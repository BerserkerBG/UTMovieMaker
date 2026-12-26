/*=============================================================================
	MM_Players.cpp: the players of a demo, moved smoothly (MOVIEPLAYERS).

	Why they stutter. A server moves a player when his packets reach it, and
	a demo recorded there holds where every tick of the server found him:
	none of his moves had come in one tick, two in the next. He ran evenly
	and is played back in steps half as long and half again as long as they
	should be, each place rounded to a whole unit, his turning just as
	uneven. (And how far his body leans, as it does with every change of his
	speed, comes in steps of 1.4 degrees.) Between two of them the game carries him on at his speed, and
	corrects him with a jump at each. At full speed that is a shimmer, in
	slow motion a stutter.

	The demo is a file, so what comes next is there to be read. This reads a
	little ahead of the game: the packets the game will read in a moment,
	taken apart the way it takes them apart (its package map, its
	properties), but into memory of this file's own, from a file handle of
	its own. Nothing of the game is changed by it. What they say about the
	players is noted, with the time of each packet: where they are, where
	they look.

	Then, for every picture, a player is put where a straight line through
	his places around this very moment has him, those just gone and those
	just to come, the nearer they are the more they count. Unevenness and
	rounding average out; he is not shown late, as he would be with only the
	past to go by; and the same moment of the demo always shows him in the
	same place, in playback, in a take, in a camera path run twice. A new
	life or a teleporter ends one line and begins another.

	He stands there for the picture only: put there before it (FRAME, sent
	by the mod after the level's update, before any camera is worked out),
	and put back before the next update begins (MMPlayersBack). What rides
	on him - a shield belt's glow, a flag - is moved along. Nothing the game
	does with him, collision or animation, ever sees it.

	IG+ servers write places of their own into a demo as well, and while a
	player is watched IG+ draws him, and the others as he saw them, from a
	short history of those (IGPlus_SDHist...). What stands there is made even
	for the picture in the same way, and put back after it as well.

	The demo's recorder is left out: he has a smoothing of his own.

	Only in a demo that is played back: the command is a film command
	(MMFilmCommand), and everything is let go on the first frame without one.

	Commands:
	  MOVIEPLAYERS ON SMOOTH=<0-100>   how far to each side it looks
	  MOVIEPLAYERS OFF
	  MOVIEPLAYERS FRAME [AHEAD=<seconds>]   once a frame, on or off. AHEAD: in
	                                   a take, how far its clock is past the
	                                   last packet read (MMDemoNow)
	  MOVIEPLAYERS STATE
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")

namespace MMPlayers
{
	// What is noted of a player with each packet that speaks of him.
	enum { LocX, LocY, LocZ, PosX, PosY, PosZ, Eye, PosEye, Yaw, Pitch, Body, Nod, Lean, PosYaw, PosPitch, Late, Speed, Values };
	enum { GotLoc = 1, GotPos = 2, GotEye = 4, GotPosEye = 8, GotView = 16, GotBody = 32, GotPosView = 64, GotExact = 128, GotSpeed = 256 };

	struct FNote
	{
		DOUBLE T;            // the packet's time
		DOUBLE V[Values];    // (angles counted on past a full turn, so a line can go through them)
		UBOOL  bCut;         // he did not come here from the place before by moving
		UBOOL  bCutPos;      // the same of IG+'s places, which are a little behind
	};
	struct FTrack
	{
		APawn*        Pawn;
		INT           Ch;       // his channel
		DWORD         Got;      // which of the values the demo has given
		UBOOL         bGone;    // hidden (dead)...
		UBOOL         bAnew;    // ...or was until this packet
		FNote         Now;      // as the last packet read left them
		TArray<FNote> Notes;
		DOUBLE        Step;     // the usual time from one place to the next
		FVector       Off;      // how far from the game's place he was drawn last
		INT           OffBody, OffNod, OffLean, OffYaw, OffPitch;
		FLOAT         OffEye;
		UBOOL         bHist;
		TArray<BYTE>  Hist;     // IG+'s history of him as IG+ wrote it, while it is changed for a picture
	};
	struct FPacket { INT End; DOUBLE T; };
	struct FTick { DOUBLE T; FLOAT Server; };

	static TArray<FTrack*>  Tracks;
	static TArray<FPacket>  Packets;     // read here, and not by the game yet
	static TArray<FTick>    Ticks;       // the server's clock with each packet (IGPlus_DemoClock)
	static TArray<BYTE>     Temp;        // a property is read into this
	static TArray<BYTE>     Raw;
	static ULevel*          Level = nullptr;
	static UDemoRecDriver*  Driver = nullptr;
	static FArchive*        File = nullptr;
	static INT              At = 0;      // how far the file has been read here
	static INT              Last = 0;    // where the game was in it
	static DOUBLE           Applied = 0.0;   // time of the last packet the game has read
	static DOUBLE           Step = 0.0;      // time from packet to packet
	static FLOAT            TakeAhead = 0.f; // a take's clock past the last packet (FRAME's AHEAD)
	static DOUBLE           Back = 0.0;      // how far back it has read at the last start (STATE)
	static DOUBLE           Barred[UNetConnection::MAX_CHANNELS];   // a channel opened or closed ahead: left alone until the game is there
	static UBOOL            bOn = 0;
	static INT              Smooth = 50;
	static DOUBLE           ClockBefore = 0.0, LevelBefore = 0.0;   // the picture before: the driver's clock, the level's
	static DOUBLE           AppliedOf = 0.0, AppliedAt = 0.0;     // played by frames: the last packet's time, and the driver's clock as it was read
	static DOUBLE           FramesNow = 0.0;                      // ... and the demo's time there (ByFrames)
	static UBOOL            bStands = 0;     // the demo stands while the level goes on (World float)
	static UBOOL            bFailed = 0;     // the file could not be opened

	// What was moved for the picture, and where it was.
	struct FMoved
	{
		AActor*  A;
		FVector  Loc, Put;
		FRotator Rot, PutRot, View, PutView;
		FLOAT    Eye, PutEye;
		UBOOL    bPawn;
	};
	static TArray<FMoved> Moved;

	static void ForgetLifts();
	static void Forget()
	{
		for ( INT i = 0; i < Tracks.Num(); i++ )
			delete Tracks(i);
		Tracks.Empty();
		ForgetLifts();
		Packets.Empty();
		Ticks.Empty();
		Step = 0.0;
		Applied = 0.0;
		for ( INT i = 0; i < ARRAY_COUNT(Barred); i++ )
			Barred[i] = 0.0;
	}

	static void Close()
	{
		Forget();
		if ( File )
			delete File;
		File = nullptr;
		Driver = nullptr;
		Level = nullptr;
		bFailed = 0;
	}

	static FTrack* TrackOf(APawn* P)
	{
		for ( INT i = 0; i < Tracks.Num(); i++ )
			if ( Tracks(i)->Pawn == P )
				return Tracks(i);
		return nullptr;
	}

	// An angle by the shorter way round, -32768 to 32767.
	static INT Short(INT A)
	{
		return ((A + 32768) & 65535) - 32768;
	}

	// The angle A (0 to 65535), counted on from Before by the shorter way round.
	static DOUBLE Turned(DOUBLE Before, INT A)
	{
		const INT D = ((A - (INT)appFloor((FLOAT)fmod(Before, 65536.0))) & 65535);
		return Before + (D > 32768 ? D - 65536 : D);
	}

	// Where a class of player keeps IG+'s things (see The history of IG+ below).
	struct FHist
	{
		UClass* Class;
		INT Size;
		INT Loc, Pos, View, Eye, Rel, Base;
		INT NowPos, NowEye, NowYaw, NowPitch, NowLate;   // what comes in with the demo
	};
	static TArray<FHist> Hists;

	static INT OffsetOf(UClass* C, const TCHAR* Name, INT Dim)
	{
		UProperty* P = FindField<UProperty>(C, Name);
		return P && P->ArrayDim == Dim ? P->Offset : -1;
	}

	static const FHist& HistOf(UClass* C)
	{
		for ( INT i = 0; i < Hists.Num(); i++ )
			if ( Hists(i).Class == C )
				return Hists(i);
		FHist& H = Hists(Hists.Add());
		H.Class = C;
		UProperty* P = FindField<UProperty>(C, TEXT("IGPlus_SDHistLoc"));
		H.Size = P ? P->ArrayDim : 0;
		H.Loc  = OffsetOf(C, TEXT("IGPlus_SDHistLoc"), H.Size);
		H.Pos  = OffsetOf(C, TEXT("IGPlus_SDHistPos"), H.Size);
		H.View = OffsetOf(C, TEXT("IGPlus_SDHistView"), H.Size);
		H.Eye  = OffsetOf(C, TEXT("IGPlus_SDHistEye"), H.Size);
		H.Rel  = OffsetOf(C, TEXT("IGPlus_SDHistRel"), H.Size);
		H.Base = OffsetOf(C, TEXT("IGPlus_SDHistBase"), H.Size);
		H.NowPos   = OffsetOf(C, TEXT("IGPlus_DemoPos"), 1);
		H.NowEye   = OffsetOf(C, TEXT("IGPlus_DemoEye"), 1);
		H.NowYaw   = OffsetOf(C, TEXT("DemoViewYaw"), 1);
		H.NowPitch = OffsetOf(C, TEXT("DemoViewPitch"), 1);
		H.NowLate  = OffsetOf(C, TEXT("IGPlus_DemoOthersDelayMs"), 1);
		if ( H.Loc < 0 || H.Pos < 0 || H.View < 0 || H.Eye < 0 || H.Rel < 0 || H.Base < 0
			|| H.NowPos < 0 || H.NowEye < 0 || H.NowYaw < 0 || H.NowPitch < 0 || H.NowLate < 0 )
			H.Size = 0;
		return H;
	}

	/*-------------------------------------------------------------------------
		Reading ahead.
	-------------------------------------------------------------------------*/

	// One property out of a bunch, into memory of ours.
	static BYTE* Read(UNetConnection* C, FInBunch& B, UProperty* P)
	{
		const INT Need = P->ElementSize + 64;
		if ( Temp.Num() < Need )
			Temp.Add(Need - Temp.Num());
		appMemzero(&Temp(0), Need);
		P->NetSerializeItem(B, C->PackageMap, &Temp(0));
		return &Temp(0);
	}

	static FName N_Location, N_Velocity, N_Rotation, N_ViewRotation, N_EyeHeight, N_Hidden, N_DemoPos, N_DemoEye, N_DemoYaw, N_DemoPitch, N_DemoRaw, N_DemoLate, N_ServerTime;
	static void Names()
	{
		static UBOOL bDone = 0;
		if ( bDone )
			return;
		bDone = 1;
		N_Location = FName(TEXT("Location"));
		N_Velocity = FName(TEXT("Velocity"));
		N_Rotation = FName(TEXT("Rotation"));
		N_ViewRotation = FName(TEXT("ViewRotation"));
		N_EyeHeight = FName(TEXT("EyeHeight"));
		N_Hidden = FName(TEXT("bHidden"));
		N_DemoPos = FName(TEXT("IGPlus_DemoPos"));
		N_DemoEye = FName(TEXT("IGPlus_DemoEye"));
		N_DemoYaw = FName(TEXT("DemoViewYaw"));
		N_DemoPitch = FName(TEXT("DemoViewPitch"));
		N_DemoRaw = FName(TEXT("IGPlus_DemoRawView"));
		N_DemoLate = FName(TEXT("IGPlus_DemoOthersDelayMs"));
		N_ServerTime = FName(TEXT("ServerTime"));
	}

	// What a value just read says about a player.
	static void Note(FTrack& K, UProperty* P, const BYTE* D)
	{
		const FName N = P->GetFName();
		DOUBLE* V = K.Now.V;
		if ( N == N_Location )
		{
			const FVector& L = *(const FVector*)D;
			V[LocX] = L.X; V[LocY] = L.Y; V[LocZ] = L.Z;
			K.Got |= GotLoc;
		}
		else if ( N == N_Velocity )
		{
			V[Speed] = ((const FVector*)D)->Size();
			K.Got |= GotSpeed;
		}
		else if ( N == N_Rotation )
		{
			V[Body] = Turned(V[Body], ((const FRotator*)D)->Yaw & 65535);
			V[Nod] = Turned(V[Nod], ((const FRotator*)D)->Pitch & 65535);
			V[Lean] = Turned(V[Lean], ((const FRotator*)D)->Roll & 65535);
			K.Got |= GotBody;
		}
		else if ( N == N_ViewRotation )
		{
			if ( !(K.Got & GotExact) )
			{
				V[Yaw] = Turned(V[Yaw], ((const FRotator*)D)->Yaw & 65535);
				V[Pitch] = Turned(V[Pitch], ((const FRotator*)D)->Pitch & 65535);
				K.Got |= GotView;
			}
		}
		else if ( N == N_EyeHeight )
		{
			V[Eye] = *(const FLOAT*)D;
			K.Got |= GotEye;
		}
		else if ( N == N_Hidden )
		{
			const UBoolProperty* Bool = Cast<UBoolProperty>(P);
			const UBOOL bNow = Bool && (*(const BITFIELD*)D & Bool->BitMask) != 0;
			K.bAnew |= bNow != K.bGone;
			K.bGone = bNow;
		}
		// IG+: the view to the last unit, and the player at his own pace
		else if ( N == N_DemoRaw )
		{
			const INT W = *(const INT*)D;
			V[Yaw] = Turned(V[Yaw], W & 65535);
			V[Pitch] = Turned(V[Pitch], (W >> 16) & 65535);
			K.Got |= GotView | GotExact;
		}
		else if ( N == N_DemoPos )
		{
			const FVector& L = *(const FVector*)D;
			V[PosX] = L.X; V[PosY] = L.Y; V[PosZ] = L.Z;
			K.Got |= GotPos;
		}
		else if ( N == N_DemoEye )
		{
			V[PosEye] = *(const FLOAT*)D;
			K.Got |= GotPosEye;
		}
		else if ( N == N_DemoYaw )
		{
			V[PosYaw] = Turned(V[PosYaw], *(const INT*)D & 65535);
			K.Got |= GotPosView;
		}
		else if ( N == N_DemoPitch )
			V[PosPitch] = Turned(V[PosPitch], *(const INT*)D & 65535);
		else if ( N == N_DemoLate )
			V[Late] = 0.001 * *(const INT*)D;
	}

	static DOUBLE Between(const DOUBLE* A, const DOUBLE* B)
	{
		return sqrt(Square(A[0] - B[0]) + Square(A[1] - B[1]) + Square(A[2] - B[2]));
	}

	// Whether he stood still when this was noted: then nothing said of him means
	// that he still does. (Otherwise it means that word of him was lost.)
	static UBOOL Stood(const FTrack& K, const FNote& N)
	{
		return !(K.Got & GotSpeed) || N.V[Speed] < 5.0;
	}

	// A packet has spoken of him: his values now are noted with its time.
	static void Keep(FTrack& K, DOUBLE T)
	{
		FNote N = K.Now;
		N.T = T;
		N.bCut = N.bCutPos = 0;
		if ( K.Notes.Num() )
		{
			FNote& Q = K.Notes(K.Notes.Num() - 1);
			if ( T <= Q.T + 0.0000001 )
			{
				// (one tick of the server in several packets)
				N.bCut = Q.bCut;
				N.bCutPos = Q.bCutPos;
				Q = N;
				return;
			}
			const DOUBLE D = T - Q.T, Usual = Max(K.Step, Step);
			// farther than anyone runs or falls in the time
			const DOUBLE Far = 70.0 + 2500.0 * Min(D, 0.1);
			N.bCut = K.bAnew || Between(Q.V + LocX, N.V + LocX) > Far;
			N.bCutPos = K.bAnew || Between(Q.V + PosX, N.V + PosX) > Far;
			K.bAnew = 0;
			if ( Usual <= 0.0 || D < Usual * 2.5 )
				K.Step = K.Step == 0.0 ? D : K.Step + (D - K.Step) * (D < K.Step ? 0.3 : 0.1);
			else if ( Stood(K, Q) )
			{
				// nothing for a while, now something again: he stood until just before
				FNote H = Q;
				const DOUBLE From = Q.T;
				H.bCut = H.bCutPos = 0;
				const INT Num = Min((INT)floor(Min(D, 0.3) / Max(Usual, 0.005)), 60);
				for ( INT i = Num; i >= 1; i-- )
				{
					H.T = T - Usual * i;
					if ( H.T > From + Usual * 0.5 )
						K.Notes.AddItem(H);
				}
			}
		}
		K.Notes.AddItem(N);
	}

	static void ReadActor(UNetConnection* C, FInBunch& B, AActor* A, FTrack* K, DOUBLE T)
	{
		FClassNetCache* Cache = C->PackageMap->GetClassNetCache(A->GetClass());
		if ( !Cache )
			return;
		for ( INT i = 0; i < 1024; i++ )
		{
			const INT Index = B.ReadInt(Cache->GetMaxIndex());
			FFieldNetCache* F = B.IsError() ? nullptr : Cache->GetFromIndex(Index);
			if ( !F )
				break;
			if ( UProperty* P = Cast<UProperty>(F->Field) )
			{
				BYTE Element = 0;
				if ( P->ArrayDim != 1 )
					B << Element;
				BYTE* D = Read(C, B, P);
				if ( !B.IsError() )
				{
					if ( K )
						Note(*K, P, D);
					else if ( P->GetFName() == N_ServerTime )
					{
						FTick& N = Ticks(Ticks.Add());
						N.T = T;
						N.Server = *(FLOAT*)D;
					}
				}
				P->DestroyValue(D);
			}
			else if ( UFunction* Fn = Cast<UFunction>(F->Field) )
			{
				// a call: its parameters are read past
				for ( TFieldIterator<UProperty> It(Fn); It && (It->PropertyFlags & (CPF_Parm | CPF_ReturnParm)) == CPF_Parm; ++It )
					if ( C->PackageMap->ObjectToIndex(*It) != INDEX_NONE && (Cast<UBoolProperty>(*It) || B.ReadBit()) )
						It->DestroyValue(Read(C, B, *It));
			}
			else
				break;
		}
	}

	// The values of What in To as they are in From.
	static void Fill(FNote& To, const FNote& From, DWORD What)
	{
		static const struct { DWORD Bit; INT First, Num; } Of[] =
		{
			{ GotLoc, LocX, 3 }, { GotPos, PosX, 3 }, { GotEye, Eye, 1 }, { GotPosEye, PosEye, 1 }, { GotView, Yaw, 2 },
			{ GotBody, Body, 3 }, { GotPosView, PosYaw, 2 }, { GotSpeed, Speed, 1 },
		};
		for ( INT i = 0; i < ARRAY_COUNT(Of); i++ )
			if ( What & Of[i].Bit )
				for ( INT v = Of[i].First; v < Of[i].First + Of[i].Num; v++ )
					To.V[v] = From.V[v];
	}

	// What was noted on a channel is of somebody else.
	static void Drop(INT Ch)
	{
		for ( INT i = Tracks.Num() - 1; i >= 0; i-- )
			if ( Tracks(i)->Ch == Ch )
			{
				delete Tracks(i);
				Tracks.Remove(i);
			}
	}

	// What the game has of him now, to begin with.
	static FTrack* Begin(APawn* P, INT Ch)
	{
		FTrack* K = new FTrack;
		K->Pawn = P;
		K->Ch = Ch;
		K->Got = 0;
		K->bGone = P->bHidden;
		K->bAnew = 0;
		K->Step = 0.0;
		K->bHist = 0;
		K->Off = FVector(0, 0, 0);
		K->OffBody = K->OffNod = K->OffLean = K->OffYaw = K->OffPitch = 0;
		K->OffEye = 0.f;
		appMemzero(&K->Now, sizeof(K->Now));
		DOUBLE* V = K->Now.V;
		V[LocX] = P->Location.X; V[LocY] = P->Location.Y; V[LocZ] = P->Location.Z;
		V[Speed] = P->Velocity.Size();
		V[Body] = P->Rotation.Yaw & 65535;
		V[Nod] = Short(P->Rotation.Pitch);
		V[Lean] = Short(P->Rotation.Roll);
		V[Yaw] = P->ViewRotation.Yaw & 65535;
		V[Pitch] = P->ViewRotation.Pitch & 65535;
		V[Eye] = P->EyeHeight;
		const FHist& H = HistOf(P->GetClass());
		if ( H.Size )
		{
			const BYTE* D = (const BYTE*)P;
			const FVector& L = *(const FVector*)(D + H.NowPos);
			V[PosX] = L.X; V[PosY] = L.Y; V[PosZ] = L.Z;
			V[PosEye] = *(const FLOAT*)(D + H.NowEye);
			V[PosYaw] = *(const INT*)(D + H.NowYaw) & 65535;
			V[PosPitch] = *(const INT*)(D + H.NowPitch) & 65535;
			V[Late] = 0.001 * *(const INT*)(D + H.NowLate);
		}
		Tracks.AddItem(K);
		return K;
	}

	// A packet, as UNetConnection::ReceivedPacket reads it.
	static void ReadPacket(UNetConnection* C, BYTE* Data, INT Count, DOUBLE T, UBOOL bPast)
	{
		if ( Count <= 0 || !Data[Count - 1] )
			return;
		BYTE End = Data[Count - 1];
		INT Bits = Count * 8 - 1;
		while ( !(End & 0x80) )
		{
			End <<= 1;
			Bits--;
		}
		FBitReader R(Data, Bits);
		R.ReadInt(MAX_PACKETID);
		while ( !R.AtEnd() )
		{
			const UBOOL bAck = R.ReadBit();
			if ( R.IsError() )
				return;
			if ( bAck )
			{
				R.ReadInt(MAX_PACKETID);
				if ( R.IsError() )
					return;
				continue;
			}
			FInBunch B(C);
			const UBOOL bControl = R.ReadBit();
			B.bOpen     = bControl ? R.ReadBit() : 0;
			B.bClose    = bControl ? R.ReadBit() : 0;
			B.bReliable = R.ReadBit();
			B.ChIndex   = R.ReadInt(UNetConnection::MAX_CHANNELS);
			if ( B.bReliable )
				R.ReadInt(MAX_CHSEQUENCE);
			B.ChType    = (B.bReliable || B.bOpen) ? R.ReadInt(CHTYPE_MAX) : CHTYPE_None;
			const INT Size = R.ReadInt(C->MaxPacket * 8);
			if ( R.IsError() )
				return;
			B.SetData(R, Size);
			if ( R.IsError() )
				return;
			// The channel as the game has it now. One that a packet still to come
			// opens or closes is another by then: nothing more is read of it until
			// the game has got there. (And one opened in a packet from before was
			// another until then.)
			if ( B.bOpen || B.bClose )
			{
				if ( bPast )
					Drop(B.ChIndex);
				else
					Barred[B.ChIndex] = T;
				continue;
			}
			if ( Barred[B.ChIndex] > Applied )
				continue;
			UActorChannel* Ch = Cast<UActorChannel>(C->Channels[B.ChIndex]);
			AActor* A = Ch ? Ch->Actor : nullptr;
			if ( !A || A->bDeleteMe )
				continue;
			APawn* P = Cast<APawn>(A);
			if ( !P )
			{
				static FName N_Clock(TEXT("IGPlus_DemoClock"));
				if ( A->GetClass()->GetFName() == N_Clock )
					ReadActor(C, B, A, nullptr, T);
				continue;
			}
			FTrack* K = TrackOf(P);
			if ( !K )
				K = Begin(P, B.ChIndex);
			K->Ch = B.ChIndex;
			const DWORD Had = K->Got;
			ReadActor(C, B, P, K, T);
			// (read from before the game's own place: what the game has of him now
			// is from later, so what is first said stands for the time before)
			if ( bPast && K->Got != Had )
				for ( INT i = 0; i < K->Notes.Num(); i++ )
					Fill(K->Notes(i), K->Now, K->Got & ~Had);
			if ( K->Got )
				Keep(*K, T);
		}
	}

	// The file, from where it was read to last up to the time Until, or up to
	// the place Stop in it (the past, see Start).
	static void ReadTo(UNetConnection* C, DOUBLE Until, INT Stop = MAXINT)
	{
		const INT Head = sizeof(INT) + sizeof(FTime) + sizeof(DWORD);
		const INT Size = File->TotalSize();
		File->Seek(At);
		while ( Size - At > Head && At < Stop )
		{
			INT Frame;
			FTime T;
			DWORD Count;
			*File << Frame << T;
			if ( T.GetDouble() > Until )
				break;
			*File << Count;
			if ( Count > 4096 || Size - At - Head < (INT)Count )
			{
				At = Size;      // (cut off there: the game stops there too)
				break;
			}
			if ( Raw.Num() < (INT)Count + 1 )
				Raw.Add((INT)Count + 1 - Raw.Num());
			if ( Count )
				File->Serialize(&Raw(0), Count);
			At += Head + Count;
			const DOUBLE D = Packets.Num() ? T.GetDouble() - Packets(Packets.Num() - 1).T : 0.0;
			if ( D > 0.0005 && D < 0.25 )
				Step = Step == 0.0 ? D : Step + (D - Step) * 0.1;
			FPacket& P = Packets(Packets.Add());
			P.End = At;
			P.T = T.GetDouble();
			ReadPacket(C, &Raw(0), Count, P.T, Stop != MAXINT);
		}
	}

	// Whether a demo is played by its frames ("Frame based", what demoplay does
	// without ?timebased): one of the server's for each of the game's, whatever
	// the driver's clock says. That one runs on alone then, and seconds away
	// when the game is slower than the server was: the demo is where its
	// packets are.
	static UBOOL ByFrames(UDemoRecDriver* D)
	{
		return !D->TimeBased && !D->NoFrameCap;
	}

	// A new start, at Here in the file: where the game is now. From a little
	// before it, so that there is a past to go by at once. The packets lie one
	// after another there, each with its length in front: one that ends where a
	// known one begins, of the same count of frames and of just before, is the
	// one before it.
	static void Start(UDemoRecDriver* D, INT Here)
	{
		Forget();
		At = Last = Here;
		const INT Head = sizeof(INT) + sizeof(FTime) + sizeof(DWORD);
		const INT Size = Min(Here, 262144);
		if ( Size < Head )
			return;
		TArray<BYTE> Tail;
		Tail.Add(Size);
		File->Seek(Here - Size);
		File->Serialize(&Tail(0), Size);
		INT Start = Size, Num = 0, Frame = 0;
		DOUBLE T = D->Time.GetDouble();
		if ( ByFrames(D) && File->TotalSize() - Here > Head )
		{
			// (the packet still to come)
			INT F;
			FTime W;
			File->Seek(Here);
			*File << F << W;
			T = W.GetDouble();
		}
		const DOUBLE Until = T - 0.35;
		while ( Num < 400 && (Num < 3 || T > Until) )
		{
			INT p = Start - Head;
			for ( ; p >= 0 && p >= Start - Head - 4096; p-- )
			{
				if ( *(DWORD*)&Tail(p + sizeof(INT) + sizeof(FTime)) != (DWORD)(Start - Head - p) )
					continue;
				INT F;
				FTime W;
				File->Seek(Here - Size + p);
				*File << F << W;
				const DOUBLE When = W.GetDouble();
				if ( When <= T + 0.0001 && When > T - 1.0 && F >= 0 && (Num == 0 || (F <= Frame && F > Frame - 100)) )
				{
					Frame = F;
					T = When;
					break;
				}
			}
			if ( p < 0 || p < Start - Head - 4096 )
				break;
			Start = p;
			Num++;
		}
		if ( Num < 3 )
			return;     // (the first packets of the demo)
		At = Here - Size + Start;
		ReadTo(D->ServerConnection, 1e9, Here);
		At = Here;
		if ( Packets.Num() )
			Applied = Packets(Packets.Num() - 1).T;
		Back = Packets.Num() ? Applied - Packets(0).T : 0.0;
	}

	/*-------------------------------------------------------------------------
		Where he is.
	-------------------------------------------------------------------------*/

	// The value of a line through K's notes around T, at T: Num values from
	// First on. Those within Half seconds count, the nearer the more.
	static UBOOL Line(const FTrack& K, DOUBLE T, DOUBLE Half, INT First, INT Num, DOUBLE* Out)
	{
		const INT Count = K.Notes.Num();
		if ( !Count )
			return 0;
		// the notes from one cut to the next that T falls in
		const UBOOL bPos = First == PosX || First == PosEye || First == PosYaw;
		auto Cut = [&](INT n) { return bPos ? K.Notes(n).bCutPos : K.Notes(n).bCut; };
		INT i = Count - 1;
		while ( i > 0 && K.Notes(i).T > T )
			i--;
		INT A = i, Z = i;
		while ( A > 0 && !Cut(A) && K.Notes(A - 1).T > T - Half )
			A--;
		while ( Z < Count - 1 && !Cut(Z + 1) && K.Notes(Z).T < T + Half )
			Z++;
		const UBOOL bOpenEnd = Z == Count - 1;
		if ( T < K.Notes(A).T )
			T = K.Notes(A).T;
		if ( !bOpenEnd && T > K.Notes(Z).T )
			T = K.Notes(Z).T;
		DOUBLE S0 = 0.0, S1 = 0.0, S2 = 0.0, Y0[Values], Y1[Values];
		for ( INT v = 0; v < Num; v++ )
			Y0[v] = Y1[v] = 0.0;
		const DOUBLE* Hold = K.Notes(Z).V + First;
		auto Count1 = [&](DOUBLE At1, const DOUBLE* V)
		{
			const DOUBLE U = (At1 - T) / Half;
			if ( U <= -1.0 || U >= 1.0 )
				return;
			const DOUBLE W = (1.0 - U * U) * (1.0 - U * U);
			S0 += W;
			S1 += W * U;
			S2 += W * U * U;
			for ( INT v = 0; v < Num; v++ )
			{
				Y0[v] += W * (V[v] - Hold[v]);
				Y1[v] += W * U * (V[v] - Hold[v]);
			}
		};
		for ( INT j = A; j <= Z; j++ )
			Count1(K.Notes(j).T, K.Notes(j).V + First);
		// Nothing has been said of him since his last note, though the file has
		// been read on: he has not moved.
		const DOUBLE Gap = Max(K.Step, Step);
		if ( bOpenEnd && Gap > 0.0 && Packets.Num() && Stood(K, K.Notes(Z)) )
		{
			const DOUBLE Upto = Packets(Packets.Num() - 1).T;
			if ( Upto > K.Notes(Z).T + Gap * 2.5 )
				for ( DOUBLE H = Max(K.Notes(Z).T + Gap, T - Half); H <= Upto && H < T + Half; H += Gap )
					Count1(H, Hold);
		}
		if ( S0 <= 0.0 )
		{
			// (nothing that near: the note before, if he stands there still)
			if ( i == Count - 1 && !Stood(K, K.Notes(i)) )
				return 0;
			for ( INT v = 0; v < Num; v++ )
				Out[v] = K.Notes(i).V[First + v];
			return 1;
		}
		const DOUBLE Det = S0 * S2 - S1 * S1;
		for ( INT v = 0; v < Num; v++ )
			Out[v] = Hold[v] + (Det > 1e-9 * S0 * S0 ? (Y0[v] * S2 - Y1[v] * S1) / Det : Y0[v] / S0);
		return 1;
	}

	// How far to each side is looked, in seconds: for places, and for turning,
	// which is quicker and less uneven.
	static DOUBLE HalfPlace(DOUBLE Usual)
	{
		return Max(Smooth * 0.0013, Max(Min(Usual, 0.1), Step) * 2.2);
	}
	static DOUBLE HalfTurn(DOUBLE Usual)
	{
		return Max(Smooth * 0.00045, Max(Min(Usual, 0.1), Step) * 1.6);
	}
	// And for how he leans: eight steps to the side are all there is of it, and a
	// slow lean takes a tenth of a second and more from one to the next.
	static DOUBLE HalfLean(DOUBLE Usual)
	{
		return HalfPlace(Usual) * 1.4;
	}

	/*-------------------------------------------------------------------------
		The history of IG+ (bbPlayer.IGPlus_SDHist...): where a player was with
		each tick of the server, by the server's clock. While a player is watched
		IG+ draws him from his own, and each of the others from theirs, at the
		time he saw them, a little earlier (IGPlus_DemoOthersDelayMs). It goes
		between two entries by a clock it reckons from when packets come in,
		which runs unevenly itself. So for the picture the whole history says the
		one thing that is right now, and any clock will do.
	-------------------------------------------------------------------------*/

	// Its parts one after another, out of the player (bOut) or back.
	static void CopyHist(const FHist& H, APawn* P, BYTE* Mem, UBOOL bOut)
	{
		const INT Parts[5][2] = { { H.Loc, sizeof(FVector) }, { H.Pos, sizeof(FVector) }, { H.View, sizeof(INT) }, { H.Eye, sizeof(FLOAT) }, { H.Rel, sizeof(FVector) } };
		for ( INT i = 0; i < 5; i++ )
		{
			BYTE* In = (BYTE*)P + Parts[i][0];
			const INT Bytes = Parts[i][1] * H.Size;
			appMemcpy(bOut ? Mem : In, bOut ? In : Mem, Bytes);
			Mem += Bytes;
		}
	}
	static INT HistBytes(const FHist& H)
	{
		return H.Size * (3 * sizeof(FVector) + sizeof(INT) + sizeof(FLOAT));
	}

	// The lifts: a player on one is drawn where on it he was, on the lift as it
	// is now. So where it was has to be known.
	struct FLiftAt { DOUBLE T; FVector Loc; };
	struct FLift { AActor* A; TArray<FLiftAt> Been; };
	static TArray<FLift*> Lifts;

	static void ForgetLifts()
	{
		for ( INT i = 0; i < Lifts.Num(); i++ )
			delete Lifts(i);
		Lifts.Empty();
	}

	static void NoteLifts(DOUBLE Now)
	{
		for ( INT i = 0; i < Tracks.Num(); i++ )
		{
			AActor* B = Tracks(i)->Pawn->Base;
			if ( !B || !B->IsA(AMover::StaticClass()) )
				continue;
			INT j = 0;
			while ( j < Lifts.Num() && Lifts(j)->A != B )
				j++;
			if ( j == Lifts.Num() )
			{
				Lifts.AddItem(new FLift);
				Lifts(j)->A = B;
			}
		}
		for ( INT i = 0; i < Lifts.Num(); i++ )
		{
			TArray<FLiftAt>& B = Lifts(i)->Been;
			if ( B.Num() && Now <= B(B.Num() - 1).T )
				continue;
			FLiftAt& N = B(B.Add());
			N.T = Now;
			N.Loc = Lifts(i)->A->Location;
			INT Old = 0;
			while ( Old < B.Num() - 2 && B(Old + 1).T < Now - 0.6 )
				Old++;
			if ( Old )
				B.Remove(0, Old);
		}
	}

	static FVector LiftAt(AActor* A, DOUBLE T)
	{
		for ( INT i = 0; i < Lifts.Num(); i++ )
			if ( Lifts(i)->A == A )
			{
				const TArray<FLiftAt>& B = Lifts(i)->Been;
				INT j = B.Num() - 1;
				if ( j < 0 || T >= B(j).T )
					break;
				while ( j > 0 && B(j).T > T )
					j--;
				if ( B(j).T >= T )
					return B(j).Loc;
				return B(j).Loc + (B(j + 1).Loc - B(j).Loc) * (FLOAT)((T - B(j).T) / (B(j + 1).T - B(j).T));
			}
		return A->Location;
	}

	// The server's seconds in one of the demo's (its level may run faster).
	static DOUBLE ServerRate()
	{
		if ( Ticks.Num() > 1 )
		{
			const FTick& A = Ticks(0);
			const FTick& Z = Ticks(Ticks.Num() - 1);
			if ( Z.T > A.T + 0.02 && Z.Server > A.Server )
				return Clamp<DOUBLE>((Z.Server - A.Server) / (Z.T - A.T), 0.25, 4.0);
		}
		return 1.0;
	}

	// For the picture at T with the player of Seen watched: K's history.
	static void PutHistory(FTrack& K, const FTrack& Seen, DOUBLE T)
	{
		const FHist& H = HistOf(K.Pawn->GetClass());
		if ( !H.Size || !(K.Got & GotLoc) )
			return;
		BYTE* P = (BYTE*)K.Pawn;
		DOUBLE V[3];
		FVector Loc, Pos;
		INT View = 0;
		FLOAT Eyes = 0.f;
		const UBOOL bSeen = &K == &Seen;
		const DWORD Want = GotPos | GotPosEye | GotPosView;
		if ( bSeen )
		{
			if ( (K.Got & Want) != Want )
				return;
			if ( !Line(K, T, HalfPlace(K.Step), PosX, 3, V) )
				return;
			Pos = FVector((FLOAT)V[0], (FLOAT)V[1], (FLOAT)V[2]);
			if ( !Line(K, T, HalfPlace(K.Step), PosEye, 1, V) )
				return;
			Eyes = (FLOAT)V[0];
			if ( !Line(K, T, HalfTurn(K.Step), PosYaw, 2, V) )
				return;
			View = (((INT)floor(V[1] + 0.5) & 65535) << 16) | ((INT)floor(V[0] + 0.5) & 65535);
		}
		else
		{
			if ( Line(Seen, T, HalfPlace(Seen.Step), Late, 1, V) )
				T -= Max(V[0], 0.0) / ServerRate();
			if ( !Line(K, T, HalfPlace(K.Step), LocX, 3, V) )
				return;
			Loc = FVector((FLOAT)V[0], (FLOAT)V[1], (FLOAT)V[2]);
		}
		if ( K.Hist.Num() != HistBytes(H) )
		{
			K.Hist.Empty();
			K.Hist.Add(HistBytes(H));
		}
		CopyHist(H, K.Pawn, &K.Hist(0), 1);
		K.bHist = 1;
		for ( INT i = 0; i < H.Size; i++ )
		{
			if ( bSeen )
			{
				((FVector*)(P + H.Pos))[i] = Pos;
				((INT*)(P + H.View))[i] = View;
				((FLOAT*)(P + H.Eye))[i] = Eyes;
				continue;
			}
			((FVector*)(P + H.Loc))[i] = Loc;
			if ( AActor* B = ((AActor**)(P + H.Base))[i] )
				((FVector*)(P + H.Rel))[i] = Loc - LiftAt(B, T);
		}
	}

	/*-------------------------------------------------------------------------
		A frame.
	-------------------------------------------------------------------------*/

	// An actor put somewhere, the collision's books kept: nothing is touched
	// or told of it.
	static void SetAt(AActor* A, const FVector& To)
	{
		const UBOOL bBooked = A->bCollideActors && Level->Hash;
		if ( bBooked )
			Level->Hash->RemoveActor(A);
		A->Location = To;
		if ( bBooked )
			Level->Hash->AddActor(A);
	}

	static void PutBack(ULevel* Now)
	{
		if ( Now != Level )
			Moved.EmptyNoRealloc();
		for ( INT i = 0; i < Tracks.Num(); i++ )
		{
			FTrack& K = *Tracks(i);
			INT Idx;
			if ( K.bHist && Now == Level && Level->Actors.FindItem(K.Pawn, Idx) )
				CopyHist(HistOf(K.Pawn->GetClass()), K.Pawn, &K.Hist(0), 0);
			K.bHist = 0;
		}
		// (nobody who is gone, or whom something else has moved since)
		for ( INT i = 0; i < Moved.Num(); i++ )
		{
			FMoved& M = Moved(i);
			INT Idx;
			if ( !Level->Actors.FindItem(M.A, Idx) )
				continue;
			if ( M.A->Location == M.Put )
				SetAt(M.A, M.Loc);
			if ( M.A->Rotation == M.PutRot )
				M.A->Rotation = M.Rot;
			if ( M.bPawn )
			{
				APawn* P = (APawn*)M.A;
				if ( P->ViewRotation == M.PutView )
					P->ViewRotation = M.View;
				if ( P->EyeHeight == M.PutEye )
					P->EyeHeight = M.Eye;
			}
		}
		Moved.EmptyNoRealloc();
	}

	static FMoved& Move(AActor* A)
	{
		FMoved& M = Moved(Moved.Add());
		appMemzero(&M, sizeof(M));
		M.A = A;
		M.Loc = M.Put = A->Location;
		M.Rot = M.PutRot = A->Rotation;
		return M;
	}

	// He is moved for the picture. bOwn: the game moves him by itself while the
	// demo stands (World float): as far from its place as he was drawn last.
	static void Place(FTrack& K, DOUBLE T, UBOOL bOwn)
	{
		APawn* P = K.Pawn;
		if ( P->bHidden || P->Role == ROLE_Authority || !K.Got )
			return;
		// the demo's recorder (udemo gives him a player)
		if ( P->IsA(APlayerPawn::StaticClass()) && ((APlayerPawn*)P)->Player )
			return;
		if ( !bOwn )
		{
			DOUBLE V[3];
			K.Off = FVector(0, 0, 0);
			K.OffBody = K.OffNod = K.OffLean = K.OffYaw = K.OffPitch = 0;
			K.OffEye = 0.f;
			if ( (K.Got & GotLoc) && Line(K, T, HalfPlace(K.Step), LocX, 3, V) )
				K.Off = FVector((FLOAT)V[0], (FLOAT)V[1], (FLOAT)V[2]) - P->Location;
			// Only near where the game has him: it may have moved him for a reason
			// of its own, or this may have read him wrong.
			if ( K.Off.SizeSquared() > Square(70.f + 0.08f * P->Velocity.Size()) )
			{
				K.Off = FVector(0, 0, 0);
				return;
			}
			const INT Yaw0 = P->Rotation.Yaw & 65535;
			INT To = Yaw0;
			const UBOOL bBody = (K.Got & GotBody) && Line(K, T, HalfTurn(K.Step), Body, 1, V);
			if ( bBody )
				To = (INT)floor(V[0] + 0.5) & 65535;
			if ( (K.Got & GotView) && Line(K, T, HalfTurn(K.Step), Yaw, 2, V) )
			{
				const INT Y = (INT)floor(V[0] + 0.5) & 65535;
				K.OffYaw = Y - (P->ViewRotation.Yaw & 65535);
				K.OffPitch = ((INT)floor(V[1] + 0.5) & 65535) - (P->ViewRotation.Pitch & 65535);
				// He faces where he looks, but in steps of 256: the view has the rest.
				const INT Between1 = (Y - Yaw0) & 65535;
				if ( Between1 < 1500 || Between1 > 65536 - 1500 )
					To = Y;
			}
			K.OffBody = To - Yaw0;
			if ( (K.Got & GotBody) && Line(K, T, HalfLean(K.Step), Nod, 2, V) )
			{
				K.OffNod  = Short((INT)floor(V[0] + 0.5) - P->Rotation.Pitch);
				K.OffLean = Short((INT)floor(V[1] + 0.5) - P->Rotation.Roll);
			}
			if ( (K.Got & GotEye) && Line(K, T, HalfPlace(K.Step), Eye, 1, V) && Abs(V[0] - P->EyeHeight) < 12.0 )
				K.OffEye = (FLOAT)V[0] - P->EyeHeight;
		}
		FMoved& M = Move(P);
		M.bPawn = 1;
		M.View = M.PutView = P->ViewRotation;
		M.Eye = P->EyeHeight;
		M.Put = M.Loc + K.Off;
		M.PutRot = FRotator(M.Rot.Pitch + K.OffNod, M.Rot.Yaw + K.OffBody, M.Rot.Roll + K.OffLean);
		M.PutView.Yaw += K.OffYaw;
		M.PutView.Pitch += K.OffPitch;
		M.PutEye = M.Eye + K.OffEye;
		const FVector Way = K.Off;
		SetAt(P, M.Put);
		P->Rotation = M.PutRot;
		P->ViewRotation = M.PutView;
		P->EyeHeight = M.PutEye;
		// what he wears and carries
		AActor* Flag = P->PlayerReplicationInfo ? (AActor*)P->PlayerReplicationInfo->HasFlag : nullptr;
		for ( INT i = Level->iFirstDynamicActor; i < Level->Actors.Num(); i++ )
		{
			AActor* A = Level->Actors(i);
			if ( !A || A == P || A->bDeleteMe || A->bHidden )
				continue;
			const UBOOL bTrails = A->Owner == P && A->Physics == PHYS_Trailer;
			if ( !bTrails && A->Base != P && A != Flag )
				continue;
			if ( (A->Location - M.Loc).SizeSquared() > 200.f * 200.f )
				continue;
			FMoved& R = Move(A);
			R.Put = R.Loc + Way;
			if ( bTrails && A->bTrailerSameRotation )
				R.PutRot = FRotator(R.Rot.Pitch + K.OffNod, R.Rot.Yaw + K.OffBody, R.Rot.Roll + K.OffLean);
			SetAt(A, R.Put);
			A->Rotation = R.PutRot;
		}
	}

	static void Frame(UViewport* V)
	{
		ULevel* L = V->Actor->XLevel;
		PutBack(L);
		UDemoRecDriver* D = Cast<UDemoRecDriver>(L->DemoRecDriver);
		if ( !D || !D->ServerConnection || !D->FileAr || !D->ServerConnection->PackageMap )
			return;
		if ( L != Level || D != Driver )
		{
			Close();
			Level = L;
			Driver = D;
			Names();
		}
		if ( bFailed )
			return;
		if ( !File )
		{
			File = GFileManager->CreateFileReader(*D->DemoFilename);
			if ( !File )
			{
				bFailed = 1;
				debugf(NAME_Init, TEXT("%ls: players not smoothed, could not read %ls"), MM_LOG, *D->DemoFilename);
				return;
			}
			Start(D, D->FileAr->Tell());
		}
		// The game is ahead of what was read here, or behind where it was: a
		// seek. Everything known is of another time.
		const INT Here = D->FileAr->Tell();
		if ( Here > At || Here < Last )
			Start(D, Here);
		Last = Here;
		while ( Packets.Num() > 1 && Packets(0).End <= Here )
		{
			Applied = Packets(0).T;
			Packets.Remove(0);
		}
		if ( Packets.Num() && Packets(0).End <= Here )
			Applied = Packets(0).T;
		const DOUBLE Clock = D->Time.GetDouble() + TakeAhead;
		DOUBLE Now = Clock;
		if ( ByFrames(D) )
		{
			if ( Applied != AppliedOf )
			{
				AppliedOf = Applied;
				AppliedAt = Clock;
			}
			Now = Applied + Max(Clock - AppliedAt, 0.0);
		}
		DOUBLE Usual = 0.0;
		for ( INT i = 0; i < Tracks.Num(); i++ )
			Usual = Max(Usual, Min(Tracks(i)->Step, 0.1));
		ReadTo(D->ServerConnection, Now + HalfLean(Usual) + 0.02);
		if ( ByFrames(D) )
		{
			// (no further than the packet that is still to come)
			INT i = 0;
			while ( i < Packets.Num() && Packets(i).End <= Here )
				i++;
			if ( i < Packets.Num() )
				Now = Min(Now, Packets(i).T);
			FramesNow = Now;
		}

		const DOUBLE LevelNow = L->TimeSeconds.GetDouble();
		if ( Abs(Clock - ClockBefore) > 0.0000001 )
			bStands = 0;
		else if ( LevelNow > LevelBefore )
			bStands = 1;
		ClockBefore = Clock;
		LevelBefore = LevelNow;

		// the player who is watched, if he has a history of IG+'s
		FTrack* Seen = nullptr;

		// those the game no longer has, and notes too old to count
		for ( INT i = Tracks.Num() - 1; i >= 0; i-- )
		{
			FTrack* K = Tracks(i);
			UActorChannel* Ch = Cast<UActorChannel>(D->ServerConnection->Channels[K->Ch]);
			if ( !Ch || Ch->Actor != K->Pawn || K->Pawn->bDeleteMe )
			{
				delete K;
				Tracks.Remove(i);
				continue;
			}
			INT Old = 0;
			while ( Old < K->Notes.Num() - 2 && K->Notes(Old + 1).T < Now - 0.4 )
				Old++;
			if ( Old )
				K->Notes.Remove(0, Old);
			if ( K->Pawn == V->Actor->ViewTarget && (K->Got & GotPos) )
				Seen = K;
		}
		NoteLifts(Now);
		for ( INT i = 0; i < Tracks.Num(); i++ )
		{
			if ( Seen )
				PutHistory(*Tracks(i), *Seen, Now);
			Place(*Tracks(i), Now, bStands);
		}
		INT Old = 0;
		while ( Old < Ticks.Num() - 1 && Ticks(Old).T < Now - 1.0 )
			Old++;
		if ( Old )
			Ticks.Remove(0, Old);
	}
}

