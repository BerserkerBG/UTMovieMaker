/*=============================================================================
	MM_SkyDecode.cpp: reading the sky image's file (MM_Sky.cpp).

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
	int C = 0;
	Bytes = stbi_load_from_memory(D, (int)N, &W, &H, &C, 4);
	if (!Bytes)
	{
		snprintf(Err, ErrLen, "%s (EXR, HDR, PNG, JPG, TGA, BMP, PSD, GIF or QOI)", stbi_failure_reason());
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
