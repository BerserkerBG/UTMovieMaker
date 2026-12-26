/*=============================================================================
	MM_Meshes.cpp: a mesh of the game's shown as another one, for custom shaders
	(MM_Shaders.cpp; //@mesh and //@meshes in a file).

	Every mesh is drawn by URender::DrawMesh, with the actor it belongs to
	(MM_ActorHook.cpp). For the length of that call the actor has the other mesh,
	and then it is as it was again. The game itself knows nothing of it: what is
	hit, where a shot comes from and what a demo holds stay the same. Whether an
	actor is in sight is asked of its mesh as well (UMesh::GetRenderBoundingBox),
	so there the other one answers.

	Both can be named by the mesh or by a class of the game's: an actor's class
	has the mesh its actors are born with, a weapon's three (in the hand of the
	one who looks through its owner's eyes, in another's, and lying there).
	Shown as a class, an actor is as large as those of that class are, stands on the
	same ground, holds a gun where that gun is held, and a player wears the skin
	that class has, in the colour of his team (FSwap::Dress). A player's mesh stands
	for the class that has it. Any other mesh alone has no size of its own: it is made
	as large as the one it replaces, and put where that was.

	Or a player is named, and whatever has his mesh is shown with the other one
	(PlayerOf): himself, his body when he is dead, an effect that lies over him,
	an echo of him.

	ITS TEXTURES. A mesh has numbered slots for them, and an actor can fill each with
	one of its own: MultiSkins[n] first, then the mesh's own - for slot 0 the
	actor's Skin before that (UMesh::GetTexture). Any of them can be given another
	texture or a picture (FSwap::Stand; MM_Swaps.cpp draws those). With no other mesh
	named it is the textures alone that change.

	BersWeapons comes first. The gun it draws in the hand is left alone, and so is
	a weapon whose mesh it has changed.

	Only where custom shaders are allowed: this is told what to change by
	MM_Shaders.cpp, which asks first and lets go of all of it with the level.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Thing.h"

INT GMMMeshSwaps = 0;       // how many there are: with none, nothing here is asked

namespace MMMeshes
{
	enum { SKINS = 4, TEAMS = 4, SLOTS = 8 };
	struct FSwap
	{
		FString What, As;
		UBOOL   Player;             // What is the name of one, or of several
		TArray<APlayerReplicationInfo*> Players;   // who that is (only ever compared)
		UTexture* Stand[SLOTS];     // what its texture slots are given, or null: what they have
		UBOOL   Dressed() const
		{
			for ( INT i = 0; i < SLOTS; i++ )
				if ( Stand[i] )
					return 1;
			return 0;
		}
		FMMThing From, To;          // a mesh, or a class; no To: the mesh stays
		FMMThing Dress[TEAMS + 1][SKINS];   // what a player of To wears: in no team, and in each
		FMMThing Whole;             // or the one skin he has
		INT     Wait;               // pictures until From is looked for again
		UBOOL   Tried;              // To has been
		FString Say;
		UBOOL   Ready() const { return To.O || !As.Len(); }
	};
	static TArray<FSwap> Swaps;
	static TArray<FSwap> Asked;     // those only their slots have been asked of (MMMeshSlots)
	static UBOOL Any = 0;           // one of them is for players
	// Whose body each one is.
	struct FBody { FMMThing Is, Who; };
	static TArray<FBody> Bodies;
	static UBOOL In = 0;            // an actor has another mesh now

	static UBOOL OfPackage(const UObject* O, const TCHAR* Name)
	{
		while ( O && O->GetOuter() )
			O = O->GetOuter();
		return O && !appStricmp(O->GetName(), Name);
	}

	static UBOOL HasMesh(UClass* C)
	{
		const AActor* A = C->GetDefaultActor();
		return A->Mesh || (A->IsA(AInventory::StaticClass()) && ((AInventory*)A)->PickupViewMesh);
	}

	static UClass* ClassOf(const TCHAR* Name)
	{
		return (UClass*)UObject::StaticLoadObject(UClass::StaticClass(), nullptr, Name, nullptr, LOAD_NoWarn | LOAD_Quiet, nullptr);
	}

	// A class of players, of those the game lists for its player menu: the one that has
	// mesh M, or without one the one that is called so, by its name or as it is there.
	static UObject* PlayerClass(UMesh* M, const FString& Called)
	{
		static const TCHAR* const Lists[] = { TEXT("Botpack.TournamentPlayer"), TEXT("UnrealShare.UnrealiPlayer") };
		for ( INT n = 0; n < ARRAY_COUNT(Lists); n++ )
		{
			UClass* const List = ClassOf(Lists[n]);
			TArray<FRegistryObjectInfo> All;
			if ( List )
				UObject::GetRegistryObjects(All, UClass::StaticClass(), List, 0);
			for ( INT i = 0; i < All.Num(); i++ )
			{
				const FString Name = All(i).Object;
				const INT Dot = Name.InStr(TEXT("."));
				if ( Dot <= 0 || (M ? !OfPackage(M, *Name.Left(Dot)) : appStricmp(*Name.Mid(Dot + 1), *Called) && appStricmp(*All(i).Description, *Called)) )
					continue;
				UClass* const C = ClassOf(*Name);
				if ( C && C->IsChildOf(APlayerPawn::StaticClass()) && (M ? C->GetDefaultActor()->Mesh == M : HasMesh(C)) )
					return C;
			}
		}
		return nullptr;
	}

	// A mesh or a class of actors, by its name. Of two of the same name, what is
	// replaced is the mesh, whoever has it, and what is shown the class, which has the
	// mesh's looks as well. bShown: that, and from its package if it is not in memory;
	// of a mesh of the game's players it is the class that has it.
	static UObject* Named(const FString& Name, UBOOL bShown)
	{
		const UBOOL Whole = Name.InStr(TEXT(".")) > 0, bLoad = bShown;
		UClass* const Kinds[2] = { bShown ? UClass::StaticClass() : UMesh::StaticClass(), bShown ? UMesh::StaticClass() : UClass::StaticClass() };
		for ( INT n = 0; n < (bLoad && Whole ? 4 : 2); n++ )
		{
			UObject* O = n < 2 ? UObject::StaticFindObject(Kinds[n & 1], Whole ? nullptr : ANY_PACKAGE, *Name)
				: UObject::StaticLoadObject(Kinds[n & 1], nullptr, *Name, nullptr, LOAD_NoWarn | LOAD_Quiet, nullptr);
			if ( !O || (O->IsA(UClass::StaticClass()) && (!((UClass*)O)->IsChildOf(AActor::StaticClass()) || (bShown && !HasMesh((UClass*)O)))) )
				continue;
			UObject* const Class = bShown && O->IsA(UMesh::StaticClass()) ? PlayerClass((UMesh*)O, Name) : nullptr;
			return Class ? Class : O;
		}
		return bShown && !Whole ? PlayerClass(nullptr, Name) : nullptr;
	}

	// The pose a mesh is in when nothing goes on, or none: it has no name for it.
	static FName RestOf(UMesh* M)
	{
		static const TCHAR* const Poses[] = { TEXT("Still"), TEXT("Idle"), TEXT("Breath1"), TEXT("Pickup"), TEXT("All") };
		for ( INT i = 0; i < ARRAY_COUNT(Poses); i++ )
		{
			const FName N(Poses[i], FNAME_Find);
			if ( N != NAME_None && M->GetAnimSeq(N) )
				return N;
		}
		return NAME_None;
	}

	// The animation of a mesh in place of one it does not have: the one whose name begins
	// like that for the longest, by three letters at least ("Run" for "RunLgFr"), or none.
	static FName Nearest(UMesh* M, FName Was)
	{
		struct FKept { UMesh* M; FName Name, Was, Is; };
		static FKept Kept[64];
		FKept& K = Kept[(((size_t)M >> 6) + Was.GetIndex()) & 63];
		if ( K.M == M && K.Name == M->GetFName() && K.Was == Was )
			return K.Is;
		K.M = M;
		K.Name = M->GetFName();
		K.Was = Was;
		K.Is = NAME_None;
		const TCHAR* const Old = *Was;
		INT Best = 0;
		for ( INT i = 0; i < M->AnimSeqs.Num() && Was != NAME_None; i++ )
		{
			const TCHAR* const New = *M->AnimSeqs(i).Name;
			INT n = 0;
			while ( Old[n] && appToUpper(Old[n]) == appToUpper(New[n]) )
				n++;
			const INT Fit = n < 3 ? 0 : n * 64 - (appStrlen(New) - n);
			if ( Fit > Best )
			{
				Best = Fit;
				K.Is = M->AnimSeqs(i).Name;
			}
		}
		return K.Is;
	}

	// The corners of a mesh as an actor would have it, unturned and at a DrawScale
	// of 1: of how it stands or lies there, not of all it can do.
	struct FBounds
	{
		FVector Lo, Hi;
		FVector Mid() const { return (Lo + Hi) * 0.5f; }
		FLOAT   Size() const { return (Hi - Lo).Size(); }
	};
	static FBounds BoundsOf(UMesh* M)
	{
		struct FKept { UMesh* M; FName Name; FBounds B; };
		static FKept Kept[64];
		FKept& K = Kept[((size_t)M >> 6) & 63];
		if ( K.M == M && K.Name == M->GetFName() )
			return K.B;
		const FMeshAnimSeq* Rest = M->GetAnimSeq(RestOf(M));
		INT First = Rest ? Rest->StartFrame : 0;
		M->Verts.Load();
		First *= M->FrameVerts;
		if ( First < 0 || First + M->FrameVerts > M->Verts.Num() )
			First = 0;
		const FCoords C = GMath.UnitCoords * M->RotOrigin * FScale(M->Scale, 0.f, SHEER_None);
		const FVector X(C.XAxis.X, C.YAxis.X, C.ZAxis.X), Y(C.XAxis.Y, C.YAxis.Y, C.ZAxis.Y), Z(C.XAxis.Z, C.YAxis.Z, C.ZAxis.Z);
		// (a LodMesh has the points its weapon is held by first)
		const INT Skip = M->IsA(ULodMesh::StaticClass()) ? Clamp(((ULodMesh*)M)->SpecialVerts, 0, M->FrameVerts) : 0;
		FVector Lo(1.0e9f, 1.0e9f, 1.0e9f), Hi = -Lo;
		for ( INT i = Skip; i < M->FrameVerts && First + i < M->Verts.Num(); i++ )
		{
			const FMeshVert& V = M->Verts(First + i);
			const FVector P = X * (V.X - M->Origin.X) + Y * (V.Y - M->Origin.Y) + Z * (V.Z - M->Origin.Z);
			Lo.X = Min(Lo.X, P.X); Lo.Y = Min(Lo.Y, P.Y); Lo.Z = Min(Lo.Z, P.Z);
			Hi.X = Max(Hi.X, P.X); Hi.Y = Max(Hi.Y, P.Y); Hi.Z = Max(Hi.Z, P.Z);
		}
		K.M = M;
		K.Name = M->GetFName();
		K.B.Lo = Lo.X > Hi.X ? FVector(0, 0, 0) : Lo;
		K.B.Hi = Lo.X > Hi.X ? FVector(0, 0, 0) : Hi;
		return K.B;
	}

	// What a player of the class wears: textures called as its skin is
	// ("CommandoSkins.cmdo"), with the number of the part behind it, and T_ and the
	// team's behind that; the one with the face has the face's name there. Some are all
	// of one piece, called as the skin is.
	static void Dressed(FSwap& S)
	{
		if ( !S.To.O || !S.To.O->IsA(UClass::StaticClass()) )
			return;
		UStrProperty* P = FindField<UStrProperty>((UClass*)S.To.O, TEXT("DefaultSkinName"));
		FString Skin;
		if ( P )
			Skin = *(FString*)((BYTE*)((UClass*)S.To.O)->GetDefaultActor() + P->Offset);
		const INT Dot = Skin.InStr(TEXT("."));
		if ( Dot <= 0 )
			return;
		const FString Item = Skin.Mid(Dot + 1);
		UObject* Pkg = UObject::LoadPackage(nullptr, *Skin.Left(Dot), LOAD_NoWarn | LOAD_Quiet);
		if ( !Pkg )
			return;
		for ( INT t = 0; t <= TEAMS; t++ )
			for ( INT n = 0; n < SKINS; n++ )
			{
				const FString Part = FString::Printf(TEXT("%ls%i"), *Item, n + 1);
				UTexture* Best = nullptr;
				INT Fit = 0;
				for ( TObjectIterator<UTexture> It; It; ++It )
				{
					UObject* Top = *It;
					while ( Top->GetOuter() )
						Top = Top->GetOuter();
					if ( Top != Pkg || appStrnicmp(It->GetName(), *Part, Part.Len()) )
						continue;
					const TCHAR* Rest = It->GetName() + Part.Len();
					const UBOOL Team = !appStrnicmp(Rest, TEXT("T_"), 2);
					const INT F = Team ? (t && appAtoi(Rest + 2) == t - 1 ? 3 : 0) : !*Rest ? 2 : 1;
					if ( F > Fit )
					{
						Fit = F;
						Best = *It;
					}
				}
				S.Dress[t][n].Set(Best);
			}
		for ( TObjectIterator<UTexture> It; It && !S.Dress[0][0].O && !S.Whole.O; ++It )
			if ( OfPackage(*It, Pkg->GetName()) && !appStricmp(It->GetName(), *Item) )
				S.Whole.Set(*It);
	}

	// The team whose colour an actor wears, from the names of his skins: 1 and up, or 0.
	static INT TeamOf(const AActor* A)
	{
		for ( INT i = 0; i < ARRAY_COUNT(A->MultiSkins); i++ )
		{
			const FString N = A->MultiSkins[i] ? FString(A->MultiSkins[i]->GetName()) : FString();
			const INT At = N.InStr(TEXT("T_"));
			if ( At > 0 && At + 3 == N.Len() && (*N)[At + 2] >= '0' && (*N)[At + 2] < '0' + TEAMS )
				return (*N)[At + 2] - '0' + 1;
		}
		return 0;
	}

	// What BersWeapons shows: its own gun in the hand, a mesh of its own, or
	// another one it has given a weapon.
	static UBOOL Taken(AActor* A, UMesh* M)
	{
		static const TCHAR* const Mod = TEXT("BersWeapons");
		if ( OfPackage(A->GetClass(), Mod) || OfPackage(M, Mod) )
			return 1;
		if ( !A->IsA(AWeapon::StaticClass()) )
			return 0;
		const AInventory* I = (AInventory*)A;
		const AInventory* D = (AInventory*)A->GetClass()->GetDefaultActor();
		return (M == I->PickupViewMesh && I->PickupViewMesh != D->PickupViewMesh)
			|| (M == I->ThirdPersonMesh && I->ThirdPersonMesh != D->ThirdPersonMesh);
	}

	// Which player it is that A has the mesh of, or none: he himself, his body, or what
	// lies over him or is a copy of him and says whose it is. Him: he, if he is there.
	static APlayerReplicationInfo* PlayerOf(const AActor* A, const APawn*& Him)
	{
		Him = nullptr;
		if ( A->IsA(ACarcass::StaticClass()) )
		{
			for ( INT i = 0; i < Bodies.Num(); i++ )
				if ( Bodies(i).Is.O == A )
					return (APlayerReplicationInfo*)Bodies(i).Who.O;
			return nullptr;
		}
		const AActor* const Of[3] = { A, A->Owner, A->Instigator };
		for ( INT i = 0; i < 3; i++ )
			if ( Of[i] && Of[i]->IsA(APawn::StaticClass()) && Of[i]->Mesh == A->Mesh && ((const APawn*)Of[i])->PlayerReplicationInfo )
			{
				Him = (const APawn*)Of[i];
				return Him->PlayerReplicationInfo;
			}
		return nullptr;
	}

	// Is S for A? 1, 0, or -1: it would be, but for a reason not to show A with another.
	static INT Goes(const FSwap& S, AActor* A, const APlayerReplicationInfo* Who)
	{
		UMesh* const M = A->Mesh;
		if ( !S.Ready() )
			return 0;
		if ( S.Player )
			return Who && S.Players.FindItemIndex(const_cast<APlayerReplicationInfo*>(Who)) != INDEX_NONE;
		if ( !S.From.O || (S.From.O != M && !(S.From.O->IsA(UClass::StaticClass()) && A->IsA((UClass*)S.From.O))) )
			return 0;
		// (a weapon named by its class: not the flash at its muzzle)
		if ( S.From.O != M && A->IsA(AInventory::StaticClass())
			&& (M == ((AInventory*)A)->MuzzleFlashMesh || M == ((AInventory*)A->GetClass()->GetDefaultActor())->MuzzleFlashMesh) )
			return -1;
		return Taken(A, M) ? -1 : 1;
	}

	static FSwap* SwapFor(AActor* A)
	{
		if ( !A || !A->Mesh )
			return nullptr;
		const APawn* Him;
		const APlayerReplicationInfo* const Who = Any ? PlayerOf(A, Him) : nullptr;
		for ( INT i = 0; i < Swaps.Num(); i++ )
			if ( const INT Is = Goes(Swaps(i), A, Who) )
				return Is > 0 ? &Swaps(i) : nullptr;
		return nullptr;
	}

	// The mesh S shows A with, and the actor of the class it was named by, if it was.
	static UMesh* MeshFor(const FSwap& S, const AActor* A, const AActor*& Like)
	{
		Like = nullptr;
		if ( !S.To.O )
			return A->Mesh;
		if ( !S.To.O->IsA(UClass::StaticClass()) )
			return (UMesh*)S.To.O;
		Like = ((UClass*)S.To.O)->GetDefaultActor();
		if ( Like->IsA(AInventory::StaticClass()) && A->IsA(AInventory::StaticClass()) )
		{
			const AInventory* I = (AInventory*)Like;
			const AInventory* D = (AInventory*)A->GetClass()->GetDefaultActor();
			UMesh* M = A->Mesh == D->ThirdPersonMesh ? I->ThirdPersonMesh : A->Mesh == D->PickupViewMesh ? I->PickupViewMesh : I->PlayerViewMesh;
			return M ? M : I->PickupViewMesh ? I->PickupViewMesh : I->Mesh;
		}
		return Like->Mesh;
	}

	// The axes a rotation has.
	static void AxesOf(const FRotator& R, FVector& X, FVector& Y, FVector& Z)
	{
		const FCoords C = GMath.UnitCoords / R;
		X = C.XAxis;
		Y = C.YAxis;
		Z = C.ZAxis;
	}
}

// An actor with the other mesh and the other textures, from here to the end of the
// block it is in.
FMMMeshPut::FMMMeshPut(AActor* Of) : A(nullptr)
{
	using namespace MMMeshes;
	if ( GMMMeshSwaps && !In )
		if ( const FSwap* S = SwapFor(Of) )
			Put(Of, S);
}

void FMMMeshPut::Put(AActor* Of, const void* How)
{
	using namespace MMMeshes;
	const FSwap* const S = (const FSwap*)How;
	const AActor* Like;
	UMesh* To = MeshFor(*S, Of, Like);
	if ( !To || (To == Of->Mesh && !S->Dressed()) || Of->DrawType != DT_Mesh )
		return;
	A = Of;
	In = 1;
	Mesh = A->Mesh;
	Skin = A->Skin;
	Texture = A->Texture;
	DrawScale = A->DrawScale;
	PrePivot = A->PrePivot;
	bEnviro = A->bMeshEnviroMap;
	AnimSequence = A->AnimSequence;
	AnimFrame = A->AnimFrame;
	for ( INT i = 0; i < ARRAY_COUNT(MultiSkins); i++ )
		MultiSkins[i] = A->MultiSkins[i];
	// (what shines all over in a texture of its own, on a mesh that was given to it, keeps
	// that: a shield belt over a player, a player nobody is to see)
	const AActor* Born = A->GetClass()->GetDefaultActor();
	const UBOOL bShines = A->bMeshEnviroMap && (!Born->bMeshEnviroMap || Born->Mesh != Mesh);
	if ( To != Mesh )
		Shape(To, Like, S, bShines);
	// Its slots, those that are given something. It is drawn the way what was there was.
	for ( INT i = 0; i < SLOTS && !bShines; i++ )
		if ( S->Stand[i] && i < A->Mesh->Textures.Num() )
		{
			const UTexture* Was = A->Mesh->GetTexture(i, A);
			S->Stand[i]->PolyFlags = Was ? Was->PolyFlags : 0;
			A->MultiSkins[i] = S->Stand[i];
		}
}

// The mesh itself, with what comes with it: its size, its place, its skins.
void FMMMeshPut::Shape(UMesh* To, const AActor* Like, const void* How, UBOOL bShines)
{
	using namespace MMMeshes;
	const FSwap* const S = (const FSwap*)How;
	FVector X, Y, Z, Off(0, 0, 0);
	AxesOf(A->Rotation, X, Y, Z);
	// (what has a player's mesh and is not he goes by him)
	const APawn* Him;
	PlayerOf(A, Him);
	const AActor* Who = Him ? Him : A;
	const AActor* Own = Who->GetClass()->GetDefaultActor();
	const FBounds Was = BoundsOf(Mesh), Is = BoundsOf(To);
	const UBOOL bStands = Who->IsA(APawn::StaticClass()) || A->IsA(AInventory::StaticClass()) || A->IsA(ADecoration::StaticClass());   // (a carcass is one)
	UBOOL bFit = 0;
	if ( Like && Like->IsA(AWeapon::StaticClass()) && A->IsA(AWeapon::StaticClass()) )
	{
		// a gun as another one
		const AInventory* Old = (AInventory*)Own;
		const AInventory* New = (AInventory*)Like;
		const AInventory* Cur = (AInventory*)A;
		if ( Mesh == Old->ThirdPersonMesh )
			A->DrawScale = New->ThirdPersonScale;
		else if ( Mesh == Old->PickupViewMesh )
		{
			A->DrawScale = New->PickupViewScale;
			Off.Z = New->CollisionHeight - Old->CollisionHeight;
		}
		else
		{
			// in the hand of whoever looks: where that one is held, on the side this one is on
			// (Weapon.SetHand, Inventory.CalcDrawOffset)
			const APawn* P = A->Owner && A->Owner->IsA(APawn::StaticClass()) ? (APawn*)A->Owner : nullptr;
			const FLOAT Fov = P && P->IsA(APlayerPawn::StaticClass()) ? Clamp(((APlayerPawn*)P)->FovAngle, 10.0f, 170.0f) : 90.0f;
			const FVector O = Old->PlayerViewOffset, N = New->PlayerViewOffset, C = Cur->PlayerViewOffset * 0.01f;
			const FVector To2(N.X * (Abs(O.X) > 0.01f ? C.X / O.X : 1.0f), N.Y * (Abs(O.Y) > 0.01f ? C.Y / O.Y : 1.0f), N.Z * (Abs(O.Z) > 0.01f ? C.Z / O.Z : 1.0f));
			Off = (X * (To2.X - C.X) + Y * (To2.Y - C.Y) + Z * (To2.Z - C.Z)) * (90.0f / Fov);
			A->DrawScale = New->PlayerViewScale;
		}
	}
	else if ( Like )
	{
		// (a pickup's size is one for how it lies there)
		const FLOAT Its = Like->IsA(AInventory::StaticClass()) && To == ((AInventory*)Like)->PickupViewMesh ? ((AInventory*)Like)->PickupViewScale : Like->DrawScale;
		if ( !A->bParticles )   // (there it is how large each of them is)
			A->DrawScale = Its * (Own->DrawScale > 0.0f && !A->IsA(AInventory::StaticClass()) ? DrawScale / Own->DrawScale : 1.0f);
		if ( bStands )
			Off = Like->PrePivot - Own->PrePivot + FVector(0, 0, Like->CollisionHeight - Own->CollisionHeight);
	}
	else if ( !A->bParticles && Was.Size() > 0.0f && Is.Size() > 0.0f )
	{
		A->DrawScale = DrawScale * Was.Size() / Is.Size();
		bFit = 1;
	}
	// a mesh alone: its middle where the other's was, and if that stood on the ground,
	// its lowest point as well
	FVector Old = Was.Mid(), New = Is.Mid();
	if ( bStands )
	{
		Old.Z = Was.Lo.Z;
		New.Z = Is.Lo.Z;
	}
	if ( bFit )
		Off = (X * Old.X + Y * Old.Y + Z * Old.Z) * DrawScale - (X * New.X + Y * New.Y + Z * New.Z) * A->DrawScale;
	A->PrePivot += Off;
	A->Mesh = To;
	// (an animation it does not have)
	if ( !To->GetAnimSeq(AnimSequence) )
	{
		A->AnimSequence = Nearest(To, AnimSequence);
		if ( A->AnimSequence == NAME_None )
		{
			A->AnimSequence = RestOf(To);
			A->AnimFrame = 0.0f;
		}
	}
	if ( bShines )
		return;
	const INT Team = Like && S->Dress[0][0].O ? TeamOf(A) : 0;
	A->Skin = !Like ? nullptr : Like->Skin || !S->Whole.O ? Like->Skin : (UTexture*)S->Whole.O;
	for ( INT i = 0; i < ARRAY_COUNT(MultiSkins); i++ )
	{
		A->MultiSkins[i] = Like ? Like->MultiSkins[i] : nullptr;
		if ( i < SKINS && Like && S->Dress[Team][i].O )
			A->MultiSkins[i] = (UTexture*)S->Dress[Team][i].O;
	}
	if ( Like )
	{
		A->bMeshEnviroMap = Like->bMeshEnviroMap;
		A->Texture = Like->Texture;
	}
}

FMMMeshPut::~FMMMeshPut()
{
	if ( !A )
		return;
	A->Mesh = Mesh;
	A->Skin = Skin;
	A->Texture = Texture;
	A->DrawScale = DrawScale;
	A->PrePivot = PrePivot;
	A->bMeshEnviroMap = bEnviro;
	A->AnimSequence = AnimSequence;
	A->AnimFrame = AnimFrame;
	for ( INT i = 0; i < ARRAY_COUNT(MultiSkins); i++ )
		A->MultiSkins[i] = MultiSkins[i];
	MMMeshes::In = 0;
}

/*-----------------------------------------------------------------------------
	How large an actor is on the screen.
-----------------------------------------------------------------------------*/