// The demo's time in seconds, in a take that of the picture being made. It
// stands in a pause, and goes on slower in slow motion.
DOUBLE MMDemoNow(ULevel* Level)
{
	UDemoRecDriver* D = Level ? Cast<UDemoRecDriver>(Level->DemoRecDriver) : nullptr;
	if ( !D )
		return 0.0;
	if ( MMPlayers::bOn && MMPlayers::Driver == D && MMPlayers::File && MMPlayers::ByFrames(D) )
		return MMPlayers::FramesNow;
	return D->Time.GetDouble() + MMPlayers::TakeAhead;
}

// Everyone back where the game had him: before the game's update
// (MM_Time.cpp), Level the one it has now.
void MMPlayersBack(ULevel* Level)
{
	if ( MMPlayers::Tracks.Num() )
		MMPlayers::PutBack(Level);
}

// Each frame, in Lock: nothing is kept outside a demo.
void MMPlayersFrame(UViewport* Viewport)
{
	if ( !GMMInDemo )
		MMPlayers::TakeAhead = 0.f;
	if ( MMPlayers::Level && (!GMMInDemo || !Viewport || !Viewport->Actor || Viewport->Actor->XLevel != MMPlayers::Level) )
	{
		MMPlayers::Moved.Empty();
		MMPlayers::Close();
	}
}

