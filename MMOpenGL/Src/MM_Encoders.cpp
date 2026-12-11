/*=============================================================================
	MM_Encoders.cpp: image encoders, on worker threads.

	PNG  fpng (Rich Geldreich, public domain)
	QOI  Quite OK Image (Dominic Szablewski, MIT)
	JPG, TGA, BMP  stb_image_write (Sean Barrett, public domain)

	Frames arrive as RGBA rows bottom-up as read from GL and are flipped and
	converted here, off the game thread. No engine headers: see MM_Capture.h.
=============================================================================*/

#include "MM_Capture.h"
#ifdef _WIN32
#include <windows.h>
#endif

#include <atomic>
#include <condition_variable>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <thread>
#include <chrono>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ext/fpng.h"

#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "ext/qoi.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "ext/stb_image_write.h"

namespace MMCap
{
	struct FJob
	{
		std::wstring Path;
		int Width = 0, Height = 0, Format = 0, Quality = 90;
		uint8_t* RGBA = nullptr;   // from NewFrame; freed once turned into RGB
		bool Alpha = false;        // kept as RGBA (Alpha cutout), where the format has an alpha channel
		// A depth map instead (QueueDepth): RGBA holds the depth buffer as
		// floats, rows bottom-up, 0 near to 1 far as the projection left them.
		bool  Depth = false;
		FDepthParams DP;
	};

	static std::mutex              Lock;
	static std::condition_variable WorkReady;   // a job came in, or stop
	static std::condition_variable SpaceFree;   // a job was taken, or all done
	static std::deque<FJob>        Jobs;
	static std::vector<std::thread> Workers;
	static int  MaxJobs  = 32;
	static int  Busy     = 0;
	static bool Stopping = false;
	static bool Inited   = false;
	static FStats Counts = {};