namespace MMMeshes
{
	// FBox UMesh::GetRenderBoundingBox(const AActor*, UBOOL): what it returns goes
	// where the caller says, by a pointer in front of the mesh's or behind it.
#ifdef _WIN32
	typedef FBox* (*FGetBox)(UMesh* This, FBox* Out, const AActor* Owner, UBOOL Exact);
	static FBox* Hook(UMesh* This, FBox* Out, const AActor* Owner, UBOOL Exact);
	#define MM_BOX(M, Out) (M), (Out)
#else
	typedef FBox* (*FGetBox)(FBox* Out, UMesh* This, const AActor* Owner, UBOOL Exact);
	static FBox* Hook(FBox* Out, UMesh* This, const AActor* Owner, UBOOL Exact);
	#define MM_BOX(M, Out) (Out), (M)
#endif
	static FGetBox Real = nullptr;
	static void**  Slot = nullptr;
	static UBOOL   Tried = 0;

#ifdef _WIN32
	static FBox* Hook(UMesh* This, FBox* Out, const AActor* Owner, UBOOL Exact)
#else
	static FBox* Hook(FBox* Out, UMesh* This, const AActor* Owner, UBOOL Exact)
#endif
	{
		if ( GMMMeshSwaps && !In && Owner && Owner->Mesh == This )
		{
			FMMMeshPut Put(const_cast<AActor*>(Owner));
			if ( Put.A )
				return Real(MM_BOX(Owner->Mesh, Out), Owner, Exact);
		}
		return Real(MM_BOX(This, Out), Owner, Exact);
	}

