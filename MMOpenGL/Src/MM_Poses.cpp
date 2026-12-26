/*=============================================================================
	MM_Poses.cpp: mesh animations without their corners (MOVIEPOSES).

	A mesh animation is a row of poses, 10 to 30 for each second. Between two
	of them the game blends: every point goes in a straight line, at an even
	speed, from where one pose has it to where the next one does, and turns a
	corner there. The same from one animation to the next (a tween): straight
	from the pose it is in to the first one of the new row. At full speed
	nobody sees that. In slow motion a leg goes straight, stops, goes straight
	again, whatever the frame rate.

	The poses and the time each takes are the game's here too, nothing is made
	up between them:
	- In a row a point goes through the same poses in a curve (Catmull-Rom: its
	  direction at a pose is from the pose before to the one after), never
	  further off the straight line than a small share of the body (ASIDE). A
	  pose that is a jump away for the mesh as a whole is of another movement,
	  and has no say.
	- A tween goes straight, as in the game.
	- What is left of corners - where a tween begins and ends, where the row
	  changes - is rounded for players, their weapons and carcasses: they are
	  shown in the mean of the last twentieth of a second (SPAN), so a fortieth
	  behind.

	How: ULodMesh::GetFrame gives the points of a mesh for the picture. While a
	mesh is being drawn (GMMDrawActor) it is called as ever, so what the game
	keeps for its tweens stays its own, and what is worked out here from the
	mesh's own poses (Read) is given instead of its points. Each mesh is looked
	at first: only where the same sum with the game's straight lines comes out
	as the game has it (Checked) is it touched. The pose each actor was drawn in
	last is remembered here, as the actor would see it, for the tween that may
	come.

	Only in a demo that is played back: the command is a film command
	(MMFilmCommand), the function is taken over on the first frame of a demo
	and given back on the first one without (MMPosesFrame).

	Commands:
	  MOVIEPOSES ON | OFF
	  MOVIEPOSES STATE
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")

namespace MMPoses
{
	typedef void (*FGetFrame)(ULodMesh* This, FVector* Verts, INT Size, FCoords Coords, AActor* Owner, INT& LODRequest);

	static FGetFrame Real = nullptr;
	static void**    Slot = nullptr;
	static UBOOL     bOn = 0;
	static UBOOL     bFailed = 0;
	static INT       PicNow = 0;
	static INT       Meshes = 0, MeshesLast = 0;   // drawn from here, this picture and the last

	static const FLOAT SPAN = 0.05f;    // seconds the mean goes over
	static const FLOAT ASIDE = 0.06f;   // of the body's size, off the straight line at most
	static const INT   KEEP = 24;       // places in the mean's row, a twentieth of SPAN apart at least

	// An actor's mesh as it was drawn last, as the actor would see it: before it
	// is turned and put in its place, in the level's units.
	struct FBody
	{
		AActor*         A;
		UMesh*          Mesh;
		INT             Picture;
		DOUBLE          T;          // the level's time then
		FName           Seq;
		UBOOL           bTween;     // in a tween, from From on
		FLOAT           At;         // AnimFrame then
		FLOAT           Size;       // the body's largest side
		TArray<FVector> Was, From;
		// The row's poses around the time it is at, read once for all the pictures
		// between two of them (Row).
		TArray<FVector> Key[4];
		UMesh*          KeyMesh;
		FName           KeySeq;
		INT             KeyAt;
		FLOAT           KeyScale;
		UBOOL           bKeyLoop, bBefore, bAfter;
		// The mean: what the points add up to over the time (Sum, less Base, now),
		// and the same at a few moments before.
		TArray<FVector> Base, Sum;
		TArray<FVector> Past[KEEP];
		DOUBLE          PastT[KEEP], BaseT;
		INT             NumPast, Next;
	};
	static TArray<FBody*> Bodies;
	static ULevel*        LevelWas = nullptr;

	// The meshes looked at so far: 1 as it should be, 0 left alone.
	struct FSeen { UMesh* Mesh; INT Verts; UBOOL bRight; };
	static TArray<FSeen> Seen;

	static TArray<FVector> Pose[2], Now3, Mean3;

	static void Forget()
	{
		for ( INT i = 0; i < Bodies.Num(); i++ )
			delete Bodies(i);
		Bodies.Empty();
		Seen.Empty();
	}

	static void Room(TArray<FVector>& P, INT Count)
	{
		if ( P.Num() != Count )
		{
			P.Empty();
			P.Add(Count);
		}
	}

	// Pose Key of the row (or of the mesh, without one) as the actor would see it.
	static void Read(ULodMesh* M, const AActor* A, const FMeshAnimSeq* Seq, INT Key, TArray<FVector>& P)
	{
		const INT Count = M->FrameVerts, First = ((Seq ? Seq->StartFrame : 0) + Key) * Count;
		Room(P, Count);
		if ( First < 0 || First + Count > M->Verts.Num() )
		{
			for ( INT i = 0; i < Count; i++ )
				P(i) = FVector(0, 0, 0);
			return;
		}
		const FCoords C = GMath.UnitCoords * M->RotOrigin * FScale(M->Scale * (A->bParticles ? 1.f : A->DrawScale), 0.f, SHEER_None);
		const FVector X(C.XAxis.X, C.YAxis.X, C.ZAxis.X), Y(C.XAxis.Y, C.YAxis.Y, C.ZAxis.Y), Z(C.XAxis.Z, C.YAxis.Z, C.ZAxis.Z);
		const FMeshVert* V = &M->Verts(First);
		for ( INT i = 0; i < Count; i++, V++ )
			P(i) = X * (V->X - M->Origin.X) + Y * (V->Y - M->Origin.Y) + Z * (V->Z - M->Origin.Z);
	}

	// From there to the picture.
	struct FSpace
	{
		FVector X, Y, Z, At;
		FSpace(const AActor* A, const FCoords& Coords)
		{
			const FCoords C = Coords * A->Rotation;
			X = FVector(C.XAxis.X, C.YAxis.X, C.ZAxis.X);
			Y = FVector(C.XAxis.Y, C.YAxis.Y, C.ZAxis.Y);
			Z = FVector(C.XAxis.Z, C.YAxis.Z, C.ZAxis.Z);
			At = (A->Location + A->PrePivot).TransformPointBy(Coords);
		}
		FVector Out(const FVector& P) const { return At + X * P.X + Y * P.Y + Z * P.Z; }
	};

	static FLOAT SizeOf(const TArray<FVector>& P)
	{
		if ( !P.Num() )
			return 0.f;
		FVector Lo = P(0), Hi = P(0);
		for ( INT i = 1; i < P.Num(); i++ )
		{
			Lo.X = Min(Lo.X, P(i).X); Lo.Y = Min(Lo.Y, P(i).Y); Lo.Z = Min(Lo.Z, P(i).Z);
			Hi.X = Max(Hi.X, P(i).X); Hi.Y = Max(Hi.Y, P(i).Y); Hi.Z = Max(Hi.Z, P(i).Z);
		}
		return Max(Max(Hi.X - Lo.X, Hi.Y - Lo.Y), Hi.Z - Lo.Z);
	}

	// The mean square of how far the points of one pose are from the other's.
	static FLOAT Way(const TArray<FVector>& A, const TArray<FVector>& B)
	{
		FLOAT D = 0.f;
		const INT Count = Min(A.Num(), B.Num());
		for ( INT i = 0; i < Count; i++ )
			D += (A(i) - B(i)).SizeSquared();
		return Count ? D / Count : 0.f;
	}

	static FBody* BodyOf(AActor* A)
	{
		for ( INT i = 0; i < Bodies.Num(); i++ )
			if ( Bodies(i)->A == A )
				return Bodies(i);
		FBody* B = new FBody;
		B->A = A;
		B->Mesh = nullptr;
		B->T = 0.0;
		B->Seq = NAME_None;
		B->bTween = 0;
		B->At = B->Size = B->KeyScale = 0.f;
		B->KeyMesh = nullptr;
		B->KeySeq = NAME_None;
		B->KeyAt = 0;
		B->bKeyLoop = B->bBefore = B->bAfter = 0;
		B->NumPast = B->Next = 0;
		Bodies.AddItem(B);
		return B;
	}

	// Whether the mesh comes out as the game has it: Got are the points the game
	// gave for the row's pose Key and U of the way to the next.
	static UBOOL Checked(ULodMesh* M, AActor* A, const FMeshAnimSeq* Seq, INT Num, FLOAT At, const FVector* Got, INT Size, INT Given, const FSpace& S)
	{
		for ( INT i = 0; i < Seen.Num(); i++ )
			if ( Seen(i).Mesh == M && Seen(i).Verts == M->FrameVerts )
				return Seen(i).bRight;
		if ( At < 0.f )
			return 0;       // (not yet: a row's pose tells)
		const FLOAT In = At * Max(Num, 1);
		const INT K = appFloor(In);
		Read(M, A, Seq, Num ? K % Num : 0, Pose[0]);
		Read(M, A, Seq, Num ? (K + 1) % Num : 0, Pose[1]);
		const FLOAT U = In - K, Off = Max(SizeOf(Pose[0]) * 0.01f, 0.05f);
		UBOOL bRight = 1;
		for ( INT i = 0; i < Given && bRight; i++ )
		{
			const FVector P = S.Out(Pose[0](i) + (Pose[1](i) - Pose[0](i)) * U);
			bRight = (P - *(const FVector*)((const BYTE*)Got + i * Size)).SizeSquared() < Off * Off;
		}
		FSeen& N = Seen(Seen.AddZeroed());
		N.Mesh = M;
		N.Verts = M->FrameVerts;
		N.bRight = bRight;
		if ( !bRight )
			debugf(NAME_Init, TEXT("%ls: the animations of %ls stay as they are"), MM_LOG, M->GetName());
		return bRight;
	}

	// V, but not longer than what Most2 is the square of.
	static FVector Held(const FVector& V, FLOAT Most2)
	{
		const FLOAT Now = V.SizeSquared();
		return Now > Most2 ? V * (FLOAT)appSqrt(Most2 / Now) : V;
	}

	// A point's direction at a pose: B came before it, N comes after it. Not
	// more than twice the shorter one, so that a point at rest stays where it is
	// until it goes, and one that jumps does not swing out before.
	static FVector Slope(const FVector& B, const FVector& N)
	{
		return Held((B + N) * 0.5f, 4.f * Min(B.SizeSquared(), N.SizeSquared()));
	}

	// The row's pose at At, into P.
	static void Row(FBody* B, ULodMesh* M, AActor* A, const FMeshAnimSeq* Seq, INT Num, FLOAT At, UBOOL bLoop, TArray<FVector>& P)
	{
		const INT Count = M->FrameVerts;
		const FLOAT In = At * Num;
		const INT K = Num ? appFloor(In) : 0;
		const FLOAT U = In - K;
		// (one pose, or the last: the game goes on to the row's first from there)
		const UBOOL bStraight = Num < 2 || (!bLoop && K + 1 >= Num);
		TArray<FVector>* Key = B->Key;
		const FName Name = Seq ? Seq->Name : FName(NAME_None);
		if ( B->KeyMesh != M || B->KeySeq != Name || B->KeyAt != K || B->KeyScale != A->DrawScale || B->bKeyLoop != bLoop || Key[1].Num() != Count )
		{
			B->KeyMesh = M;
			B->KeySeq = Name;
			B->KeyAt = K;
			B->KeyScale = A->DrawScale;
			B->bKeyLoop = bLoop;
			// (a row that is not a loop goes on straight at its ends)
			B->bBefore = !bStraight && (bLoop || K > 0);
			B->bAfter = !bStraight && (bLoop || K + 2 < Num);
			Read(M, A, Seq, Num ? K % Num : 0, Key[1]);
			Read(M, A, Seq, Num ? (K + 1) % Num : 0, Key[2]);
			if ( B->bBefore )
				Read(M, A, Seq, (K + Num - 1) % Num, Key[0]);
			if ( B->bAfter )
				Read(M, A, Seq, (K + 2) % Num, Key[3]);
			const FLOAT Far = Way(Key[1], Key[2]) * 9.f;
			if ( B->bBefore && Way(Key[0], Key[1]) > Far )
				B->bBefore = 0;
			if ( B->bAfter && Way(Key[2], Key[3]) > Far )
				B->bAfter = 0;
		}
		// (off the straight line by 4/27 of how much the two directions differ from it)
		const FLOAT Most2 = Square(ASIDE * B->Size * 27.f / 8.f), U2 = U * U, U3 = U2 * U, H1 = U3 - 2.f * U2 + U, H2 = U3 - U2;
		for ( INT i = 0; i < Count; i++ )
		{
			const FVector& P1 = Key[1](i);
			const FVector D = Key[2](i) - P1;
			FVector Q = P1 + D * U;
			if ( B->bBefore )
				Q += Held(Slope(P1 - Key[0](i), D) - D, Most2) * H1;
			if ( B->bAfter )
				Q += Held(Slope(D, Key[3](i) - Key[2](i)) - D, Most2) * H2;
			P(i) = Q;
		}
	}

	// Whose corners are rounded.
	static UBOOL HasMean(AActor* A)
	{
		if ( A->IsA(APawn::StaticClass()) || A->IsA(ACarcass::StaticClass()) )
			return 1;
		return A->IsA(AInventory::StaticClass()) && A->Owner && A->Owner->IsA(APawn::StaticClass()) && A->Mesh == ((AInventory*)A)->ThirdPersonMesh;
	}

	// The time the mean goes by: the level's, but it stands while the level is
	// paused. (The level's own runs on in a pause, and would let the rest of the
	// mean run out: a pose that still moves on somebody who has stopped.)
	static DOUBLE Clock(ULevel* L)
	{
		static DOUBLE Sum = 0.0, Last = 0.0;
		static INT    Picture = -1;
		if ( Picture != PicNow )
		{
			Picture = PicNow;
			const DOUBLE T = L->TimeSeconds.GetDouble();
			if ( T < Last )
				Sum += 1.0;       // (another time: every mean begins anew)
			else if ( !L->GetLevelInfo()->Pauser.Len() )
				Sum += T - Last;
			Last = T;
		}
		return Sum;
	}

	// The mean begins anew, with this pose.
	static void Restart(FBody* B, const TArray<FVector>& P)
	{
		B->NumPast = B->Next = 0;
		B->Base = P;
		Room(B->Sum, P.Num());
		for ( INT i = 0; i < P.Num(); i++ )
			B->Sum(i) = FVector(0, 0, 0);
	}

	// The sums counted anew from this pose and moment, before they get large; what
	// they say stays the same.
	static void Rebase(FBody* B, const TArray<FVector>& P, DOUBLE Now)
	{
		for ( INT k = 0; k < B->NumPast; k++ )
		{
			TArray<FVector>& S = B->Past[(B->Next + KEEP - 1 - k) % KEEP];
			const FLOAT Ago = (FLOAT)(Now - B->PastT[(B->Next + KEEP - 1 - k) % KEEP]);
			for ( INT i = 0; i < P.Num(); i++ )
				S(i) = S(i) - B->Sum(i) + (P(i) - B->Base(i)) * Ago;
		}
		for ( INT i = 0; i < P.Num(); i++ )
			B->Sum(i) = FVector(0, 0, 0);
		B->Base = P;
		B->BaseT = Now;
	}

	static void Note(FBody* B, DOUBLE T)
	{
		B->Past[B->Next] = B->Sum;
		B->PastT[B->Next] = T;
		B->Next = (B->Next + 1) % KEEP;
		B->NumPast = Min(B->NumPast + 1, KEEP);
	}

	// The mean of the poses over the last SPAN seconds, the straight way between
	// two pictures, into Out. P is this picture's.
	static void Mean(FBody* B, const TArray<FVector>& P, DOUBLE Now, TArray<FVector>& Out)
	{
		const INT Count = P.Num();
		Room(Out, Count);
		const DOUBLE Dt = Now - B->T;
		if ( !B->NumPast )
		{
			B->BaseT = Now;
			Note(B, Now);
			Out = P;
			return;
		}
		if ( Dt > 0.0 )
		{
			const FLOAT Half = (FLOAT)(Dt * 0.5);
			for ( INT i = 0; i < Count; i++ )
				B->Sum(i) += (P(i) - B->Base(i) + (B->Was(i) - B->Base(i))) * Half;
			if ( Now - B->BaseT > 10.0 )
				Rebase(B, P, Now);
			if ( Now - B->PastT[(B->Next + KEEP - 1) % KEEP] >= SPAN / 20.f )
				Note(B, Now);
		}
		// where the span began: between two of the moments kept, or the first
		const DOUBLE Start = Now - SPAN;
		INT After = -1, Before = -1;
		for ( INT k = 1; k <= B->NumPast; k++ )
		{
			const INT i = (B->Next + KEEP - k) % KEEP;
			if ( B->PastT[i] <= Start )
			{
				Before = i;
				break;
			}
			After = i;
		}
		const INT First = Before >= 0 ? Before : After;
		if ( First < 0 )
		{
			Out = P;
			return;
		}
		// (Sum(Start), straight between the two; without one before it, what there was
		// before stood still: the first pose)
		FLOAT U = 0.f;
		if ( Before >= 0 )
		{
			const DOUBLE Next = After >= 0 ? B->PastT[After] : Now;
			U = Next > B->PastT[Before] ? (FLOAT)((Start - B->PastT[Before]) / (Next - B->PastT[Before])) : 0.f;
		}
		const TArray<FVector>& S0 = B->Past[First];
		const TArray<FVector>& S1 = Before >= 0 && After >= 0 ? B->Past[After] : B->Sum;
		const FLOAT By = 1.f / SPAN;
		for ( INT i = 0; i < Count; i++ )
			Out(i) = B->Base(i) + (B->Sum(i) - S0(i) - (S1(i) - S0(i)) * U) * By;
	}

	static void Hook(ULodMesh* This, FVector* Verts, INT Size, FCoords Coords, AActor* Owner, INT& LODRequest)
	{
		Real(This, Verts, Size, Coords, Owner, LODRequest);
		const INT Count = This ? This->FrameVerts : 0;
		AActor* Anim = Owner && Owner->bAnimByOwner && Owner->Owner ? Owner->Owner : Owner;
		// (a mesh of one pose stands still)
		if ( !GMMDrawActor || !Owner || Count <= 0 || This->AnimFrames < 2 || !Anim->XLevel || !This->Verts.Num() )
			return;
		const FMeshAnimSeq* Seq = This->GetAnimSeq(Anim->AnimSequence);
		const INT Num = Seq ? Seq->NumFrames : 0;
		const FLOAT At = Anim->AnimFrame;
		// (the points the game asks for, of all of them)
		const INT Given = Min(LODRequest + This->SpecialVerts, Count);
		const FSpace S(Owner, Coords);
		if ( !Checked(This, Owner, Seq, Num, At, Verts, Size, Given, S) )
			return;
		const DOUBLE Now = Clock(Anim->XLevel);
		FBody* B = BodyOf(Owner);
		B->Picture = PicNow;
		const UBOOL bNew = B->Was.Num() != Count, bLate = Now < B->T || Now - B->T > 0.25;
		if ( bNew || !B->Mesh )
			B->bTween = 0;

		// This picture's pose, before the mean.
		TArray<FVector>& P = Now3;
		Room(P, Count);
		if ( B->Size <= 0.f || B->Mesh != This )
		{
			Read(This, Owner, Seq, 0, Pose[0]);
			B->Size = SizeOf(Pose[0]);
		}
		if ( At >= 0.f || bNew )
		{
			B->bTween = 0;
			Row(B, This, Owner, Seq, Num, Max(At, 0.f), Anim->bAnimLoop, P);
		}
		else
		{
			// A tween: from how it was last to the row's first pose, all the way there
			// as AnimFrame comes up to 0 from a pose's share below it.
			const FLOAT Start = -1.f / Max(Num, 1);
			if ( !B->bTween || B->Seq != Anim->AnimSequence || At < B->At )
			{
				B->bTween = 1;
				B->From = B->Was;
			}
			Read(This, Owner, Seq, 0, Pose[0]);
			const FLOAT U = Clamp(1.f - At / Start, 0.f, 1.f);
			for ( INT i = 0; i < Count; i++ )
				P(i) = B->From(i) + (Pose[0](i) - B->From(i)) * U;
		}

		const TArray<FVector>* Shown = &P;
		if ( HasMean(Owner) )
		{
			// Another mesh in the same pose is the same body (a mod may have one of its
			// own for a movement); in another it is not. And another pose with no time
			// gone by is a seek in a pause.
			if ( bNew || bLate || (B->Mesh != This && Way(B->Was, P) > Square(B->Size * 0.1f))
				|| (Now <= B->T && Way(B->Was, P) > Square(B->Size * 0.001f)) )
			{
				Restart(B, P);
				B->T = Now;
			}
			Mean(B, P, Now, Mean3);
			Shown = &Mean3;
		}
		B->Was = P;
		B->Mesh = This;
		B->Seq = Anim->AnimSequence;
		B->At = At;
		B->T = Now;
		for ( INT i = 0; i < Given; i++ )
			*(FVector*)((BYTE*)Verts + i * Size) = S.Out((*Shown)(i));
		Meshes++;
	}

	static UBOOL Install(ULodMesh* M)
	{
		void* Fn = MMEngineExport("?GetFrame@ULodMesh@@UEAAXPEAVFVector@@HVFCoords@@PEAVAActor@@AEAH@Z", "_ZN8ULodMesh8GetFrameEP7FVectori7FCoordsP6AActorRi");
		Slot = MMFindSlot(M, Fn);
		if ( !Slot )
			return 0;
		Real = (FGetFrame)*Slot;
		if ( MMPokeSlot(Slot, (void*)&Hook) )
			return 1;
		Slot = nullptr;
		return 0;
	}

	static void Remove()
	{
		if ( Slot )
			MMPokeSlot(Slot, (void*)Real);
		Slot = nullptr;
		Forget();
	}
}

// Each frame, in Lock: the function is the game's own but in a demo.
void MMPosesFrame(UViewport* Viewport)
{
	using namespace MMPoses;
	PicNow++;
	MeshesLast = Meshes;
	Meshes = 0;
	const UBOOL bWant = bOn && !bFailed && GMMInDemo && GMMActorHookOk;
	if ( !bWant )
	{
		if ( Slot )
			Remove();
		return;
	}
	if ( !Slot )
	{
		// (its table of functions, from any mesh of the kind)
		ULevel* L = Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr;
		for ( INT i = 0; L && i < L->Actors.Num(); i++ )
			if ( L->Actors(i) && L->Actors(i)->Mesh && L->Actors(i)->Mesh->GetClass() == ULodMesh::StaticClass() )
			{
				bFailed = !Install((ULodMesh*)L->Actors(i)->Mesh);
				if ( bFailed )
					debugf(NAME_Init, TEXT("%ls: animations stay as they are, the game's function was not found"), MM_LOG);
				break;
			}
		return;
	}
	if ( Viewport && Viewport->Actor && Viewport->Actor->XLevel != LevelWas )
	{
		LevelWas = Viewport->Actor->XLevel;
		Forget();
	}
	// those not drawn for a while (an actor may be gone, and another in its place)
	for ( INT i = Bodies.Num() - 1; i >= 0; i-- )
		if ( PicNow - Bodies(i)->Picture > 100 )
		{
			delete Bodies(i);
			Bodies.Remove(i);
		}
}

// The renderer goes.
void MMPosesExit()
{
	MMPoses::Remove();
}

UBOOL MMPosesExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if ( !ParseCommand(&Cmd, TEXT("MOVIEPOSES")) )
		return 0;
	if ( ParseCommand(&Cmd, TEXT("ON")) )
	{
		MMPoses::bOn = 1;
		MMActorHookInstall();
	}
	else if ( ParseCommand(&Cmd, TEXT("OFF")) )
		MMPoses::bOn = 0;
	Ar.Logf(TEXT("%ls: animations %ls (%i meshes in the last picture)"), MM_LOG, MMPoses::bOn ? TEXT("without corners") : TEXT("as the game blends them"), MMPoses::MeshesLast);
	return 1;
}
