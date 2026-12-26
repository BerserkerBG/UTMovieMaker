/*=============================================================================
	MM_ActorHook.cpp: which actor the mesh being drawn belongs to.

	The render device only sees polygons and textures, but the matte, wire
	and fill layers need the actor. Every mesh goes through URender::DrawMesh
	(Render.dll), which gets the actor, so every E8 call to DrawMesh inside
	Render.dll is redirected to a thunk placed within 2 GB that records the
	actor in GMMDrawActor and calls the original. Installed on first use,
	removed when a net game starts and when the renderer shuts down. In a net
	game only Brighter Pawns and bloom put it in again.

	The same actor lets pawns be lit brighter (PawnBrightness; see the end), and
	a custom shader have other meshes in place of the game's (MM_Meshes.cpp).

	Sprites go through URender::DrawActorSprite. Its calls are redirected the
	same way for MM_Fades.cpp, which only works while a demo plays.

	On Linux Render.so makes those calls through its PLT, so all calls of one
	function go through one slot of its GOT: that slot is pointed here
	(MMElfGotSlot), and the original is the exported function itself.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "Render.h"      // (FDynamicSprite)
#define MM_LOG TEXT("MMOpenGL")

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

/*-----------------------------------------------------------------------------
	High mesh detail.

	The game draws a mesh that is small on the screen with fewer of its
	points. MeshDetail keeps them all:
	2  every mesh - the game's own switch for it, MLMODE 0, as typing it
	   would be (sent every frame, so nothing else's MLMODE 1 undoes it);
	1  pawns and what they carry - each one's LODBias (how soon its mesh
	   drops points) set so high it never does;
	0  the game's own.
	Only what was switched here is switched back. Nothing in the game's
	code is changed for it, so it works anywhere, demo or not.
-----------------------------------------------------------------------------*/

static UBOOL GMMDetailAll = 0;       // MLMODE 0 was sent for every mesh

static UBOOL GMMDetailBias = 0;      // the pawns' LODBias was raised

// Pawns and what they carry: LODBias raised, or back to their class's own.
static void MMPawnBias(ULevel* Level, UBOOL On)
{
	if ( !Level )
		return;
	for ( INT i = 0; i < Level->Actors.Num(); i++ )
	{
		AActor* A = Level->Actors(i);
		if ( !A || A->bDeleteMe )
			continue;
		const UBOOL Pawnish = A->IsA(APawn::StaticClass()) || (A->IsA(AInventory::StaticClass()) && A->Owner && A->Owner->IsA(APawn::StaticClass()));
		if ( Pawnish )
			A->LODBias = On ? 100000.0f : ((AActor*)A->GetClass()->GetDefaultObject())->LODBias;
	}
}

// Once a frame (MMLockFrame): Level is what is wanted, 0 to 2.
void MMMeshDetailFrame(URenderBase* Render, INT Level, ULevel* World)
{
	GMMDetail = Level;
	if ( Level == 1 || GMMDetailBias )
		MMPawnBias(World, Level == 1);
	GMMDetailBias = Level == 1 && World;
	const UBOOL All = Level == 2;
	if ( Render && (All || GMMDetailAll) )
		Render->Exec(All ? TEXT("MLMODE 0") : TEXT("MLMODE 1"), *GNull);
	GMMDetailAll = All && Render;
}

INT GMMDetail = 0, GMMDetailForce = 0;
INT GMMMeshTris = 0, GMMMeshTrisLast = 0;
AActor* GMMDrawActor = nullptr;   // the actor whose mesh is being drawn now (None: not a mesh)
UBOOL   GMMActorHookOk = 0;       // the actors are told apart (installed)