	// (its table of functions, from any mesh of the kind)
	static void Install(ULevel* L)
	{
		for ( INT i = 0; L && i < L->Actors.Num(); i++ )
			if ( L->Actors(i) && L->Actors(i)->Mesh && L->Actors(i)->Mesh->GetClass() == ULodMesh::StaticClass() )
			{
				Tried = 1;
				void* Fn = MMEngineExport("?GetRenderBoundingBox@UMesh@@UEAA?AVFBox@@PEBVAActor@@H@Z", "_ZN5UMesh20GetRenderBoundingBoxEPK6AActori");
				Slot = Fn ? MMFindSlot(L->Actors(i)->Mesh, Fn) : nullptr;
				if ( Slot )
				{
					Real = (FGetBox)*Slot;
					if ( !MMPokeSlot(Slot, (void*)&Hook) )
						Slot = nullptr;
				}
				if ( !Slot )
					debugf(TEXT("MMOpenGL: UMesh::GetRenderBoundingBox not found - a larger mesh in place of another may go at the edge of the picture"));
				return;
			}
	}

	static void Remove()
	{
		if ( Slot )
			MMPokeSlot(Slot, (void*)Real);
		Slot = nullptr;
		Tried = 0;
	}
}

/*-----------------------------------------------------------------------------
	What is changed.
-----------------------------------------------------------------------------*/

