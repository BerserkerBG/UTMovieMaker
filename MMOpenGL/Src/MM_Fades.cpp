/*=============================================================================
	MM_Fades.cpp: the pictures of an animated sprite faded into one another
	(MOVIEFADES).

	An explosion, a puff of smoke, a shock ball: each is a row of pictures
	(Texture, AnimNext) shown one after another, 10 to 30 a second. In slow
	motion each of them stands for a long time and the next one is suddenly
	there. Here a picture fades into the next one over the time it is shown.

	The order is put right as well. A sprite whose row runs by itself asks for
	its picture twice: URender::DrawActorSprite asks the actor's texture, and
	UCanvas::DrawTile asks the picture it was given. That one is a texture like
	any other. It has a next one too, but no frame rate - in the game's
	packages only the first of a row has - and a texture without one runs on
	at 60 a second. So the shock ball (ASMDAlt, 20 a second, four pictures)
	shows 1 1 1, 2 3 4, 3 4 3, 4 4 4 instead of 1 1 1, 2 2 2, 3 3 3, 4 4 4. A
	sprite shows what its own texture is at here.

	How far a sprite is from one picture to the next (MMFadeBegin):
	- DT_Sprite: its texture says how long it has been at this one
	  (Accumulator).
	- DT_SpriteAnimOnce, an explosion: by its own life. The game takes the row
	  apart while it draws one of these, so it is read before. Its last
	  picture fades into nothing.

	The two pictures are mixed into a texture of this file's own, which is
	drawn instead (MMFadeFor, from DrawTile); the game's own are only read. A
	mix is made once, in one of LEVELS steps, and kept until there is no room
	for another one of its size. A picture a custom shader has replaced
	(MM_Swaps.cpp) fades too.

	Only in a demo that is played back: the command is a film command
	(MMFilmCommand), and everything is let go on the first frame without one.
	What is cut out of its texture (masked) is only put in order: two shapes
	do not fade.

	Commands:
	  MOVIEFADES ON | OFF
	  MOVIEFADES STATE
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include <emmintrin.h>

UBOOL GMMFades = 0;      // on, and a demo plays
UBOOL GMMFading = 0;     // a sprite with a row of pictures is being drawn

namespace MMFades
{
	enum { LEVELS = 64 };                // steps from one picture to the next
	enum { SMALL = 64 * 64, TINY = 32 * 32 };   // up to these every second, every fourth will do (smoke, much of it at once)
	enum { LARGE = 1024 * 1024 };        // beyond this none are made
	enum { LEAST = 6, MOST = 256, ROOM = 16 * 1024 * 1024 };   // how many of one size are kept, and how much they may take

	static UBOOL bOn = 0;
	static INT   Picture = 0;            // counts the pictures drawn
	static INT   Mixed = 0, MixedLast = 0;   // mixes made for this picture, and for the last
	static DWORD Next = 0;               // numbers for the card's record of textures
	static FColor White(255, 255, 255, 255);

	// ---- the sprite being drawn
	static TArray<UTexture*> Row;        // its pictures
	static UTexture* Shown = nullptr;    // the one it is at
	static UTexture* Then = nullptr;     // the one after it (None: nothing, the sprite is about to go)
	static INT       Part = 0;           // how far on the way there, in LEVELS
	static FTime     Now;                // the texture clock it is drawn at
	static FTextureInfo Held;            // Shown, if this file had to lock it
	static UBOOL     bHeld = 0;

	// ---- the mixes
	struct FMix
	{
		QWORD        A, B;               // the two pictures' own numbers
		INT          Part;               // of B, in LEVELS
		INT          Used;               // the picture it was last drawn in
		INT          NumMips;
		TArray<BYTE> Data[MAX_MIPS];     // BGRA
		FMipmapBase  Mip[MAX_MIPS];
		QWORD        CacheID;
		UBOOL        bNew;               // not at the card yet
		FTextureInfo Info;
	};
	struct FSize
	{
		INT           U, V, NumMips;
		INT           Most;              // so many are kept
		TArray<FMix*> Mixes;
	};
	static TArray<FSize*> Sizes;
	static ULevel* Level = nullptr;

	static INT Kept()
	{
		INT n = 0;
		for ( INT i = 0; i < Sizes.Num(); i++ )
			n += Sizes(i)->Mixes.Num();
		return n;
	}

	static void Forget()
	{
		for ( INT i = 0; i < Sizes.Num(); i++ )
		{
			for ( INT k = 0; k < Sizes(i)->Mixes.Num(); k++ )
				delete Sizes(i)->Mixes(k);
			delete Sizes(i);
		}
		Sizes.Empty();
	}

	// The mixes there are of pictures of A's size.
	static FSize& SizeOf(const FTextureInfo& A)
	{
		for ( INT i = 0; i < Sizes.Num(); i++ )
			if ( Sizes(i)->U == A.USize && Sizes(i)->V == A.VSize && Sizes(i)->NumMips == A.NumMips )
				return *Sizes(i);
		FSize* S = new FSize;
		S->U = A.USize;
		S->V = A.VSize;
		S->NumMips = A.NumMips;
		S->Most = Clamp((INT)ROOM / (A.USize * A.VSize * 16 / 3 + 1), (INT)LEAST, (INT)MOST);
		Sizes.AddItem(S);
		return *S;
	}

	// Something with colours to mix: an indexed picture, or one of MM_Swaps.cpp.
	static UBOOL Readable(const FTextureInfo& T)
	{
		if ( (T.Format != TEXF_P8 || !T.Palette) && T.Format != TEXF_BGRA8 )
			return 0;
		if ( T.NumMips < 1 || T.bRealtime )
			return 0;
		for ( INT i = 0; i < T.NumMips; i++ )
			if ( !T.Mips[i] || !T.Mips[i]->DataPtr )
				return 0;
		return 1;
	}

	static UBOOL Alike(const FTextureInfo& A, const FTextureInfo& B)
	{
		if ( A.USize != B.USize || A.VSize != B.VSize || A.NumMips != B.NumMips )
			return 0;
		for ( INT i = 0; i < A.NumMips; i++ )
			if ( A.Mips[i]->USize != B.Mips[i]->USize || A.Mips[i]->VSize != B.Mips[i]->VSize )
				return 0;
		return 1;
	}

	// One picture's share: Times of LEVELS, four words a pixel.
	struct FShare
	{
		const FTextureInfo& T;
		__m128i Times;
		QWORD   Table[256];              // an indexed one's colours, times that
		UBOOL   bTable;
		FShare(const FTextureInfo& InT, INT InTimes)
		:	T(InT)
		,	bTable(InT.Format == TEXF_P8)
		{
			Times = _mm_set1_epi16((short)InTimes);
			if ( bTable )
				for ( INT i = 0; i < 256; i++ )
				{
					_WORD* P = (_WORD*)&Table[i];
					P[0] = T.Palette[i].B * InTimes;
					P[1] = T.Palette[i].G * InTimes;
					P[2] = T.Palette[i].R * InTimes;
					P[3] = 255 * InTimes;
				}
			// (what is cut out has no colour, whatever the palette says)
			if ( FGL::FCacheID(T.CacheID).IsMaskedUTexture() )
				Table[0] = 0;
		}
		// The same grey all over. (A picture is still read, whatever it holds.)
		FShare(const FTextureInfo& InT, INT InTimes, BYTE Grey)
		:	T(InT)
		,	bTable(1)
		{
			for ( INT i = 0; i < 256 * 4; i++ )
				((_WORD*)Table)[i] = (i & 3) == 3 ? 255 * InTimes : Grey * InTimes;
		}
		// (pixels i and k)
		__forceinline __m128i Two(const BYTE* D, INT i, INT k) const
		{
			if ( bTable )
				return _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i*)&Table[D[i]]), _mm_loadl_epi64((const __m128i*)&Table[D[k]]));
			const __m128i P = _mm_unpacklo_epi32(_mm_cvtsi32_si128(((const INT*)D)[i]), _mm_cvtsi32_si128(((const INT*)D)[k]));
			return _mm_mullo_epi16(_mm_unpacklo_epi8(P, _mm_setzero_si128()), Times);
		}
	};

	static void Fill(FMix& M, const FTextureInfo& A, const FTextureInfo& B, const FShare& PB)
	{
		const FShare PA(A, LEVELS - M.Part);
		const __m128i Half = _mm_set1_epi16(LEVELS / 2);
		for ( INT n = 0; n < M.NumMips; n++ )
		{
			const INT Count = A.Mips[n]->USize * A.Mips[n]->VSize;
			if ( M.Data[n].Num() != Count * 4 )
			{
				M.Data[n].Empty();
				M.Data[n].Add(Count * 4);
			}
			const BYTE* DA = A.Mips[n]->DataPtr;
			const BYTE* DB = B.Mips[n]->DataPtr;
			INT* D = (INT*)&M.Data[n](0);
			for ( INT i = 0; i < Count; i += 2 )
			{
				const INT k = Min(i + 1, Count - 1);
				const __m128i S = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(PA.Two(DA, i, k), PB.Two(DB, i, k)), Half), 6);
				const __m128i O = _mm_packus_epi16(S, S);
				if ( k > i )
					_mm_storel_epi64((__m128i*)&D[i], O);
				else
					D[i] = _mm_cvtsi128_si32(O);
			}
			M.Mip[n].DataPtr = &M.Data[n](0);
			M.Mip[n].USize = A.Mips[n]->USize;
			M.Mip[n].VSize = A.Mips[n]->VSize;
			M.Mip[n].UBits = A.Mips[n]->UBits;
			M.Mip[n].VBits = A.Mips[n]->VBits;
		}
		M.bNew = 1;
		Mixed++;
	}

	// The mix of A and what comes after it, as far as the sprite is. Null: none.
	static FMix* Get(const FTextureInfo& A, DWORD PolyFlags, UBOOL bMaskedStorage, URenderDevice* RenDev)
	{
		if ( !Then && !(PolyFlags & (PF_Translucent | PF_Modulated)) )
			return nullptr;
		const INT Area = A.USize * A.VSize;
		const INT Step = Area > SMALL ? 1 : Area > TINY ? 2 : 4;
		const INT Way = (Part + Step / 2) / Step * Step;
		if ( !Way || Area > LARGE || !Readable(A) )
			return nullptr;
		FTextureInfo N;
		if ( Then )
		{
			Then->Lock(N, Now, A.LOD, RenDev);
			FGL::FixCacheID(N, bMaskedStorage);
		}
		const FTextureInfo& B = Then ? *MMSwapFor(&N, bMaskedStorage, RenDev) : A;
		// (what does not show: black where it is added, grey where it is multiplied)
		const BYTE Nothing = (PolyFlags & PF_Modulated) ? 128 : 0;
		const QWORD IdB = Then ? B.CacheID : Nothing;
		FMix* M = nullptr;
		if ( A.CacheID != IdB && Readable(B) && Alike(A, B) )
		{
			FSize& S = SizeOf(A);
			FMix* Old = nullptr;
			for ( INT i = 0; i < S.Mixes.Num() && !M; i++ )
			{
				FMix* O = S.Mixes(i);
				if ( O->A == A.CacheID && O->B == IdB && O->Part == Way )
					M = O;
				else if ( O->Used < Picture && (!Old || O->Used < Old->Used) )
					Old = O;
			}
			if ( !M && (Old || S.Mixes.Num() < S.Most) )
			{
				// (a new one while there is room: what is kept need not be made again)
				if ( S.Mixes.Num() < S.Most )
				{
					M = new FMix;
					M->CacheID = ((QWORD)(0x68000000 + (Next++ & 0xFFFFFF)) << 8) + CID_RenderTexture;
					M->NumMips = A.NumMips;
					S.Mixes.AddItem(M);
				}
				else
					M = Old;
				M->A = A.CacheID;
				M->B = IdB;
				M->Part = Way;
				if ( Then )
					Fill(*M, A, B, FShare(B, Way));
				else
					Fill(*M, A, B, FShare(B, Way, Nothing));
			}
		}
		if ( Then )
			Then->Unlock(N);
		return M;
	}
}

// A sprite is about to be drawn (the hook in MM_ActorHook.cpp): the picture it
// is at, the one after it, and how far it is on the way there.
void MMFadeBegin(AActor* Of, UViewport* Viewport)
{
	using namespace MMFades;
	GMMFading = 0;
	UTexture* Own = Of && (Of->DrawType == DT_Sprite || Of->DrawType == DT_SpriteAnimOnce) ? Of->Texture : nullptr;
	if ( !Own || !Own->AnimNext || !Viewport )
		return;
	Row.EmptyNoRealloc();
	for ( UTexture* P = Own; P && Row.Num() < 256 && (P != Own || !Row.Num()); P = P->AnimNext )
		Row.AddItem(P);
	Now = Viewport->CurrentTime;
	FLOAT Way = 0.0f;
	if ( Of->DrawType == DT_SpriteAnimOnce )
	{
		const FLOAT At = Of->LifeFraction() * Row.Num();
		const INT n = Clamp(appFloor(At), 0, Row.Num() - 1);
		Shown = Row(n);
		Then = n + 1 < Row.Num() ? Row(n + 1) : nullptr;
		// (one without an end stays at its last picture)
		Way = Then || Of->LifeSpan > 0.0f ? At - n : 0.0f;
	}
	else
	{
		Shown = Own->Get(Now);
		Then = Shown->AnimNext ? Shown->AnimNext : Own;
		if ( Own->MaxFrameRate == 0.0f && Own->MinFrameRate == 0.0f )
		{
			// (none set: the game steps it 60 times a second)
			const DOUBLE C = MMTexClock() * 60.0;
			Way = (FLOAT)(C - appFloor(C));
		}
		else
			Way = Own->Accumulator * Clamp(Own->MaxFrameRate, 0.01f, 100.0f);
	}
	Part = Clamp(appRound(Way * LEVELS), 0, (INT)LEVELS);
	GMMFading = 1;
}

void MMFadeEnd()
{
	using namespace MMFades;
	GMMFading = 0;
	if ( bHeld )
		Shown->Unlock(Held);
	bHeld = 0;
}

// What a sprite's tile is drawn with in place of Info.
FTextureInfo* MMFadeFor(FTextureInfo* Info, DWORD PolyFlags, UBOOL bMaskedStorage, URenderDevice* RenDev)
{
	using namespace MMFades;
	if ( !Info->Texture || Row.FindItemIndex(Info->Texture) == INDEX_NONE )
		return MMSwapFor(Info, bMaskedStorage, RenDev);
	// the picture it is at, whatever became of it on the way here
	if ( Shown != Info->Texture )
	{
		if ( !bHeld )
			Shown->Lock(Held, Now, Info->LOD, RenDev);
		bHeld = 1;
		FGL::FixCacheID(Held, bMaskedStorage);
		Info = &Held;
	}
	Info = MMSwapFor(Info, bMaskedStorage, RenDev);
	if ( !Part || (PolyFlags & (PF_Masked | PF_AlphaBlend | PF_Highlighted)) )
		return Info;
	FMix* M = Get(*Info, PolyFlags, bMaskedStorage, RenDev);
	if ( !M )
		return Info;
	M->Used = Picture;
	FTextureInfo& O = M->Info;
	O = *Info;
	O.Texture = nullptr;
	O.CacheID = M->CacheID;
	O.PaletteCacheID = 0;
	O.Palette = nullptr;
	O.MaxColor = &White;
	O.Format = TEXF_BGRA8;
	O.LOD = 0;
	O.bRealtime = O.bParametric = 0;
	O.bRealtimeChanged = M->bNew;
	M->bNew = 0;
	for ( INT i = 0; i < MAX_MIPS; i++ )
		O.Mips[i] = i < M->NumMips ? &M->Mip[i] : nullptr;
	return &O;
}

// Each frame, in Lock: nothing is kept outside a demo.
void MMFadesFrame(UViewport* Viewport)
{
	using namespace MMFades;
	Picture++;
	MixedLast = Mixed;
	Mixed = 0;
	GMMFades = bOn && GMMInDemo && Viewport && Viewport->Actor && MMSpriteHookInstall();
	ULevel* L = GMMFades ? Viewport->Actor->XLevel : nullptr;
	if ( L != Level )
		Forget();
	Level = L;
}

UBOOL MMFadesExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	using namespace MMFades;
	if ( !ParseCommand(&Cmd, TEXT("MOVIEFADES")) )
		return 0;
	if ( ParseCommand(&Cmd, TEXT("ON")) )
		bOn = 1;
	else if ( ParseCommand(&Cmd, TEXT("OFF")) )
		bOn = 0;
	Ar.Logf(TEXT("MMOpenGL: animated sprites %ls (%i mixes kept, %i made for the last picture)"), bOn ? TEXT("fade") : TEXT("as the game shows them"), Kept(), MixedLast);
	return 1;
}
