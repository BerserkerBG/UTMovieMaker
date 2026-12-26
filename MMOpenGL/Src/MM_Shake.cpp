/*=============================================================================
	MM_Shake.cpp: the view shaken by what blows up or hits near the camera, for
	custom shaders (MM_Shaders.cpp; //@shake in a file).

	WHAT COUNTS as a hit: the effect the game shows where a shot lands. Every
	weapon has one of its own (KindOf), and it is there in every kind of demo and
	in a level, made on the spot by the projectile or sent by the server, while the
	shots themselves are often gone before they can be seen to land. Two need
	more: a pulse ball turns into its own explosion, and Enforcer and Minigun
	leave the same mark, so whoever aims there tells them apart. What is there
	after a seek has been there before and is no hit.

	WHOSE it was, for a shake that only some players' hits make (Shooter), by the
	surest sign there is: the projectile, of which the game sends who fired it; the
	beam of a shock rifle, which starts where the one who fired it stands; the aim,
	of whoever has such a weapon in hand. A hit nobody is found for is nobody's.
	Other custom shaders ask for it as well (MMWhose), and then all of this is kept
	up with no shake on.

	HOW HARD: the strength of the weapon, falling off with the square of the
	distance to the camera and gone at its reach. Strength 1 is a rocket right at
	the camera. Every hit is kept with its own time and strength until it has died
	down, and a picture's shake is worked out from all of them (Eval): it depends
	on the clock and the hits alone. The same demo shakes the same way every time,
	slow motion slows it. Of hits close together the strongest counts in full, and
	each of the others adds less than the one before (Total).

	HOW: the picture is drawn from a camera that is moved and turned (MM_View.cpp).

	A pause shows the view as it is. Held in the middle of a shake it would stand
	crooked. The shake goes on where it was.

	Only where custom shaders are allowed (MMShakeFrame is told by them).
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

namespace MMShake
{
	enum { K_ROCKET, K_FLAKBALL, K_CHUNK, K_BEAM, K_BALL, K_COMBO, K_INSTAGIB, K_BLADE, K_BLADEX, K_BIO, K_PLASMA, K_ENFORCER, K_MINIGUN, K_SNIPER,
		K_MELEE, K_REDEEMER, KINDS, K_BULLET = 100, K_FLESH, K_CRACK };
	static_assert(KINDS == FMMShake::KINDS, "as many weapons as there are settings");
	struct FKind { FLOAT Reach, Length; };
	static const FKind Kind[KINDS] =
	{
		{ 1300, 1 }, { 1300, 1 }, { 700, 1 }, { 1300, 1 }, { 1300, 1 }, { 1800, 1 }, { 1300, 1 }, { 700, 1 }, { 1300, 1 }, { 700, 1 }, { 700, 1 },
		{ 700, 1 }, { 700, 1 }, { 1300, 1 }, { 700, 1 }, { 5000, 2.2f },
	};

	static FMMShake Set;
	static UBOOL    On = 0;               // there is a shake
	static UBOOL    Asks = 0;             // it is to be known whose a hit is

	/*-------------------------------------------------------------------------
		The motion.
	-------------------------------------------------------------------------*/

	enum { CLASSIC, BLAST, RUMBLE, RATTLE, SWAY };

	struct FMotion
	{
		enum { MOST = 24 };
		FLOAT   T;                      // seconds; starts over whenever nothing shakes
		INT     N;
		FLOAT   HT[MOST], HA[MOST], HL[MOST];   // when a hit landed, how strong it is, how long it lasts
		FVector HD[MOST];               // the way it pushes: from the hit to the camera
		// Classic's swing: one for all hits, begun again by each strong one. SwT:
		// when; Sw0 and Ti0: where the swing and the tilt stood then. Wa0: the same
		// for the clock the others wander by. SwD: how long that hit lasts.
		FLOAT   SwT, Sw0, Ti0, Seed, Wa0, SwD;

		static constexpr FLOAT SWINGRATE = 1.4f, TILTRATE = 0.1f;   // radians per root of a millisecond
		static constexpr FLOAT FIRSTMS = 20.0f, ROOTFIRST = 4.472136f;   // the first jolt holds this long; its root

		static FLOAT Ease() { return Set.Ease; }

		static FLOAT Fade(FLOAT X, FLOAT From)
		{
			if ( X <= From )
				return 1.0f;
			X = (1.0f - X) / (1.0f - From);
			return X * X * (3.0f - 2.0f * X);
		}

		// How long a hit of strength A lasts, without Ease.
		static FLOAT Lasts(FLOAT A, FLOAT Len)
		{
			switch ( Set.Motion )
			{
				case CLASSIC: return 0.467f * Len * Max(A, 0.3f);     // (the weaker, the sooner it is not worth showing)
				case BLAST:   return 0.62f * Len;
				case RUMBLE:  return 0.85f * Len * (0.55f + 0.45f * Min(A, 2.0f));
				case RATTLE:  return 0.36f * Len * (0.55f + 0.45f * Min(A, 2.0f));
			}
			return 2.2f * Len * (0.55f + 0.45f * Min(A, 2.0f));
		}

		// How much of a hit of strength A is left S seconds after it. Ease leaves the
		// hit itself as it is, and what follows dies down over a longer time.
		static FLOAT Envelope(FLOAT S, FLOAT A, FLOAT Len)
		{
			if ( S < 0.0f )
				return 0.0f;
			const FLOAT D = Lasts(A, Len), All = D * (1.0f + 2.0f * Ease());
			if ( S >= All )
				return 0.0f;
			FLOAT Rise = 1.0f, Hold = 0.7f, E = 0.0f;
			switch ( Set.Motion )
			{
				case CLASSIC:
					Hold = 0.45f;
					if ( S < D )
						E = Fade(S / D, 0.6f) / Max(1.0f, S * 1000.0f / (FIRSTMS * Len));
					break;
				case BLAST:
					Hold = 0.5f;
					if ( S < D )
						E = Fade(S / D, 0.5f) * appExp(-S / (0.14f * Len));
					break;
				case RUMBLE: Rise = Min(1.0f, 0.25f + 0.75f * S / 0.03f); break;
				case RATTLE: Rise = Min(1.0f, 0.25f + 0.75f * S / 0.008f); break;
				default:     Rise = Min(1.0f, 0.25f + 0.75f * S / 0.1f); break;
			}
			if ( Set.Motion >= RUMBLE && S < D )
				E = Square(1.0f - S / D) * Rise;
			if ( Ease() <= 0.0f )
				return E;
			const FLOAT X = Square(1.0f - S / All) * Rise;
			if ( X > E )
				E += (X - E) * (1.0f - appExp(-Ease() * Hold));
			return E;
		}

		// S seconds after a hit that lasts D, as its swing counts them: slower and
		// slower with Ease.
		static FLOAT Slowed(FLOAT S, FLOAT D)
		{
			if ( Ease() <= 0.0f || D <= 0.0f )
				return S;
			D /= Ease();
			return D * appLoge(1.0f + S / D);
		}

		static FLOAT Total(FLOAT Sum, FLOAT Most)
		{
			if ( Set.Limit <= 1.0f || Sum <= Most )
				return Most;
			return Most * (1.0f + (Set.Limit - 1.0f) * (1.0f - appExp(-0.45f * Set.Build * (Sum - Most) / Most)));
		}

		FLOAT Root() const { return appSqrt(Max((T - SwT) * 1000.0f, FIRSTMS)) - ROOTFIRST; }
		FLOAT Swing() const { return Sw0 + SWINGRATE * Set.Speed * Root(); }
		FLOAT Tilt() const { return Ti0 + TILTRATE * Set.Speed * Root(); }

		void Clear() { N = 0; T = 0.0f; }
		void Step(FLOAT Dt) { if ( N > 0 ) T += Max(Dt, 0.0f); }

		// A hit of strength A, now. Dir: from it to the camera. NewSeed, 0 to 1: no
		// two shakes start alike, and the same one always does.
		void Kick(FLOAT A, const FVector& Dir, FLOAT Len, FLOAT NewSeed)
		{
			if ( A <= 0.0005f )
				return;
			Len = Clamp(Len, 0.05f, 20.0f);
			INT k = 0;
			if ( N == 0 )
			{
				T = SwT = Wa0 = 0.0f;
				Seed = NewSeed;
				SwD = Lasts(A, Len);
				Sw0 = SWINGRATE * (Seed * 360.0f + ROOTFIRST);
				Ti0 = TILTRATE * (Seed * 360.0f + ROOTFIRST);
			}
			else
			{
				FLOAT Left = 1.0e6f, Most = 0.0f;
				for ( INT i = 0; i < N; i++ )
				{
					const FLOAT E = HA[i] * Envelope(T - HT[i], HA[i], HL[i]);
					Most = Max(Most, E);
					if ( E < Left )
					{
						Left = E;
						k = i;
					}
				}
				// One as strong as half of what is still going on starts the swing over,
				// fast again, from where it stands; a weaker one leaves it be.
				if ( A >= 0.5f * Most )
				{
					Sw0 = Swing();
					Ti0 = Tilt();
					Wa0 += Slowed(T - SwT, SwD);
					SwT = T;
					SwD = Lasts(A, Len);
				}
			}
			if ( N < MOST )
				k = N++;                // (no room: the one least felt makes way)
			HT[k] = T;
			HA[k] = A;
			HL[k] = Len;
			HD[k] = Dir;
		}

		// A smooth wandering between about -1 and 1, F swings a second.
		FLOAT Wander(FLOAT F, FLOAT Ch) const
		{
			const FLOAT X = (Wa0 + Slowed(T - SwT, SwD)) * F * 6.283185f, P = Seed * 40.0f + Ch * 2.4f;
			return 0.58f * appSin(X + P) + 0.32f * appSin(X * 1.73f + P * 1.9f + 1.0f) + 0.24f * appSin(X * 2.61f + P * 0.7f + 4.0f);
		}

		// Every way at once: Side and Up in the game's units, Turn and Lean in degrees.
		void Shiver(FLOAT G, FLOAT F, FLOAT Side, FLOAT Up, FLOAT Turn, FLOAT Lean, FVector& P, FVector& R) const
		{
			F *= Set.Speed;
			P = FVector(G * Side * Wander(F, 1.0f), G * Side * Wander(F * 1.09f, 2.0f), G * Up * Wander(F * 1.17f, 3.0f));
			R = FVector(G * Turn * Wander(F * 0.93f, 4.0f), G * Turn * Wander(F * 0.87f, 5.0f), G * Lean * Wander(F * 0.81f, 6.0f));
		}

		// The picture's shake: P in the game's units, R the pitch, yaw and roll in
		// degrees. Ahead and Right: the camera's. False: all has died down.
		UBOOL Eval(const FVector& Ahead, const FVector& Right, FVector& P, FVector& R)
		{
			FLOAT E[MOST], Sum = 0.0f, Most = 0.0f;
			P = R = FVector(0, 0, 0);
			INT k = 0;
			for ( INT i = 0; i < N; i++ )
			{
				const FLOAT S = HA[i] * Envelope(T - HT[i], HA[i], HL[i]);
				if ( S <= 0.0f && T > HT[i] )
					continue;
				HT[k] = HT[i];
				HA[k] = HA[i];
				HL[k] = HL[i];
				HD[k] = HD[i];
				E[k++] = S;
				Sum += S;
				Most = Max(Most, S);
			}
			N = k;
			if ( N == 0 )
				T = 0.0f;
			if ( Sum <= 0.0f )
				return 0;
			const FLOAT G = Total(Sum, Most);
			switch ( Set.Motion )
			{
				case CLASSIC:
					P.Z = G * 27.3f * appSin(Swing());
					R.Z = G * (7.0f * appSin(Tilt()) - 3.5f);
					break;
				case BLAST:
					// each hit pushes its own way and swings back on its own time
					for ( INT i = 0; i < N; i++ )
					{
						const FLOAT S = Slowed(T - HT[i], Lasts(HA[i], HL[i])) * Set.Speed;
						const FLOAT X = E[i] * appSin(S * 34.0f), Y = E[i] * appSin(S * 41.0f), F = HD[i] | Ahead, W = HD[i] | Right;
						P += HD[i] * (X * 32.0f);
						R += FVector(-F * Y * 2.4f, W * Y * 1.8f, W * Y * 6.0f);
					}
					P = P * (G / Sum) + FVector(0, 0, G * 2.2f * Wander(17.0f * Set.Speed, 1.0f));
					R = R * (G / Sum) + FVector(0.35f * Wander(14.0f * Set.Speed, 2.0f), 0.30f * Wander(13.0f * Set.Speed, 3.0f), 1.2f * Wander(12.0f * Set.Speed, 4.0f)) * G;
					break;
				case RUMBLE: Shiver(G, 6.5f, 16.0f, 20.0f, 1.4f, 3.6f, P, R); break;
				case RATTLE: Shiver(G, 17.0f, 13.0f, 16.0f, 1.5f, 3.2f, P, R); break;
				default:     Shiver(G, 1.35f, 20.0f, 24.0f, 2.3f, 5.5f, P, R); break;
			}
			return 1;
		}
	};
	static FMotion Hits, Trial;           // the game's, on its clock; and the test shots', on their own
	static DOUBLE  Clock = 0.0;           // seconds the hits' clock has run

	/*-------------------------------------------------------------------------
		The hits.
	-------------------------------------------------------------------------*/

	enum { MOST_NEW = 32, MOST_SEEN = 512, MOST_SHOTS = 128, MOST_MEN = 64, MOST_PAST = 64 };
	struct FNew { INT Kind; FVector At; };
	static FNew New[MOST_NEW];
	static INT  NumNew = 0;

	// The effects there are, to tell the new ones.
	struct FSeen { AActor* Of; FName Name; INT Pic; };
	static TArray<FSeen> Seen;
	static INT Pic = 0;

	// A projectile, until a moment after it is gone.
	struct FShot { AActor* Of; FName Name; INT Makes; APlayerReplicationInfo* By; FVector At, Vel; DOUBLE Last; INT Pic; UBOOL Burst; };
	static TArray<FShot> Shots;

	// Whose weapon has flashed when.
	struct FMan { APawn* P; AWeapon* W; BYTE Flash; DOUBLE Fired; INT Pic; };
	static TArray<FMan> Men;

	// Where the one who recorded the demo was and looked lately: what his shot hit
	// can come back from the server only after his ping.
	struct FPast { DOUBLE T; FVector Eye, Dir; };
	static FPast  Past[MOST_PAST];
	static INT    NextPast = 0;
	static APawn* Rec = nullptr;

	static UBOOL IsKind(const AActor* A, const TCHAR* Name)
	{
		for ( UClass* C = A->GetClass(); C; C = C->GetSuperClass() )
			if ( !appStricmp(C->GetName(), Name) )
				return 1;
		return 0;
	}

	// What an actor's class is to this: the kind of hit its effect shows (0 and up,
	// K_...), NOT nothing, or, for a projectile, the hits it can make, a bit each.
	enum { NOT = -1 };
	struct FName2 { const TCHAR* Name; INT Is; };
	static INT KindOf(UClass* Of, UBOOL Shot)
	{
		static const FName2 Effects[] =
		{
			// (those that go with another one - a fireball's sparks, a combo's second ring - are none of their own)
			{ TEXT("UT_RingExplosion4"), NOT }, { TEXT("UT_ComboRing"), K_COMBO }, { TEXT("UT_SuperRing2"), K_INSTAGIB }, { TEXT("UT_SuperRing"), NOT },
			{ TEXT("UT_RingExplosion5"), K_BEAM }, { TEXT("UT_RingExplosion"), K_BALL },
			{ TEXT("UT_SpriteBallChild"), NOT }, { TEXT("SuperShockExplo"), NOT }, { TEXT("UT_SpriteBallExplosion"), K_ROCKET },
			{ TEXT("UT_FlameExplosion"), K_FLAKBALL }, { TEXT("FlameExplosion"), K_FLAKBALL }, { TEXT("RipperPulse"), K_BLADEX }, { TEXT("ShockWave"), K_REDEEMER },
			{ TEXT("UT_GreenGelPuff"), K_BIO }, { TEXT("ImpactMark"), K_MELEE }, { TEXT("SawHit"), K_MELEE }, { TEXT("UT_HeavyWallHitEffect"), K_SNIPER },
			{ TEXT("UT_WallHit"), K_BULLET }, { TEXT("UT_BigBloodHit"), NOT }, { TEXT("UT_BloodHit"), K_FLESH }, { TEXT("WallCrack"), K_CRACK }, { TEXT("SmallSpark"), K_CRACK },
		};
		static const FName2 Projectiles[] =
		{
			{ TEXT("UTChunk"), 1 << K_CHUNK }, { TEXT("PlasmaSphere"), 1 << K_PLASMA }, { TEXT("ShockProj"), (1 << K_BALL) | (1 << K_COMBO) },
			{ TEXT("RocketMk2"), 1 << K_ROCKET }, { TEXT("UT_Grenade"), 1 << K_ROCKET }, { TEXT("FlakSlug"), 1 << K_FLAKBALL },
			{ TEXT("Razor2"), (1 << K_BLADE) | (1 << K_BLADEX) }, { TEXT("UT_BioGel"), 1 << K_BIO }, { TEXT("WarShell"), 1 << K_REDEEMER },
			{ TEXT("TranslocatorTarget"), 0 }, { TEXT("PBolt"), 0 }, { TEXT("UT_ShellCase"), 0 }, { TEXT("ShellCase"), 0 }, { TEXT("MTracer"), 0 }, { TEXT("Projectile"), 65535 },
		};
		const FName2* List = Shot ? Projectiles : Effects;
		const INT Num = Shot ? ARRAY_COUNT(Projectiles) : ARRAY_COUNT(Effects);
		for ( UClass* C = Of; C; C = C->GetSuperClass() )
			for ( INT i = 0; i < Num; i++ )
				if ( !appStricmp(C->GetName(), List[i].Name) )
					return List[i].Is;
		return Shot ? 0 : NOT;
	}

	// The same for a class looked up before: there are few of them, and many actors.
	static INT Kinds(UClass* C, UBOOL Shot)
	{
		struct FKnown { UClass* C; FName Name; INT Is; };
		static FKnown Known[2][1024];
		FKnown& K = Known[Shot][((size_t)C >> 6) & 1023];
		if ( K.C != C || K.Name != C->GetFName() )
		{
			K.C = C;
			K.Name = C->GetFName();
			K.Is = KindOf(C, Shot);
		}
		return K.Is;
	}

	static UBOOL Flag(AActor* A, const TCHAR* Name)
	{
		UBoolProperty* P = FindField<UBoolProperty>(A->GetClass(), Name);
		return P && (*(BITFIELD*)((BYTE*)A + P->Offset) & P->BitMask) != 0;
	}

	static void AddHit(INT K, const FVector& At)
	{
		if ( NumNew < MOST_NEW )
		{
			New[NumNew].Kind = K;
			New[NumNew++].At = At;
		}
	}

	static UBOOL IsMan(const APawn* P)
	{
		return P->PlayerReplicationInfo && !P->bDeleteMe && !P->PlayerReplicationInfo->bIsSpectator;
	}

	static FVector EyeOf(const APawn* P)
	{
		return P->Location + FVector(0, 0, P->EyeHeight != 0.0f ? P->EyeHeight : P->BaseEyeHeight);
	}

	// What has appeared in the level since the last picture. Again: the demo is
	// somewhere else than it was, and what is there has been there before.
	static void Gather(UViewport* V, UBOOL Again)
	{
		ULevel* L = V->Actor->XLevel;
		Pic++;
		NumNew = 0;
		if ( Again )
		{
			Seen.Empty();
			Shots.Empty();
			Men.Empty();
			appMemzero(Past, sizeof(Past));
		}
		Rec = nullptr;
		if ( UObjectProperty* P = FindField<UObjectProperty>(V->Actor->GetClass(), TEXT("PlayerLinked")) )
			Rec = Cast<APawn>(*(UObject**)((BYTE*)V->Actor + P->Offset));
		for ( INT n = 0; n < L->Actors.Num(); n++ )
		{
			AActor* A = L->Actors(n);
			if ( !A || A->bDeleteMe )
				continue;
			if ( A->IsA(AProjectile::StaticClass()) )
			{
				const INT Makes = Kinds(A->GetClass(), 1);
				if ( !Makes )
					continue;
				INT i = 0;
				while ( i < Shots.Num() && (Shots(i).Of != A || Shots(i).Name != A->GetFName()) )
					i++;
				const UBOOL Burst = Makes == 1 << K_PLASMA && Flag(A, TEXT("bExplosionEffect"));
				if ( i == Shots.Num() )
				{
					if ( i == MOST_SHOTS )
						continue;
					Shots.AddZeroed();
					Shots(i).Of = A;
					Shots(i).Name = A->GetFName();
					Shots(i).Makes = Makes;
					Shots(i).Burst = Burst;
				}
				FShot& S = Shots(i);
				S.At = A->Location;
				S.Vel = A->Velocity;
				S.Last = Clock;
				S.Pic = Pic;
				if ( !S.By && A->Instigator )
					S.By = A->Instigator->PlayerReplicationInfo;
				if ( Burst && !S.Burst )
					AddHit(K_PLASMA, A->Location);
				S.Burst = Burst;
			}
			else if ( A->IsA(APawn::StaticClass()) )
			{
				APawn* P = (APawn*)A;
				if ( !Asks || !P->Weapon || !P->PlayerReplicationInfo )
					continue;
				INT i = 0;
				while ( i < Men.Num() && Men(i).P != P )
					i++;
				if ( i == Men.Num() )
				{
					if ( i == MOST_MEN )
						continue;
					Men.AddZeroed();
					Men(i).P = P;
					Men(i).Fired = -10.0;
				}
				FMan& M = Men(i);
				if ( M.W == P->Weapon && (M.Flash != P->Weapon->FlashCount || P->Weapon->bSteadyFlash3rd) )
					M.Fired = Clock;
				M.W = P->Weapon;
				M.Flash = P->Weapon->FlashCount;
				M.Pic = Pic;
			}
			else if ( !A->bStatic )
			{
				const INT K = Kinds(A->GetClass(), 0);
				if ( K < 0 )
					continue;
				INT i = 0;
				while ( i < Seen.Num() && (Seen(i).Of != A || Seen(i).Name != A->GetFName()) )
					i++;
				if ( i < Seen.Num() )
				{
					Seen(i).Pic = Pic;
					continue;
				}
				if ( i == MOST_SEEN )
					continue;
				Seen.AddZeroed();
				Seen(i).Of = A;
				Seen(i).Name = A->GetFName();
				Seen(i).Pic = Pic;
				if ( Again )
					continue;
				if ( K != K_CRACK )
				{
					AddHit(K, A->Location);
					continue;
				}
				// A blade and a flak chunk crack the wall alike: whichever is there.
				for ( INT s = 0; s < Shots.Num(); s++ )
					if ( (Shots(s).Makes & ((1 << K_CHUNK) | (1 << K_BLADE))) && Shots(s).Makes != 65535 && Clock - Shots(s).Last < 0.35
						&& (Shots(s).At - A->Location).SizeSquared() < 60.0f * 60.0f )
					{
						AddHit(Shots(s).Makes == 1 << K_CHUNK ? K_CHUNK : K_BLADE, A->Location);
						break;
					}
			}
		}
		for ( INT i = Seen.Num() - 1; i >= 0; i-- )
			if ( Seen(i).Pic != Pic )
				Seen.Remove(i);
		for ( INT i = Shots.Num() - 1; i >= 0; i-- )
			if ( Shots(i).Pic != Pic && (Clock - Shots(i).Last > 0.5 || Clock < Shots(i).Last) )
				Shots.Remove(i);
		for ( INT i = Men.Num() - 1; i >= 0; i-- )
			if ( Men(i).Pic != Pic )
				Men.Remove(i);
		if ( Rec && Abs(Clock - Past[(NextPast + MOST_PAST - 1) % MOST_PAST].T) >= 0.008 )
		{
			FPast& P = Past[NextPast];
			P.T = Clock;
			P.Eye = EyeOf(Rec);
			P.Dir = Rec->ViewRotation.Vector();
			NextPast = (NextPast + 1) % MOST_PAST;
		}
		if ( Again )
			NumNew = 0;
	}

	/*-------------------------------------------------------------------------
		Whose a hit is.
	-------------------------------------------------------------------------*/

	// Is W a weapon that makes hits of kind K?
	static UBOOL Fits(const AWeapon* W, INT K)
	{
		static const TCHAR* const Of[KINDS][2] =
		{
			{ TEXT("UT_Eightball"), TEXT("Eightball") }, { TEXT("UT_FlakCannon"), TEXT("FlakCannon") }, { TEXT("UT_FlakCannon"), TEXT("FlakCannon") },
			{ TEXT("ShockRifle"), TEXT("ASMD") }, { TEXT("ShockRifle"), TEXT("ASMD") }, { TEXT("ShockRifle"), TEXT("ASMD") }, { TEXT("ShockRifle"), TEXT("ASMD") },
			{ TEXT("Ripper"), TEXT("Razorjack") }, { TEXT("Ripper"), TEXT("Razorjack") }, { TEXT("UT_BioRifle"), TEXT("GESBioRifle") }, { TEXT("PulseGun"), TEXT("Stinger") },
			{ TEXT("Enforcer"), TEXT("AutoMag") }, { TEXT("Minigun2"), TEXT("Minigun") }, { TEXT("SniperRifle"), TEXT("Rifle") }, { TEXT("ImpactHammer"), TEXT("ChainSaw") },
			{ TEXT("WarheadLauncher"), TEXT("WarheadLauncher") },
		};
		return W && K >= 0 && K < KINDS && (IsKind(W, Of[K][0]) || IsKind(W, Of[K][1]));
	}

	// The kind of hit a gun makes whose bullet marked a wall (K_BULLET) or a player.
	static INT KindOfGun(const AWeapon* W, INT K)
	{
		if ( Fits(W, K_MINIGUN) )
			return K_MINIGUN;
		if ( Fits(W, K_ENFORCER) )
			return K_ENFORCER;
		if ( K == K_FLESH && Fits(W, K_SNIPER) )
			return K_SNIPER;
		return K == K_FLESH && Fits(W, K_CHUNK) ? (INT)K_CHUNK : -1;
	}

	static FLOAT Between(const FVector& A, const FVector& B)
	{
		return appAtan2((A ^ B).Size(), A | B) * 180.0f / PI;
	}

	// How many degrees P looks past D. A demo has everybody's view only if the
	// server recorded it. In the others his body tells: it turns with his view, and
	// tilts with it a little way.
	static FLOAT LooksOff(const APawn* P, FVector D)
	{
		FRotator R = P->ViewRotation;
		if ( Abs((SWORD)(R.Yaw - P->Rotation.Yaw)) > 900 )
		{
			R = P->Rotation;
			if ( Abs((SWORD)R.Pitch) > 3800 )
			{
				D.Z = 0.0f;
				R.Pitch = 0;
			}
		}
		return Between(D, R.Vector());
	}

	// The recorder, as he looked when what he shot at had yet to come back.
	static FLOAT LookedOff(const FVector& At)
	{
		FLOAT Least = 180.0f;
		const FLOAT Ping = Rec->PlayerReplicationInfo ? Rec->PlayerReplicationInfo->Ping / 1000.0f : 0.0f;
		for ( INT i = 0; i < MOST_PAST; i++ )
		{
			const FLOAT Ago = (FLOAT)(Clock - Past[i].T);
			if ( Past[i].T > 0.0 && Ago >= 0.0f && Abs(Ago - Ping) <= 0.04f )
				Least = Min(Least, Between(At - Past[i].Eye, Past[i].Dir));
		}
		return Least;
	}

	// The projectile that was there: the nearest of those that make such hits, each
	// taken on from where it was last seen.
	static APlayerReplicationInfo* ByShot(INT& K, const FVector& At)
	{
		const INT Bit = 1 << (K == K_FLESH ? (INT)K_CHUNK : K);
		FLOAT Best = K == K_FLESH || K == K_CHUNK ? 60.0f : 150.0f;
		const FShot* Found = nullptr;
		for ( INT i = 0; i < Shots.Num(); i++ )
		{
			const FShot& S = Shots(i);
			if ( !(S.Makes & Bit) || Clock - S.Last > 0.35 )
				continue;
			const FVector Way = S.Vel * (FLOAT)(Clock - S.Last + 0.05);
			const FLOAT Len = Way.SizeSquared();
			const FLOAT D = (At - S.At - (Len > 0.01f ? Way * Clamp(((At - S.At) | Way) / Len, 0.0f, 1.0f) : FVector(0, 0, 0))).Size();
			if ( D < Best )
			{
				Best = D;
				Found = &S;
			}
		}
		if ( !Found )
			return nullptr;
		if ( K == K_FLESH && Found->By )
			K = K_CHUNK;
		return Found->By;
	}

	// The beam that leads there. It is a row of pieces: the first to appear, which is
	// the furthest from what it hit, is where it was fired from.
	static APlayerReplicationInfo* ByBeam(ULevel* L, const FVector& At)
	{
		FLOAT Far = 0.0f;
		FVector Start(0, 0, 0);
		for ( INT n = 0; n < L->Actors.Num(); n++ )
		{
			AActor* E = L->Actors(n);
			// (they fade as they age)
			if ( !E || E->bDeleteMe || E->bHidden || E->bStatic || E->ScaleGlow < 0.7f || FString(E->GetClass()->GetName()).Caps().InStr(TEXT("BEAM")) < 0 )
				continue;
			const FVector D = At - E->Location, X = E->Rotation.Vector();
			const FLOAT Along = D | X;
			if ( Along > Far && (D - X * Along).Size() < 40.0f + 0.03f * Along )
			{
				Far = Along;
				Start = E->Location;
			}
		}
		if ( Far <= 0.0f )
			return nullptr;
		FLOAT Near = 200.0f;
		APawn* Best = nullptr;
		for ( INT i = 0; i < Men.Num(); i++ )
		{
			APawn* P = Men(i).P;
			const FLOAT D = (EyeOf(P) - Start).Size() + (Fits(P->Weapon, K_BEAM) ? 0.0f : 80.0f);
			if ( IsMan(P) && D < Near )
			{
				Near = D;
				Best = P;
			}
		}
		return Best ? Best->PlayerReplicationInfo : nullptr;
	}

	// Who has a weapon for it in hand and looks there best, in degrees.
	static APlayerReplicationInfo* ByAim(INT& K, const FVector& At)
	{
		FLOAT Least = 30.0f;
		const APawn* Best = nullptr;
		INT KBest = -1;
		for ( INT i = 0; i < Men.Num(); i++ )
		{
			const APawn* P = Men(i).P;
			const INT KP = K >= K_BULLET ? KindOfGun(P->Weapon, K) : K;
			if ( !IsMan(P) || !Fits(P->Weapon, KP) )
				continue;
			const FVector D = At - EyeOf(P);
			const FLOAT Dist = D.Size();
			FLOAT Off;
			if ( KP == K_MELEE )
			{
				if ( Dist > 250.0f )
					continue;
				Off = Dist * 0.1f;
			}
			else
			{
				if ( Dist < 60.0f )
					continue;             // (the one who was hit)
				Off = LooksOff(P, D);
				if ( P == Rec )
					Off = Min(Off, LookedOff(At));
				if ( Off > 25.0f )
					continue;
			}
			if ( Clock - Men(i).Fired >= 0.2 )
				Off += 6.0f;
			if ( Off < Least )
			{
				Least = Off;
				Best = P;
				KBest = KP;
			}
		}
		if ( !Best )
			return nullptr;
		K = KBest;
		return Best->PlayerReplicationInfo;
	}

	// Whose hit it is, or null. K comes back as the weapon's, where the effect left it
	// open.
	static APlayerReplicationInfo* Whose(ULevel* L, INT& K, const FVector& At)
	{
		APlayerReplicationInfo* By = nullptr;
		if ( K < KINDS || K == K_FLESH )
			By = ByShot(K, At);
		if ( !By && (K == K_BEAM || K == K_INSTAGIB || K == K_BALL || K == K_COMBO) )
			By = ByBeam(L, At);
		return By ? By : ByAim(K, At);
	}

	// Does the hit shake the view?
	static UBOOL Counts(UViewport* V, INT& K, const FVector& At)
	{
		ULevel* L = V->Actor->XLevel;
		const APlayerReplicationInfo* By = Whose(L, K, At);
		if ( !By )
			return 0;
		if ( Set.Who == 1 )
			return By == (Rec ? Rec->PlayerReplicationInfo : V->Actor->PlayerReplicationInfo);
		return MMPlayerNamed(L, Set.Names, By);
	}

	// Who fired the bullet that hit At, when all hits count: whoever has such a weapon
	// and faces it best. Fallback when nobody does.
	static INT BulletKind(ULevel* L, const FVector& At, INT Fallback)
	{
		FLOAT Best = 0.94f;
		INT Found = Fallback;
		for ( INT n = 0; n < L->Actors.Num(); n++ )
		{
			if ( !L->Actors(n) || !L->Actors(n)->IsA(APawn::StaticClass()) )
				continue;
			const APawn* P = (APawn*)L->Actors(n);
			if ( !P->Weapon || P->Health <= 0 )
				continue;
			const INT K = KindOfGun(P->Weapon, K_FLESH);
			if ( K < 0 )
				continue;
			FVector D = At - P->Location;
			D.Z = 0.0f;
			const FLOAT A = D.SafeNormal() | FRotator(0, P->Rotation.Yaw, 0).Vector();
			if ( A > Best )
			{
				Best = A;
				Found = K;
			}
		}
		return Found;
	}

	// The same hit twice: a mod may let a player's own machine show his shot at once
	// and the server show it again a moment later, and his demo holds both.
	static UBOOL Twice(INT K, const FVector& At)
	{
		static FVector LastAt[KINDS];
		static DOUBLE  LastT[KINDS] = {};
		const UBOOL Beams = K == K_BEAM || K == K_INSTAGIB || K == K_BALL || K == K_SNIPER;
		const FLOAT Within = K == K_COMBO ? 0.4f : 0.25f, Near = K == K_COMBO ? 400.0f : Beams ? 40.0f : 0.0f;
		const UBOOL Is = Near > 0.0f && LastT[K] > 0.0 && Clock >= LastT[K] && Clock - LastT[K] < Within && (At - LastAt[K]).Size() < Near;
		LastAt[K] = At;
		LastT[K] = Clock;
		return Is;
	}

	/*-------------------------------------------------------------------------
		The camera.
	-------------------------------------------------------------------------*/

	static void AxesOf(const FRotator& R, FVector& X, FVector& Y, FVector& Z)
	{
		const FCoords C = GMath.UnitCoords / R;
		X = C.XAxis;
		Y = C.YAxis;
		Z = C.ZAxis;
	}

	static void Turn(FVector& A, FVector& B, FLOAT Degrees)
	{
		const FLOAT S = appSin(Degrees * PI / 180.0f), C = appCos(Degrees * PI / 180.0f);
		const FVector Was = A;
		A = A * C + B * S;
		B = B * C - Was * S;
	}

	// Is this view to be shaken?
	static UBOOL Shakes(const UViewport* V)
	{
		const APlayerPawn* P = V->Actor;
		const AActor* Of = P->ViewTarget ? P->ViewTarget : P;
		const UBOOL Free = Of == P ? !P->PlayerReplicationInfo || P->PlayerReplicationInfo->bIsSpectator || GMMInDemo : !Of->IsA(APawn::StaticClass());
		return Free ? Set.Free : Set.Eyes;
	}

	static UBOOL Shake(UViewport* V, FVector& L, FRotator& R)
	{
		ULevel* Level = V->Actor->XLevel;
		for ( INT i = 0; i < NumNew; i++ )
		{
			INT K = New[i].Kind;
			const FVector At = New[i].At;
			if ( Set.Who && !Counts(V, K, At) )
				continue;
			if ( K >= K_BULLET )
				K = BulletKind(Level, At, K == K_BULLET ? (INT)K_MINIGUN : -1);
			if ( K < 0 || Set.Kind[K] <= 0.0f || Twice(K, At) )
				continue;
			const FLOAT Reach = Kind[K].Reach * Set.Reach, D = (L - At).Size();
			if ( D >= Reach )
				continue;
			FLOAT A = Square(1.0f - D / Reach) * Set.Kind[K];
			FCheckResult Hit(1.0f);
			if ( Set.Walls < 1.0f && !Level->SingleLineCheck(Hit, V->Actor, At, L, TRACE_Level) )
				A *= Set.Walls;
			// (not the same for every hit, and the same for the same one)
			const FLOAT F = Abs(At.X * 0.0137f + At.Y * 0.0231f + At.Z * 0.0419f);
			Hits.Kick(A, (L - At).SafeNormal(), Kind[K].Length * Set.Length, F - appFloor(F));
		}
		NumNew = 0;
		if ( !Shakes(V) || (!Hits.N && !Trial.N) )
			return 0;
		FVector X, Y, Z, P, T, P2, T2;
		AxesOf(R, X, Y, Z);
		const UBOOL Still = Level->GetLevelInfo()->Pauser.Len() > 0;
		UBOOL Any = !Still && Hits.Eval(X, Y, P, T);
		if ( !Any )
			P = T = FVector(0, 0, 0);
		if ( Trial.Eval(X, Y, P2, T2) )
		{
			P += P2;
			T += T2;
			Any = 1;
		}
		if ( !Any )
			return 0;
		// Zoomed in, the same push and turn would throw the picture about.
		const FLOAT Zoom = Clamp<FLOAT>(appTan(Clamp(V->Actor->FovAngle, 1.0f, 170.0f) * PI / 360.0f), 0.1f, 1.0f);
		P *= Set.Strength * Set.Move * Zoom;
		T *= Set.Strength * Set.Turn;
		// (up to the wall, if one is in the way)
		FCheckResult Hit(1.0f);
		const FLOAT Way = P.Size();
		if ( Way > 0.01f && Level->Model->PointRegion(Level->GetLevelInfo(), L).ZoneNumber != 0
			&& !Level->SingleLineCheck(Hit, V->Actor, L + P * ((Way + 8.0f) / Way), L, TRACE_Level | TRACE_Movers) )
			P *= Clamp((Hit.Time * (Way + 8.0f) - 8.0f) / Way, 0.0f, 1.0f);
		L += P;
		Turn(X, Z, T.X * Zoom);
		Turn(X, Y, T.Y * Zoom);
		Turn(Y, Z, -T.Z);
		R = FCoords(FVector(0, 0, 0), X, Y, Z).OrthoRotation();
		return 1;
	}
}