void MMMeshesClear()
{
	using namespace MMMeshes;
	Swaps.Empty();
	Asked.Empty();
	Bodies.Empty();
	GMMMeshSwaps = Any = 0;
	Remove();
}

// What, a mesh or a player, is shown as As from now on, or as it is if that is empty,
// and with these textures in its slots (MMSwapStand) or null; of two that go for the
// same actor the first one added counts. Its number, for MMMeshSay.
INT MMMeshAdd(const FString& What, const FString& As, UBOOL Player, UTexture* const* Stand)
{
	using namespace MMMeshes;
	FSwap& S = Swaps(Swaps.AddZeroed());
	S.What = What;
	S.As = As;
	S.Player = Player;
	for ( INT i = 0; i < SLOTS; i++ )
		S.Stand[i] = Stand ? Stand[i] : nullptr;
	Any = Any || Player;
	GMMMeshSwaps = Swaps.Num();
	return Swaps.Num() - 1;
}

// The player an actor is or belongs to, or none.
APlayerReplicationInfo* MMPlayerOf(const AActor* A)
{
	const APawn* Him;
	APlayerReplicationInfo* const Who = MMMeshes::PlayerOf(A, Him);
	const AActor* const By = A->Owner;
	return Who || !By || !By->IsA(APawn::StaticClass()) ? Who : ((const APawn*)By)->PlayerReplicationInfo;
}