// Is the mesh being drawn BersWeapons' gun in the hand, an actor before the camera for its
// owner's eyes only? (The shots it draws are such actors as well, so it goes by the class.)
// The game's own gun is drawn after the level.
UBOOL MMGunActor(const UViewport* V)
{
	const AActor* A = GMMActorHookOk ? GMMDrawActor : nullptr;
	return A && A->bOnlyOwnerSee && A->Owner && V && A->Owner == V->Actor && !appStricmp(A->GetClass()->GetName(), TEXT("BW_Ghost"));
}

// A mesh of the gun in the hand is about to be drawn: how far the gun reaches, and where it
// is in the picture.
FMMGun GMMGun = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
void MMGunDrawn()
{
	FMMGun& G = GMMGun;
	if ( G.Reach <= 0.0f )
	{
		G.Reach = 0.01f;
		G.X0 = G.Y0 = 1000000.0f;
		G.X1 = G.Y1 = -1000000.0f;
	}
	const INT Num = GMMFillTriPts ? GMMFillTriNum : 0;
	for ( INT i = 0; i < Num; i++ )
	{
		const FVector& P = GMMFillTriPts[i].Point;
		const FLOAT Z = Max(P.Z, 0.5f), X = P.X / Z, Y = P.Y / Z;
		G.Reach = Max(G.Reach, P.Z + 0.5f);
		G.X0 = Min(G.X0, X);
		G.X1 = Max(G.X1, X);
		G.Y0 = Min(G.Y0, Y);
		G.Y1 = Max(G.Y1, Y);
	}
	if ( !Num )
	{
		// (in single polygons: the game's own gun is all within 10 units of the eye)
		G.Reach = Max(G.Reach, 11.0f);
		G.X0 = G.Y0 = -1000000.0f;
		G.X1 = G.Y1 = 1000000.0f;
	}
}

namespace MMActorHook
{
	// URender::DrawMesh(Frame, Owner, LightSink, SpanBuffer, Zone, Coords, LeafLights, Volumetrics, PolyFlags)
	typedef void (*FDrawMesh)(void* This, void* Frame, AActor* Owner, void* LightSink, void* Span, void* Zone,
		const void* Coords, void* LeafLights, void* Volumetrics, DWORD PolyFlags);
	// URender::DrawActorSprite(Frame, Sprite)
	typedef void (*FDrawSprite)(void* This, FSceneNode* Frame, FDynamicSprite* Sprite);

	static FDrawMesh   Real = nullptr;
	static FDrawSprite RealSprite = nullptr;
	static UBOOL Tried = 0, TriedSprites = 0, SpritesOk = 0;

	static void Hook(void* This, void* Frame, AActor* Owner, void* LightSink, void* Span, void* Zone,
		const void* Coords, void* LeafLights, void* Volumetrics, DWORD PolyFlags)
	{
		AActor* Before = GMMDrawActor;
		GMMDrawActor = Owner;
		if ( GMMMeshSwaps )
		{
			// custom shaders: with another mesh (MM_Meshes.cpp)
			FMMMeshPut Put(Owner);
			Real(This, Frame, Owner, LightSink, Span, Zone, Coords, LeafLights, Volumetrics, PolyFlags);
		}
		else
		Real(This, Frame, Owner, LightSink, Span, Zone, Coords, LeafLights, Volumetrics, PolyFlags);
		GMMDrawActor = Before;
	}

	static void HookSprite(void* This, FSceneNode* Frame, FDynamicSprite* Sprite)
	{
		if ( GMMFades )
			MMFadeBegin(Sprite->Actor, Frame->Viewport);
		RealSprite(This, Frame, Sprite);
		MMFadeEnd();
	}

#ifdef _WIN32
	static TArray<BYTE*> Sites;        // the calls pointed at us
	static TArray<INT>   Was;          // and where they went before
	static BYTE* Thunk = nullptr;      // two jumps: to Hook, and 16 bytes on to HookSprite