// The picture is about to be drawn from L, looking along R: the hits since the last one
// are felt there, and the camera is moved and turned. False: it stays as it is.
UBOOL MMShakeView(UViewport* V, FVector& L, FRotator& R)
{
	return MMShake::On && MMShake::Shake(V, L, R);
}

UBOOL MMShakeOn()
{
	return MMShake::On;
}

// As a frame starts. S: how it is to shake, or null: not at all. Went: seconds the
// hits' clock has run since the last one, and Trial's. Again: the demo is
// somewhere else than it was. Ask: MMWhose will be asked.
void MMShakeFrame(UViewport* V, const FMMShake* S, FLOAT Went, FLOAT WentTrial, UBOOL Again, UBOOL Ask)
{
	using namespace MMShake;
	if ( !S && On )
	{
		Hits.Clear();
		Trial.Clear();
	}
	if ( !S && !Ask )
	{
		if ( On || Asks )
		{
			NumNew = 0;
			Seen.Empty();
			Shots.Empty();
			Men.Empty();
			On = Asks = 0;
		}
		return;
	}
	Again = Again || !(On || Asks);
	if ( S )
		Set = *S;
	On = S != nullptr;
	Asks = Ask || (S && S->Who);
	if ( Again )
		Hits.Clear();
	Clock += Max(Went, 0.0f);
	if ( On )
	{
		Hits.Step(Went);
		Trial.Step(WentTrial);
	}
	Gather(V, Again);
}