// What is wrong with one of them, or nothing.
FString MMMeshSay(INT i)
{
	return i >= 0 && i < MMMeshes::Swaps.Num() ? MMMeshes::Swaps(i).Say : FString();
}

namespace MMMeshes
{
	// A part of a body that has come apart: a carcass to the game as well.
	static UBOOL IsChunk(const AActor* A)
	{
		static const FName Chunks(TEXT("CreatureChunks")), UTChunks(TEXT("UTCreatureChunks"));
		for ( const UClass* C = A->GetClass(); C; C = C->GetSuperClass() )
			if ( C->GetFName() == Chunks || C->GetFName() == UTChunks )
				return 1;
		return 0;
	}

	static UBOOL SameSkins(const AActor* A, const AActor* B)
	{
		UBOOL Any = 0;
		for ( INT i = 0; i < ARRAY_COUNT(A->MultiSkins); i++ )
		{
			if ( A->MultiSkins[i] != B->MultiSkins[i] )
				return 0;
			Any = Any || A->MultiSkins[i];
		}
		return Any;
	}

	// Whose body each one in the level is. A demo does not say. It comes to be where he
	// was, so he is the player next to it; and of one that has been lying there, he is the
	// only one with its skins, or it is nobody's.
	static void FindBodies(ULevel* L)
	{
		for ( INT i = Bodies.Num() - 1; i >= 0; i-- )
		{
			if ( Bodies(i).Who.Gone() )
				Bodies(i).Who.Set(nullptr);
			if ( Bodies(i).Is.Gone() )
				Bodies.Remove(i);
		}
		for ( INT i = 0; i < L->Actors.Num(); i++ )
		{
			AActor* A = L->Actors(i);
			if ( !A || A->bDeleteMe || !A->Mesh || !A->IsA(ACarcass::StaticClass()) )
				continue;
			INT k = 0;
			while ( k < Bodies.Num() && Bodies(k).Is.O != A )
				k++;
			if ( k < Bodies.Num() || IsChunk(A) )
				continue;
			APlayerReplicationInfo* Near = nullptr;
			APlayerReplicationInfo* Like = nullptr;
			INT Likes = 0;
			FLOAT Least = Square(80.0f);
			for ( INT n = 0; n < L->Actors.Num(); n++ )
			{
				const APawn* P = L->Actors(n) && L->Actors(n)->IsA(APawn::StaticClass()) ? (APawn*)L->Actors(n) : nullptr;
				if ( !P || P->bDeleteMe || !P->PlayerReplicationInfo )
					continue;
				const FLOAT D = (P->Location - A->Location).SizeSquared();
				if ( D < Least )
				{
					Least = D;
					Near = P->PlayerReplicationInfo;
				}
				if ( SameSkins(P, A) )
				{
					Like = P->PlayerReplicationInfo;
					Likes++;
				}
			}
			FBody& B = Bodies(Bodies.AddZeroed());
			B.Is.Set(A);
			B.Who.Set(((ACarcass*)A)->PlayerOwner ? ((ACarcass*)A)->PlayerOwner : Near ? Near : Likes == 1 ? Like : nullptr);
		}
	}
}