	const wchar_t* Extension(int Format)
	{
		static const wchar_t* E[] = { L"png", L"qoi", L"jpg", L"tga", L"bmp", L"avi", L"avi", L"mkv", L"mov", L"mov", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4", L"mp4" };
		return (Format >= 0 && Format < FMT_MAX) ? E[Format] : L"png";
	}

	const wchar_t* Name(int Format)
	{
		static const wchar_t* N[] = { L"PNG", L"QOI", L"JPG", L"TGA", L"BMP", L"MagicYUV", L"UTVideo", L"FFV1", L"ProRes", L"DNxHR", L"H264_NVENC", L"HEVC_NVENC", L"AV1_NVENC",
			L"MPEG4", L"H264_MF", L"HEVC_MF", L"H264_AMF", L"HEVC_AMF", L"AV1_AMF", L"H264_VAAPI", L"HEVC_VAAPI", L"AV1_VAAPI" };
		return (Format >= 0 && Format < FMT_MAX) ? N[Format] : L"PNG";
	}

	static void Append(void* Context, void* Data, int Size)
	{
		std::vector<uint8_t>* Out = (std::vector<uint8_t>*)Context;
		Out->insert(Out->end(), (uint8_t*)Data, (uint8_t*)Data + Size);
	}

	static void PngChunk(std::vector<uint8_t>& Out, const char* Type, const uint8_t* Data, uint32_t Len)
	{
		static uint32_t Table[256];
		static bool bTable = false;
		if (!bTable)
		{
			for (uint32_t n = 0; n < 256; n++)
			{
				uint32_t c = n;
				for (int k = 0; k < 8; k++)
					c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
				Table[n] = c;
			}
			bTable = true;
		}
		const uint8_t L[4] = { (uint8_t)(Len >> 24), (uint8_t)(Len >> 16), (uint8_t)(Len >> 8), (uint8_t)Len };
		Out.insert(Out.end(), L, L + 4);
		size_t Start = Out.size();
		Out.insert(Out.end(), (const uint8_t*)Type, (const uint8_t*)Type + 4);
		if (Len)
			Out.insert(Out.end(), Data, Data + Len);
		uint32_t C = 0xFFFFFFFFu;
		for (size_t i = Start; i < Out.size(); i++)
			C = Table[(C ^ Out[i]) & 0xFF] ^ (C >> 8);
		C ^= 0xFFFFFFFFu;
		const uint8_t T[4] = { (uint8_t)(C >> 24), (uint8_t)(C >> 16), (uint8_t)(C >> 8), (uint8_t)C };
		Out.insert(Out.end(), T, T + 4);
	}

	// DEPTH MAPS. A pixel's distance along the view: the projection undone.
	static inline double DepthUnits(const FDepthParams& P, float Zb)
	{
		const double n = P.NearZ, f = P.FarZ;
		const double Ndc = 2.0 * Zb - 1.0;
		return (2.0 * n * f) / (f + n - Ndc * (f - n));
	}

	// Units to 0 (black) - 1 (white) as the settings say.
	static inline double DepthShade(const FDepthParams& P, double D)
	{
		const double N = P.Near > 0.0f ? P.Near : 0.0, F = P.Far > N + 1.0 ? P.Far : N + 1.0;
		double t;
		if (P.Curve == 1)
		{
			// logarithmic: each doubling of the distance as many shades
			const double n1 = N + 1.0, d1 = (D > N ? D : N) + 1.0;
			t = log(d1 / n1) / log((F + 1.0) / n1);
		}
		else if (P.Curve == 2)
		{
			// inverse, as a depth buffer has it (from 1 unit if Near is 0)
			const double n1 = N > 1.0 ? N : 1.0, d1 = D > n1 ? D : n1;
			t = (1.0 / n1 - 1.0 / d1) / (1.0 / n1 - 1.0 / F);
		}
		else
			t = (D - N) / (F - N);
		t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
		return P.WhiteFar ? t : 1.0 - t;
	}

	static void PngGrey16(std::vector<uint8_t>& Out, int W, int H, const std::vector<uint16_t>& V)
	{
		// rows with a filter byte each (2 = "up": each byte less the byte above it), 16-bit big-endian
		std::vector<uint8_t> Raw((size_t)(W * 2 + 1) * H);
		for (int y = 0; y < H; y++)
		{
			const uint16_t* Row = &V[(size_t)y * W];
			const uint16_t* Prev = y ? &V[(size_t)(y - 1) * W] : nullptr;
			uint8_t* D = &Raw[(size_t)y * (W * 2 + 1)];
			*D++ = 2;
			for (int x = 0; x < W; x++)
			{
				const uint16_t p = Prev ? Prev[x] : 0;
				*D++ = (uint8_t)((Row[x] >> 8) - (p >> 8));
				*D++ = (uint8_t)((Row[x] & 0xFF) - (p & 0xFF));
			}
		}
		int ZLen = 0;
		unsigned char* Zl = stbi_zlib_compress(Raw.data(), (int)Raw.size(), &ZLen, 5);
		if (!Zl)
			return;
		static const uint8_t Sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
		Out.assign(Sig, Sig + 8);
		const uint8_t Ihdr[13] = { (uint8_t)(W >> 24), (uint8_t)(W >> 16), (uint8_t)(W >> 8), (uint8_t)W,
			(uint8_t)(H >> 24), (uint8_t)(H >> 16), (uint8_t)(H >> 8), (uint8_t)H,
			16, 0, 0, 0, 0 };   // 16 bits, greyscale
		PngChunk(Out, "IHDR", Ihdr, 13);
		PngChunk(Out, "IDAT", Zl, (uint32_t)ZLen);
		STBIW_FREE(Zl);
		PngChunk(Out, "IEND", nullptr, 0);
	}

	// OpenEXR, one 32-bit float channel "Z", ZIP compression (16 rows a block,
	// the format's own byte split and delta first), rows top-down.
	static void Put32(std::vector<uint8_t>& O, uint32_t v) { for (int i = 0; i < 4; i++) O.push_back((uint8_t)(v >> (8 * i))); }
	static void Attr(std::vector<uint8_t>& O, const char* Name, const char* Type, const std::vector<uint8_t>& V)
	{
		O.insert(O.end(), Name, Name + strlen(Name) + 1);
		O.insert(O.end(), Type, Type + strlen(Type) + 1);
		Put32(O, (uint32_t)V.size());
		O.insert(O.end(), V.begin(), V.end());
	}
	static void ExrZ(std::vector<uint8_t>& Out, int W, int H, const std::vector<float>& V)
	{
		std::vector<uint8_t> O = { 0x76, 0x2f, 0x31, 0x01, 2, 0, 0, 0 };
		std::vector<uint8_t> A;
		A = { 'Z', 0 }; Put32(A, 2); A.push_back(0); A.push_back(0); A.push_back(0); A.push_back(0); Put32(A, 1); Put32(A, 1); A.push_back(0);
		Attr(O, "channels", "chlist", A);
		Attr(O, "compression", "compression", { 3 });
		A.clear(); Put32(A, 0); Put32(A, 0); Put32(A, (uint32_t)(W - 1)); Put32(A, (uint32_t)(H - 1));
		Attr(O, "dataWindow", "box2i", A);
		Attr(O, "displayWindow", "box2i", A);
		Attr(O, "lineOrder", "lineOrder", { 0 });
		float One = 1.0f, Zero = 0.0f;
		A.assign((uint8_t*)&One, (uint8_t*)&One + 4);
		Attr(O, "pixelAspectRatio", "float", A);
		A.assign((uint8_t*)&Zero, (uint8_t*)&Zero + 4); A.insert(A.end(), (uint8_t*)&Zero, (uint8_t*)&Zero + 4);
		Attr(O, "screenWindowCenter", "v2f", A);
		A.assign((uint8_t*)&One, (uint8_t*)&One + 4);
		Attr(O, "screenWindowWidth", "float", A);
		O.push_back(0);
		const int Blocks = (H + 15) / 16;
		const size_t TableAt = O.size();
		O.resize(O.size() + (size_t)Blocks * 8);
		std::vector<uint8_t> Tmp, Raw;
		for (int b = 0; b < Blocks; b++)
		{
			const int y0 = b * 16, Rows = (H - y0) < 16 ? (H - y0) : 16;
			const size_t n = (size_t)Rows * W * 4;
			const uint8_t* Src = (const uint8_t*)&V[(size_t)y0 * W];
			Tmp.resize(n);
			// even bytes first, then odd
			size_t t1 = 0, t2 = (n + 1) / 2;
			for (size_t i = 0; i < n; i++)
				Tmp[(i & 1) ? t2++ : t1++] = Src[i];
			// each byte as the step from the one before
			int p = Tmp[0];
			for (size_t i = 1; i < n; i++)
			{
				const int d = (int)Tmp[i] - p + (128 + 256);
				p = Tmp[i];
				Tmp[i] = (uint8_t)d;
			}
			int ZLen = 0;
			unsigned char* Zl = stbi_zlib_compress(Tmp.data(), (int)n, &ZLen, 4);
			const uint64_t At = O.size();
			for (int i = 0; i < 8; i++)
				O[TableAt + (size_t)b * 8 + i] = (uint8_t)(At >> (8 * i));
			Put32(O, (uint32_t)y0);
			if (Zl && (size_t)ZLen < n)
			{
				Put32(O, (uint32_t)ZLen);
				O.insert(O.end(), Zl, Zl + ZLen);
			}
			else
			{
				// not smaller: stored as it is (a reader takes a full-size block as raw)
				Put32(O, (uint32_t)n);
				O.insert(O.end(), Src, Src + n);
			}
			if (Zl)
				STBIW_FREE(Zl);
		}
		Out.swap(O);
	}

	static bool EncodeDepth(FJob& J, std::vector<uint8_t>& Out)
	{
		const int W = J.Width, H = J.Height;
		const float* Z = (const float*)J.RGBA;
		const FDepthParams& P = J.DP;
		if (P.Exr == 1)
		{
			std::vector<float> V((size_t)W * H);
			for (int y = 0; y < H; y++)
			{
				const int gy = H - 1 - y;   // OpenGL's rows are bottom-up
				const float* S = Z + (size_t)gy * W;
				for (int x = 0; x < W; x++)
					V[(size_t)y * W + x] = (float)DepthUnits(P, S[x]);
			}
			free(J.RGBA);
			J.RGBA = nullptr;
			ExrZ(Out, W, H, V);
			return !Out.empty();
		}
		std::vector<uint16_t> V((size_t)W * H);
		for (int y = 0; y < H; y++)
		{
			const int gy = H - 1 - y;
			const float* S = Z + (size_t)gy * W;
			for (int x = 0; x < W; x++)
				V[(size_t)y * W + x] = (uint16_t)(DepthShade(P, DepthUnits(P, S[x])) * 65535.0 + 0.5);
		}
		free(J.RGBA);
		J.RGBA = nullptr;
		PngGrey16(Out, W, H, V);
		return !Out.empty();
	}

	struct FDepthViewJob
	{
		const float* Z;
		uint16_t* RGBA;
		int W, H;
		const FDepthParams* P;
	};

	static void Parallel(size_t N, int Threads, void (*Work)(size_t, size_t, void*), void* Ctx);

	static void DepthViewWork(size_t B, size_t E, void* C)
	{
		FDepthViewJob& J = *(FDepthViewJob*)C;
		for (size_t i = B; i < E; i++)
		{
			const uint16_t v = (uint16_t)(DepthShade(*J.P, DepthUnits(*J.P, J.Z[i])) * 65535.0 + 0.5);
			J.RGBA[i * 4 + 0] = J.RGBA[i * 4 + 1] = J.RGBA[i * 4 + 2] = v;
			J.RGBA[i * 4 + 3] = 65535;
		}
	}

	void DepthToRGBA16(const float* Z, uint16_t* RGBA, int Width, int Height, const FDepthParams& P, int Threads)
	{
		FDepthViewJob J = { Z, RGBA, Width, Height, &P };
		Parallel((size_t)Width * Height, Threads, DepthViewWork, &J);
	}

	void DepthToRGBA(const float* Z, uint8_t* RGBA, int Width, int Height, const FDepthParams& P, int Threads)
	{
		std::vector<uint16_t> Wide((size_t)Width * Height * 4);
		DepthToRGBA16(Z, Wide.data(), Width, Height, P, Threads);
		for (size_t i = 0; i < Wide.size(); i++)
			RGBA[i] = (uint8_t)((Wide[i] + 128) / 257);
	}

	static bool Encode(FJob& J, std::vector<uint8_t>& Out)
	{
		if (J.Depth)
			return EncodeDepth(J, Out);
		const int W = J.Width, H = J.Height;
		// Top-down Rgb (or Rgba, with its alpha: C 4). With room to spare at
		// the end: fpng reads each 3-byte pixel as 4 bytes, so the last one
		// reads past the end of the picture (a crash whenever the buffer
		// ended at a page boundary).
		const int C = (J.Alpha && (J.Format == FMT_PNG || J.Format == FMT_QOI || J.Format == FMT_TGA)) ? 4 : 3;
		std::vector<uint8_t> Rgb((size_t)W * H * C + 64);
		for (int y = 0; y < H; y++)
		{
			const uint8_t* S = J.RGBA + (size_t)(H - 1 - y) * W * 4;
			uint8_t* D = &Rgb[(size_t)y * W * C];
			if (C == 4)
				memcpy(D, S, (size_t)W * 4);
			else
				for (int x = 0; x < W; x++, S += 4, D += 3)
				{
					D[0] = S[0];
					D[1] = S[1];
					D[2] = S[2];
				}
		}
		free(J.RGBA);
		J.RGBA = nullptr;

		switch (J.Format)
		{
			case FMT_QOI:
			{
				qoi_desc Desc = { (unsigned int)W, (unsigned int)H, (unsigned char)C, QOI_SRGB };
				int Len = 0;
				void* P = qoi_encode(Rgb.data(), &Desc, &Len);
				if (!P)
					return false;
				Out.assign((uint8_t*)P, (uint8_t*)P + Len);
				free(P);
				return true;
			}
			case FMT_JPG:
				return stbi_write_jpg_to_func(Append, &Out, W, H, 3, Rgb.data(), J.Quality < 1 ? 90 : (J.Quality > 100 ? 100 : J.Quality)) != 0;
			case FMT_TGA:
				return stbi_write_tga_to_func(Append, &Out, W, H, C, Rgb.data()) != 0;
			case FMT_BMP:
				return stbi_write_bmp_to_func(Append, &Out, W, H, 3, Rgb.data()) != 0;
			default:
				return fpng::fpng_encode_image_to_memory(Rgb.data(), W, H, C, Out);
		}
	}

	static bool SaveFile(const std::wstring& Path, const std::vector<uint8_t>& Data)
	{
#ifdef _WIN32
		FILE* F = _wfopen(Path.c_str(), L"wb");
#else
		std::string Narrow(Path.begin(), Path.end());
		FILE* F = fopen(Narrow.c_str(), "wb");
#endif
		if (!F)
			return false;
		bool Ok = fwrite(Data.data(), 1, Data.size(), F) == Data.size();
		Ok = (fclose(F) == 0) && Ok;
		return Ok;
	}

	static void Worker()
	{
		for (;;)
		{
			FJob J;
			{
				std::unique_lock<std::mutex> L(Lock);
				WorkReady.wait(L, [] { return Stopping || !Jobs.empty(); });
				if (Jobs.empty())
					return;   // stopping, and nothing left
				J = std::move(Jobs.front());
				Jobs.front().RGBA = nullptr;
				Jobs.pop_front();
				Busy++;
			}
			SpaceFree.notify_all();
			// below the game and the rest of the desktop (encoding waits,
			// they do not), unless the take is at full power
			KeepPriority();

			auto T0 = std::chrono::steady_clock::now();
			std::vector<uint8_t> Out;
			bool Ok = Encode(J, Out) && SaveFile(J.Path, Out);
			// Nothing half-written is left behind (a full disk leaves empty
			// files otherwise).
			if (!Ok)
			{
#ifdef _WIN32
				_wremove(J.Path.c_str());
#else
				std::string Narrow(J.Path.begin(), J.Path.end());
				remove(Narrow.c_str());
#endif
			}
			const uint64_t Written = Out.size();
			Out.clear();
			Out.shrink_to_fit();
			double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();

			{
				std::lock_guard<std::mutex> L(Lock);
				Busy--;
				Counts.EncodeSeconds += Secs;
				if (Ok)
				{
					Counts.Written++;
					Counts.Bytes += Written;
				}
				else
				{
					Counts.Failed++;
					wcsncpy(Counts.LastError, J.Path.c_str(), 511);
					Counts.LastError[511] = 0;
				}
			}
			SpaceFree.notify_all();
		}
	}

	void Start(int NumThreads, int MaxQueued)
	{
		if (!Inited)
		{
			fpng::fpng_init();
			Inited = true;
		}
		if (NumThreads <= 0)
		{
			int C = Cores();
			NumThreads = C > 2 ? C - 1 : 1;
		}
		if (NumThreads > (FullPower() ? 64 : 32))
			NumThreads = FullPower() ? 64 : 32;
		// Another number of threads than are running: those finish first.
		if (!Workers.empty() && (int)Workers.size() != NumThreads)
			Stop();
		std::lock_guard<std::mutex> L(Lock);
		MaxJobs = MaxQueued < 2 ? 2 : MaxQueued;
		if (!Workers.empty())
			return;
		Stopping = false;
		for (int i = 0; i < NumThreads; i++)
			Workers.emplace_back(Worker);
	}

	uint8_t* NewFrame(size_t Bytes)
	{
		return (uint8_t*)malloc(Bytes);
	}

	void FreeFrame(uint8_t* Frame)
	{
		free(Frame);
	}

	void Queue(const wchar_t* Path, int Width, int Height, uint8_t* RGBA, int Format, int Quality, bool Alpha)
	{
		FJob J;
		J.Alpha = Alpha;
		J.Path = Path;
		J.Width = Width;
		J.Height = Height;
		J.Format = Format;
		J.Quality = Quality;
		J.RGBA = RGBA;
		{
			std::unique_lock<std::mutex> L(Lock);
			if ((int)Jobs.size() >= MaxJobs)
			{
				const auto T0 = std::chrono::steady_clock::now();
				SpaceFree.wait(L, [] { return (int)Jobs.size() < MaxJobs; });
				Counts.WaitSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
			}
			Jobs.push_back(std::move(J));
		}
		WorkReady.notify_one();
	}

	// Motion blur's adding up, split by rows over the processor's threads.
	static void Parallel(size_t N, int Threads, void (*Work)(size_t, size_t, void*), void* Ctx)
	{
		if (Threads < 1)
			Threads = 1;
		if (Threads > 64)
			Threads = 64;
		if (Threads == 1 || N < 65536)
		{
			Work(0, N, Ctx);
			return;
		}
		std::vector<std::thread> T;
		const size_t Chunk = (N + Threads - 1) / Threads;
		for (int t = 1; t < Threads; t++)
		{
			const size_t B = Chunk * t, E = (B + Chunk < N) ? B + Chunk : N;
			if (B < E)
				T.emplace_back(Work, B, E, Ctx);
		}
		Work(0, Chunk < N ? Chunk : N, Ctx);
		for (auto& Th : T)
			Th.join();
	}

	struct FAccumJob
	{
		float* Sum;
		uint8_t* RGBA;
		const float* ToLinear;
		const uint8_t* ToScreen;
		float K;               // add: the picture's weight; average: 1 / the weights' sum
		const float* Boost;    // add: bright trails, by the brightest channel (256), or null
		const float* Y;        // average, roll back: each value's light after the boost (256, rising)
		int Mode;              // average: 0 clip, 1 keep colour, 2 roll back
	};

	static void AddWork(size_t B, size_t E, void* C)
	{
		FAccumJob& J = *(FAccumJob*)C;
		float* S = J.Sum + B * 3;
		const uint8_t* P = J.RGBA + B * 4;
		if (!J.Boost)
		{
			for (size_t p = B; p < E; p++, P += 4, S += 3)
			{
				S[0] += J.ToLinear[P[0]] * J.K;
				S[1] += J.ToLinear[P[1]] * J.K;
				S[2] += J.ToLinear[P[2]] * J.K;
			}
			return;
		}
		for (size_t p = B; p < E; p++, P += 4, S += 3)
		{
			uint8_t M = P[0] > P[1] ? P[0] : P[1];
			if (P[2] > M)
				M = P[2];
			const float F = J.K * J.Boost[M];
			S[0] += J.ToLinear[P[0]] * F;
			S[1] += J.ToLinear[P[1]] * F;
			S[2] += J.ToLinear[P[2]] * F;
		}
	}

	// The light x (0-1) whose boosted light is y: the boost undone (Y rises with x).
	static float Unboost(const float* Y, const float* ToLinear, float y)
	{
		if (y >= Y[255])
			return 1.0f;
		int Lo = 0, Hi = 255;
		while (Hi - Lo > 1)
		{
			int Mid = (Lo + Hi) / 2;
			if (Y[Mid] <= y)
				Lo = Mid;
			else
				Hi = Mid;
		}
		const float D = Y[Hi] - Y[Lo];
		const float t = D > 0.0f ? (y - Y[Lo]) / D : 0.0f;
		return ToLinear[Lo] + (ToLinear[Hi] - ToLinear[Lo]) * t;
	}

	static void AverageWork(size_t B, size_t E, void* C)
	{
		FAccumJob& J = *(FAccumJob*)C;
		float* S = J.Sum + B * 3;
		uint8_t* P = J.RGBA + B * 4;
		for (size_t p = B; p < E; p++, P += 4, S += 3)
		{
			float V[3] = { S[0] * J.K, S[1] * J.K, S[2] * J.K };
			if (J.Mode)
			{
				float M = V[0] > V[1] ? V[0] : V[1];
				if (V[2] > M)
					M = V[2];
				float Scale = 1.0f;
				if (J.Mode == 1 && M > 1.0f)
					Scale = 1.0f / M;                                   // keep colour: the brightest channel just white
				else if (J.Mode == 2 && J.Y && M > 0.0f)
					Scale = Unboost(J.Y, J.ToLinear, M) / M;            // roll back: what stood still is as it was
				V[0] *= Scale; V[1] *= Scale; V[2] *= Scale;
			}
			for (int c = 0; c < 3; c++)
			{
				int v = (int)(V[c] * 65535.0f + 0.5f);
				P[c] = J.ToScreen[v > 65535 ? 65535 : (v < 0 ? 0 : v)];
				S[c] = 0.0f;
			}
			P[3] = 255;
		}
	}

	void AccumAdd(float* Sum, const uint8_t* RGBA, size_t Pixels, const float* ToLinear, int Threads, float Weight, const float* Boost)
	{
		FAccumJob J = { Sum, (uint8_t*)RGBA, ToLinear, nullptr, Weight, Boost, nullptr, 0 };
		Parallel(Pixels, Threads, AddWork, &J);
	}

	void AccumAverage(float* Sum, uint8_t* RGBA, size_t Pixels, float Weights, const uint8_t* ToScreen, int Threads, const float* ToLinear, int Mode, const float* Y)
	{
		FAccumJob J = { Sum, RGBA, ToLinear, ToScreen, 1.0f / (Weights > 0.0f ? Weights : 1.0f), nullptr, Y, Mode };
		Parallel(Pixels, Threads, AverageWork, &J);
	}

	void QueueDepth(const wchar_t* Path, int Width, int Height, uint8_t* Floats, const FDepthParams& P)
	{
		FJob J;
		J.Path = Path;
		J.Width = Width;
		J.Height = Height;
		J.RGBA = Floats;
		J.Depth = true;
		J.DP = P;
		{
			std::unique_lock<std::mutex> L(Lock);
			if ((int)Jobs.size() >= MaxJobs)
			{
				const auto T0 = std::chrono::steady_clock::now();
				SpaceFree.wait(L, [] { return (int)Jobs.size() < MaxJobs; });
				Counts.WaitSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
			}
			Jobs.push_back(std::move(J));
		}
		WorkReady.notify_one();
	}

	void Drain()
	{
		{
			std::unique_lock<std::mutex> L(Lock);
			SpaceFree.wait(L, [] { return Jobs.empty() && Busy == 0; });
		}
		MMVid::Drain();
	}

	void Stop()
	{
		{
			std::lock_guard<std::mutex> L(Lock);
			Stopping = true;
		}
		WorkReady.notify_all();
		for (auto& T : Workers)
			if (T.joinable())
				T.join();
		Workers.clear();
		std::lock_guard<std::mutex> L(Lock);
		Stopping = false;
	}

	FStats Stats()
	{
		FStats S;
		{
			std::lock_guard<std::mutex> L(Lock);
			S = Counts;
		}
		MMVid::AddStats(S);
		return S;
	}

	void ResetStats()
	{
		{
			std::lock_guard<std::mutex> L(Lock);
			Counts = FStats{};
		}
		MMVid::ResetStats();
	}

	int Cores()
	{
		int C = (int)std::thread::hardware_concurrency();
		return C > 0 ? C : 1;
	}

	int Threads()
	{
		std::lock_guard<std::mutex> L(Lock);
		return (int)Workers.size();
	}

	/*-------------------------------------------------------------------------
		Full power (THREADS=ALL): the writer threads at normal priority, as
		many as the processor has, and on Windows the process kept out of
		power throttling (EcoQoS: Windows 11 puts a window in the background
		on the slower cores). Otherwise the writers run below the game.
	-------------------------------------------------------------------------*/

	static std::atomic<int> FullOn{ 0 };

	bool FullPower()
	{
		return FullOn.load() != 0;
	}

	void SetFullPower(bool On)
	{
		const int Was = FullOn.exchange(On ? 1 : 0);
#ifdef _WIN32
		if (Was == (On ? 1 : 0))
			return;
		// (SetProcessInformation: Windows 8 and later; ProcessPowerThrottling
		// is class 4, execution speed bit 1. Control without State: never
		// throttled; neither: Windows decides again.)
		typedef BOOL (WINAPI *FSetInfo)(HANDLE, int, void*, DWORD);
		static FSetInfo Set = (FSetInfo)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation");
		if (Set)
		{
			struct { ULONG Version, ControlMask, StateMask; } S = { 1, On ? 1u : 0u, 0u };
			Set(GetCurrentProcess(), 4, &S, sizeof(S));
		}
#else
		(void)Was;
#endif
	}

	// From each writer thread as it takes a job: its priority as the take wants it.
	void KeepPriority()
	{
#ifdef _WIN32
		thread_local int Mine = -1;
		const int Want = FullOn.load();
		if (Mine != Want)
		{
			SetThreadPriority(GetCurrentThread(), Want ? THREAD_PRIORITY_NORMAL : THREAD_PRIORITY_BELOW_NORMAL);
			Mine = Want;
		}
#endif
	}

	/*-------------------------------------------------------------------------
		A copy out of a buffer the graphics driver has mapped, on a thread of
		its own: a live recording's frame leaves the game's thread with no
		copy of its own there (CopyStart, then CopyTake on a later frame).
	-------------------------------------------------------------------------*/

	static std::thread             CopyThread;
	static std::mutex              CopyLock;
	static std::condition_variable CopyWake, CopyDone;
	static const void*             CopySrc = nullptr;
	static size_t                  CopyBytes = 0;
	static size_t                  CopyPitch = 0;      // CopyStartRows: the source's row pitch (0: one block)
	static size_t                  CopyRow = 0;        // ... and the bytes of a row
	static int                     CopyRows = 0;
	static uint8_t*                CopyOut = nullptr;
	static int                     CopyState = 0;   // 0 idle, 1 copying, 2 done
	static bool                    CopyQuit = false;

	static void CopyRun()
	{
		for (;;)
		{
			const void* Src;
			size_t Bytes, Pitch, Row;
			int Rows;
			{
				std::unique_lock<std::mutex> L(CopyLock);
				CopyWake.wait(L, [] { return CopyQuit || CopyState == 1; });
				if (CopyQuit)
					return;
				Src = CopySrc;
				Bytes = CopyBytes;
				Pitch = CopyPitch;
				Row = CopyRow;
				Rows = CopyRows;
			}
			KeepPriority();   // the game first, unless at full power
			uint8_t* Out = (uint8_t*)malloc(Bytes);
			if (Out && Pitch)
			{
				// rows top-down at Pitch into rows bottom-up (OpenGL's order)
				for (int y = 0; y < Rows; y++)
					memcpy(Out + (size_t)(Rows - 1 - y) * Row, (const uint8_t*)Src + (size_t)y * Pitch, Row);
			}
			else if (Out)
				memcpy(Out, Src, Bytes);
			{
				std::lock_guard<std::mutex> L(CopyLock);
				CopyOut = Out;
				CopyState = 2;
			}
			CopyDone.notify_all();
		}
	}

	bool CopyStart(const void* Src, size_t Bytes)
	{
		{
			std::lock_guard<std::mutex> L(CopyLock);
			if (CopyState != 0)
				return false;
			if (!CopyThread.joinable())
			{
				CopyQuit = false;
				CopyThread = std::thread(CopyRun);
			}
			CopySrc = Src;
			CopyBytes = Bytes;
			CopyPitch = 0;
			CopyOut = nullptr;
			CopyState = 1;
		}
		CopyWake.notify_all();
		return true;
	}

	bool CopyStartRows(const void* Src, size_t Pitch, size_t RowBytes, int Rows)
	{
		{
			std::lock_guard<std::mutex> L(CopyLock);
			if (CopyState != 0)
				return false;
			if (!CopyThread.joinable())
			{
				CopyQuit = false;
				CopyThread = std::thread(CopyRun);
			}
			CopySrc = Src;
			CopyBytes = RowBytes * (size_t)Rows;
			CopyPitch = Pitch;
			CopyRow = RowBytes;
			CopyRows = Rows;
			CopyOut = nullptr;
			CopyState = 1;
		}
		CopyWake.notify_all();
		return true;
	}

	int CopyTake(uint8_t** Out, bool Wait)
	{
		std::unique_lock<std::mutex> L(CopyLock);
		if (CopyState == 0)
			return -1;
		if (Wait)
			CopyDone.wait(L, [] { return CopyState == 2; });
		if (CopyState != 2)
			return 0;
		*Out = CopyOut;
		CopyOut = nullptr;
		CopyState = 0;
		return 1;
	}

	void CopyStop()
	{
		uint8_t* Left = nullptr;
		CopyTake(&Left, true);
		free(Left);
		{
			std::lock_guard<std::mutex> L(CopyLock);
			CopyQuit = true;
		}
		CopyWake.notify_all();
		if (CopyThread.joinable())
			CopyThread.join();
	}
}