	static UBOOL Poke(BYTE* At, INT Value)
	{
		DWORD Old;
		if ( !VirtualProtect(At, 4, PAGE_EXECUTE_READWRITE, &Old) )
			return 0;
		*(INT*)At = Value;
		VirtualProtect(At, 4, Old, &Old);
		FlushInstructionCache(GetCurrentProcess(), At, 4);
		return 1;
	}

	// The jumps, as near Render.dll as can be had: its calls reach 2 GB.
	static UBOOL MakeThunk(HMODULE R)
	{
		if ( Thunk )
			return 1;
		for ( INT Step = 1; Step < 30000 && !Thunk; Step++ )
		{
			BYTE* Try = (BYTE*)R - (SIZE_T)Step * 0x10000;
			if ( Try < (BYTE*)0x10000 )
				break;
			Thunk = (BYTE*)VirtualAlloc(Try, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
		}
		if ( !Thunk )
			return 0;
		void* const To[2] = { (void*)&Hook, (void*)&HookSprite };
		for ( INT i = 0; i < 2; i++ )
		{
			BYTE* const J = Thunk + i * 16;
			J[0] = 0x48; J[1] = 0xB8;                           // mov rax, To
			*(void**)(J + 2) = To[i];
			J[10] = 0xFF; J[11] = 0xE0;                         // jmp rax
		}
		FlushInstructionCache(GetCurrentProcess(), Thunk, 32);
		return 1;
	}

	// The calls of Fn in Render.dll's code (its executable sections), pointed
	// at To. How many there are.
	static INT Redirect(HMODULE R, void* Fn, BYTE* To)
	{
		INT Found = 0;
		BYTE* Base = (BYTE*)R;
		IMAGE_DOS_HEADER* Dos = (IMAGE_DOS_HEADER*)Base;
		IMAGE_NT_HEADERS* Nt = (IMAGE_NT_HEADERS*)(Base + Dos->e_lfanew);
		IMAGE_SECTION_HEADER* Sec = IMAGE_FIRST_SECTION(Nt);
		for ( INT s = 0; s < Nt->FileHeader.NumberOfSections; s++, Sec++ )
		{
			if ( !(Sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) )
				continue;
			BYTE* P = Base + Sec->VirtualAddress;
			BYTE* End = P + Sec->Misc.VirtualSize - 5;
			for ( ; P < End; P++ )
			{
				if ( *P != 0xE8 )
					continue;
				const INT Rel = *(INT*)(P + 1);
				if ( P + 5 + Rel != (BYTE*)Fn )
					continue;
				const INT64 D = (INT64)(To - (P + 5));
				if ( D < INT_MIN || D > INT_MAX )
					continue;
				if ( Poke(P + 1, (INT)D) )
				{
					Sites.AddItem(P + 1);
					Was.AddItem(Rel);
					Found++;
				}
			}
		}
		return Found;
	}
#else
	// Render.so's slot for a function, pointed at ours
	struct FSlot
	{
		void** At;
		void*  Was;
		UBOOL Set(const char* Name, void* To)
		{
			At = MMElfGotSlot("Render.so", Name);
			if ( !At )
				return 0;
			Was = *At;
			if ( !MMElfWrite(At, &To, sizeof(To)) )
				At = nullptr;
			return At != nullptr;
		}
		void Back()
		{
			if ( At )
				MMElfWrite(At, &Was, sizeof(Was));
			At = nullptr;
		}
	};
	static FSlot MeshSlot, SpriteSlot;
	static const char* DrawMeshName = "_ZN7URender8DrawMeshEP10FSceneNodeP6AActorS3_P11FSpanBufferP9AZoneInfoRK7FCoordsP13FVolActorLinkP10FActorLinkj";
	static const char* DrawSpriteName = "_ZN7URender15DrawActorSpriteEP10FSceneNodeP14FDynamicSprite";
#endif

	UBOOL Install()
	{
		if ( GMMActorHookOk )
			return 1;
		// in the game (demos, offline, online), not in the editor
		if ( GIsEditor || Tried )
			return 0;
		Tried = 1;
#ifdef _WIN32
		HMODULE R = GetModuleHandleW(L"Render.dll");
		if ( !R )
		{
			debugf(TEXT("%ls: Render.dll not found - Alpha Matte cannot tell the actors apart"), MM_LOG);
			return 0;
		}
		Real = (FDrawMesh)GetProcAddress(R, "?DrawMesh@URender@@QEAAXPEAUFSceneNode@@PEAVAActor@@1PEAVFSpanBuffer@@PEAVAZoneInfo@@AEBVFCoords@@PEAUFVolActorLink@@PEAUFActorLink@@K@Z");
		if ( !Real )
		{
			debugf(TEXT("%ls: URender::DrawMesh not found - Alpha Matte cannot tell the actors apart"), MM_LOG);
			return 0;
		}
		if ( !MakeThunk(R) )
		{
			debugf(TEXT("%ls: no room near Render.dll - Alpha Matte cannot tell the actors apart"), MM_LOG);
			return 0;
		}
		const INT Found = Redirect(R, (void*)Real, Thunk);
		debugf(TEXT("%ls: the actors are told apart (%i calls of DrawMesh in Render.dll) - for Alpha Matte, custom shaders and Brighter Pawns"), MM_LOG, Found);
		GMMActorHookOk = Found > 0;
#else
		Real = (FDrawMesh)dlsym(RTLD_DEFAULT, DrawMeshName);
		if ( !Real || !MeshSlot.Set(DrawMeshName, (void*)&Hook) )
		{
			debugf(TEXT("%ls: URender::DrawMesh not found in Render.so, or its call not changed - Alpha Matte cannot tell the actors apart"), MM_LOG);
			return 0;
		}
		debugf(TEXT("%ls: the actors are told apart (Render.so's calls of DrawMesh) - for Alpha Matte, custom shaders and Brighter Pawns"), MM_LOG);
		GMMActorHookOk = 1;
#endif
		return GMMActorHookOk;
	}

	// The same for the sprites, for MM_Fades.cpp.
	UBOOL InstallSprites()
	{
		if ( SpritesOk || TriedSprites || GIsEditor )
			return SpritesOk;
		TriedSprites = 1;
#ifdef _WIN32
		HMODULE R = GetModuleHandleW(L"Render.dll");
		RealSprite = R ? (FDrawSprite)GetProcAddress(R, "?DrawActorSprite@URender@@QEAAXPEAUFSceneNode@@PEAUFDynamicSprite@@@Z") : nullptr;
		SpritesOk = RealSprite && MakeThunk(R) && Redirect(R, (void*)RealSprite, Thunk + 16) > 0;
#else
		RealSprite = (FDrawSprite)dlsym(RTLD_DEFAULT, DrawSpriteName);
		SpritesOk = RealSprite && SpriteSlot.Set(DrawSpriteName, (void*)&HookSprite);
#endif
		debugf(TEXT("%ls: %ls"), MM_LOG, SpritesOk ? TEXT("the sprites are told apart - for the fading of animated ones") : TEXT("URender::DrawActorSprite not found - animated sprites do not fade"));
		return SpritesOk;
	}

	// Everything back as it was. It may be installed again: after a net game,
	// or in it by Brighter Pawns or bloom.
	void Uninstall()
	{
#ifdef _WIN32
		for ( INT i = 0; i < Sites.Num(); i++ )
			Poke(Sites(i), Was(i));
		Sites.Empty();
		Was.Empty();
		// (the jumps are left: a call still on its way through must land)
#else
		MeshSlot.Back();
		SpriteSlot.Back();
#endif
		if ( GMMActorHookOk )
			Tried = 0;
		if ( SpritesOk )
			TriedSprites = 0;
		GMMActorHookOk = SpritesOk = 0;
	}
}

UBOOL MMActorHookInstall()
{
	return MMActorHook::Install();
}

UBOOL MMSpriteHookInstall()
{
	return MMActorHook::InstallSprites();
}

void MMActorHookUninstall()
{
	MMActorHook::Uninstall();
}

/*-----------------------------------------------------------------------------
	Brighter pawns.

	PawnBrightness scales the light of every pawn's mesh - players, bots,
	monsters - and of what a pawn carries (its weapon, first person and
	third). The rest of the level, decorations included, stays as the
	mapper lit it.
	Translucent and modulated meshes (effects, shields) are left alone. The
	engine's vertices are not changed: lit copies are drawn (a mesh can be
	drawn from the same vertices more than once a frame). It needs the
	actor being drawn (the hook above).
-----------------------------------------------------------------------------*/

// How much brighter the mesh being drawn is lit; false if it is not.
static UBOOL MMPawnLightFor(DWORD PolyFlags, FLOAT Brightness, FLOAT& Scale)
{
	if ( Brightness <= 1.001f || (PolyFlags & (PF_Translucent | PF_Modulated)) )
		return 0;
	// the actors are told apart from the first mesh on
	if ( !GMMActorHookOk )
	{
		MMActorHookInstall();
		return 0;
	}
	// (unlit ones too: players a mod draws unlit are still players)
	AActor* A = GMMDrawActor;
	if ( !A )
		return 0;
	const UBOOL Pawn = A->IsA(APawn::StaticClass());
	const UBOOL Held = !Pawn && A->IsA(AInventory::StaticClass()) && A->Owner && A->Owner->IsA(APawn::StaticClass());
	if ( !Pawn && !Held )
		return 0;
	Scale = Clamp(Brightness, 1.0f, 3.0f);
	return 1;
}

static void MMLight(FPlane& L, FLOAT Scale)
{
	L.X *= Scale;
	L.Y *= Scale;
	L.Z *= Scale;
}

FTransTexture* MMPawnLightTris(FTransTexture* Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness)
{
	static TArray<FTransTexture> Lit;
	FLOAT Scale;
	if ( NumPts <= 0 || !MMPawnLightFor(PolyFlags, Brightness, Scale) )
		return Pts;
	if ( Lit.Num() < NumPts )
		Lit.SetSize(NumPts);
	for ( INT i = 0; i < NumPts; i++ )
	{
		Lit(i) = Pts[i];
		MMLight(Lit(i).Light, Scale);
	}
	return &Lit(0);
}

FTransTexture** MMPawnLightPoly(FTransTexture** Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness)
{
	static FTransTexture Lit[64];
	static FTransTexture* LitPts[64];
	FLOAT Scale;
	if ( NumPts <= 0 || NumPts > 64 || !MMPawnLightFor(PolyFlags, Brightness, Scale) )
		return Pts;
	for ( INT i = 0; i < NumPts; i++ )
	{
		Lit[i] = *Pts[i];
		MMLight(Lit[i].Light, Scale);
		LitPts[i] = &Lit[i];
	}
	return LitPts;
}

// MOVIEDETAIL [0|1|2]: meshes at full detail while an effect is at work
// (UTMovieMaker), whatever MeshDetail says; counts only while a demo
// plays. Without a number: what is on.
UBOOL MMDetailExec(const TCHAR* Cmd, FOutputDevice& Ar, INT MeshDetail)
{
	if ( !ParseCommand(&Cmd, TEXT("MOVIEDETAIL")) )
		return 0;
	while ( *Cmd == ' ' )
		Cmd++;
	if ( *Cmd >= '0' && *Cmd <= '9' )
		GMMDetailForce = Clamp(appAtoi(Cmd), 0, 2);
	Ar.Logf(TEXT("%ls: mesh detail %i (asked %i, set %i), %i mesh triangles in the last frame"), MM_LOG, GMMDetail, GMMDetailForce, MeshDetail, GMMMeshTrisLast);
	return 1;
}