namespace MMMeshes
{
	// Who or what S names is looked for, if it is not known yet or has gone.
	static void Settle(FSwap& S, ULevel* L)
	{
		if ( S.From.Gone() )
			S.From.Set(nullptr);
		UBOOL bLost = S.To.Gone() || S.Whole.Gone();
		for ( INT t = 0; t <= TEAMS; t++ )
			for ( INT n = 0; n < SKINS; n++ )
				bLost = bLost || S.Dress[t][n].Gone();
		if ( bLost )
		{
			S.To.Set(nullptr);
			S.Whole.Set(nullptr);
			for ( INT t = 0; t <= TEAMS; t++ )
				for ( INT n = 0; n < SKINS; n++ )
					S.Dress[t][n].Set(nullptr);
			S.Tried = 0;
		}
		// (what is not in this level now may come later)
		if ( S.Player && --S.Wait <= 0 )
		{
			S.Wait = 10;
			S.Players.Empty();
			for ( INT n = 0; n < L->Actors.Num(); n++ )
				if ( L->Actors(n) && L->Actors(n)->IsA(APlayerReplicationInfo::StaticClass()) && MMPlayerNamed(L, S.What, (APlayerReplicationInfo*)L->Actors(n)) )
					S.Players.AddItem((APlayerReplicationInfo*)L->Actors(n));
			if ( S.Ready() )
				S.Say = S.Players.Num() ? FString() : FString::Printf(TEXT("There is no player %ls here."), *S.What);
		}
		else if ( !S.Player && !S.From.O && --S.Wait <= 0 )
		{
			S.Wait = 30;
			S.From.Set(Named(S.What, 0));
		}
		if ( S.As.Len() && !S.To.O && !S.Tried )
		{
			S.Tried = 1;
			S.To.Set(Named(S.As, 1));
			Dressed(S);
			S.Say = S.To.O ? FString() : S.As + TEXT(": no such mesh");
			debugf(TEXT("MMOpenGL: %ls shown as %ls"), *S.What, S.Say.Len() ? *S.Say : *S.As);
		}
	}
}

