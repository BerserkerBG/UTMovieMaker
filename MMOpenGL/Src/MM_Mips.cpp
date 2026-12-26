/*=============================================================================
	MM_Mips.cpp: mipmaps for the textures that come without (GenerateMipmaps).

	A texture without mipmaps - many custom skins, and maps that were built
	without - is read pixel by pixel however far away it is: it shimmers and
	crawls when the camera moves. With the setting on, UploadTexture
	(OpenGL_Texture.cpp) has the missing levels made here, once, as the texture
	is uploaded.

	A level's pixel is the mean of the four above it, weighed by their alpha:
	what is cut out of a masked texture lends no colour to its edges. A masked
	texture keeps the share of pixels its alpha test lets through, so fences
	and grates do not thin out with distance. Compressed textures are kept as
	RGBA then (the driver unpacks them).

	Left as they are: textures that change (fire, water, scripted), light and
	fog maps, fonts, decals kept in a format of their own, and what is met
	first in the HUD or a menu (FMMNoMips).
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "OpenGL_TextureFormat.h"

UBOOL GMMNoMips = 0;

static UBOOL MMMipsFont(UObject* O)
{
	for ( ; O; O = O->GetOuter() )
		if ( O->IsA(UFont::StaticClass()) )
			return 1;
	return 0;
}

static UBOOL MMMipsFormat(BYTE Format)
{
	return Format == TEXF_P8 || Format == TEXF_BGRA8 || Format == TEXF_RGBA8_ || Format == TEXF_BC1 || Format == TEXF_BC1_PA || Format == TEXF_BC2 || Format == TEXF_BC3 || Format == TEXF_BC7;
}

// Whether a texture (one with a single level) has levels made.
UBOOL MMMipsFor(const FTextureInfo& Info)
{
	const BYTE Type = Info.CacheID & 0xFF;
	return !GMMNoMips && Info.Texture && !Info.bParametric && !Info.bRealtime && MMMipsFormat(Info.Format)
		&& Type != CID_RenderFogMap && Type != CID_StaticMap && Type != CID_DynamicMap && !MMMipsFont(Info.Texture);
}

UBOOL MMMipsFor(UTexture* Tex, BYTE Format)
{
	return !Tex->bParametric && !Tex->bRealtime && MMMipsFormat(Format) && !MMMipsFont(Tex);
}

// A converter (OpenGL_TextureFormat.h) for compressed textures: the driver
// unpacks them, the texture unit in use left as it was: nothing bound.
bool FASTCALL MMMipsUnpack(FTextureUploadState& State)
{
	static TArray<BYTE> Out;
	const FTextureFormatInfo& Fmt = FTextureFormatInfo::Get(State.InitialFormat);
	const INT W = State.USize, H = State.VSize;
	if ( Out.Num() < W * H * 4 )
		Out.SetSize(W * H * 4);
	GLint Pack = 0;
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &Pack);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	GLuint T = 0;
	FOpenGLBase::glGenTextures(1, &T);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, T);
	FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	FOpenGLBase::glCompressedTexImage2D(GL_TEXTURE_2D, 0, Fmt.InternalFormat, W, H, 0, Fmt.GetTextureBytes(W, H), State.Data);
	FOpenGLBase::glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, &Out(0));
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, 0);
	FOpenGLBase::glDeleteTextures(1, &T);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)Pack);
	State.Data = &Out(0);
	return true;
}

// The level after S (W x H) into D, which may be S itself.
static void MMMipsHalf(const BYTE* S, INT W, INT H, BYTE* D)
{
	const INT DW = Max(W / 2, 1), DH = Max(H / 2, 1);
	for ( INT y = 0; y < DH; y++ )
		for ( INT x = 0; x < DW; x++, D += 4 )
		{
			const BYTE* A = S + (Min(y * 2, H - 1) * W + Min(x * 2, W - 1)) * 4;
			const BYTE* B = S + (Min(y * 2, H - 1) * W + Min(x * 2 + 1, W - 1)) * 4;
			const BYTE* C = S + (Min(y * 2 + 1, H - 1) * W + Min(x * 2, W - 1)) * 4;
			const BYTE* E = S + (Min(y * 2 + 1, H - 1) * W + Min(x * 2 + 1, W - 1)) * 4;
			const INT Sum = A[3] + B[3] + C[3] + E[3];
			INT Out[4];
			for ( INT k = 0; k < 3; k++ )
				Out[k] = Sum ? (A[k] * A[3] + B[k] * B[3] + C[k] * C[3] + E[k] * E[3] + Sum / 2) / Sum : (A[k] + B[k] + C[k] + E[k] + 2) / 4;
			Out[3] = (Sum + 2) / 4;
			for ( INT k = 0; k < 4; k++ )
				D[k] = (BYTE)Out[k];
		}
}

// How many of N pixels pass the alpha test.
static INT MMMipsPassing(const BYTE* P, INT N)
{
	INT Num = 0;
	for ( INT i = 0; i < N; i++ )
		Num += P[i * 4 + 3] >= 128;
	return Num;
}

// The levels 1 to MaxLevel of State's texture, from its level 0 (State.Data,
// 4 bytes a pixel).
void MMMipsMake(FTextureUploadState& State, const FTextureFormatInfo& Fmt, INT MaxLevel, UBOOL bMasked)
{
	static TArray<BYTE> Level, Shown;
	INT W = State.USize, H = State.VSize;
	const FLOAT Share = bMasked ? (FLOAT)MMMipsPassing(State.Data, W * H) / (W * H) : 1.0f;
	const BYTE* Src = State.Data;
	if ( Level.Num() < W * H * 2 )
		Level.SetSize(W * H * 2);   // (half as wide or half as high at most: a quarter, or half for a strip)
	for ( INT L = 1; L <= Min<INT>(MaxLevel, State.Texture->MaxLevel); L++ )
	{
		MMMipsHalf(Src, W, H, &Level(0));
		Src = &Level(0);
		W = Max(W / 2, 1);
		H = Max(H / 2, 1);
		BYTE* Data = &Level(0);
		if ( Share > 0.0f && Share < 1.0f )
		{
			// the alpha that as large a share of this level has at least, made the test's
			INT Count[256] = { 0 }, Num = 0, At = 255;
			for ( INT i = 0; i < W * H; i++ )
				Count[Level(i * 4 + 3)]++;
			for ( ; At > 1 && (Num += Count[At]) < Share * W * H; At-- );
			if ( Shown.Num() < W * H * 4 )
				Shown.SetSize(W * H * 4);
			appMemcpy(&Shown(0), Data, W * H * 4);
			Data = &Shown(0);
			for ( INT i = 0; i < W * H; i++ )
				Data[i * 4 + 3] = (BYTE)Min(Data[i * 4 + 3] * 128 / At, 255);
		}
		FOpenGLBase::SetTextureData(*State.Texture, Fmt, L, W, H, State.Layer, Data, Fmt.GetTextureBytes(W, H));
	}
}
