/*=============================================================================
	MM_View.cpp: the view the game draws, changed on its way into URender.

	Three of URender's functions are called through its table of functions, and
	there one of ours can stand in front of each:

	DrawWorld draws the level. While the camera is outside of it, in the void,
	  the game leaves out every sheet that parts two zones - the surface of slime
	  or water. It is outside of every zone there and does not go through any, and
	  such a sheet is only ever drawn as the way through. For the length of the
	  call the sheets are plain ones, and so they are drawn as any other
	  see-through surface is, by the game itself.

	CreateMasterFrame sets the camera of a frame up. With a screen shake
	  (MM_Shake.cpp) it is handed another place and another rotation. Nothing in the
	  level is moved, and there is nothing to put back.

	DrawActor draws the weapon in hand, over the level. It gets the camera as it is
	  without the shake, so the weapon stays where it is held. The gun BersWeapons
	  puts into the level goes along with the camera while the level is drawn.

	In a demo and in a level of one's own. In a net game the functions are the
	game's own (MMViewFrame), and nothing here runs.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "Render.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace MMView
{
	typedef FSceneNode* (*FCreateFrame)(URenderBase* This, UViewport* Viewport, FVector Location, FRotator Rotation, FScreenBounds* Bounds);
	typedef void (*FDrawWorld)(URenderBase* This, FSceneNode* Frame);
	typedef void (*FDrawActor)(URenderBase* This, FSceneNode* Frame, AActor* Actor);
	enum { WORLD, CREATE, ACTOR, FUNCTIONS };
	static void*  Real[FUNCTIONS] = {};
	static void** Slot[FUNCTIONS] = {};
	static UBOOL  Failed[FUNCTIONS] = {};

	static UBOOL       Fresh = 0;         // the next frame that is set up is the picture's
	static FSceneNode* Main = nullptr;    // it, if it is shaken
	static FVector     CleanLoc, ShakenLoc;
	static FRotator    CleanRot, ShakenRot;

	static FSceneNode* HookCreate(URenderBase* This, UViewport* V, FVector Location, FRotator Rotation, FScreenBounds* Bounds)
	{
		const UBOOL Mine = Fresh && V && V->Actor && V->Actor->XLevel;
		Fresh = 0;
		if ( !Mine )
			return ((FCreateFrame)Real[CREATE])(This, V, Location, Rotation, Bounds);
		Main = nullptr;
		CleanLoc = ShakenLoc = Location;
		CleanRot = ShakenRot = Rotation;
		const UBOOL Is = MMShakeView(V, ShakenLoc, ShakenRot);
		FSceneNode* F = ((FCreateFrame)Real[CREATE])(This, V, ShakenLoc, ShakenRot, Bounds);
		if ( Is )
			Main = F;
		return F;
	}

	// BersWeapons' gun is an actor in front of the camera: it goes where the camera
	// goes, for as long as the level is drawn.
	struct FGone { AActor* A; FVector Location, PrePivot; FRotator Rotation; };
	static void AxesOf(const FRotator& R, FVector& X, FVector& Y, FVector& Z)
	{
		const FCoords C = GMath.UnitCoords / R;
		X = C.XAxis;
		Y = C.YAxis;
		Z = C.ZAxis;
	}
	static void Along(ULevel* L, TArray<FGone>& Gone)
	{
		FVector X0, Y0, Z0, X1, Y1, Z1;
		AxesOf(CleanRot, X0, Y0, Z0);
		AxesOf(ShakenRot, X1, Y1, Z1);
		auto With = [&](const FVector& D) { return X1 * (D | X0) + Y1 * (D | Y0) + Z1 * (D | Z0); };
		for ( INT i = 0; i < L->Actors.Num(); i++ )
		{
			AActor* A = L->Actors(i);
			if ( !A || A->bDeleteMe || A->bHidden || A->DrawType != DT_Mesh || (A->Location - CleanLoc).SizeSquared() > 100.0f * 100.0f
				|| !A->GetClass()->GetOuter() || appStricmp(A->GetClass()->GetOuter()->GetName(), TEXT("BersWeapons")) )
				continue;
			FGone& G = Gone(Gone.AddZeroed());
			G.A = A;
			G.Location = A->Location;
			G.PrePivot = A->PrePivot;
			G.Rotation = A->Rotation;
			FVector X, Y, Z;
			AxesOf(A->Rotation, X, Y, Z);
			A->Location = ShakenLoc + With(A->Location - CleanLoc);
			A->PrePivot = With(A->PrePivot);
			A->Rotation = FCoords(FVector(0, 0, 0), With(X), With(Y), With(Z)).OrthoRotation();
		}
	}

	// The sheets that part two zones and can be seen: not the way into a warp zone, which
	// is no surface.
	static void Sheets(UModel* M, TArray<INT>& Found)
	{
		for ( INT i = 0; M && i < M->Nodes.Num(); i++ )
		{
			const FBspNode& N = M->Nodes(i);
			const DWORD Flags = M->Surfs(N.iSurf).PolyFlags;
			if ( !(Flags & PF_Portal) || (Flags & PF_Invisible) || Found.FindItemIndex(N.iSurf) != INDEX_NONE )
				continue;
			UBOOL Warp = 0;
			for ( INT k = 0; k < 2; k++ )
				Warp = Warp || (M->Zones[N.iZone[k]].ZoneActor && M->Zones[N.iZone[k]].ZoneActor->IsA(AWarpZoneInfo::StaticClass()));
			if ( !Warp )
				Found.AddItem(N.iSurf);
		}
	}

	static void HookWorld(URenderBase* This, FSceneNode* Frame)
	{
		TArray<FGone> Gone;
		TArray<INT> Open;
		UModel* M = Frame && Frame->Level && !Frame->Parent ? Frame->Level->Model : nullptr;
		if ( M && Frame->ZoneNumber == 0 )
			Sheets(M, Open);
		if ( Main && Frame == Main )
			Along(Frame->Level, Gone);
		for ( INT i = 0; i < Open.Num(); i++ )
			M->Surfs(Open(i)).PolyFlags &= ~PF_Portal;
		((FDrawWorld)Real[WORLD])(This, Frame);
		for ( INT i = 0; i < Open.Num(); i++ )
			M->Surfs(Open(i)).PolyFlags |= PF_Portal;
		for ( INT i = 0; i < Gone.Num(); i++ )
		{
			Gone(i).A->Location = Gone(i).Location;
			Gone(i).A->PrePivot = Gone(i).PrePivot;
			Gone(i).A->Rotation = Gone(i).Rotation;
		}
	}

	// The weapon in hand, and what else is held right before the eye. (The game draws
	// it within DrawWorld, once the level is done; the level's own actors do not come
	// this way.)
	static void HookActor(URenderBase* This, FSceneNode* Frame, AActor* Actor)
	{
		const UBOOL Held = Main && Frame == Main && Actor
			&& (Actor->IsA(AInventory::StaticClass()) || (Actor->Location - CleanLoc).SizeSquared() < 40.0f * 40.0f);
		if ( Held )
			Frame->ComputeRenderCoords(CleanLoc, CleanRot);
		((FDrawActor)Real[ACTOR])(This, Frame, Actor);
		if ( Held )
			Frame->ComputeRenderCoords(ShakenLoc, ShakenRot);
	}

	static void* Export(const char* WinName, const char* NixName)
	{
#ifdef _WIN32
		HMODULE R = GetModuleHandleW(L"Render.dll");
		return R ? (void*)GetProcAddress(R, WinName) : nullptr;
#else
		return dlsym(RTLD_DEFAULT, NixName);
#endif
	}

	static void Put(INT Which, URenderBase* Render, UBOOL bOn)
	{
		if ( !bOn || !Render )
		{
			if ( Slot[Which] )
				MMPokeSlot(Slot[Which], Real[Which]);
			Slot[Which] = nullptr;
			return;
		}
		if ( Slot[Which] || Failed[Which] )
			return;
		static const char* const Names[FUNCTIONS][2] =
		{
			{ "?DrawWorld@URender@@UEAAXPEAUFSceneNode@@@Z", "_ZN7URender9DrawWorldEP10FSceneNode" },
			{ "?CreateMasterFrame@URender@@UEAAPEAUFSceneNode@@PEAVUViewport@@VFVector@@VFRotator@@PEAUFScreenBounds@@@Z",
				"_ZN7URender17CreateMasterFrameEP9UViewport7FVector8FRotatorP13FScreenBounds" },
			{ "?DrawActor@URender@@UEAAXPEAUFSceneNode@@PEAVAActor@@@Z", "_ZN7URender9DrawActorEP10FSceneNodeP6AActor" },
		};
		void* const Mine[FUNCTIONS] = { (void*)&HookWorld, (void*)&HookCreate, (void*)&HookActor };
		void* Fn = Export(Names[Which][0], Names[Which][1]);
		void** At = Fn ? MMFindSlot(Render, Fn) : nullptr;
		Real[Which] = At ? *At : nullptr;
		if ( At && MMPokeSlot(At, Mine[Which]) )
			Slot[Which] = At;
		else
		{
			Failed[Which] = 1;
			debugf(TEXT("MMOpenGL: %ls"), Which == WORLD ? TEXT("URender::DrawWorld not found - zone sheets go when the camera leaves the level") : TEXT("the game's camera was not found - no screen shake"));
		}
	}
}

// As a frame starts: ours in front of the game's where they are wanted, and the
// game's own again where they are not.
void MMViewFrame(UViewport* V)
{
	using namespace MMView;
	URenderBase* Render = V && V->GetOuterUClient() && V->GetOuterUClient()->Engine ? V->GetOuterUClient()->Engine->Render : nullptr;
	const UBOOL bHere = !GIsEditor && (GMMInDemo || MMAlone(V));
	Put(WORLD, Render, bHere);
	Put(CREATE, Render, bHere && MMShakeOn());
	Put(ACTOR, Render, bHere && MMShakeOn());
	Main = nullptr;
	Fresh = Slot[CREATE] != nullptr;
}

// The renderer goes.
void MMViewExit()
{
	for ( INT i = 0; i < MMView::FUNCTIONS; i++ )
		MMView::Put(i, nullptr, 0);
}