UBOOL MMPlayersExec(const TCHAR* Cmd, FOutputDevice& Ar, UViewport* Viewport)
{
	if ( !ParseCommand(&Cmd, TEXT("MOVIEPLAYERS")) )
		return 0;
	if ( ParseCommand(&Cmd, TEXT("FRAME")) )
	{
		MMPlayers::TakeAhead = 0.f;
		Parse(Cmd, TEXT("AHEAD="), MMPlayers::TakeAhead);
		MMPlayers::TakeAhead = Clamp(MMPlayers::TakeAhead, 0.f, 0.5f);
		if ( MMPlayers::bOn && MMDemoPlaying(Viewport) )
			MMPlayers::Frame(Viewport);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("ON")) )
	{
		Parse(Cmd, TEXT("SMOOTH="), MMPlayers::Smooth);
		MMPlayers::Smooth = Clamp(MMPlayers::Smooth, 0, 100);
		MMPlayers::bOn = 1;
		Ar.Logf(TEXT("%ls: players smoothed, %i"), MM_LOG, MMPlayers::Smooth);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("OFF")) )
	{
		MMPlayersBack(Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr);
		MMPlayers::Close();
		MMPlayers::bOn = 0;
		Ar.Logf(TEXT("%ls: players as the demo has them"), MM_LOG);
		return 1;
	}
	Ar.Logf(TEXT("%ls: players smoothed %i, %i known, packets %.4f s apart, read %.3f s ahead, %.3f s back at the start"), MM_LOG,
		MMPlayers::bOn ? MMPlayers::Smooth : -1, MMPlayers::Tracks.Num(), MMPlayers::Step,
		MMPlayers::Packets.Num() ? MMPlayers::Packets(MMPlayers::Packets.Num() - 1).T - MMPlayers::Applied : 0.0, MMPlayers::Back);
	return 1;
}
