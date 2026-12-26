/*=============================================================================
	MM_SkyDecode.cpp: reading a picture's file, for the sky image (MM_Sky.cpp)
	and the pictures of custom shaders (MM_Shaders.cpp).

	No engine headers here, as in MM_Encoders.cpp: the engine replaces
	operator new and delete in every file that includes it, and the readers
	below (tinyexr, stb_image, qoi) allocate with the C library. Kept apart,
	whatever they allocate is freed the way it was allocated.
=============================================================================*/

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "ext/stb_image.h"
#define TINYEXR_USE_MINIZ 0
#define TINYEXR_USE_STB_ZLIB 1
#define TINYEXR_USE_THREAD 0
#define TINYEXR_USE_OPENMP 0
#define TINYEXR_IMPLEMENTATION
#include "ext/tinyexr.h"
#include "ext/qoi.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// PCX, the format of UT's own texture tools: 8 bits a channel, with a palette
// of 256 at the end of the file or in three planes. Null: not one, or damaged.
static unsigned char* Pcx(const unsigned char* D, size_t N, int& W, int& H)
{
	if (N < 128 || D[0] != 10 || D[1] > 5 || D[2] > 1 || D[3] != 8)
		return nullptr;
	W = D[8] + D[9] * 256 - D[4] - D[5] * 256 + 1;
	H = D[10] + D[11] * 256 - D[6] - D[7] * 256 + 1;
	const int Planes = D[65], Line = D[66] + D[67] * 256;
	if (W < 1 || H < 1 || W > 16384 || H > 16384 || Line < W || (Planes != 1 && Planes != 3))
		return nullptr;
	const unsigned char* Pal = nullptr;
	if (Planes == 1)
	{
		if (N < 128 + 769 || D[N - 769] != 12)
			return nullptr;
		Pal = D + N - 768;
	}
	const size_t End = Pal ? N - 769 : N;
	unsigned char* Out = (unsigned char*)malloc((size_t)W * H * 4);
	unsigned char* Row = (unsigned char*)malloc((size_t)Line * Planes);
	size_t At = 128;
	if (Out && Row)
		for (int y = 0; y < H; y++)
		{
			memset(Row, 0, (size_t)Line * Planes);
			for (int i = 0; i < Line * Planes && At < End; )
			{
				int Run = 1;
				unsigned char V = D[At++];
				if (D[2] == 1 && (V & 0xC0) == 0xC0)
				{
					Run = V & 0x3F;
					if (At >= End)
						break;
					V = D[At++];
				}
				while (Run-- > 0 && i < Line * Planes)
					Row[i++] = V;
			}
			for (int x = 0; x < W; x++)
			{
				unsigned char* P = Out + ((size_t)y * W + x) * 4;
				for (int c = 0; c < 3; c++)
					P[c] = Pal ? Pal[Row[x] * 3 + c] : Row[x + c * Line];
				P[3] = 255;
			}
		}
	free(Row);
	return Out;
}

// The file's pixels, RGBA, the top row first: as light in Floats (EXR,
// Radiance HDR) or as 8-bit in Bytes (everything else); the other is null.
// Kind names the format. False: Err says why. MMSkyFree frees them.
bool MMSkyDecode(const unsigned char* D, size_t N, int& W, int& H, float*& Floats, unsigned char*& Bytes, const char*& Kind, char* Err, int ErrLen)
{
	Floats = nullptr;
	Bytes = nullptr;
	W = H = 0;
	Kind = "";
	if (ErrLen > 0)
		Err[0] = 0;
	if (N >= 4 && D[0] == 0x76 && D[1] == 0x2f && D[2] == 0x31 && D[3] == 0x01)
	{
		const char* E = nullptr;
		if (LoadEXRFromMemory(&Floats, &W, &H, D, N, &E) != TINYEXR_SUCCESS || !Floats)
		{
			snprintf(Err, ErrLen, "EXR: %s", E ? E : "?");
			if (E)
				FreeEXRErrorMessage(E);
			Floats = nullptr;
			return false;
		}
		Kind = "EXR";
		return true;
	}
	if (stbi_is_hdr_from_memory(D, (int)N))
	{
		int C = 0;
		Floats = stbi_loadf_from_memory(D, (int)N, &W, &H, &C, 4);
		if (!Floats)
		{
			snprintf(Err, ErrLen, "HDR: %s", stbi_failure_reason());
			return false;
		}
		Kind = "HDR";
		return true;
	}
	if (N >= 4 && D[0] == 'q' && D[1] == 'o' && D[2] == 'i' && D[3] == 'f')
	{
		qoi_desc Desc;
		Bytes = (unsigned char*)qoi_decode(D, (int)N, &Desc, 4);
		if (!Bytes)
		{
			snprintf(Err, ErrLen, "QOI: not readable");
			return false;
		}
		W = (int)Desc.width;
		H = (int)Desc.height;
		Kind = "QOI";
		return true;
	}
	Bytes = Pcx(D, N, W, H);
	if (Bytes)
	{
		Kind = "PCX";
		return true;
	}
	int C = 0;
	Bytes = stbi_load_from_memory(D, (int)N, &W, &H, &C, 4);
	if (!Bytes)
	{
		snprintf(Err, ErrLen, "%s (EXR, HDR, PNG, JPG, TGA, BMP, PCX, PSD, GIF or QOI)", stbi_failure_reason());
		return false;
	}
	Kind = "8-bit";
	return true;
}

void MMSkyFree(float* Floats, unsigned char* Bytes)
{
	// (all of them allocate with the C library's malloc)
	free(Floats);
	free(Bytes);
}
