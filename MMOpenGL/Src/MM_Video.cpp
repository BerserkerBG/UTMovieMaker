/*=============================================================================
	MM_Video.cpp: video output through FFmpeg.

	One file per pass: <CapturePath>\CaptureK\CaptureK-<pass>.<ext>.

	  MagicYUV .avi, UTVideo .avi, FFV1 .mkv   lossless RGB (alpha capable)
	  ProRes 4444 .mov, DNxHR 444 .mov         10-bit 4:4:4
	  H264/HEVC/AV1 _NVENC, _AMF, _VAAPI; H264/HEVC _MF  .mp4 hardware encoders
	  MPEG4 .mp4                                software, plays anywhere
	CaptureQuality sets the lossy encoders' quality (100 best). Lossy output
	is BT.709 limited range and tagged as such.

	FFmpeg's LGPL libraries (avcodec, avformat, avutil, swscale) ship as
	DLLs in System\MMOpenGL\ and are loaded by full path when a
	video take starts, so nothing else needs them and no other FFmpeg on the
	system is picked up. Entry points come from GetProcAddress; the headers
	only provide types.

	VA-API (Linux): libavutil needs libva.so.2 and libva-drm.so.2. The
	system's are loaded first (they match its VA drivers); without them, or
	when they are too old for libavutil, the ones in System/MMOpenGL. The
	encoders work on the graphics card's own surfaces: each picture is
	converted to NV12 here and uploaded. The render node (/dev/dri/renderD128
	and on) is the first whose driver opens the encoder, kept for the session.

	One writer thread per file converts, encodes and writes in order; the
	encoders slice frames over CaptureThreads threads. External audio from
	MMOpenAL is muxed in when available (MMVidAudioWanted).

	No engine headers: see MM_Capture.h.
=============================================================================*/

#include "MM_Capture.h"
#ifdef _WIN32
#include <windows.h>
#define MMV_EXPORT extern "C" __declspec(dllexport)
#else
#include <dlfcn.h>
#include <sys/stat.h>
#define MMV_EXPORT extern "C" __attribute__((visibility("default")))
#endif

#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <cwctype>
#include <chrono>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

namespace MMVid
{
	/*-------------------------------------------------------------------------
		The libraries, loaded by hand.
	-------------------------------------------------------------------------*/

	#define MMV_FUNCS(X) \
		X(avcodec, avcodec_find_encoder_by_name) \
		X(avcodec, avcodec_alloc_context3) \
		X(avcodec, avcodec_open2) \
		X(avcodec, avcodec_send_frame) \
		X(avcodec, avcodec_receive_packet) \
		X(avcodec, avcodec_free_context) \
		X(avcodec, avcodec_parameters_from_context) \
		X(avcodec, avcodec_get_supported_config) \
		X(avcodec, av_packet_alloc) \
		X(avcodec, av_packet_free) \
		X(avcodec, av_packet_unref) \
		X(avcodec, av_packet_rescale_ts) \
		X(avformat, avformat_alloc_output_context2) \
		X(avformat, avformat_new_stream) \
		X(avformat, avio_open) \
		X(avformat, avio_closep) \
		X(avformat, avio_size) \
		X(avformat, avformat_write_header) \
		X(avformat, av_interleaved_write_frame) \
		X(avformat, av_write_trailer) \
		X(avformat, avformat_free_context) \
		X(avutil, av_frame_alloc) \
		X(avutil, av_frame_free) \
		X(avutil, av_frame_get_buffer) \
		X(avutil, av_frame_make_writable) \
		X(avutil, av_opt_set) \
		X(avutil, av_opt_set_int) \
		X(avutil, av_strerror) \
		X(avutil, av_log_set_callback) \
		X(avutil, av_log_set_level) \
		X(avutil, av_d2q) \
		X(avutil, av_frame_unref) \
		X(avutil, av_buffer_ref) \
		X(avutil, av_buffer_unref) \
		X(avutil, av_hwdevice_ctx_create) \
		X(avutil, av_hwframe_ctx_alloc) \
		X(avutil, av_hwframe_ctx_init) \
		X(avutil, av_hwframe_get_buffer) \
		X(avutil, av_hwframe_transfer_data) \
		X(swscale, sws_scale_frame) \
		X(swscale, sws_alloc_context) \
		X(swscale, sws_init_context) \
		X(swscale, sws_freeContext) \
		X(swscale, sws_setColorspaceDetails) \
		X(swscale, sws_getCoefficients)

	struct FApi
	{
		#define MMV_PTR(Lib, Name) decltype(&::Name) Name = nullptr;
		MMV_FUNCS(MMV_PTR)
		#undef MMV_PTR
	};
	static FApi Api;
	static bool Loaded = false;
	static std::wstring LoadError;

	static std::wstring Widen(const char* S)
	{
		std::wstring W;
		for (; S && *S; S++)
			W += (wchar_t)(unsigned char)*S;
		return W;
	}

