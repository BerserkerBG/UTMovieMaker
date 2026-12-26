/*=============================================================================
	MM_Look.cpp: names, for the settings of custom shaders that want a mesh, a
	texture or a player of the game's named (MM_Shaders.cpp).

	MOVIESHADER MIDDLE says what is in the middle of the picture. For a while
	after it has been asked (ASKED pictures) each polygon of the world and of the
	weapon that is handed to the renderer is looked at: whether the
	middle of the view goes through it. The nearest one counts. When nobody asks,
	none of it runs.

	MOVIESHADER WORN has all the textures of whoever is watched: a player with his
	weapon and what he carries, a rocket, anything the view goes with.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

INT GMMLook = 0;      // pictures it is still looked for

namespace MMLook
{
	enum { ASKED = 120 };

	struct FSeen
	{
		UObject* Mesh;
		TCHAR    Player[64];         // whose it is
		FLOAT    Dist;
		void Clear()
		{
			Mesh = nullptr;
			Player[0] = 0;
			Dist = 1.0e20f;
		}
	};
	static FSeen Seen[2];            // the last picture's, and the one being drawn
	static INT   Cur = 0;

	// As much of a player's name as can be typed for him: the longest part without what
	// keeps settings and names apart.
	static FString Typed(const FString& Name)
	{
		FString Best, One;
		for ( INT i = 0; i <= Name.Len(); i++ )
		{
			const TCHAR C = i < Name.Len() ? (*Name)[i] : 0;
			if ( C && C != ',' && C != ';' && C != '|' && C != '"' )
			{
				const TCHAR Next[2] = { C, 0 };
				One += Next;
				continue;
			}
			if ( One.Len() > Best.Len() )
				Best = One;
			One.Empty();
		}
		return Best;
	}

	static void Take(FLOAT Dist)
	{
		FSeen& S = Seen[Cur];
		if ( Dist >= S.Dist )
			return;
		S.Dist = Dist;
		S.Mesh = GMMDrawActor ? GMMDrawActor->Mesh : nullptr;
		const APlayerReplicationInfo* Who = GMMDrawActor ? MMPlayerOf(GMMDrawActor) : nullptr;
		appStrncpy(S.Player, Who ? *Typed(Who->PlayerName) : TEXT(""), ARRAY_COUNT(S.Player));
	}

	// How far away the polygon is where the middle of the view goes through it, or
	// a negative number: it does not. At gives a corner, as the view has it.
	template<class T> static FLOAT Middle(T At, INT Num)
	{
		INT Left = 0, Right = 0;
		for ( INT i = 0; i < Num; i++ )
		{
			const FVector A = At(i), B = At(i + 1 < Num ? i + 1 : 0);
			if ( A.Z < 1.0f )
				return -1.0f;
			const FLOAT S = A.X * B.Y - A.Y * B.X;
			Left += S > 0.0f;
			Right += S < 0.0f;
		}
		if ( Left && Right )
			return -1.0f;
		const FVector N = (At(1) - At(0)) ^ (At(2) - At(0));
		return Abs(N.Z) < 0.0001f ? -1.0f : (N | At(0)) / N.Z;
	}
}

// As a frame starts: the one before is the picture there is.
void MMLookFrame()
{
	using namespace MMLook;
	if ( !GMMLook )
		return;
	GMMLook--;
	Cur ^= 1;
	Seen[Cur].Clear();
}

void MMLookDrop()
{
	GMMLook = 0;
	MMLook::Seen[0].Clear();
	MMLook::Seen[1].Clear();
}

// A polygon is drawn: of the level's, or of a mesh.
void MMLookFacet(const FSceneNode* Frame, const FSurfaceFacet& Facet)
{
	using namespace MMLook;
	if ( GMMWorldDone )
		return;
	for ( FSavedPoly* Poly = Facet.Polys; Poly; Poly = Poly->Next )
	{
		if ( Poly->NumPts < 3 )
			continue;
		const FLOAT D = Middle([&](INT i) { return Poly->Pts[i]->Point; }, Poly->NumPts);
		if ( D > 1.0f )
			Take(Frame->Parent ? D + 1.0e6f : D);
	}
}

void MMLookPoly(const FSceneNode* Frame, FTransTexture* const* Pts, INT Num)
{
	using namespace MMLook;
	if ( GMMWorldDone || Num < 3 )
		return;
	const FLOAT D = Middle([&](INT i) { return Pts[i]->Point; }, Num);
	if ( D > 1.0f )
		Take(Frame->Parent ? D + 1.0e6f : D);
}

void MMLookTris(const FSceneNode* Frame, const FTransTexture* Pts, INT Num)
{
	using namespace MMLook;
	if ( GMMWorldDone )
		return;
	for ( INT n = 0; n + 2 < Num; n += 3 )
	{
		const FLOAT D = Middle([&](INT i) { return Pts[n + i].Point; }, 3);
		if ( D > 1.0f )
			Take(Frame->Parent ? D + 1.0e6f : D);
	}
}

// The mesh and the player in the middle, a | between them. Looked for from now on for a
// while: the first time it is asked there is nothing yet.
FString MMLookMiddle()
{
	using namespace MMLook;
	GMMLook = ASKED;
	const FSeen& S = Seen[Cur];
	return FString(S.Mesh ? S.Mesh->GetPathName() : TEXT("")) + TEXT("|") + S.Player;
}

namespace MMLook
{
	// What names a texture for //@textures: it alone, or, if it runs on through others,
	// what they all begin with.
	static FString Called(const UTexture* T)
	{
		const FString Name = T->GetPathName(), First = T->GetName();
		INT Same = First.Len();
		const UTexture* N = T->AnimNext;
		for ( INT i = 0; N && N != T && i < 200; i++, N = N->AnimNext )
		{
			if ( N->GetOuter() != T->GetOuter() )
				return Name;
			const TCHAR* C = N->GetName();
			INT k = 0;
			while ( k < Same && C[k] && appToUpper(C[k]) == appToUpper((*First)[k]) )
				k++;
			Same = k;
		}
		return Same < 3 || Same == First.Len() ? Name : Name.Left(Name.Len() - First.Len() + Same) + TEXT("*");
	}

	// A list of textures: a line for each, what names it, the texture itself and where it
	// is, a tab between them. One that is in it already is left out.
	struct FList
	{
		TArray<FString> Names;
		FString All;
		void Add(const UTexture* T, const FString& Where)
		{
			if ( !T || T->GetOuter() == UObject::GetTransientPackage() )
				return;
			const FString Name = Called(T);
			if ( Names.FindItemIndex(Name) != INDEX_NONE )
				return;
			Names.AddItem(Name);
			All += FString::Printf(TEXT("%ls\t%ls\t%ls\n"), *Name, T->GetPathName(), *Where);
		}
		// Those of a mesh, as A would have it.
		void Mesh(UMesh* M, AActor* A, const FString& As)
		{
			if ( A->bParticles || A->bMeshEnviroMap )
			{
				Add(A->Texture, As);
				return;
			}
			const DWORD Bits = MMMeshUses(M);
			for ( INT i = 0; i < 32; i++ )
				if ( Bits & (1u << i) )
					Add(M->GetTexture(i, A), FString::Printf(TEXT("%ls%ls[%i]"), *As, As.Len() ? TEXT(" ") : TEXT(""), i));
		}
		void Actor(AActor* A, const FString& As)
		{
			if ( A->DrawType == DT_Mesh && A->Mesh )
			{
				FMMMeshPut Put(A);
				Mesh(A->Mesh, A, As);
			}
			else if ( A->DrawType != DT_Mesh && A->DrawType != DT_None && A->DrawType != DT_Brush )
				Add(A->Texture, As);
		}
	};

	// All of A: itself, the weapon in its hand and what goes with it.
	static void Whole(FList& L, AActor* A)
	{
		L.Actor(A, TEXT(""));
		AWeapon* W = A->IsA(APawn::StaticClass()) ? ((APawn*)A)->Weapon : nullptr;
		if ( W )
		{
			if ( W->ThirdPersonMesh )
				L.Mesh(W->ThirdPersonMesh, W, TEXT("Weapon"));
			if ( W->PlayerViewMesh )
				L.Mesh(W->PlayerViewMesh, W, TEXT("Weapon"));
			L.Add(W->MuzzleFlashTexture, TEXT("Muzzle flash"));
			L.Add(W->MFTexture, TEXT("Muzzle flash"));
		}
		ULevel* const Level = A->XLevel;
		for ( INT n = 0; Level && n < Level->Actors.Num(); n++ )
		{
			AActor* X = Level->Actors(n);
			if ( X && X != A && X != W && !X->bDeleteMe && !X->bHidden && (X->Owner == A || X->Base == A) && !X->IsA(APawn::StaticClass()) )
				L.Actor(X, X->GetClass()->GetName());
		}
	}

	// Its name: the player's, or what it is.
	static FString NameOf(const AActor* A)
	{
		const APlayerReplicationInfo* Who = A->IsA(APawn::StaticClass()) ? ((APawn*)A)->PlayerReplicationInfo : nullptr;
		FString Name = Who && Who->PlayerName.Len() ? FString(Who->PlayerName) : FString(A->GetClass()->GetName());
		FString Out;
		for ( INT i = 0; i < Name.Len(); i++ )
		{
			const TCHAR C[2] = { (*Name)[i] < 32 ? (TCHAR)' ' : (*Name)[i], 0 };
			Out += C;
		}
		return Out;
	}
}

// Whoever the view goes with: the one watched in a demo, oneself in a game of one's own.
// Null: a free camera.
AActor* MMWatched(UViewport* V)
{
	APlayerPawn* const P = V && V->Actor ? V->Actor : nullptr;
	AActor* Of = P ? P->ViewTarget : nullptr;
	// (a camera of a mod's that follows somebody says so: BersCam's)
	if ( Of && Of != P && Of->bIsPawn && Of->DrawType == DT_None && Of->Instigator && !Of->Instigator->bDeleteMe )
		Of = Of->Instigator;
	if ( Of && Of != P && !Of->bDeleteMe && !Of->IsA(ACamera::StaticClass()) )
		return Of;
	return P && !GMMInDemo && (!Of || Of == P) && P->Mesh && P->PlayerReplicationInfo && !P->PlayerReplicationInfo->bIsSpectator ? P : nullptr;
}

// The textures of whoever is watched: a line with his name, then one for each (FList).
FString MMLookWorn(UViewport* V)
{
	using namespace MMLook;
	AActor* const A = MMWatched(V);
	if ( !A )
		return FString();
	FList L;
	Whole(L, A);
	return NameOf(A) + TEXT("\n") + L.All;
}

// Is Who one of those named? Names has names or parts of them, a comma between two,
// and large and small letters are the same. A part that is all of another player's
// name goes for him alone.
UBOOL MMPlayerNamed(ULevel* L, const FString& Names, const APlayerReplicationInfo* By)
{
	const FString Who = FString(By->PlayerName).Caps();
	FString Rest = Names.Caps();
	while ( Rest.Len() )
	{
		const INT Cut = Rest.InStr(TEXT(","));
		FString One = Cut >= 0 ? Rest.Left(Cut) : Rest;
		Rest = Cut >= 0 ? Rest.Mid(Cut + 1) : FString();
		while ( One.Len() && (*One)[0] == ' ' )
			One = One.Mid(1);
		while ( One.Len() && (*One)[One.Len() - 1] == ' ' )
			One = One.Left(One.Len() - 1);
		if ( !One.Len() || Who.InStr(One) < 0 )
			continue;
		UBOOL Other = 0;
		for ( INT n = 0; n < L->Actors.Num() && Who != One && !Other; n++ )
			Other = L->Actors(n) && L->Actors(n)->IsA(APlayerReplicationInfo::StaticClass())
				&& FString(((APlayerReplicationInfo*)L->Actors(n))->PlayerName).Caps() == One;
		if ( !Other )
			return 1;
	}
	return 0;
}