// Whose hit it was that has just left an effect at At, or null: there is no telling.
// Kind: as custom shaders count them (ReadMe.txt, mmHitKind).
APlayerReplicationInfo* MMWhose(ULevel* L, INT Kind, const FVector& At)
{
	using namespace MMShake;
	static const INT Of[] = { -1, K_ROCKET, K_ROCKET, K_FLAKBALL, K_CHUNK, K_BALL, K_BLADEX, K_BIO, K_PLASMA, K_REDEEMER, -1, K_COMBO, K_INSTAGIB, K_BEAM, K_BULLET, K_SNIPER };
	INT K = Kind >= 0 && Kind < ARRAY_COUNT(Of) ? Of[Kind] : -1;
	return Asks && K >= 0 ? Whose(L, K, At) : nullptr;
}

// A test shot: weapon Which's hit a little ahead of the camera.
void MMShakeTest(const TCHAR* Which)
{
	using namespace MMShake;
	static const FName2 Words[] =
	{
		{ TEXT("Rocket"), K_ROCKET }, { TEXT("Grenade"), K_ROCKET }, { TEXT("Flak ball"), K_FLAKBALL }, { TEXT("Shock ball"), K_BALL }, { TEXT("Shock combo"), K_COMBO },
		{ TEXT("Shock beam"), K_BEAM }, { TEXT("Ripper blade"), K_BLADEX }, { TEXT("Bio"), K_BIO }, { TEXT("Pulse ball"), K_PLASMA }, { TEXT("Bullet"), K_MINIGUN },
		{ TEXT("Sniper rifle"), K_SNIPER }, { TEXT("Instagib"), K_INSTAGIB }, { TEXT("Redeemer"), K_REDEEMER },
	};
	for ( INT i = 0; i < ARRAY_COUNT(Words); i++ )
		if ( !appStricmp(Words[i].Name, Which) )
			Trial.Kick(Set.Kind[Words[i].Is] * 0.7f, FRotator(0, 40000, 0).Vector(), Kind[Words[i].Is].Length * Set.Length, appFrand());
}