// As a frame starts: whoever is not known yet is looked for.
void MMMeshesFrame(ULevel* L)
{
	using namespace MMMeshes;
	if ( !GMMMeshSwaps )
		return;
	if ( !Slot && !Tried )
		Install(L);
	if ( Any )
		FindBodies(L);
	for ( INT i = 0; i < Swaps.Num(); i++ )
		Settle(Swaps(i), L);
}

// Which of its texture slots a mesh has polygons in that can be seen, a bit each.
DWORD MMMeshUses(UMesh* M)
{
	struct FKept { UMesh* M; FName Name; DWORD Bits; };
	static FKept Kept[64];
	FKept& K = Kept[((size_t)M >> 6) & 63];
	if ( K.M == M && K.Name == M->GetFName() )
		return K.Bits;
	DWORD Bits = 0;
	const INT Num = Min(M->Textures.Num(), 32);
	if ( M->IsA(ULodMesh::StaticClass()) && ((ULodMesh*)M)->Faces.Num() )
	{
		const ULodMesh* L = (ULodMesh*)M;
		for ( INT i = 0; i < L->Faces.Num(); i++ )
			if ( L->Faces(i).MaterialIndex < L->Materials.Num() )
			{
				const FMeshMaterial& F = L->Materials(L->Faces(i).MaterialIndex);
				if ( F.TextureIndex >= 0 && F.TextureIndex < Num && !(F.PolyFlags & PF_Invisible) )
					Bits |= 1u << F.TextureIndex;
			}
	}
	else
	{
		M->Tris.Load();
		for ( INT i = 0; i < M->Tris.Num(); i++ )
			if ( M->Tris(i).TextureIndex >= 0 && M->Tris(i).TextureIndex < Num && !(M->Tris(i).PolyFlags & PF_Invisible) )
				Bits |= 1u << M->Tris(i).TextureIndex;
	}
	K.M = M;
	K.Name = M->GetFName();
	K.Bits = Bits;
	return Bits;
}

