/*=============================================================================
	MM_ActorHook.cpp: which actor the mesh being drawn belongs to.

	The render device only sees polygons and textures, but the matte, wire
	and fill layers need the actor. Every mesh goes through URender::DrawMesh
	(Render.dll), which gets the actor, so every E8 call to DrawMesh inside
	Render.dll is redirected to a thunk placed within 2 GB that records the
	actor in GMMDrawActor and calls the original. Installed on first use,
	removed when the renderer shuts down.

	The same actor lets pawns be lit brighter (PawnBrightness; see the end).

	On Linux Render.so makes those calls through its PLT, so they all go
	through one slot of its GOT: that slot is pointed at Hook (MMElfGotSlot),
	and the original is the exported function itself.
=============================================================================*/

#ifdef MMD3D11
// (also built into MMD3D11, the Direct3D 11 renderer)
#include "Precomp.h"
#include "MMShared.h"
#define MM_LOG TEXT("MMD3D11")
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")
#endif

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

namespace MMActorHook
{
	// URender::DrawMesh(Frame, Owner, LightSink, SpanBuffer, Zone, Coords, LeafLights, Volumetrics, PolyFlags)
	typedef void (*FDrawMesh)(void* This, void* Frame, AActor* Owner, void* LightSink, void* Span, void* Zone,
		const void* Coords, void* LeafLights, void* Volumetrics, DWORD PolyFlags);

	static FDrawMesh Real = nullptr;
	static TArray<BYTE*> Sites;        // the calls pointed at us
	static TArray<INT>   Was;          // and where they went before
	static BYTE* Thunk = nullptr;
	static UBOOL Tried = 0;
#ifndef _WIN32
	static void** GotSlot = nullptr;   // Render.so's slot for DrawMesh, pointed at Hook
	static void*  GotWas = nullptr;    // what it held
	static const char* DrawMeshName = "_ZN7URender8DrawMeshEP10FSceneNodeP6AActorS3_P11FSpanBufferP9AZoneInfoRK7FCoordsP13FVolActorLinkP10FActorLinkj";
#endif

	static void Hook(void* This, void* Frame, AActor* Owner, void* LightSink, void* Span, void* Zone,
		const void* Coords, void* LeafLights, void* Volumetrics, DWORD PolyFlags)
	{
		AActor* Before = GMMDrawActor;
		GMMDrawActor = Owner;
		Real(This, Frame, Owner, LightSink, Span, Zone, Coords, LeafLights, Volumetrics, PolyFlags);
		GMMDrawActor = Before;
	}

	static UBOOL Poke(BYTE* At, INT Value)
	{
#ifdef _WIN32
		DWORD Old;
		if ( !VirtualProtect(At, 4, PAGE_EXECUTE_READWRITE, &Old) )
			return 0;
		*(INT*)At = Value;
		VirtualProtect(At, 4, Old, &Old);
		FlushInstructionCache(GetCurrentProcess(), At, 4);
		return 1;
#else
		return 0;
#endif
	}

	UBOOL Install()
	{
		if ( Real && Sites.Num() )
			return 1;
		// in the game (demos, offline, online), not in the editor
		if ( GIsEditor )
			return 0;
		if ( Tried )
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
		// the jump, as near Render.dll as can be had
		BYTE* Base = (BYTE*)R;
		for ( INT Step = 1; Step < 30000 && !Thunk; Step++ )
		{
			BYTE* Try = Base - (SIZE_T)Step * 0x10000;
			if ( Try < (BYTE*)0x10000 )
				break;
			Thunk = (BYTE*)VirtualAlloc(Try, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
		}
		if ( !Thunk )
		{
			debugf(TEXT("%ls: no room near Render.dll - Alpha Matte cannot tell the actors apart"), MM_LOG);
			return 0;
		}
		Thunk[0] = 0x48; Thunk[1] = 0xB8;                       // mov rax, Hook
		*(void**)(Thunk + 2) = (void*)&Hook;
		Thunk[10] = 0xFF; Thunk[11] = 0xE0;                     // jmp rax
		FlushInstructionCache(GetCurrentProcess(), Thunk, 12);

		// Render.dll's code: its executable sections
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
				if ( P + 5 + Rel != (BYTE*)Real )
					continue;
				const SIZE_T Dist = (SIZE_T)(Thunk - (P + 5));
				const INT64 D = (INT64)(Thunk - (P + 5));
				if ( D < INT_MIN || D > INT_MAX )
					continue;
				if ( Poke(P + 1, (INT)D) )
				{
					Sites.AddItem(P + 1);
					Was.AddItem(Rel);
				}
				(void)Dist;
			}
		}
		debugf(TEXT("%ls: the actors are told apart (%i calls of DrawMesh in Render.dll) - for Alpha Matte, wireframe and Brighter Pawns"), MM_LOG, Sites.Num());
		GMMActorHookOk = Sites.Num() > 0;
		return GMMActorHookOk;
#else
		Real = (FDrawMesh)dlsym(RTLD_DEFAULT, DrawMeshName);
		GotSlot = MMElfGotSlot("Render.so", DrawMeshName);
		if ( !Real || !GotSlot )
		{
			debugf(TEXT("%ls: URender::DrawMesh not found in Render.so - Alpha Matte cannot tell the actors apart"), MM_LOG);
			Real = nullptr;
			GotSlot = nullptr;
			return 0;
		}
		GotWas = *GotSlot;
		void* To = (void*)&Hook;
		if ( !MMElfWrite(GotSlot, &To, sizeof(To)) )
		{
			debugf(TEXT("%ls: Render.so's call of DrawMesh could not be changed - Alpha Matte cannot tell the actors apart"), MM_LOG);
			GotSlot = nullptr;
			return 0;
		}
		Sites.AddItem((BYTE*)GotSlot);
		Was.AddItem(0);
		debugf(TEXT("%ls: the actors are told apart (Render.so's calls of DrawMesh) - for Alpha Matte, wireframe and Brighter Pawns"), MM_LOG);
		GMMActorHookOk = 1;
		return 1;
#endif
	}

	void Uninstall()
	{
#ifdef _WIN32
		for ( INT i = 0; i < Sites.Num(); i++ )
			Poke(Sites(i), Was(i));
#else
		if ( GotSlot )
			MMElfWrite(GotSlot, &GotWas, sizeof(GotWas));
		GotSlot = nullptr;
#endif
		// (may be installed again, for the next demo)
		if ( Sites.Num() )
			Tried = 0;
		Sites.Empty();
		Was.Empty();
		GMMActorHookOk = 0;
		// (the jump is left: a call still on its way through it must land)
	}
}

UBOOL MMActorHookInstall()
{
	return MMActorHook::Install();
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