	// The libraries' folder: System\MMOpenGL\, next to this DLL.
	static std::wstring LibFolder()
	{
#ifdef _WIN32
		HMODULE Self = nullptr;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&LibFolder, &Self);
		wchar_t Buf[MAX_PATH * 2] = L"";
		GetModuleFileNameW(Self, Buf, MAX_PATH * 2);
		std::wstring P = Buf;
		size_t Slash = P.find_last_of(L"\\/");
		P = (Slash == std::wstring::npos) ? L"" : P.substr(0, Slash + 1);
		return P + L"MMOpenGL\\";
#else
		Dl_info Info;
		if (!dladdr((void*)&LibFolder, &Info) || !Info.dli_fname)
			return L"";
		std::string P = Info.dli_fname;
		size_t Slash = P.find_last_of('/');
		P = (Slash == std::string::npos) ? "" : P.substr(0, Slash + 1);
		return Widen(P.c_str()) + L"MMOpenGL/";
#endif
	}

	static bool Load()
	{
		if (Loaded)
			return true;
#ifdef _WIN32
		const std::wstring Dir = LibFolder();
		// Dependencies first; by full path, and LOAD_WITH_ALTERED_SEARCH_PATH
		// so each finds the others in the same folder.
		static const wchar_t* Files[] = { L"avutil-59.dll", L"swscale-8.dll", L"avcodec-61.dll", L"avformat-61.dll" };
		HMODULE Mod[4] = {};
		for (int i = 0; i < 4; i++)
		{
			Mod[i] = LoadLibraryExW((Dir + Files[i]).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
			if (!Mod[i])
			{
				LoadError = L"the video libraries are missing: " + Dir + Files[i] + L" could not be loaded";
				return false;
			}
		}
		HMODULE avutil = Mod[0], swscale = Mod[1], avcodec = Mod[2], avformat = Mod[3];
		#define MMV_GET(Lib, Name) \
			Api.Name = (decltype(Api.Name))GetProcAddress(Lib, #Name); \
			if (!Api.Name) { LoadError = L"the video libraries are not the right version (no " + Widen(#Name) + L")"; return false; }
		MMV_FUNCS(MMV_GET)
		#undef MMV_GET
		Loaded = true;
		return true;
#else
		// The same four, as Linux names them, by full path and in this
		// order: each one's own NEEDED entries (by soname) are then the ones
		// already loaded. RTLD_GLOBAL so they find each other's symbols.
		const std::wstring DirW = LibFolder();
		std::string Dir;
		for (wchar_t C : DirW)
			Dir += (char)C;
		// libavutil's VA-API part: the system's libva, else ours; a system
		// libva libavutil cannot use (older than the 2.14 it was built
		// with) is let go and ours taken instead.
		static const char* Va[] = { "libva.so.2", "libva-drm.so.2" };
		void* VaMod[2] = {};
		bool VaOwn = false;
		auto OwnVa = [&]()
		{
			for (int v = 1; v >= 0; v--)
				if (VaMod[v])
					dlclose(VaMod[v]);
			VaOwn = true;
			for (int v = 0; v < 2; v++)
				VaMod[v] = dlopen((Dir + Va[v]).c_str(), RTLD_NOW | RTLD_GLOBAL);
		};
		for (int v = 0; v < 2 && (v == 0 || VaMod[0]); v++)
			VaMod[v] = dlopen(Va[v], RTLD_NOW | RTLD_GLOBAL);
		if (!VaMod[0] || !VaMod[1])
			OwnVa();
		static const char* Files[] = { "libavutil.so.59", "libswscale.so.8", "libavcodec.so.61", "libavformat.so.61" };
		void* Mod[4] = {};
		for (int i = 0; i < 4; i++)
		{
			Mod[i] = dlopen((Dir + Files[i]).c_str(), RTLD_NOW | RTLD_GLOBAL);
			if (!Mod[i] && i == 0 && !VaOwn)
			{
				OwnVa();
				Mod[i] = dlopen((Dir + Files[i]).c_str(), RTLD_NOW | RTLD_GLOBAL);
			}
			if (!Mod[i])
			{
				LoadError = L"the video libraries are missing: " + DirW + Widen(Files[i]) + L" could not be loaded (" + Widen(dlerror()) + L")";
				return false;
			}
		}
		void *avutil = Mod[0], *swscale = Mod[1], *avcodec = Mod[2], *avformat = Mod[3];
		#define MMV_GET(Lib, Name) \
			Api.Name = (decltype(Api.Name))dlsym(Lib, #Name); \
			if (!Api.Name) { LoadError = L"the video libraries are not the right version (no " + Widen(#Name) + L")"; return false; }
		MMV_FUNCS(MMV_GET)
		#undef MMV_GET
		Loaded = true;
		return true;
#endif
	}

	// FFmpeg's own messages: errors only, the last one kept to say why
	// something failed.
	static std::mutex LogLock;
	static char LastLog[512] = "";
	static void LogCallback(void*, int Level, const char* Fmt, va_list Args)
	{
		if (Level > AV_LOG_ERROR)
			return;
		std::lock_guard<std::mutex> L(LogLock);
		vsnprintf(LastLog, sizeof(LastLog), Fmt, Args);
		size_t N = strlen(LastLog);
		while (N && (LastLog[N - 1] == '\n' || LastLog[N - 1] == '\r'))
			LastLog[--N] = 0;
	}

	static std::string Utf8(const std::wstring& W)
	{
#ifdef _WIN32
		int N = WideCharToMultiByte(CP_UTF8, 0, W.c_str(), -1, nullptr, 0, nullptr, nullptr);
		std::string S(N > 0 ? N - 1 : 0, '\0');
		if (N > 1)
			WideCharToMultiByte(CP_UTF8, 0, W.c_str(), -1, &S[0], N, nullptr, nullptr);
		return S;
#else
		// wchar_t is a whole code point here
		std::string S;
		for (wchar_t WC : W)
		{
			const unsigned int C = (unsigned int)WC;
			if (C < 0x80) S += (char)C;
			else if (C < 0x800) { S += (char)(0xC0 | (C >> 6)); S += (char)(0x80 | (C & 0x3F)); }
			else if (C < 0x10000) { S += (char)(0xE0 | (C >> 12)); S += (char)(0x80 | ((C >> 6) & 0x3F)); S += (char)(0x80 | (C & 0x3F)); }
			else { S += (char)(0xF0 | (C >> 18)); S += (char)(0x80 | ((C >> 12) & 0x3F)); S += (char)(0x80 | ((C >> 6) & 0x3F)); S += (char)(0x80 | (C & 0x3F)); }
		}
		return S;
#endif
	}

	// A file's size in bytes; 0 if it cannot be read.
	static int64_t MMVFileSize(const std::wstring& Path)
	{
#ifdef _WIN32
		FILE* Fl = _wfopen(Path.c_str(), L"rb");
		if (!Fl)
			return 0;
		_fseeki64(Fl, 0, SEEK_END);
		const int64_t Size = _ftelli64(Fl);
		fclose(Fl);
		return Size;
#else
		struct stat St;
		return stat(Utf8(Path).c_str(), &St) == 0 ? (int64_t)St.st_size : 0;
#endif
	}

	static std::wstring ErrText(int Err)
	{
		char Buf[256] = "";
		Api.av_strerror(Err, Buf, sizeof(Buf));
		std::wstring W = Widen(Buf);
		std::lock_guard<std::mutex> L(LogLock);
		if (LastLog[0])
			W += L" (" + Widen(LastLog) + L")";
		LastLog[0] = 0;
		return W;
	}

	/*-------------------------------------------------------------------------
		Formats.
	-------------------------------------------------------------------------*/

	struct FSpec
	{
		const char* Encoder;
		AVPixelFormat Pix[3];     // wanted, in order; the first the encoder takes is used
		bool Lossless;            // RGB as drawn: no colour conversion
	};

	static FSpec SpecOf(int Format)
	{
		switch (Format)
		{
			case MMCap::FMT_MAGICYUV:   return { "magicyuv",   { AV_PIX_FMT_GBRP, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, true };
			case MMCap::FMT_UTVIDEO:    return { "utvideo",    { AV_PIX_FMT_GBRP, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, true };
			case MMCap::FMT_FFV1:       return { "ffv1",       { AV_PIX_FMT_BGR0, AV_PIX_FMT_GBRP, AV_PIX_FMT_NONE }, true };
			case MMCap::FMT_PRORES:     return { "prores_ks",  { AV_PIX_FMT_YUV444P10, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_DNXHR:      return { "dnxhd",      { AV_PIX_FMT_YUV444P10, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
			// (NV12 first: the encoder's own layout, and the card's conversion's)
			case MMCap::FMT_H264_NVENC: return { "h264_nvenc", { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_HEVC_NVENC: return { "hevc_nvenc", { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_AV1_NVENC:  return { "av1_nvenc",  { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_MPEG4:      return { "mpeg4",      { AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_H264_MF:    return { "h264_mf",    { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_HEVC_MF:    return { "hevc_mf",    { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_H264_AMF:   return { "h264_amf",   { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_HEVC_AMF:   return { "hevc_amf",   { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_AV1_AMF:    return { "av1_amf",    { AV_PIX_FMT_NV12, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE }, false };
			// (converted here to NV12; the encoder takes it as a VA surface)
			case MMCap::FMT_H264_VAAPI: return { "h264_vaapi", { AV_PIX_FMT_NV12, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_HEVC_VAAPI: return { "hevc_vaapi", { AV_PIX_FMT_NV12, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
			case MMCap::FMT_AV1_VAAPI:  return { "av1_vaapi",  { AV_PIX_FMT_NV12, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
		}
		return { nullptr, { AV_PIX_FMT_NONE, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, true };
	}

	static AVPixelFormat PickPix(const AVCodec* C, const FSpec& Sp)
	{
		const void* Cfg = nullptr;
		int N = 0;
		if (Api.avcodec_get_supported_config(nullptr, C, AV_CODEC_CONFIG_PIX_FORMAT, 0, &Cfg, &N) < 0 || !Cfg)
			return Sp.Pix[0];   // takes any
		const AVPixelFormat* List = (const AVPixelFormat*)Cfg;
		for (int w = 0; w < 3 && Sp.Pix[w] != AV_PIX_FMT_NONE; w++)
			for (int i = 0; i < N; i++)
				if (List[i] == Sp.Pix[w])
					return Sp.Pix[w];
		return AV_PIX_FMT_NONE;
	}

	static int Clampi(int V, int Lo, int Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }

	static bool IsVaapi(int Format) { return Format >= MMCap::FMT_H264_VAAPI && Format <= MMCap::FMT_AV1_VAAPI; }

	// VA-API devices, one per render node (/dev/dri/renderD128 + n), made
	// when first asked for; VaNode: the one whose encoder opened (-1: none
	// yet). Kept for the session.
	static const int VaNodes = 8;
	static AVBufferRef* VaDev[VaNodes] = {};
	static bool VaTried[VaNodes] = {};
	static bool VaThere[VaNodes] = {};
	static int VaNode = -1;

	static AVBufferRef* VaDevice(int N, std::wstring& Error)
	{
		char Path[64];
		snprintf(Path, sizeof(Path), "/dev/dri/renderD%d", 128 + N);
		if (!VaTried[N])
		{
			VaTried[N] = true;
			FILE* Node = fopen(Path, "rb");
			VaThere[N] = Node != nullptr;
			if (Node)
				fclose(Node);
			if (VaThere[N] && Api.av_hwdevice_ctx_create(&VaDev[N], AV_HWDEVICE_TYPE_VAAPI, Path, nullptr, 0) < 0)
				VaDev[N] = nullptr;
		}
		if (VaThere[N] && !VaDev[N])
			Error = Widen(Path) + L": no VA-API driver for this graphics card";
		return VaDev[N];
	}

	// Media Foundation: the graphics card's encoder is tried first (Check);
	// if Windows has none for this format, its own, on the processor.
	static bool MfHw = true;
	static bool LiveSpeed = false;   // a live recording: encoders set to keep up with the game (MMVid::SetLive)

	// The encoder for a W x H picture, open. Null: Error says why.
	// The same with an alpha channel (Alpha cutout): only those formats that
	// have one; the others as ever.
	static FSpec AlphaSpecOf(int Format)
	{
		switch (Format)
		{
			case MMCap::FMT_MAGICYUV: return { "magicyuv",  { AV_PIX_FMT_GBRAP, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, true };
			case MMCap::FMT_UTVIDEO:  return { "utvideo",   { AV_PIX_FMT_GBRAP, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, true };
			case MMCap::FMT_FFV1:     return { "ffv1",      { AV_PIX_FMT_BGRA, AV_PIX_FMT_GBRAP, AV_PIX_FMT_NONE }, true };
			case MMCap::FMT_PRORES:   return { "prores_ks", { AV_PIX_FMT_YUVA444P10, AV_PIX_FMT_NONE, AV_PIX_FMT_NONE }, false };
		}
		return SpecOf(Format);
	}

	// The lossy formats: a fixed quantiser from Quality, no B-frames, a key
	// frame every 2 seconds, and the encoder's quicker settings - the file's
	// size is the Quality slider's to decide, the encoder's speed comes first.
	// (Node: VA-API's render node.)
	static AVCodecContext* OpenEncoderOn(int Format, int Quality, double Fps, int Threads, int W, int H, bool GlobalHeader, AVPixelFormat& Pix, std::wstring& Error, bool Alpha, int Node)
	{
		const int Gop = (int)((Fps > 0.0 ? Fps : 60.0) * 2.0);
		const FSpec Sp = Alpha ? AlphaSpecOf(Format) : SpecOf(Format);
		const AVCodec* C = Sp.Encoder ? Api.avcodec_find_encoder_by_name(Sp.Encoder) : nullptr;
		if (!C)
		{
			Error = L"no " + Widen(Sp.Encoder ? Sp.Encoder : "?") + L" encoder in the video libraries";
			return nullptr;
		}
		Pix = IsVaapi(Format) ? Sp.Pix[0] : PickPix(C, Sp);
		if (Pix == AV_PIX_FMT_NONE)
		{
			Error = L"the encoder takes none of the picture formats wanted";
			return nullptr;
		}
		AVCodecContext* X = Api.avcodec_alloc_context3(C);
		if (!X)
		{
			Error = L"out of memory";
			return nullptr;
		}
		const AVRational Rate = Api.av_d2q(Fps > 0.0 ? Fps : 60.0, 1000000);
		X->width = W;
		X->height = H;
		X->pix_fmt = Pix;
		X->framerate = Rate;
		X->time_base = { Rate.den, Rate.num };
		X->sample_aspect_ratio = { 1, 1 };
		X->thread_count = Threads;
		X->thread_type = FF_THREAD_SLICE;
		if (!Sp.Lossless)
		{
			X->color_primaries = AVCOL_PRI_BT709;
			X->color_trc = AVCOL_TRC_BT709;
			X->colorspace = AVCOL_SPC_BT709;
			X->color_range = AVCOL_RANGE_MPEG;
		}
		else
			X->color_range = AVCOL_RANGE_JPEG;
		if (GlobalHeader)
			X->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

		switch (Format)
		{
			case MMCap::FMT_MAGICYUV:
			case MMCap::FMT_UTVIDEO:
				X->slices = Clampi(Threads, 1, 16);
				Api.av_opt_set(X->priv_data, "pred", "median", 0);
				break;
			case MMCap::FMT_FFV1:
				// version 3, slices so it can use the threads, a check sum per
				// slice; every frame on its own (gop 1) so any frame can be cut
				Api.av_opt_set_int(X->priv_data, "level", 3, 0);
				Api.av_opt_set_int(X->priv_data, "slicecrc", 1, 0);
				Api.av_opt_set_int(X->priv_data, "coder", 1, 0);
				Api.av_opt_set_int(X->priv_data, "context", 1, 0);
				X->slices = Threads > 8 ? 16 : (Threads > 4 ? 12 : (Threads > 1 ? 6 : 4));
				X->gop_size = 1;
				break;
			case MMCap::FMT_PRORES:
				Api.av_opt_set(X->priv_data, "profile", "4444", 0);
				Api.av_opt_set(X->priv_data, "vendor", "apl0", 0);
				if (Alpha)
					Api.av_opt_set_int(X->priv_data, "alpha_bits", 16, 0);
				// A fixed fine quantiser: ProRes's own bit budget rang around
				// UT's sharp edges and text (up to 62 levels off on 0.6% of the
				// pixels); at 2 no pixel was more than 6 off, and files were
				// smaller (tested on a 303-frame take).
				X->flags |= AV_CODEC_FLAG_QSCALE;
				X->global_quality = FF_QP2LAMBDA * 2;
				break;
			case MMCap::FMT_DNXHR:
				Api.av_opt_set(X->priv_data, "profile", "dnxhr_444", 0);
				break;
			case MMCap::FMT_MPEG4:
			{
				// a fixed quantiser: Quality 100 -> 1 (finest), 92 -> 3, 50 -> 16
				const int Q = Clampi(1 + (100 - Clampi(Quality, 1, 100)) * 3 / 10, 1, 31);
				X->flags |= AV_CODEC_FLAG_QSCALE;
				X->global_quality = FF_QP2LAMBDA * Q;
				X->gop_size = Gop;
				X->max_b_frames = 0;
				break;
			}
			case MMCap::FMT_H264_MF:
			case MMCap::FMT_HEVC_MF:
			{
				// the graphics card's encoder if Windows has one for it (MfHw),
				// else Windows' own on the processor; quality-based, with a
				// generous bit rate for encoders that go by that instead
				Api.av_opt_set(X->priv_data, "rate_control", "quality", 0);
				Api.av_opt_set_int(X->priv_data, "quality", Clampi(Quality, 1, 100), 0);
				Api.av_opt_set_int(X->priv_data, "hw_encoding", MfHw ? 1 : 0, 0);
				X->bit_rate = (int64_t)((double)W * H * (Fps > 0.0 ? Fps : 60.0) * (0.05 + 0.25 * Clampi(Quality, 1, 100) / 100.0));
				X->gop_size = Gop;
				X->max_b_frames = 0;
				X->thread_count = 1;
				break;
			}
			case MMCap::FMT_H264_AMF:
			case MMCap::FMT_HEVC_AMF:
			case MMCap::FMT_AV1_AMF:
			{
				// as NVENC: a constant quantiser from Quality (AV1's scale is 4 times wider)
				int Qp = Clampi(12 + (100 - Clampi(Quality, 1, 100)) / 2, 0, 51);
				if (Format == MMCap::FMT_AV1_AMF)
					Qp = Clampi(Qp * 4, 0, 255);
				Api.av_opt_set(X->priv_data, "usage", "transcoding", 0);
				Api.av_opt_set(X->priv_data, "quality", "balanced", 0);   // (as NVENC's preset)
				Api.av_opt_set(X->priv_data, "rc", "cqp", 0);
				Api.av_opt_set_int(X->priv_data, "qp_i", Qp, 0);
				Api.av_opt_set_int(X->priv_data, "qp_p", Qp, 0);
				Api.av_opt_set_int(X->priv_data, "qp_b", Qp, 0);
				X->gop_size = Gop;
				X->max_b_frames = 0;
				X->thread_count = 1;
				break;
			}
			case MMCap::FMT_H264_VAAPI:
			case MMCap::FMT_HEVC_VAAPI:
			case MMCap::FMT_AV1_VAAPI:
			{
				// the card's surfaces, NV12, on render node Node; a constant
				// quantiser as NVENC's (AV1's scale is 4 times wider)
				AVBufferRef* Dev = VaDevice(Node, Error);
				if (!Dev)
				{
					if (Error.empty())
						Error = L"no graphics card here";
					Api.avcodec_free_context(&X);
					return nullptr;
				}
				AVBufferRef* Frames = Api.av_hwframe_ctx_alloc(Dev);
				if (!Frames)
				{
					Error = L"out of memory";
					Api.avcodec_free_context(&X);
					return nullptr;
				}
				AVHWFramesContext* Fc = (AVHWFramesContext*)Frames->data;
				Fc->format = AV_PIX_FMT_VAAPI;
				Fc->sw_format = AV_PIX_FMT_NV12;
				Fc->width = W;
				Fc->height = H;
				Fc->initial_pool_size = 16;
				const int FErr = Api.av_hwframe_ctx_init(Frames);
				if (FErr < 0)
				{
					Error = L"the graphics card's surfaces could not be made: " + ErrText(FErr);
					Api.av_buffer_unref(&Frames);
					Api.avcodec_free_context(&X);
					return nullptr;
				}
				X->hw_frames_ctx = Api.av_buffer_ref(Frames);
				Api.av_buffer_unref(&Frames);
				X->pix_fmt = AV_PIX_FMT_VAAPI;
				int Qp = Clampi(12 + (100 - Clampi(Quality, 1, 100)) / 2, 0, 51);
				if (Format == MMCap::FMT_AV1_VAAPI)
					Qp = Clampi(Qp * 4, 0, 255);
				Api.av_opt_set(X->priv_data, "rc_mode", "CQP", 0);
				X->global_quality = Qp;
				X->gop_size = Gop;
				X->max_b_frames = 0;
				X->thread_count = 1;
				break;
			}
			default:   // NVENC
			{
				// Quality 100 -> QP 12 (as good as it gets), 92 -> 16, 50 -> 37.
				const int Qp = Clampi(12 + (100 - Clampi(Quality, 1, 100)) / 2, 0, 51);
				// (p3: at a fixed quantiser a slower preset buys a smaller file,
				// not a better picture; at p5 the card's encoder held a 1440p
				// take to about 160 frames a second, at p3 about 230)
				Api.av_opt_set(X->priv_data, "preset", "p3", 0);
				Api.av_opt_set(X->priv_data, "tune", "hq", 0);
				Api.av_opt_set(X->priv_data, "rc", "constqp", 0);
				Api.av_opt_set_int(X->priv_data, "qp", Qp, 0);
				X->gop_size = Gop;
				X->max_b_frames = 0;
				X->thread_count = 1;
				break;
			}
		}
		int Err = Api.avcodec_open2(X, C, nullptr);
		if (Err < 0)
		{
			Error = L"the " + Widen(Sp.Encoder) + L" encoder could not be opened: " + ErrText(Err);
			Api.avcodec_free_context(&X);
			return nullptr;
		}
		return X;
	}

	// VA-API: the render node that opened before, else each in turn (a
	// computer with two graphics cards: the first whose driver encodes this).
	static AVCodecContext* OpenEncoder(int Format, int Quality, double Fps, int Threads, int W, int H, bool GlobalHeader, AVPixelFormat& Pix, std::wstring& Error, bool Alpha = false)
	{
		if (!IsVaapi(Format))
			return OpenEncoderOn(Format, Quality, Fps, Threads, W, H, GlobalHeader, Pix, Error, Alpha, 0);
		if (VaNode >= 0)
			if (AVCodecContext* X = OpenEncoderOn(Format, Quality, Fps, Threads, W, H, GlobalHeader, Pix, Error, Alpha, VaNode))
				return X;
		std::wstring First;
		for (int N = 0; N < VaNodes; N++)
		{
			if (N == VaNode)
				continue;
			std::wstring Why;
			if (AVCodecContext* X = OpenEncoderOn(Format, Quality, Fps, Threads, W, H, GlobalHeader, Pix, Why, Alpha, N))
			{
				VaNode = N;
				return X;
			}
			if (First.empty() && Why != L"no graphics card here")
				First = Why;
		}
		if (VaNode < 0)
			Error = First.empty() ? L"no graphics card here (no /dev/dri/renderD128)" : First;
		return nullptr;
	}

	/*-------------------------------------------------------------------------
		One file.
	-------------------------------------------------------------------------*/

	struct FFile
	{
		std::wstring Path;
		bool Alpha = false;   // made with an alpha channel (Alpha cutout)
		AVFormatContext* Out = nullptr;
		AVStream* Stream = nullptr;
		AVCodecContext* Enc = nullptr;
		SwsContext* Sws = nullptr;
		AVFrame* Frame = nullptr;
		AVFrame* Src = nullptr;    // wraps each picture as read (no copy)
		AVFrame* Hw = nullptr;     // VA-API: Frame uploaded to the card
		AVPacket* Packet = nullptr;
		std::mutex Mux;            // the file's writes: the writer's pictures, the sound thread's sound
		AVPixelFormat Pix = AV_PIX_FMT_NONE;
		int W = 0, H = 0;
		int64_t Next = 0;          // the next frame's number in the file
		// The take's sound (MMOpenAL), in the take's first file only
		AVCodecContext* AEnc = nullptr;
		AVStream* AStream = nullptr;
		AVFrame* AFrame = nullptr;
		AVPacket* APacket = nullptr;
		int64_t ANext = 0;         // the next sample's number
		std::vector<float> APend;  // samples (left, right) not yet a whole frame
		double InMean = -1.0, OutMean = -1.0;   // the first frame's average level, as read and as encoded (for the report)
		bool Broken = false;       // failed once: takes no more frames
	};

	static int Fmt = 0, Quality = 92, NumThreads = 1, MaxJobs = 32;
	static double Fps = 60.0;

	static bool Fail(FFile& F, const std::wstring& Why);
	static std::mutex    Lock;

	// The take's sound, from MMOpenAL (MMVidAudioBegin/Push below):
	// mixed on the take's clock, put in the take's first video file as its
	// sound track. AudioRate 0: none this take.
	// It is encoded on a thread of its own (SoundRun), so the writer's
	// thread only hands pictures to their encoder; the two share the file's
	// writes (FFile::Mux).
	static int    AudioRate = 0;
	static bool   AudioTaken = false;      // a file carries it (the writer thread's)
	static FFile* AudioFile = nullptr;     // that file (the writer thread's)
	static std::vector<float> AudioStage;  // pushed, not yet encoded (under Lock)
	static FFile* SoundFile = nullptr;     // the file the sound thread feeds, once its header is written (under Lock)
	static bool   SoundBusy = false, SoundQuit = false;   // (under Lock)
	static std::condition_variable SoundWake, SoundIdle;
	static std::thread Sounder;
	static MMCap::FStats Counts = {};

	// Where the writer's time goes, for the take's report: the picture made
	// ready (colours), handed to the encoder, packets taken from it, written
	// to the file; and the sound thread's (TSound). Summed over the take and
	// reset when its files are finished.
	static double TPrep = 0.0, TSend = 0.0, TRecv = 0.0, TDisk = 0.0, TSound = 0.0;
	static int64_t TFrames = 0;
	static double Lap(std::chrono::steady_clock::time_point& T)
	{
		const auto N = std::chrono::steady_clock::now();
		const double D = std::chrono::duration<double>(N - T).count();
		T = N;
		return D;
	}

	static bool WritePackets(FFile& F)
	{
		auto T = std::chrono::steady_clock::now();
		for (;;)
		{
			int Err = Api.avcodec_receive_packet(F.Enc, F.Packet);
			TRecv += Lap(T);
			if (Err == AVERROR(EAGAIN) || Err == AVERROR_EOF)
				return true;
			if (Err < 0)
				return Fail(F, L"encoding failed: " + ErrText(Err));
			{
				std::lock_guard<std::mutex> L(Lock);
				Counts.Bytes += (uint64_t)F.Packet->size;
			}
			Api.av_packet_rescale_ts(F.Packet, F.Enc->time_base, F.Stream->time_base);
			F.Packet->stream_index = F.Stream->index;
			{
				std::lock_guard<std::mutex> M(F.Mux);
				Err = Api.av_interleaved_write_frame(F.Out, F.Packet);
			}
			Api.av_packet_unref(F.Packet);
			TDisk += Lap(T);
			if (Err < 0)
				return Fail(F, L"writing failed: " + ErrText(Err));
		}
	}

	static bool WriteAudioPackets(FFile& F)
	{
		for (;;)
		{
			int Err = Api.avcodec_receive_packet(F.AEnc, F.APacket);
			if (Err == AVERROR(EAGAIN) || Err == AVERROR_EOF)
				return true;
			if (Err < 0)
				return Fail(F, L"sound encoding failed: " + ErrText(Err));
			Api.av_packet_rescale_ts(F.APacket, F.AEnc->time_base, F.AStream->time_base);
			F.APacket->stream_index = F.AStream->index;
			{
				std::lock_guard<std::mutex> M(F.Mux);
				Err = Api.av_interleaved_write_frame(F.Out, F.APacket);
			}
			Api.av_packet_unref(F.APacket);
			if (Err < 0)
				return Fail(F, L"writing the sound failed: " + ErrText(Err));
		}
	}

	// One frame of sound: N samples from the front of APend, converted to
	// what the encoder takes (AAC: float, one plane a channel; PCM and FLAC:
	// whole numbers, the channels interleaved).
	static bool SendAudio(FFile& F, int N)
	{
		if (Api.av_frame_make_writable(F.AFrame) < 0)
			return Fail(F, L"out of memory");
		F.AFrame->nb_samples = N;
		const float* In = F.APend.data();
		auto Cl = [](float V) { return V < -1.0f ? -1.0f : (V > 1.0f ? 1.0f : V); };
		switch (F.AEnc->sample_fmt)
		{
			case AV_SAMPLE_FMT_FLTP:
				for (int i = 0; i < N; i++)
				{
					((float*)F.AFrame->data[0])[i] = In[i * 2];
					((float*)F.AFrame->data[1])[i] = In[i * 2 + 1];
				}
				break;
			case AV_SAMPLE_FMT_S16:
				for (int i = 0; i < N * 2; i++)
					((int16_t*)F.AFrame->data[0])[i] = (int16_t)(Cl(In[i]) * 32767.0f);
				break;
			default:   // S32
				for (int i = 0; i < N * 2; i++)
					((int32_t*)F.AFrame->data[0])[i] = (int32_t)((double)Cl(In[i]) * 2147483647.0);
				break;
		}
		F.APend.erase(F.APend.begin(), F.APend.begin() + (size_t)N * 2);
		F.AFrame->pts = F.ANext;
		F.ANext += N;
		const int Err = Api.avcodec_send_frame(F.AEnc, F.AFrame);
		if (Err < 0)
			return Fail(F, L"sound encoding failed: " + ErrText(Err));
		return WriteAudioPackets(F);
	}

	// Samples (left, right) into the sound file: every whole frame encoded.
	static void FeedAudio(FFile& F, const float* S, size_t Count)
	{
		if (!F.AEnc || F.Broken)
			return;
		F.APend.insert(F.APend.end(), S, S + Count);
		const int Size = F.AFrame->nb_samples > 0 ? F.AFrame->nb_samples : 1024;
		while (F.APend.size() >= (size_t)Size * 2 && !F.Broken)
			SendAudio(F, Size);
	}

	// The sound track, made with the file (before its header): AAC in MP4,
	// 24-bit PCM in MOV, 16-bit PCM in AVI, FLAC in MKV.
	static bool OpenAudio(FFile& F, bool Global)
	{
		std::wstring Ext = F.Path.substr(F.Path.find_last_of(L'.') + 1);
		for (auto& c : Ext)
			c = (wchar_t)towlower(c);
		const char* Name = Ext == L"mp4" ? "aac" : Ext == L"mov" ? "pcm_s24le" : Ext == L"avi" ? "pcm_s16le" : Ext == L"mkv" ? "flac" : nullptr;
		const AVCodec* C = Name ? Api.avcodec_find_encoder_by_name(Name) : nullptr;
		if (!C)
			return Fail(F, L"no sound encoder for this file (replace the FFmpeg files in System\\MMOpenGL with the ones from the download)");
		F.AEnc = Api.avcodec_alloc_context3(C);
		if (!F.AEnc)
			return Fail(F, L"out of memory");
		F.AEnc->sample_rate = AudioRate;
		AVChannelLayout St{};
		St.order = AV_CHANNEL_ORDER_NATIVE;
		St.nb_channels = 2;
		St.u.mask = AV_CH_LAYOUT_STEREO;
		F.AEnc->ch_layout = St;
		F.AEnc->time_base = AVRational{ 1, AudioRate };
		F.AEnc->sample_fmt = Ext == L"mp4" ? AV_SAMPLE_FMT_FLTP : (Ext == L"mov" ? AV_SAMPLE_FMT_S32 : AV_SAMPLE_FMT_S16);
		if (Ext == L"mp4")
		{
			// (the fast coder: at 320 kbit/s no different to hear, and under
			// half the time of the default on the writer's thread)
			F.AEnc->bit_rate = 320000;
			Api.av_opt_set(F.AEnc->priv_data, "aac_coder", "fast", 0);
		}
		if (Global)
			F.AEnc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		int Err = Api.avcodec_open2(F.AEnc, C, nullptr);
		if (Err < 0)
			return Fail(F, L"the sound encoder could not be opened: " + ErrText(Err));
		F.AStream = Api.avformat_new_stream(F.Out, nullptr);
		if (!F.AStream)
			return Fail(F, L"out of memory");
		Api.avcodec_parameters_from_context(F.AStream->codecpar, F.AEnc);
		F.AStream->time_base = F.AEnc->time_base;
		F.AFrame = Api.av_frame_alloc();
		F.APacket = Api.av_packet_alloc();
		if (!F.AFrame || !F.APacket)
			return Fail(F, L"out of memory");
		F.AFrame->format = F.AEnc->sample_fmt;
		F.AFrame->ch_layout = St;
		F.AFrame->sample_rate = AudioRate;
		F.AFrame->nb_samples = F.AEnc->frame_size > 0 ? F.AEnc->frame_size : 1024;
		if (Api.av_frame_get_buffer(F.AFrame, 0) < 0)
			return Fail(F, L"out of memory");
		return true;
	}

	static void Close(FFile& F, bool Finish)
	{
		// the sound's last part, and what the encoder still holds
		if (F.AEnc && Finish && !F.Broken)
		{
			if (!F.APend.empty())
				SendAudio(F, (int)(F.APend.size() / 2));
			Api.avcodec_send_frame(F.AEnc, nullptr);
			WriteAudioPackets(F);
		}
		if (F.Enc && Finish && !F.Broken)
		{
			Api.avcodec_send_frame(F.Enc, nullptr);
			WritePackets(F);
		}
		if (F.Out && F.Out->pb)
		{
			if (Finish)
				Api.av_write_trailer(F.Out);
			Api.avio_closep(&F.Out->pb);
		}
		if (F.Out)
			Api.avformat_free_context(F.Out);
		if (F.Enc)
			Api.avcodec_free_context(&F.Enc);
		if (F.Sws)
			Api.sws_freeContext(F.Sws);
		if (F.Frame)
			Api.av_frame_free(&F.Frame);
		if (F.Src)
			Api.av_frame_free(&F.Src);
		if (F.Hw)
			Api.av_frame_free(&F.Hw);
		if (F.Packet)
			Api.av_packet_free(&F.Packet);
		if (F.AEnc)
			Api.avcodec_free_context(&F.AEnc);
		if (F.AFrame)
			Api.av_frame_free(&F.AFrame);
		if (F.APacket)
			Api.av_packet_free(&F.APacket);
		F.AStream = nullptr;
		F.Out = nullptr;
		F.Stream = nullptr;
		F.Sws = nullptr;
	}

	static bool Open(FFile& F, int W, int H)
	{
		const std::string Name = Utf8(F.Path);
		int Err = Api.avformat_alloc_output_context2(&F.Out, nullptr, nullptr, Name.c_str());
		if (Err < 0 || !F.Out)
			return Fail(F, L"could not make the file: " + ErrText(Err));
		const bool Global = (F.Out->oformat->flags & AVFMT_GLOBALHEADER) != 0;
		// 4:2:0 (the NVIDIA formats) needs an even width and height: an odd
		// last column or bottom row is left out.
		const int EW = (Fmt >= MMCap::FMT_H264_NVENC) ? (W & ~1) : W;
		const int EH = (Fmt >= MMCap::FMT_H264_NVENC) ? (H & ~1) : H;
		std::wstring Why;
		F.Enc = OpenEncoder(Fmt, Quality, Fps, NumThreads, EW, EH, Global, F.Pix, Why, F.Alpha);
		if (!F.Enc)
			return Fail(F, Why);
		F.Stream = Api.avformat_new_stream(F.Out, nullptr);
		if (!F.Stream)
			return Fail(F, L"out of memory");
		Api.avcodec_parameters_from_context(F.Stream->codecpar, F.Enc);
		F.Stream->time_base = F.Enc->time_base;
		F.Stream->avg_frame_rate = F.Enc->framerate;
		F.Stream->r_frame_rate = F.Enc->framerate;
		// the take's sound, in its first file
		{
			int Rate;
			{
				std::lock_guard<std::mutex> L(Lock);
				Rate = AudioRate;
			}
			// (never the depth map's file: the sound belongs with the picture,
			// the first pass's file - Main when it is recorded)
			const size_t Dot = F.Path.find_last_of(L'.');
			const bool IsDepth = Dot != std::wstring::npos && Dot >= 6 && F.Path.compare(Dot - 6, 6, L"-Depth") == 0;
			if (Rate > 0 && !AudioTaken && !IsDepth)
			{
				AudioTaken = true;
				if (!OpenAudio(F, Global))
					return false;
				AudioFile = &F;
			}
		}
		if (!(F.Out->oformat->flags & AVFMT_NOFILE))
		{
			Err = Api.avio_open(&F.Out->pb, Name.c_str(), AVIO_FLAG_WRITE);
			if (Err < 0)
				return Fail(F, L"could not make the file: " + ErrText(Err));
		}
		Err = Api.avformat_write_header(F.Out, nullptr);
		if (Err < 0)
			return Fail(F, L"could not write the file's header: " + ErrText(Err));
		// the sound thread takes the sound from here (what came before the
		// file was there is still waiting for it)
		if (AudioFile == &F)
		{
			{
				std::lock_guard<std::mutex> L(Lock);
				SoundFile = &F;
			}
			SoundWake.notify_all();
		}

		// The picture as read: RGBA, bottom-up (turned over by reading it with
		// a negative stride).
		// The conversion splits each frame into slices on the take's threads.
		F.Sws = Api.sws_alloc_context();
		if (!F.Sws)
			return Fail(F, L"out of memory");
		Api.av_opt_set_int(F.Sws, "srcw", EW, 0);
		Api.av_opt_set_int(F.Sws, "srch", EH, 0);
		Api.av_opt_set_int(F.Sws, "src_format", AV_PIX_FMT_RGBA, 0);
		Api.av_opt_set_int(F.Sws, "dstw", EW, 0);
		Api.av_opt_set_int(F.Sws, "dsth", EH, 0);
		Api.av_opt_set_int(F.Sws, "dst_format", F.Pix, 0);
		Api.av_opt_set_int(F.Sws, "sws_flags", SWS_POINT | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT | SWS_FULL_CHR_H_INP, 0);
		Api.av_opt_set_int(F.Sws, "threads", NumThreads, 0);
		if (Api.sws_init_context(F.Sws, nullptr, nullptr) < 0)
			return Fail(F, L"no colour conversion for this format");
		F.Src = Api.av_frame_alloc();
		if (!F.Src)
			return Fail(F, L"out of memory");
		if (F.Enc->colorspace == AVCOL_SPC_BT709)
		{
			// from full-range RGB to BT.709, limited range
			Api.sws_setColorspaceDetails(F.Sws, Api.sws_getCoefficients(SWS_CS_ITU709), 1,
				Api.sws_getCoefficients(SWS_CS_ITU709), 0, 0, 1 << 16, 1 << 16);
		}
		F.Frame = Api.av_frame_alloc();
		F.Packet = Api.av_packet_alloc();
		if (!F.Frame || !F.Packet)
			return Fail(F, L"out of memory");
		F.Frame->format = F.Pix;
		F.Frame->width = EW;
		F.Frame->height = EH;
		if (Api.av_frame_get_buffer(F.Frame, 0) < 0)
			return Fail(F, L"out of memory");
		if (F.Enc->hw_frames_ctx && !(F.Hw = Api.av_frame_alloc()))
			return Fail(F, L"out of memory");
		F.W = W;
		F.H = H;
		return true;
	}

	/*-------------------------------------------------------------------------
		The writer thread.
	-------------------------------------------------------------------------*/

	struct FJob
	{
		std::wstring File;
		int W = 0, H = 0;
		uint8_t* RGBA = nullptr;
		bool Alpha = false;
		bool Yuv = false;     // NV12 already, rows top-down (made on the graphics card: MMGpuYuv...)
		int Repeat = 1;       // frames of the file this picture fills (a live recording's slow frames)
	};

	static std::condition_variable WorkReady, SpaceFree;
	static std::deque<FJob>        Jobs;
	static std::thread             Writer;
	static bool                    Busy = false, Stopping = false, Finishing = false;
	static std::map<std::wstring, FFile*> Files;   // the writer thread's alone

	static bool Fail(FFile& F, const std::wstring& Why)
	{
		F.Broken = true;
		std::lock_guard<std::mutex> L(Lock);
		Counts.Failed++;
		std::wstring Msg = F.Path + L": " + Why;
		wcsncpy(Counts.LastError, Msg.c_str(), 511);
		Counts.LastError[511] = 0;
		return false;
	}

	// An NV12 picture (EW x EH, rows top-down) into the frame the encoder
	// takes: as it is, or its chroma pulled apart into two planes.
	static bool PutYuv(FFile& F, const uint8_t* Nv12)
	{
		const int EW = F.Frame->width, EH = F.Frame->height;
		const uint8_t* Uv = Nv12 + (size_t)EW * EH;
		for (int y = 0; y < EH; y++)
			memcpy(F.Frame->data[0] + (size_t)y * F.Frame->linesize[0], Nv12 + (size_t)y * EW, EW);
		if (F.Pix == AV_PIX_FMT_NV12)
		{
			for (int y = 0; y < EH / 2; y++)
				memcpy(F.Frame->data[1] + (size_t)y * F.Frame->linesize[1], Uv + (size_t)y * EW, EW);
			return true;
		}
		if (F.Pix == AV_PIX_FMT_YUV420P)
		{
			for (int y = 0; y < EH / 2; y++)
			{
				const uint8_t* In = Uv + (size_t)y * EW;
				uint8_t* U = F.Frame->data[1] + (size_t)y * F.Frame->linesize[1];
				uint8_t* V = F.Frame->data[2] + (size_t)y * F.Frame->linesize[2];
				for (int x = 0; x < EW / 2; x++)
				{
					U[x] = In[x * 2];
					V[x] = In[x * 2 + 1];
				}
			}
			return true;
		}
		return Fail(F, L"the encoder takes no 4:2:0 picture");
	}

	static void WriteFrame(FJob& J)
	{
		FFile*& Slot = Files[J.File];
		if (!Slot)
		{
			Slot = new FFile;
			Slot->Path = J.File;
			Slot->Alpha = J.Alpha;
			if (!Open(*Slot, J.W, J.H))
				Slot->Broken = true;
		}
		FFile& F = *Slot;
		if (F.Broken)
			return;
		if (J.W != F.W || J.H != F.H)
		{
			Fail(F, L"the window changed size during the take");
			return;
		}
		auto T = std::chrono::steady_clock::now();
		if (Api.av_frame_make_writable(F.Frame) < 0)
		{
			Fail(F, L"out of memory");
			return;
		}
		if (J.Yuv)
		{
			if (!PutYuv(F, J.RGBA))
				return;
		}
		else
		{
			F.Src->format = AV_PIX_FMT_RGBA;
			F.Src->width = F.Frame->width;
			F.Src->height = F.Frame->height;
			F.Src->data[0] = J.RGBA + (size_t)(J.H - 1) * J.W * 4;
			F.Src->linesize[0] = -J.W * 4;
			if (Api.sws_scale_frame(F.Sws, F.Frame, F.Src) < 0)
			{
				Fail(F, L"colour conversion failed");
				return;
			}
		}
		if (F.Next == 0 && J.Yuv)
		{
			// (the level going in: its luma, back on the 0-255 scale)
			double Sum = 0.0;
			size_t N = 0;
			for (int y = 0; y < F.Frame->height; y += 7)
				for (int x = 0; x < F.Frame->width; x += 7, N++)
					Sum += F.Frame->data[0][(size_t)y * F.Frame->linesize[0] + x];
			F.OutMean = N ? Sum / N : 0.0;
			F.InMean = (F.OutMean - 16.0) * 255.0 / 219.0;
		}
		else if (F.Next == 0)
		{
			// The first frame's average level before and after the colour
			// conversion, for the take's report: a black file with a picture
			// going in points at the file or the player, not the capture.
			double Sum = 0.0;
			size_t N = 0;
			for (int y = 0; y < J.H; y += 7)
				for (int x = 0; x < J.W; x += 7, N++)
				{
					const uint8_t* P = J.RGBA + ((size_t)y * J.W + x) * 4;
					Sum += (P[0] + P[1] + P[2]) / 3.0;
				}
			F.InMean = N ? Sum / N : 0.0;
			Sum = 0.0;
			N = 0;
			const bool Wide = F.Pix == AV_PIX_FMT_YUV444P10 || F.Pix == AV_PIX_FMT_YUVA444P10;   // 16 bits a sample, 10 used
			for (int y = 0; y < F.Frame->height; y += 7)
				for (int x = 0; x < F.Frame->width; x += 7, N++)
				{
					const uint8_t* Row = F.Frame->data[0] + (size_t)y * F.Frame->linesize[0];
					Sum += Wide ? ((const uint16_t*)Row)[x] / 4.0 : ((F.Pix == AV_PIX_FMT_BGR0 || F.Pix == AV_PIX_FMT_BGRA) ? (Row[x * 4] + Row[x * 4 + 1] + Row[x * 4 + 2]) / 3.0 : Row[x]);
				}
			F.OutMean = N ? Sum / N : 0.0;
		}
		TPrep += Lap(T);
		TFrames++;
		// VA-API: onto one of the card's surfaces
		AVFrame* Send = F.Frame;
		if (F.Hw)
		{
			int Err = Api.av_hwframe_get_buffer(F.Enc->hw_frames_ctx, F.Hw, 0);
			if (Err >= 0)
				Err = Api.av_hwframe_transfer_data(F.Hw, F.Frame, 0);
			if (Err < 0)
			{
				Api.av_frame_unref(F.Hw);
				Fail(F, L"the picture could not go to the graphics card: " + ErrText(Err));
				return;
			}
			Send = F.Hw;
			TSend += Lap(T);   // (the upload counts as handing it over)
		}
		// (the encoder keeps its own reference: the same picture can go again
		// under the next number, converted once)
		for (int r = 0; r < (J.Repeat > 0 ? J.Repeat : 1); r++)
		{
			Send->pts = F.Next++;
			T = std::chrono::steady_clock::now();
			const int Err = Api.avcodec_send_frame(F.Enc, Send);
			TSend += Lap(T);
			if (Err < 0)
			{
				Fail(F, L"encoding failed: " + ErrText(Err));
				return;
			}
			if (!WritePackets(F))
				return;
		}
		if (F.Hw)
			Api.av_frame_unref(F.Hw);
		std::lock_guard<std::mutex> L(Lock);
		Counts.Written++;
	}

	static std::wstring Report;   // a line per file of the last take (see MMVid::Report)

	static void FinishFiles()
	{
		// every sound pushed by now encoded, and the file the sound thread's no more
		{
			std::unique_lock<std::mutex> L(Lock);
			SoundWake.notify_all();
			SoundIdle.wait(L, [] { return !SoundBusy && (!SoundFile || AudioStage.empty()); });
			SoundFile = nullptr;
		}
		std::wstring R;
		for (auto& P : Files)
		{
			FFile* F = P.second;
			Close(*F, true);
			std::wstring Name = F->Path.substr(F->Path.find_last_of(L"\\/") + 1);
			wchar_t Line[512];
			int64_t Size = 0;
			Size = MMVFileSize(F->Path);
			swprintf(Line, 512, L"%ls%ls: %lld frames %dx%d, %.1f MB, first frame level %.0f in / %.0f encoded%ls",
				R.empty() ? L"" : L"; ", Name.c_str(), (long long)F->Next, F->W, F->H, Size / (1024.0 * 1024.0),
				F->InMean, F->OutMean, F->Broken ? L" (failed)" : L"");
			R += Line;
			delete F;
		}
		Files.clear();
		if (TFrames > 0)
		{
			const double K = 1000.0 / (double)TFrames;
			wchar_t Line[256];
			swprintf(Line, 256, L"; writer per frame: colours %.1f ms, into the encoder %.1f ms, out of it %.1f ms, to disk %.1f ms; sound on its own thread %.1f ms",
				TPrep * K, TSend * K, TRecv * K, TDisk * K, TSound * K);
			R += Line;
		}
		TPrep = TSend = TRecv = TDisk = TSound = 0.0;
		TFrames = 0;
		AudioFile = nullptr;
		AudioTaken = false;
		std::lock_guard<std::mutex> L(Lock);
		AudioRate = 0;
		AudioStage.clear();
		Report = R;
	}

	// The sound thread: the take's sound, as it is pushed, encoded into its
	// file once that file's header is written.
	static void SoundRun()
	{
		for (;;)
		{
			std::vector<float> Sound;
			FFile* F;
			{
				std::unique_lock<std::mutex> L(Lock);
				SoundWake.wait(L, [] { return SoundQuit || (SoundFile && !AudioStage.empty()); });
				if (!SoundFile || AudioStage.empty())
					return;   // quitting, nothing to do
				Sound.swap(AudioStage);
				F = SoundFile;
				SoundBusy = true;
			}
			MMCap::KeepPriority();
			auto T = std::chrono::steady_clock::now();
			FeedAudio(*F, Sound.data(), Sound.size());
			TSound += Lap(T);
			{
				std::lock_guard<std::mutex> L(Lock);
				SoundBusy = false;
			}
			SoundIdle.notify_all();
		}
	}

	static void Run()
	{
		for (;;)
		{
			FJob J;
			bool Finish = false;
			{
				std::unique_lock<std::mutex> L(Lock);
				WorkReady.wait(L, [] { return Stopping || Finishing || !Jobs.empty(); });
				if (Jobs.empty())
				{
					if (Finishing)
						Finish = true;
					else
						return;   // stopping, nothing left
				}
				else
				{
					J = std::move(Jobs.front());
					Jobs.front().RGBA = nullptr;
					Jobs.pop_front();
				}
				Busy = true;
			}
			SpaceFree.notify_all();
			MMCap::KeepPriority();
			const auto T0 = std::chrono::steady_clock::now();
			if (!Finish)
			{
				WriteFrame(J);
				MMCap::FreeFrame(J.RGBA);
			}
			if (Finish)
				FinishFiles();
			const double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
			{
				std::lock_guard<std::mutex> L(Lock);
				Busy = false;
				if (Finish)
					Finishing = false;
				Counts.EncodeSeconds += Secs;
			}
			SpaceFree.notify_all();
		}
	}

	/*-------------------------------------------------------------------------
		The device's side.
	-------------------------------------------------------------------------*/

	bool Ready(wchar_t* Error, int ErrorLen)
	{
		if (Load())
			return true;
		if (Error && ErrorLen > 0)
		{
			wcsncpy(Error, LoadError.c_str(), ErrorLen - 1);
			Error[ErrorLen - 1] = 0;
		}
		return false;
	}

	// Wine (its ntdll has wine_get_version): the hardware encoders are not
	// reached through it, and the native Linux build is the way to them.
	static bool UnderWine()
	{
#ifdef _WIN32
		static int Wine = -1;
		if (Wine < 0)
		{
			HMODULE Nt = GetModuleHandleW(L"ntdll.dll");
			Wine = (Nt && GetProcAddress(Nt, "wine_get_version")) ? 1 : 0;
		}
		return Wine == 1;
#else
		return false;
#endif
	}

	bool Check(int Format, wchar_t* Error, int ErrorLen)
	{
		std::wstring Why;
		const bool Loaded = Load();
		bool Ok = Loaded;
		if (!Ok)
			Why = LoadError;
		else
		{
			Api.av_log_set_level(AV_LOG_ERROR);
			Api.av_log_set_callback(LogCallback);
			// A small picture opened and closed: an NVENC format fails here on a
			// machine that cannot do it, before the take begins.
			AVPixelFormat Pix;
			MfHw = true;
			AVCodecContext* X = OpenEncoder(Format, 90, 60.0, 1, 256, 256, false, Pix, Why);
			if (!X && (Format == MMCap::FMT_H264_MF || Format == MMCap::FMT_HEVC_MF))
			{
				MfHw = false;
				X = OpenEncoder(Format, 90, 60.0, 1, 256, 256, false, Pix, Why);
			}
			Ok = X != nullptr;
			if (X)
				Api.avcodec_free_context(&X);
			if (!Ok && (Format == MMCap::FMT_H264_AMF || Format == MMCap::FMT_HEVC_AMF || Format == MMCap::FMT_AV1_AMF))
				Why = (Format == MMCap::FMT_AV1_AMF ? L"it needs an AMD card that encodes AV1 (RX 7000 or later) and its driver; Intel Arc makes AV1 only on Linux - " :
					L"it needs an AMD graphics card and its driver - ") + Why;
			else if (!Ok && (Format == MMCap::FMT_H264_MF || Format == MMCap::FMT_HEVC_MF))
#ifdef _WIN32
				Why = (Format == MMCap::FMT_HEVC_MF ? L"Windows has no H.265 encoder here (install HEVC Video Extensions, or use a card that encodes it) - " :
					L"Windows has no H.264 encoder here - ") + Why;
#else
				Why = L"it is made by Windows itself, so only on Windows (on Linux: the NVIDIA or AMD one, or MPEG-4)";
#endif
			else if (!Ok && IsVaapi(Format))
#ifdef _WIN32
				Why = L"it is made through VA-API, so only on Linux (on Windows: the NVIDIA or AMD one, H.264 and H.265 through Windows, or MPEG-4)";
#else
				Why = (Format == MMCap::FMT_AV1_VAAPI ? L"it needs an AMD or Intel card that encodes AV1 (AMD RX 7000, Intel Arc or later) and its VA-API driver - " :
					L"it needs an AMD or Intel graphics card and its VA-API driver - ") + Why;
#endif
			else if (!Ok && Format >= MMCap::FMT_H264_NVENC && Format <= MMCap::FMT_AV1_NVENC)
			{
				// the driver's own libraries, not found: Windows', then Linux'
				if (Why.find(L"nvcuda") != std::wstring::npos || Why.find(L"nvEncodeAPI") != std::wstring::npos
					|| Why.find(L"libcuda") != std::wstring::npos || Why.find(L"libnvidia-encode") != std::wstring::npos)
					Why = L"it needs an NVIDIA graphics card and its driver - " + Why;
				else
					Why = (Format == MMCap::FMT_AV1_NVENC ? L"this NVIDIA card or driver cannot encode AV1 (RTX 40 or later) - " :
						L"this NVIDIA card or driver cannot encode this format - ") + Why;
			}
		}
		if (!Ok && Loaded && Format != MMCap::FMT_MPEG4 && Format >= MMCap::FMT_H264_NVENC && UnderWine())
			Why = L"UT is running under Wine and we can't reach the hardware encoders. Try running UT on Linux natively if you'd like to make use of the hardware encoders";
		if (!Ok && Error && ErrorLen > 0)
		{
			wcsncpy(Error, Why.c_str(), ErrorLen - 1);
			Error[ErrorLen - 1] = 0;
		}
		return Ok;
	}

	void Begin(int Format, int Q, double FramesPerSecond, int Threads, int MaxQueued)
	{
		End();
		if (Threads <= 0)
		{
			const int C = MMCap::Cores();
			Threads = C > 2 ? C - 1 : 1;
		}
		std::lock_guard<std::mutex> L(Lock);
		Fmt = Format;
		Quality = Q;
		Fps = FramesPerSecond > 0.0 ? FramesPerSecond : 60.0;
		const int Most = MMCap::FullPower() ? 64 : 16;
		NumThreads = Threads > Most ? Most : Threads;
		MaxJobs = MaxQueued < 2 ? 2 : MaxQueued;
		Stopping = false;
		Finishing = false;
		if (!Writer.joinable())
			Writer = std::thread(Run);
		if (!Sounder.joinable())
		{
			SoundQuit = false;
			Sounder = std::thread(SoundRun);
		}
	}

	void SetFps(double FramesPerSecond)
	{
		std::lock_guard<std::mutex> L(Lock);
		if (FramesPerSecond > 0.0)
			Fps = FramesPerSecond;
	}

	static bool Push(FJob& J, bool NoWait)
	{
		uint8_t* RGBA = J.RGBA;
		{
			std::unique_lock<std::mutex> L(Lock);
			if (!Writer.joinable())
			{
				L.unlock();
				MMCap::FreeFrame(RGBA);
				return false;
			}
			if ((int)Jobs.size() >= MaxJobs && NoWait)
			{
				L.unlock();
				MMCap::FreeFrame(RGBA);
				return false;
			}
			if ((int)Jobs.size() >= MaxJobs)
			{
				const auto T0 = std::chrono::steady_clock::now();
				SpaceFree.wait(L, [] { return (int)Jobs.size() < MaxJobs; });
				Counts.WaitSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
			}
			Jobs.push_back(std::move(J));
		}
		WorkReady.notify_one();
		return true;
	}

	bool Queue(const wchar_t* File, int Width, int Height, uint8_t* RGBA, bool Alpha, int Repeat, bool NoWait)
	{
		FJob J;
		J.Alpha = Alpha;
		J.Repeat = Repeat;
		J.File = File;
		J.W = Width;
		J.H = Height;
		J.RGBA = RGBA;
		return Push(J, NoWait);
	}

	bool QueueYuv(const wchar_t* File, int Width, int Height, uint8_t* Nv12, int Repeat, bool NoWait)
	{
		FJob J;
		J.Yuv = true;
		J.Repeat = Repeat;
		J.File = File;
		J.W = Width;
		J.H = Height;
		J.RGBA = Nv12;
		return Push(J, NoWait);
	}

	void SetLive(bool On)
	{
		std::lock_guard<std::mutex> L(Lock);
		LiveSpeed = On;
	}

	bool HardwareMf()
	{
		return MfHw;
	}

	int Waiting()
	{
		std::lock_guard<std::mutex> L(Lock);
		return (int)Jobs.size();
	}

	void Drain()
	{
		std::unique_lock<std::mutex> L(Lock);
		if (!Writer.joinable())
			return;
		SpaceFree.wait(L, [] { return Jobs.empty() && !Busy; });
	}

	void End()
	{
		{
			std::unique_lock<std::mutex> L(Lock);
			if (!Writer.joinable())
				return;
			Finishing = true;
		}
		WorkReady.notify_all();
		{
			std::unique_lock<std::mutex> L(Lock);
			SpaceFree.wait(L, [] { return Jobs.empty() && !Busy && !Finishing; });
			Stopping = true;
		}
		WorkReady.notify_all();
		Writer.join();
		{
			std::lock_guard<std::mutex> L(Lock);
			Stopping = false;
			SoundQuit = true;
		}
		SoundWake.notify_all();
		if (Sounder.joinable())
			Sounder.join();
	}

	void AddStats(MMCap::FStats& S)
	{
		std::lock_guard<std::mutex> L(Lock);
		S.Written += Counts.Written;
		S.Failed += Counts.Failed;
		S.Bytes += Counts.Bytes;
		S.EncodeSeconds += Counts.EncodeSeconds;
		S.WaitSeconds += Counts.WaitSeconds;
		if (Counts.Failed)
			wcsncpy(S.LastError, Counts.LastError, 512);
	}

	void ResetStats()
	{
		std::lock_guard<std::mutex> L(Lock);
		Counts = MMCap::FStats{};
	}

	void TakeReport(wchar_t* Out, int Len)
	{
		std::lock_guard<std::mutex> L(Lock);
		if (Len > 0)
		{
			wcsncpy(Out, Report.c_str(), Len - 1);
			Out[Len - 1] = 0;
		}
	}

	int Threads()
	{
		std::lock_guard<std::mutex> L(Lock);
		return NumThreads;
	}
}

/*-----------------------------------------------------------------------------
	The take's sound, from MMOpenAL (the audio driver finds these in
	this DLL by name). Begin says the take records its sound at Rate; it
	answers 1 if this take writes video files (the sound then goes into the
	first one too). Push hands on Frames samples (left, right, as floats).
-----------------------------------------------------------------------------*/

// Whether this take writes video files (the sound can go into them).
MMV_EXPORT int MMVidAudioWanted()
{
	std::lock_guard<std::mutex> L(MMVid::Lock);
	return MMVid::Writer.joinable() ? 1 : 0;
}

MMV_EXPORT int MMVidAudioBegin(int Rate)
{
	std::lock_guard<std::mutex> L(MMVid::Lock);
	if (!MMVid::Writer.joinable() || Rate <= 0)
		return 0;
	MMVid::AudioRate = Rate;
	MMVid::AudioStage.clear();
	return 1;
}

MMV_EXPORT void MMVidAudioPush(const float* Samples, int Frames)
{
	if (!Samples || Frames <= 0)
		return;
	{
		std::lock_guard<std::mutex> L(MMVid::Lock);
		if (MMVid::AudioRate <= 0)
			return;
		MMVid::AudioStage.insert(MMVid::AudioStage.end(), Samples, Samples + (size_t)Frames * 2);
	}
	MMVid::SoundWake.notify_one();
}