// The texture slots there are when What is shown as As, and what is in each: "0=name",
// a | between them. Empty: there is no telling yet.
FString MMMeshSlots(const FString& What, const FString& As, UBOOL Player, ULevel* L)
{
	using namespace MMMeshes;
	enum { MOST = 24 };
	FSwap* S = nullptr;
	for ( INT i = 0; i < Asked.Num() && !S; i++ )
		if ( Asked(i).What == What && Asked(i).As == As && Asked(i).Player == Player )
			S = &Asked(i);
	if ( !S )
	{
		if ( Asked.Num() == MOST )
			Asked.Remove(0);
		S = &Asked(Asked.AddZeroed());
		S->What = What;
		S->As = As;
		S->Player = Player;
	}
	S->Wait = 0;
	Settle(*S, L);
	if ( !S->Ready() )
		return FString();
	if ( Player )
		FindBodies(L);
	UMesh* M = nullptr;
	FString All;
	const auto List = [&](UMesh* Of, AActor* Owner)
	{
		const DWORD Bits = MMMeshUses(Of);
		for ( INT i = 0; i < SLOTS; i++ )
			if ( Bits & (1u << i) )
			{
				const UTexture* T = Of->GetTexture(i, Owner);
				if ( !Owner && S->Dress[0][Min(i, SKINS - 1)].O && i < SKINS )
					T = (UTexture*)S->Dress[0][i].O;
				All += FString::Printf(TEXT("%ls%i=%ls"), All.Len() ? TEXT("|") : TEXT(""), i, T ? T->GetPathName() : TEXT(""));
			}
	};
	// somebody who has it now: with the colours he wears
	for ( INT n = 0; n < L->Actors.Num(); n++ )
	{
		AActor* A = L->Actors(n);
		const APawn* Him;
		if ( !A || A->bDeleteMe || !A->Mesh || A->DrawType != DT_Mesh || A->bMeshEnviroMap || Goes(*S, A, Player ? PlayerOf(A, Him) : nullptr) <= 0 )
			continue;
		FMMMeshPut P;
		P.Put(A, S);
		List(A->Mesh, A);
		return All;
	}
	// nobody has: as the class has it, or the mesh alone
	UObject* const O = S->To.O ? S->To.O : S->From.O;
	if ( !O )
		return FString();
	if ( O->IsA(UMesh::StaticClass()) )
	{
		List((UMesh*)O, nullptr);
		return All;
	}
	AActor* const D = ((UClass*)O)->GetDefaultActor();
	M = D->Mesh ? D->Mesh : D->IsA(AInventory::StaticClass()) ? ((AInventory*)D)->PickupViewMesh : nullptr;
	if ( M )
		List(M, S->Dress[0][0].O ? nullptr : D);
	return All;
}
