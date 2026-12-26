/*=============================================================================
	MM_Time.cpp: frame pacing, the take clock and the texture clock.

	1. Paced limiter (FrameLimit). The stock limiter sleeps "1/rate minus
	   frame time" after each frame, so sleep overshoot accumulates. This one
	   schedules frame n at start + n/rate: high-resolution sleep until just
	   before the deadline, then spin, right before the swap. A frame that
	   misses its deadline restarts the schedule. While on, the game's own
	   limiter is disabled through GetMaxTickRate.

	2. Take clock (MOVIECLOCK <fps>, 0 off). While locked, the engine is
	   ticked by exactly 1/fps per frame regardless of how long frames take,
	   and nothing is paced.

	3. Texture clock. Animated textures with Min/MaxFrameRate follow the
	   viewport's CurrentTime; it is replaced every frame by our own clock,
	   which follows real time (times game speed with TexturesFollowGameSpeed)
	   and advances by the take step (times MOVIETEXRATE) while the take clock
	   is locked. It never jumps back. The other procedural textures (fire,
	   water, wave) are stepped by UTexture::Tick in Engine.dll at 60 Hz of
	   appSecondsNew(); that one call is patched to read the texture clock
	   (MMTexAnim), making up missed steps (up to 60 per tick).

	The engine's Tick and GetMaxTickRate entries in its vtable are replaced
	by ours, which call the originals. Everything is restored when the
	renderer shuts down - and in a net game, as client or host, none of it
	is in place (MMTimeNetGame): no hook, no patch, the take clock off. The
	paced limiter works there all the same, from the renderer alone.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")
#include <algorithm>

#ifdef _WIN32
	#include <windows.h>
#else
	#include <dlfcn.h>
	#include <sys/mman.h>
	#include <time.h>
	#include <unistd.h>
#endif

namespace MMTime
{
	typedef void  (*FTickFn)(UEngine* This, FLOAT DeltaTime);
	typedef FLOAT (*FRateFn)(UEngine* This);

	static DOUBLE   LockStep  = 0.0;      // world seconds per frame while locked; 0 = real time
	static DOUBLE   LockFPS   = 0.0;
	static UBOOL    bPacing   = 0;        // the limiter is on (set by the device every frame)
	static DOUBLE   Next      = 0.0;      // the paced limiter's next deadline (seconds)
	static UEngine* Hooked    = nullptr;
	static void**   TickSlot  = nullptr;
	static void*    RealTick  = nullptr;
	static void**   RateSlot  = nullptr;
	static void*    RealRate  = nullptr;
	static QWORD    LockedFrames = 0;
	static DOUBLE   TexTime  = -1.0;      // the texture clock (seconds); <0: not started
	static DOUBLE   TexReal  = 0.0;       // the real time it last went by
	static DOUBLE   TexPending = 0.0;     // locked steps since the last frame was drawn
	static DOUBLE   TexRate  = 1.0;       // texture seconds per locked second
	static DOUBLE   FilmTime = 0.0;       // seconds of film: real time, in a take the video's own (MMFilmTime)
	static DOUBLE   FilmPending = 0.0;    // what a take has added to it since the last picture
	static DOUBLE   FilmRate = 1.0;       // seconds of the video per locked second
	static ULevel*  LevelOf  = nullptr;   // MOVIELEVELTIME: the level whose clock is kept,
	static FTime    LevelAt;              // and what it stood at
	static DOUBLE   TakePace = 0.0;       // a locked take at most this many times real time (0: as fast as it goes)
	static DOUBLE   RenderTime = -1.0;    // the render clock (MMRenderClock); <0: not started
	// The last frames' swap-to-swap times, for MOVIESTATS.
	static const INT StatMax = 1200;
	static DOUBLE   StatTimes[StatMax];
	static INT      StatCount = 0, StatHead = 0;
	static DOUBLE   StatLast  = 0.0;
#ifdef _WIN32
	static HANDLE   Timer     = nullptr;
	static UBOOL    bHighResTimer = 0;
	static DOUBLE   QpcScale  = 0.0;
#endif

	// Seconds from a steady clock.
	static DOUBLE Now()
	{
#ifdef _WIN32
		LARGE_INTEGER C;
		if (QpcScale == 0.0)
		{
			LARGE_INTEGER F;
			QueryPerformanceFrequency(&F);
			QpcScale = 1.0 / (DOUBLE)F.QuadPart;
		}
		QueryPerformanceCounter(&C);
		return (DOUBLE)C.QuadPart * QpcScale;
#else
		timespec T;
		clock_gettime(CLOCK_MONOTONIC, &T);
		return (DOUBLE)T.tv_sec + (DOUBLE)T.tv_nsec * 1e-9;
#endif
	}

	// Sleep for about this long, never longer. Short waits are left to the spin.
	static void SleepFor(DOUBLE Seconds)
	{
		if (Seconds <= 0.0)
			return;
#ifdef _WIN32
		if (!Timer)
		{
			// A high-resolution timer (Windows 10 1803 and later) wakes within
			// a fraction of a millisecond; the old kind needs the 1 ms system
			// timer and a wider margin.
			Timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
			bHighResTimer = (Timer != nullptr);
			if (!Timer)
				Timer = CreateWaitableTimerW(nullptr, TRUE, nullptr);
		}
		if (Timer)
		{
			LARGE_INTEGER Due;
			Due.QuadPart = -(LONGLONG)(Seconds * 1e7);   // relative, in 100 ns units
			if (SetWaitableTimer(Timer, &Due, 0, nullptr, nullptr, FALSE))
			{
				WaitForSingleObject(Timer, INFINITE);
				return;
			}
		}
		Sleep((DWORD)(Seconds * 1000.0));
#else
		timespec T;
		T.tv_sec  = (time_t)Seconds;
		T.tv_nsec = (long)((Seconds - (DOUBLE)T.tv_sec) * 1e9);
		nanosleep(&T, nullptr);
#endif
	}

	// Hold until this frame's deadline, then set the next one.
	static void Pace(DOUBLE Rate)
	{
		const DOUBLE Period = 1.0 / Rate;
		DOUBLE T = Now();
		if (Next <= 0.0 || T >= Next)
		{
			// First frame, or this one is late: a new schedule from now. (Catching
			// up instead would make the next frame short, which shows as judder;
			// the average rate would stay exact but the motion would not.)
			Next = T + Period;
			return;
		}
#ifdef _WIN32
		const DOUBLE Margin = bHighResTimer ? 0.0010 : 0.0020;
#else
		const DOUBLE Margin = 0.0005;
#endif
		if (Next - T > Margin)
			SleepFor(Next - T - Margin);
		while ((T = Now()) < Next)
		{
#ifdef _WIN32
			YieldProcessor();
#endif
		}
		Next += Period;
	}

	// The moment a frame goes to the swap.
	static void NoteSwap()
	{
		DOUBLE T = Now();
		if (StatLast > 0.0 && T - StatLast < 1.0)
		{
			StatTimes[StatHead] = T - StatLast;
			StatHead = (StatHead + 1) % StatMax;
			StatCount = Min(StatCount + 1, StatMax);
		}
		StatLast = T;
	}

	// A demo's first frames. Loading the level and its packages makes the
	// first frames long, and a demo played by time would jump ahead by them,
	// its first moments never seen. Until ten frames in a row are quick (or
	// 120 frames have gone), no frame moves a new demo on by more than 1/60 s:
	// it plays from its first frame, without a pause.
	static ULevel* SeenLevel = nullptr;
	static INT     Settling  = 0;
	static INT     QuickRun  = 0;

	static UBOOL DemoLevel(ULevel* L)
	{
		UDemoRecDriver* D = (L && L->DemoRecDriver) ? Cast<UDemoRecDriver>(L->DemoRecDriver) : nullptr;
		return D && D->ServerConnection;
	}

	static FLOAT DemoStartStep(UEngine* This, FLOAT DeltaTime)
	{
		UGameEngine* Game = Cast<UGameEngine>(This);
		ULevel* L = Game ? Game->GLevel : nullptr;
		if (L != SeenLevel)
		{
			SeenLevel = L;
			Settling = DemoLevel(L) ? 120 : 0;
			QuickRun = 0;
		}
		if (Settling <= 0)
			return DeltaTime;
		QuickRun = (DeltaTime < 0.05f) ? QuickRun + 1 : 0;
		if (QuickRun >= 10 || !DemoLevel(L))
		{
			Settling = 0;
			return DeltaTime;
		}
		Settling--;
		return Min(DeltaTime, 1.0f / 60.0f);
	}

	// THE SAME TAKE TWICE (MOVIEDICE). A take reads the demo to the same moments
	// every time; what the game adds of its own goes by what was before it, and
	// two takes of one moment had other sparks, and other light on a player. In a
	// demo's take, and nowhere else, all of that begins with the take:
	//
	// - The random numbers. They are drawn while the level is updated (Part 0),
	//   while the demo is read (1) and while the picture is drawn (2), and before
	//   each the generator is set to a number made of the moment: one more or one
	//   less drawn in one part changes nothing in the next. In the update once more
	//   (3), from an actor that has been there since the demo began: before it come
	//   the map's own, whose timers go on through every seek and stand elsewhere in
	//   every take, after it what the demo brings in. A seek that runs the level up
	//   to its moment in steps can have the same (4, 5), so that what lies about
	//   when the take begins is the same as well. Only games that let theirs be set
	//   have this (Core's appSrand, 469f). (The engine draws one for the name of
	//   every actor it spawns, but not for the first of a class: so that this one
	//   makes no difference either, no class is new any more - Named.)
	// - Which lights reach an actor. Render.dll looks at each light once in 16
	//   frames, by the viewport's frame count, and keeps what it found, fading: it
	//   forgets all that, and the count starts at a multiple of 16.
	// - The level's clock while a picture is drawn: pulsing lights and moving
	//   textures go by it, and it has gone further with every seek. For the drawing
	//   alone it is the take's own, from the demo's time on. The lights go by the
	//   script's copy of it: that one only while the world is drawn (WorldBegin),
	//   not while scripts of the players' and the HUD's run.
	// - The glow of what lies about to be picked up, the sine of eight times the
	//   viewport's time, which is the texture clock here. That one never goes back,
	//   so it goes on to where the glow is as it is to be, less than a second.
	// - The textures that are a loop of pictures: each from its first one.
	// - The film clock, which shaders can go by (MMFilmTime).
	typedef UBOOL (*FSeedFn)(const BYTE* Begin, const BYTE* End);
	static FSeedFn  SetSeed = nullptr;
	static UBOOL    SeedLooked = 0;
	static UBOOL    Same = 0;             // this take has it
	static UBOOL    Fresh = 0;            // and its first picture is still to be drawn
	static QWORD    Moment = 0;           // what the random numbers are made of
	static DOUBLE   Shift = 0.0;          // from the level's clock to the take's own
	static UBOOL    SeekNext = 0;         // a seek is about to be made: its numbers with the next frame,
	static QWORD    SeekRoll = 0;         // made of this
	static ULevel*  DrawOf = nullptr;     // a picture is being drawn: the level whose clock is moved for it,
	static FTime    DrawAt;               // and what it says
	static ALevelInfo* InfoOf = nullptr;  // the same for the script's copy, from the world's first node
	static FLOAT    InfoAt = 0.f;         // to its last
	static UBOOL    WorldDue = 0;
	static const INT LandedPictures = 8;  // (in the first of them nobody may be looked through yet)
	static INT      Landed = 0;           // a seek has been made: the light of this many pictures yet begins anew too

	static QWORD Stir(QWORD& S)
	{
		S += 0x9E3779B97F4A7C15ull;
		QWORD Z = S;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
		return Z ^ (Z >> 31);
	}

	static void Roll(QWORD S)
	{
		if ( !SeedLooked )
		{
			SeedLooked = 1;
#ifdef _WIN32
			HMODULE M = GetModuleHandleW(L"Core.dll");
			SetSeed = M ? (FSeedFn)GetProcAddress(M, "?appSrand@@YAHPEBE0@Z") : nullptr;
#else
			SetSeed = (FSeedFn)dlsym(RTLD_DEFAULT, "_Z8appSrandPKhS0_");
#endif
		}
		if ( !SetSeed )
			return;
		QWORD Two[2];
		Two[0] = Stir(S);
		Two[1] = Stir(S) | 1;
		SetSeed((const BYTE*)Two, (const BYTE*)(Two + 2));
	}

	static void Named()
	{
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->ClassUnique < 1 && It->IsChildOf(AActor::StaticClass()))
				It->ClassUnique = 1;
	}

	static void Dice(INT Part)
	{
		if ( Same && LockStep > 0.0 && GMMInDemo )
			Roll(Moment * 8 + Part);
	}

	// The first picture's light. With nothing remembered, Render goes by one line
	// from each light to where an actor is this moment. A player who has just run
	// past a box, or his gun, which is drawn from his eyes, would begin the take in
	// the dark; in play, what reached him a moment ago is still there and fading. So
	// for that picture a line that is blocked is drawn again to where he was up to
	// 0.4 seconds before.
	typedef UBOOL (*FLineFn)(UModel* This, FCheckResult& Hit, AActor* Owner, FVector End, FVector Start, FVector Extent, DWORD Flags);
	static void**   LineSlot = nullptr;
	static void*    RealLine = nullptr;
	static FVector  RunAt[64], RunBy[64];   // the pawns: where they are, and how they move
	static INT      Runs = 0;

	static UBOOL BackLine(UModel* This, FCheckResult& Hit, AActor* Owner, FVector End, FVector Start, FVector Extent, DWORD Flags)
	{
		if ( ((FLineFn)RealLine)(This, Hit, Owner, End, Start, Extent, Flags) )
			return 1;
		for ( INT i = 0; i < Runs && !Owner; i++ )
			if ( (RunAt[i] - Start).SizeSquared() < 120.f * 120.f )
			{
				for ( INT k = 1; k <= 4; k++ )
				{
					FCheckResult Then(1.f);
					if ( ((FLineFn)RealLine)(This, Then, Owner, End, Start - RunBy[i] * (0.1f * k), Extent, Flags) )
						return 1;
				}
				break;
			}
		return 0;
	}

	static UBOOL  Poke(void** Slot, void* Value);
	static void*  EngineExport(const char* WinName, const char* NixName);
	static void** FindSlot(UObject* Obj, void* Fn);

	static void BackBegin(ULevel* L)
	{
		void* Line = EngineExport("?LineCheck@UModel@@UEAAHAEAUFCheckResult@@PEAVAActor@@VFVector@@22K@Z", "_ZN6UModel9LineCheckER12FCheckResultP6AActor7FVectorS4_S4_j");
		void** Slot = FindSlot(L->Model, Line);
		if ( !Slot )
			return;
		Runs = 0;
		for ( INT i = 0; i < L->Actors.Num() && Runs < 64; i++ )
		{
			APawn* P = Cast<APawn>(L->Actors(i));
			if ( P && !P->bHidden && P->Velocity.SizeSquared() > 1.f )
			{
				RunAt[Runs] = P->Location;
				RunBy[Runs++] = P->Velocity;
			}
		}
		RealLine = Line;
		if ( Runs && Poke(Slot, (void*)BackLine) )
			LineSlot = Slot;
	}

	static void WorldBegin()
	{
		if ( !WorldDue || !DrawOf )
			return;
		WorldDue = 0;
		InfoOf = DrawOf->GetLevelInfo();
		InfoAt = InfoOf->TimeSeconds;
		InfoOf->TimeSeconds = (FLOAT)(InfoAt + Shift);
	}

	// Render has marked what it drew with the time: zones, and the marks on the
	// walls, which go once they have not been seen for a while.
	static void WorldEnd()
	{
		if ( !InfoOf )
			return;
		const FLOAT Seen = InfoOf->TimeSeconds;
		InfoOf->TimeSeconds = InfoAt;
		InfoOf = nullptr;
		if ( !DrawOf || Seen == InfoAt )
			return;
		for ( INT i = 0; i < DrawOf->Actors.Num(); i++ )
		{
			ADecal* D = Cast<ADecal>(DrawOf->Actors(i));
			if ( D && D->LastRenderedTime == Seen )
				D->LastRenderedTime = InfoAt;
		}
		for ( INT i = 0; DrawOf->Model && i < FBspNode::MAX_ZONES; i++ )
			if ( DrawOf->Model->Zones[i].LastRenderTime == Seen )
				DrawOf->Model->Zones[i].LastRenderTime = InfoAt;
	}

	static void DrawEnd()
	{
		WorldEnd();
		WorldDue = 0;
		if ( LineSlot )
			Poke(LineSlot, RealLine);
		LineSlot = nullptr;
		if ( DrawOf )
			DrawOf->TimeSeconds = DrawAt;
		DrawOf = nullptr;
	}

	static void DrawBegin(UViewport* V)
	{
		DrawEnd();
		// (While the game runs slower than Min Desired Framerate, players' models
		// are drawn coarser. Not in a take, nor in the paused demo it starts from.)
		ALevelInfo* Info = V && V->Actor ? V->Actor->Level : nullptr;
		if ( Info && GMMInDemo && (LockStep > 0.0 || Info->Pauser.Len()) )
			Info->bDropDetail = Info->bAggressiveLOD = 0;
		ULevel* L = V && V->Actor ? V->Actor->GetLevel() : nullptr;
		if ( !GMMInDemo || !L )
			return;
		const UBOOL bTake = Same && LockStep > 0.0;
		if ( bTake ? Fresh : Landed > 0 )
		{
			if ( bTake || Landed == LandedPictures )
			{
				GCache.Flush(CID_ActorLightCache, 0xFF);
				V->FrameCount = (V->FrameCount + 15) & ~15;
			}
			Landed = bTake ? 0 : Landed - 1;
			Fresh = 0;
			BackBegin(L);
		}
		if ( !bTake )
			return;
		Dice(2);
		DrawOf = L;
		DrawAt = L->TimeSeconds;
		L->TimeSeconds = FTime(DrawAt.GetDouble() + Shift);
		WorldDue = 1;
	}

	static void HookTick(UEngine* This, FLOAT DeltaTime)
	{
		UGameEngine* Game = Cast<UGameEngine>(This);
		DrawEnd();
		MMPlayersBack(Game ? Game->GLevel : nullptr);   // (the players moved for the last picture: MM_Players.cpp)
		if (LockStep <= 0.0)
			DeltaTime = DemoStartStep(This, DeltaTime);
		if (LockStep > 0.0)
		{
			DeltaTime = (FLOAT)LockStep;
			LockedFrames++;
			TexPending += LockStep * TexRate;
			FilmPending += LockStep * FilmRate;
			Dice(0);
		}
		else if (SeekNext)
			Roll(SeekRoll);
		SeekNext = 0;
		((FTickFn)RealTick)(This, DeltaTime);
	}

	static FLOAT HookRate(UEngine* This)
	{
		if (LockStep > 0.0 || bPacing)
			return 0.0f;
		return ((FRateFn)RealRate)(This);
	}

	// Write one pointer into read-only memory.
	static UBOOL Poke(void** Slot, void* Value)
	{
#ifdef _WIN32
		DWORD Old;
		if (!VirtualProtect(Slot, sizeof(void*), PAGE_READWRITE, &Old))
			return 0;
		*Slot = Value;
		VirtualProtect(Slot, sizeof(void*), Old, &Old);
		FlushInstructionCache(GetCurrentProcess(), Slot, sizeof(void*));
		return 1;
#else
		return MMElfWrite(Slot, &Value, sizeof(Value));
#endif
	}

	// Engine's own function, looked up by its exported name.
	static void* EngineExport(const char* WinName, const char* NixName)
	{
#ifdef _WIN32
		HMODULE M = GetModuleHandleW(L"Engine.dll");
		return M ? (void*)GetProcAddress(M, WinName) : nullptr;
#else
		return dlsym(RTLD_DEFAULT, NixName);
#endif
	}

	// The slot in the object's function table that holds Fn, if any.
	static void** FindSlot(UObject* Obj, void* Fn)
	{
		if (!Obj || !Fn)
			return nullptr;
		void** Table = *(void***)Obj;
		for (INT i = 0; i < 400; i++)
		{
#ifdef _WIN32
			MEMORY_BASIC_INFORMATION Info;
			if (!VirtualQuery(&Table[i], &Info, sizeof(Info)) || Info.State != MEM_COMMIT)
				return nullptr;
#endif
			if (Table[i] == Fn)
				return &Table[i];
		}
		return nullptr;
	}

	static void Install(UEngine* Engine)
	{
		if (Hooked || !Engine)
			return;
		void* Tick = EngineExport("?Tick@UGameEngine@@UEAAXM@Z", "_ZN11UGameEngine4TickEf");
		void* Rate = EngineExport("?GetMaxTickRate@UGameEngine@@UEAAMXZ", "_ZN11UGameEngine14GetMaxTickRateEv");
		TickSlot = FindSlot(Engine, Tick);
		RateSlot = FindSlot(Engine, Rate);
		if (!TickSlot || !RateSlot)
		{
			debugf(NAME_Init, TEXT("%ls: could not find the engine's tick (%s) or tick rate (%s); take clock and limiter off"), MM_LOG,
				TickSlot ? TEXT("found") : TEXT("missing"), RateSlot ? TEXT("found") : TEXT("missing"));
			TickSlot = RateSlot = nullptr;
			return;
		}
		RealTick = *TickSlot;
		RealRate = *RateSlot;
		if (!Poke(TickSlot, (void*)&HookTick) || !Poke(RateSlot, (void*)&HookRate))
		{
			debugf(NAME_Init, TEXT("%ls: could not hook the engine's tick; take clock and limiter off"), MM_LOG);
			if (*TickSlot != RealTick) Poke(TickSlot, RealTick);
			TickSlot = RateSlot = nullptr;
			return;
		}
		Hooked = Engine;
		debugf(NAME_Init, TEXT("%ls: engine tick hooked (take clock and paced limiter ready)"), MM_LOG);
	}

	static void Uninstall()
	{
		if (!Hooked)
			return;
		Poke(TickSlot, RealTick);
		Poke(RateSlot, RealRate);
		Hooked = nullptr;
		TickSlot = RateSlot = nullptr;
		bPacing = 0;          // (a locked clock stays locked: it takes hold again with the hook)
#ifdef _WIN32
		if (Timer)
		{
			CloseHandle(Timer);
			Timer = nullptr;
		}
#endif
	}
}

// Seconds of film gone by: real time, and in a take the video's.
DOUBLE MMFilmTime()
{
	return MMTime::FilmTime;
}

// What UTexture::Tick is told the time is, for the textures that have no
// frame rate (MMTexAnim).
DOUBLE MMTexClock()
{
	return appFmod(Max(MMTime::TexTime, 0.0), 100.0);
}

// For the hooks of other files.
void* MMEngineExport(const char* WinName, const char* NixName)
{
	return MMTime::EngineExport(WinName, NixName);
}
void** MMFindSlot(UObject* Obj, void* Fn)
{
	return MMTime::FindSlot(Obj, Fn);
}
UBOOL MMPokeSlot(void** Slot, void* Value)
{
	return MMTime::Poke(Slot, Value);
}

/*-----------------------------------------------------------------------------
	Device side.
-----------------------------------------------------------------------------*/

// A reply to a command: on the console, and in the log as well.
static void Say(FOutputDevice& Ar, const FString& Text)
{
	Ar.Log(*Text);
	if (&Ar != GLog)
		GLog->Log(*Text);
}

// From Init and every frame: hook once the client's engine is there.
UBOOL MMRenderClockSet(UBOOL On);
UBOOL MMRenderClockOn();

static UBOOL MMTimeNetGame();

void UOpenGLRenderDevice::MMTimeSetup()
{
	if (MMTimeNetGame())
		return;
	if (!MMTime::Hooked && Viewport && Viewport->GetOuterUClient())
		MMTime::Install(Viewport->GetOuterUClient()->Engine);
	// Render.dll reads the render clock while a demo's take runs on the take
	// clock, and real time otherwise (its patch is in place only then).
	UBOOL Want = (MMTime::LockStep > 0.0 && GMMInDemo) || MMDevFlag(L"MMGL_RENDERCLOCK");
	if (Want != MMRenderClockOn())
	{
		const UBOOL Ok = MMRenderClockSet(Want);
		debugf(TEXT("%ls: Render.dll on %ls%ls"), MM_LOG, Want ? TEXT("the render clock") : TEXT("real time"), Ok ? TEXT("") : TEXT(" - could not be changed"));
	}
}

/*-----------------------------------------------------------------------------
	The texture clock for textures without a frame rate (see the top, 3).
-----------------------------------------------------------------------------*/

namespace MMTexAnim
{
	static BYTE*  Site = nullptr;       // the call's 6 bytes in UTexture::Tick
	static BYTE   Was[6];
	static BYTE*  Thunk = nullptr;
	static UBOOL  Tried = 0;

	// Instead of appSecondsNew(), in UTexture::Tick, with the texture (its
	// rbx there, passed on by the thunk): the texture clock; the steps the
	// texture would miss (60 a second, one a call) made now.
	static DOUBLE Clock(UTexture* T)
	{
		const DOUBLE Now = appFmod(Max(MMTime::TexTime, 0.0), 100.0);
		if (T && T->MaxFrameRate == 0.0f && T->MinFrameRate == 0.0f)
		{
			INT Steps = appFloor(Now * 60.0) - appFloor(T->Accumulator * 60.0);
			if (Steps < 0)
				Steps += 6000;   // (the clock went round its 100 seconds)
			for (INT k = 1; k < Steps && k <= 60; k++)
				T->ConstantTimeTick();   // (the last step is made by Tick itself)
			// (test: MMGL_TEXLOG=1 - each texture's steps against the clock, every 2 s of real time)
			static INT Log = -1;
			if (Log < 0)
				Log = MMDevFlag(L"MMGL_TEXLOG");
			if (Log > 0)
			{
				static TMap<UTexture*, INT> Count;
				static DOUBLE LastReal = 0.0, LastClock = 0.0;
				INT* C = Count.Find(T);
				if (!C)
					C = &Count.Set(T, 0);
				*C += Min(Steps, 61);
				const DOUBLE R = appSecondsNew();
				if (R - LastReal > 2.0)
				{
					for (TMap<UTexture*, INT>::TIterator It(Count); It; ++It)
						debugf(TEXT("MMTEXLOG %ls: %i steps over %.3f s of texture clock, %.3f s real (%.1f per clock second)"),
							It.Key()->GetFullName(), It.Value(), MMTime::TexTime - LastClock, R - LastReal,
							It.Value() / Max(MMTime::TexTime - LastClock, 1e-6));
					Count.Empty();
					LastReal = R;
					LastClock = MMTime::TexTime;
				}
			}
		}
		return Now;
	}

	static void Install()
	{
		if (Site || Tried)
			return;
		Tried = 1;
#ifdef _WIN32
		HMODULE Eng = GetModuleHandleW(L"Engine.dll"), Core = GetModuleHandleW(L"Core.dll");
		BYTE* Tick = Eng ? (BYTE*)GetProcAddress(Eng, "?Tick@UTexture@@UEAAXM@Z") : nullptr;
		void* Secs = Core ? (void*)GetProcAddress(Core, "?appSecondsNew@@YANXZ") : nullptr;
		if (!Tick || !Secs)
		{
			debugf(TEXT("%ls: UTexture::Tick not found - textures without a frame rate stay on real time"), MM_LOG);
			return;
		}
		// the call through the import table to appSecondsNew: FF 15 <rel32>
		BYTE* P = nullptr;
		for (INT o = 0; o < 0xC0; o++)
			if (Tick[o] == 0xFF && Tick[o + 1] == 0x15)
			{
				void** Slot = (void**)(Tick + o + 6 + *(INT*)(Tick + o + 2));
				if (*Slot == Secs)
				{
					P = Tick + o;
					break;
				}
			}
		if (!P)
		{
			debugf(TEXT("%ls: the clock read in UTexture::Tick not found - textures without a frame rate stay on real time"), MM_LOG);
			return;
		}
		// (made once: a second Install, after a net game, finds it made)
		if (!Thunk)
		{
			for (INT Step = 1; Step < 30000 && !Thunk; Step++)
			{
				BYTE* Try = (BYTE*)Eng - (SIZE_T)Step * 0x10000;
				if (Try < (BYTE*)0x10000)
					break;
				Thunk = (BYTE*)VirtualAlloc(Try, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
			}
			if (!Thunk)
				return;
			BYTE* t = Thunk;
			*t++ = 0x48; *t++ = 0x89; *t++ = 0xD9;                   // mov rcx, rbx (the texture)
			*t++ = 0x48; *t++ = 0xB8; *(void**)t = (void*)&Clock; t += 8;   // mov rax, Clock
			*t++ = 0xFF; *t++ = 0xE0;                                // jmp rax
			FlushInstructionCache(GetCurrentProcess(), Thunk, 32);
		}
		const INT64 D = (INT64)(Thunk - (P + 5));
		if (D < INT_MIN || D > INT_MAX)
			return;
		DWORD Old;
		if (!VirtualProtect(P, 6, PAGE_EXECUTE_READWRITE, &Old))
			return;
		appMemcpy(Was, P, 6);
		P[0] = 0xE8;                                             // call Thunk
		*(INT*)(P + 1) = (INT)D;
		P[5] = 0x90;
		VirtualProtect(P, 6, Old, &Old);
		FlushInstructionCache(GetCurrentProcess(), P, 6);
		Site = P;
		debugf(TEXT("%ls: textures without a frame rate go by the texture clock"), MM_LOG);
#else
		// UTexture::Tick in Engine.so calls appSecondsNew through Engine.so's
		// PLT: E8 <rel32> to the stub that jumps through the GOT slot for it.
		// The texture is in rbx there, as in the Windows build. That one call
		// goes to the thunk instead: mov rdi, rbx; mov rax, Clock; jmp rax.
		BYTE* Eng = nullptr;
		BYTE* Text = nullptr;
		SIZE_T TextSize = 0;
		BYTE* Tick = (BYTE*)dlsym(RTLD_DEFAULT, "_ZN8UTexture4TickEf");
		void** Slot = MMElfGotSlot("Engine.so", "_Z13appSecondsNewv");
		if (!Tick || !Slot || !MMElfLib("Engine.so", Eng, &Text, &TextSize))
		{
			debugf(TEXT("%ls: UTexture::Tick not found - textures without a frame rate stay on real time"), MM_LOG);
			return;
		}
		BYTE* P = nullptr;
		for (INT o = 0; o < 0x180 && !P; o++)
			if (MMElfIsPltCallTo(Tick + o, Slot, Text, Text + TextSize))
				P = Tick + o;
		if (!P)
		{
			debugf(TEXT("%ls: the clock read in UTexture::Tick not found - textures without a frame rate stay on real time"), MM_LOG);
			return;
		}
		// The thunk is made once and then made read-only: a second Install,
		// after a net game took the call back (Uninstall), finds it made and
		// must not write it again - that write crashed the game on leaving
		// a server.
		if (!Thunk)
		{
			for (INT Step = 1; Step < 30000 && !Thunk; Step++)
			{
				BYTE* Try = Eng - (SIZE_T)Step * 0x10000;
				if (Try < (BYTE*)0x10000)
					break;
				void* M = mmap(Try, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
				if (M == MAP_FAILED)
					continue;
				const SQWORD Dist = (SQWORD)((BYTE*)M - (P + 5));
				if (Dist < INT_MIN || Dist > INT_MAX)
				{
					munmap(M, 4096);
					continue;
				}
				Thunk = (BYTE*)M;
			}
			if (!Thunk)
			{
				debugf(TEXT("%ls: no room near Engine.so - textures without a frame rate stay on real time"), MM_LOG);
				return;
			}
			BYTE* t = Thunk;
			*t++ = 0x48; *t++ = 0x89; *t++ = 0xDF;                   // mov rdi, rbx (the texture)
			*t++ = 0x48; *t++ = 0xB8; *(void**)t = (void*)&Clock; t += 8;   // mov rax, Clock
			*t++ = 0xFF; *t++ = 0xE0;                                // jmp rax
			mprotect(Thunk, 4096, PROT_READ | PROT_EXEC);
		}
		BYTE Call[5];
		Call[0] = 0xE8;                                          // call Thunk
		*(INT*)(Call + 1) = (INT)(Thunk - (P + 5));
		appMemcpy(Was, P, 5);
		if (!MMElfWrite(P, Call, 5))
		{
			debugf(TEXT("%ls: UTexture::Tick could not be changed - textures without a frame rate stay on real time"), MM_LOG);
			return;
		}
		Site = P;
		debugf(TEXT("%ls: textures without a frame rate go by the texture clock"), MM_LOG);
#endif
	}

	static void Uninstall()
	{
#ifdef _WIN32
		if (!Site)
			return;
		DWORD Old;
		if (VirtualProtect(Site, 6, PAGE_EXECUTE_READWRITE, &Old))
		{
			appMemcpy(Site, Was, 6);
			VirtualProtect(Site, 6, Old, &Old);
			FlushInstructionCache(GetCurrentProcess(), Site, 6);
		}
		Site = nullptr;
		Tried = 0;
		// (the thunk is left: a call on its way through it must land)
#else
		if (!Site)
			return;
		MMElfWrite(Site, Was, 5);
		Site = nullptr;
		Tried = 0;
#endif
	}
}

/*-----------------------------------------------------------------------------
	Where the frame is: a demo playing (GMMInDemo), or a net game - client or
	host - with none (GMMOnline). Asked as each frame starts.
-----------------------------------------------------------------------------*/

UBOOL GMMInDemo = 0;     // a demo is being played (this frame)
UBOOL GMMOnline = 0;

// Whether V shows a demo being played back: its level is fed by a demo file
// (the connection a demo that is recorded does not have), and has no net
// driver, which a level has that is played on a server or hosted. Both are the
// engine's own, set where it makes the level; no script or setting reaches them.
UBOOL MMDemoPlaying(UViewport* V)
{
	if ( GIsEditor || !V || !V->Actor || !V->Actor->XLevel || V->Actor->XLevel->NetDriver )
		return 0;
	UDemoRecDriver* D = V->Actor->XLevel->DemoRecDriver ? Cast<UDemoRecDriver>(V->Actor->XLevel->DemoRecDriver) : nullptr;
	return D && D->ServerConnection;
}

// Whether V shows a level played here and by nobody else: no net driver - which
// one has that is played on a server or hosted, and which no script or setting
// reaches -, no demo played in it, and by its own account a game of its own.
UBOOL MMAlone(UViewport* V)
{
	if ( GIsEditor || !V || !V->Actor || !V->Actor->XLevel || V->Actor->XLevel->NetDriver || MMDemoPlaying(V) )
		return 0;
	const ALevelInfo* Info = V->Actor->XLevel->GetLevelInfo();
	return Info && Info->NetMode == NM_Standalone;
}

// A picture is about to be drawn, with everything of ours for it done, or has been.
void MMTakeDraw(UViewport* V, UBOOL Begin)
{
	if ( Begin )
		MMTime::DrawBegin(V);
	else
		MMTime::DrawEnd();
}

// The world of that picture: its first node, and its end.
void MMTakeWorld(UBOOL Begin)
{
	if ( Begin )
		MMTime::WorldBegin();
	else
		MMTime::WorldEnd();
}

void MMWhere(UViewport* V)
{
	GMMInDemo = MMDemoPlaying(V);
	GMMOnline = !GMMInDemo && V && V->Actor && V->Actor->XLevel && V->Actor->XLevel->NetDriver;
}

// Whether Cmd is one of the commands the demo lock is for (MM_Device.cpp,
// "The demo lock").
UBOOL MMFilmCommand(const TCHAR* Cmd)
{
	static const TCHAR* Names[] = { TEXT("MOVIEMATTE"), TEXT("MOVIECLEAN"), TEXT("MOVIEFILL"), TEXT("MOVIEDEPTH"), TEXT("MOVIEXRAY"), TEXT("MOVIEACCUM"), TEXT("MOVIERES"), TEXT("MOVIESHADER"), TEXT("MOVIEPLAYERS"), TEXT("MOVIEPOSES"), TEXT("MOVIEFADES"), TEXT("MOVIEASIDE"), TEXT("MOVIEDICE") };
	while ( *Cmd == ' ' || *Cmd == '\t' )
		Cmd++;
	for ( INT i = 0; i < ARRAY_COUNT(Names); i++ )
		if ( appStrnicmp(Cmd, Names[i], appStrlen(Names[i])) == 0 )
			return 1;
	return 0;
}

// Custom shaders are the one of them that a level of one's own has as well
// (MMAlone).
UBOOL MMShaderCommand(const TCHAR* Cmd)
{
	while ( *Cmd == ' ' || *Cmd == '\t' )
		Cmd++;
	return appStrnicmp(Cmd, TEXT("MOVIESHADER"), 11) == 0;
}

/*-----------------------------------------------------------------------------
	The mouse through a pause (DemoPauseMouse).

	In a window, the game lets go of the mouse when the level is paused
	(UGameEngine::Tick, once, at the start of the first tick that finds it
	paused) and takes it again when the pause ends: a paused demo cannot be
	looked around in, and the pointer leaves the window. With the setting
	on, while a demo plays, the mouse is taken again right after the game
	let go of it. Never outside a demo, never in full screen (where the
	game keeps it anyway).

	While a menu shows its pointer (bShowWindowsMouse: the menus, the
	console, any window) the mouse is let go again, as the game would have
	it: held, the viewport keeps the system's pointer away
	(bWindowsMouseAvailable off), so the menus drew UT's own pointer, as in
	full screen, and the pointer could not leave the window. Taken again
	when the menu closes with the pause still on.
-----------------------------------------------------------------------------*/

void UOpenGLRenderDevice::MMPauseMouseFrame()
{
	static INT   Frames = 0;     // frames in a row the mouse was wanted through a pause
	static UBOOL Held = 0;       // taken here, and not let go since
	const UBOOL Paused = DemoPauseMouse && GMMInDemo && !GIsEditor && Viewport && Viewport->Actor && Viewport->Actor->Level
		&& Viewport->Actor->Level->Pauser != TEXT("") && !Viewport->IsFullscreen();
	if ( Paused && Viewport->bShowWindowsMouse )
	{
		if ( Held )
		{
			Viewport->SetMouseCapture(0, 0, 0);
			debugf(TEXT("%ls: a menu is open - the mouse is let go"), MM_LOG);
		}
		Held = 0;
		Frames = 0;
		return;
	}
	if ( !Paused )
	{
		// (the pause over: the game takes the mouse itself)
		Held = 0;
		Frames = 0;
		return;
	}
	// The second frame is the first after the game let go; the fourth, in
	// case the pause was set after this frame's Lock and it let go a tick later.
	++Frames;
	if ( Frames == 2 || Frames == 4 )
	{
		Viewport->SetMouseCapture(1, 1, 1);
		Held = 1;
	}
	if ( Frames == 2 )
		debugf(TEXT("%ls: demo paused - the mouse stays with the view"), MM_LOG);
}

// In a net game nothing of the game's own code is changed: the engine's
// tick, UTexture::Tick, Render.dll's clock and its calls of DrawMesh and
// DrawActorSprite are put back as they were, and the take clock is let go.
// (The one exception: Brighter Pawns and bloom need the calls of DrawMesh,
// MM_ActorHook.cpp, and take them again.) True while that is so.
static UBOOL MMTimeNetGame()
{
	static UBOOL bWas = 0;
	const UBOOL bNew = GMMOnline && !bWas;
	bWas = GMMOnline;
	if (!GMMOnline)
		return 0;
	if (bNew)
		MMActorHookUninstall();
	MMTime::Uninstall();
	MMTexAnim::Uninstall();
	if (MMRenderClockOn())
		MMRenderClockSet(0);
	MMTime::LockStep = MMTime::LockFPS = 0.0;
	MMTime::TakePace = 0.0;
	MMTime::TexRate = MMTime::FilmRate = 1.0;
	return 1;
}

// As a frame starts to be drawn: the viewport's time stamp, which animated
// textures go by, becomes the texture clock's (see the top).
void UOpenGLRenderDevice::MMTimeTexture()
{
	if (!Viewport)
		return;
	// (where this frame is - a demo, a net game - is known before anything
	// is drawn or put in place)
	MMWhere(Viewport);
	if (!MMTimeNetGame())
		MMTexAnim::Install();
	const DOUBLE Real = Viewport->CurrentTime.GetDouble();
	if (MMTime::TexTime < 0.0)
		MMTime::TexTime = Real;
	else if (MMTime::LockStep > 0.0)
		MMTime::TexTime += MMTime::TexPending;
	else if (Real > MMTime::TexReal)
	{
		// (TexturesFollowGameSpeed: at the game's speed - slow motion
		// slows them too - so slowed play recorded and sped up again shows
		// them at their own speed. A paused demo stands still altogether, as
		// it does in a take)
		DOUBLE Rate = 1.0;
		if (TexturesFollowGameSpeed && Viewport->Actor && Viewport->Actor->Level)
			Rate = (GMMInDemo && Viewport->Actor->Level->Pauser.Len()) ? 0.0 : Clamp<DOUBLE>(Viewport->Actor->Level->TimeDilation, 0.0, 100.0);
		MMTime::TexTime += (Real - MMTime::TexReal) * Rate;
	}
	// The render clock (see MMRenderClock): the texture clock's step, but
	// standing still while the level is paused.
	{
		const DOUBLE Step = (MMTime::LockStep > 0.0) ? MMTime::TexPending : Max<DOUBLE>(Real - MMTime::TexReal, 0.0);
		UBOOL Paused = 0;
		if (Viewport->Actor && Viewport->Actor->Level && Viewport->Actor->Level->Pauser.Len())
			Paused = 1;
		if (MMTime::RenderTime < 0.0)
			MMTime::RenderTime = Real;
		else if (!Paused || MMTime::LockStep > 0.0)
			MMTime::RenderTime += Step;
	}
	MMTime::FilmTime += (MMTime::LockStep > 0.0) ? MMTime::FilmPending : Clamp<DOUBLE>(Real - MMTime::TexReal, 0.0, 0.5);
	MMTime::TexReal = Real;
	MMTime::TexPending = MMTime::FilmPending = 0.0;
	Viewport->CurrentTime = FTime(MMTime::TexTime);
}

/*-----------------------------------------------------------------------------
	The frame queue. An OpenGL driver lets the game run ahead of the graphics
	card, often two or three frames, and every frame waiting in that queue is
	input lag. With MaxFramesQueued 1 or 2, a marker (fence) goes in after each
	swap, and the next frame starts only once the card has finished the frame
	that many back: 1 = the frame just swapped (nothing queued), 2 = the one
	before it. 0 leaves it to the driver: uncapped, the driver's queue
	overflows and the game freezes for a tenth of a second or more every
	second or two (measured with tools/presenttest); 1, the default, keeps
	it smooth at no cost with a frame cap. Never in a take (a recording
	wants the card busy) or with the paced limiter (which finishes each
	frame already). While DXGI presents, its swap chain's frame-latency wait
	takes the fence's place (MM_Present.cpp). The waits are kept for
	MOVIESTATS.
-----------------------------------------------------------------------------*/

DOUBLE GMMQueueLastWait = 0.0;

namespace MMQueue
{
	static GLsync Fence[3] = {};
	static INT    Head = 0;
	static DOUBLE Wait[MMTime::StatMax];
	static INT    WaitCount = 0, WaitHead = 0;

	static void Clear()
	{
		for (INT i = 0; i < 3; i++)
			if (Fence[i])
			{
				FOpenGLBase::glDeleteSync(Fence[i]);
				Fence[i] = nullptr;
			}
		Head = 0;
	}

	static void Note(DOUBLE Seconds)
	{
		Wait[WaitHead] = Seconds;
		WaitHead = (WaitHead + 1) % MMTime::StatMax;
		WaitCount = Min(WaitCount + 1, MMTime::StatMax);
	}
}

void UOpenGLRenderDevice::MMQueueAfterSwap()
{
	using namespace MMQueue;
	const INT Depth = Clamp(MaxFramesQueued, 0, 2);
	GMMQueueLastWait = 0.0;
	if (MMPresentDXGI())
	{
		// DXGI presents: its swap chain's own wait (MM_Present.cpp), this one
		// not used
		Clear();
		GMMQueueLastWait = MMPresentWait();
		Note(GMMQueueLastWait);
		return;
	}
	if (Depth <= 0 || MMTime::LockStep > 0.0 || MMTime::bPacing)
	{
		Clear();
		return;
	}
	if (Fence[Head])
		FOpenGLBase::glDeleteSync(Fence[Head]);
	Fence[Head] = FOpenGLBase::glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	const INT W = (Head - (Depth - 1) + 3) % 3;
	Head = (Head + 1) % 3;
	if (!Fence[W])
		return;
	const DOUBLE T0 = MMTime::Now();
	FOpenGLBase::glClientWaitSync(Fence[W], GL_SYNC_FLUSH_COMMANDS_BIT, (GLuint64)100000000);   // 100 ms at most
	FOpenGLBase::glDeleteSync(Fence[W]);
	Fence[W] = nullptr;
	GMMQueueLastWait = MMTime::Now() - T0;
	Note(GMMQueueLastWait);
}

/*-----------------------------------------------------------------------------
	How frames reach the screen, said in the log whenever it changes; and
	the present test.

	-MMPRESENTTEST=<seconds> on the command line: in an offline game (not a
	demo, not the entry level), the player is put on the PlayerStart nearest
	the middle of the level's PlayerStarts, held there, and the view turns
	at a steady 45 degrees a second. After 3 seconds to settle, the frame
	stats start; after <seconds> more, MOVIESTATS goes to the log and the
	game quits. For measuring presentation and latency the same way every
	time (with PresentMon alongside).
-----------------------------------------------------------------------------*/

namespace MMPresent
{
	static FString Said;
	static INT     TestSeconds = -2;   // -2 not read yet, -1 no test
	static INT     Phase = 0;          // 0 waiting for a level, 1 settling, 2 measuring, 3 done
	static DOUBLE  PhaseStart = 0.0;
	static FVector Spot(0, 0, 0);
	static INT     Yaw0 = 0;
}

void UOpenGLRenderDevice::MMPresentFrame()
{
	using namespace MMPresent;
	if (GIsEditor || !Viewport)
		return;

	FString Now = FString::Printf(TEXT("%ls: frames reach the screen through %s; SwapInterval %d (0 = no vsync), MaxFramesQueued %d, frame limit %.2f, %s"), MM_LOG,
		MMPresentDXGI() ? TEXT("a DXGI swap chain") : TEXT("OpenGL's SwapBuffers"), SwapInterval, Clamp(MaxFramesQueued, 0, 2), FrameLimit, Viewport->IsFullscreen() ? TEXT("fullscreen") : TEXT("windowed"));
	if (Now != Said)
	{
		Said = Now;
		debugf(NAME_Init, TEXT("%s"), *Said);
	}

	if (TestSeconds == -2)
	{
		TestSeconds = -1;
		INT S = 0;
		if (Parse(appCmdLine(), TEXT("MMPRESENTTEST="), S) && S > 0)
			TestSeconds = Clamp(S, 5, 600);
	}
	if (TestSeconds < 0 || Phase == 3)
		return;

	APlayerPawn* P = Viewport->Actor;
	ULevel* L = P ? P->XLevel : nullptr;
	if (!P || !L || !P->Level || P->Level->NetMode != NM_Standalone || GMMInDemo || !appStricmp(*L->URL.Map, TEXT("Entry")))
		return;

	const DOUBLE T = MMTime::Now();
	if (Phase == 0)
	{
		// the PlayerStart nearest the middle of all of them (equal distances:
		// the first by name), facing its way - the same spot as the mouse
		// input test, so both see the same scenes
		FVector Mid(0, 0, 0);
		INT N = 0;
		for (INT i = 0; i < L->Actors.Num(); i++)
		{
			AActor* A = L->Actors(i);
			if (A && A->IsA(APlayerStart::StaticClass()))
			{
				Mid += A->Location;
				N++;
			}
		}
		AActor* Best = nullptr;
		FLOAT BestDist = 0.f;
		if (N > 0)
		{
			Mid /= (FLOAT)N;
			for (INT i = 0; i < L->Actors.Num(); i++)
			{
				AActor* A = L->Actors(i);
				if (!A || !A->IsA(APlayerStart::StaticClass()))
					continue;
				const FLOAT Dist = (A->Location - Mid).Size();
				if (!Best || Dist < BestDist - 1.f
					|| (Abs(Dist - BestDist) <= 1.f && appStrcmp(A->GetName(), Best->GetName()) < 0))
				{
					Best = A;
					BestDist = Dist;
				}
			}
		}
		if (Best)
		{
			Spot = Best->Location;
			Yaw0 = Best->Rotation.Yaw;
		}
		Phase = 1;
		PhaseStart = T;
		debugf(NAME_Init, TEXT("%ls: present test: %s, %d s"), MM_LOG, *L->URL.Map, TestSeconds);
	}

	// held on the spot, the view turning steadily
	L->FarMoveActor(P, Spot, 0, 1);
	P->Velocity = FVector(0, 0, 0);
	P->Acceleration = FVector(0, 0, 0);
	P->ViewRotation = FRotator(0, Yaw0 + (INT)((T - PhaseStart) * 8192.0), 0);

	if (Phase == 1 && T - PhaseStart >= 3.0)
	{
		MMTime::StatCount = MMTime::StatHead = 0;
		MMQueue::WaitCount = MMQueue::WaitHead = 0;
		MMPresentStatsReset();
		Phase = 2;
		PhaseStart = T;
	}
	else if (Phase == 2 && T - PhaseStart >= (DOUBLE)TestSeconds)
	{
		Phase = 3;
		debugf(NAME_Init, TEXT("%s"), *Said);
		MMTimeExec(TEXT("MOVIESTATS"), *GLog);
		debugf(NAME_Init, TEXT("%ls: present test done"), MM_LOG);
		GIsRequestingExit = 1;
	}
}

UBOOL MMTimeUnpaced()
{
	return MMTime::Hooked && MMTime::LockStep > 0.0 && MMTime::TakePace <= 0.0;
}

void UOpenGLRenderDevice::MMTimePace()
{
	MMTimeSetup();
	// (in a net game without the hook: the renderer paces, and the game's own
	// limiter, if one is set, holds it back as well)
	MMTime::bPacing = ((MMTime::Hooked || GMMOnline) && FrameLimit > 0.0f && MMTime::LockStep <= 0.0);
	if (MMTime::Hooked && MMTime::LockStep > 0.0 && MMTime::TakePace > 0.0)
	{
		// A locked take held to TakePace pictures per frame of real time: a
		// frame of a 60 fps film with one picture takes at least 1/60 s at
		// 1.0, 1/30 s at 0.5; with 16 pictures (TakePace 16) each picture at
		// least 1/960 s. Slower frames are not waited for. Spares the
		// processor and graphics card the heat of going faster than needed.
		// (No glFinish here, unlike the limiter below: what is saved does not
		// depend on when it is shown, and the graphics card keeps working on
		// the picture while the game prepares the next. The driver holds the
		// game back if it gets more than a frame or two ahead.)
		MMTime::Pace(Clamp<DOUBLE>(MMTime::LockFPS * MMTime::TakePace, 1.0, 100000.0));
	}
	else if (MMTime::bPacing)
	{
		// Have the frame finished before waiting, so what is held is the
		// finished picture: the swap then only shows it. (Left to the swap,
		// the driver may still be drawing after the wait, by an uneven amount.)
		FOpenGLBase::glFinish();
		MMTime::Pace(Clamp<DOUBLE>(FrameLimit, 1.0, 1000.0));
	}
	else
		MMTime::Next = 0.0;
	MMTime::NoteSwap();
}

void UOpenGLRenderDevice::MMTimeExit()
{
	MMPlayersBack(Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr);   // (what the hook would have done)
	MMPosesExit();
	MMTime::Uninstall();
	MMTexAnim::Uninstall();
	// Render.dll's calls to DrawMesh back as they were (MM_ActorHook.cpp)
	MMActorHookUninstall();
	// Render.dll back on real time before this DLL can go away.
	if (MMRenderClockOn())
		MMRenderClockSet(0);
}

// MOVIECLOCK <fps>   lock the world to 1/fps per frame (0 = back to real time)
// MOVIECLOCK         say what it is doing
// MOVIELIMIT <fps>   set the paced limiter (0 = off); same as FrameLimit in the settings
UBOOL UOpenGLRenderDevice::MMTimeExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	// MOVIERENDERER: which renderer this is, by its class
	// ("MMOpenGL.MMOpenGLRenderDevice"), for the mod's settings
	if (ParseCommand(&Cmd, TEXT("MOVIERENDERER")))
	{
		Ar.Logf(TEXT("%ls: %ls"), MM_LOG, GetClass()->GetPathName());
		return 1;
	}
	// MOVIEPACE <r>: a locked take draws at most r pictures per frame of
	// its clock in a real frame's time (1 = real time with one picture a
	// frame, 16 = real time with 16 motion blur pictures a frame, 0.5 = half;
	// 0 = as fast as it goes). Back to 0 with MOVIECLOCK 0.
	if (ParseCommand(&Cmd, TEXT("MOVIEPACE")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			MMTime::TakePace = Clamp<DOUBLE>(appAtof(Cmd), 0.0, 10000.0);
		MMTime::Next = 0.0;
		Ar.Logf(TEXT("%ls: take pace %f"), MM_LOG, MMTime::TakePace);
		return 1;
	}
	// MOVIETEXRATE <r> [FILM=<f>]: while the clock is locked, textures animate r
	// seconds per second of the take (its playback speed: 0.5 in half-speed slow
	// motion). f: seconds of the video a locked second is (less than 1 for the
	// several pictures of one frame with motion blur, 0 while the take holds).
	if (ParseCommand(&Cmd, TEXT("MOVIETEXRATE")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			MMTime::TexRate = Clamp<DOUBLE>(appAtof(Cmd), 0.0, 100.0);
		{
			FLOAT Film = 1.0f;
			Parse(Cmd, TEXT("FILM="), Film);
			MMTime::FilmRate = Clamp<DOUBLE>(Film, 0.0, 1.0);
		}
		Ar.Logf(TEXT("%ls: texture rate %f"), MM_LOG, MMTime::TexRate);
		return 1;
	}
	// MOVIELEVELTIME KEEP|BACK: a take moves the level on by a frame's step
	// and then has the demo manager read the demo to the same moment, which
	// moves the level's clock on by what was read once more: anything that
	// goes by Level.TimeSeconds (a mod's own animations and smoothing,
	// panning surfaces) ran at twice its speed in a take. The clock is noted
	// before the read and put back after it. Only while the take clock is
	// locked, which it never is in a net game.
	if (ParseCommand(&Cmd, TEXT("MOVIELEVELTIME")))
	{
		ULevel* Level = (Viewport && Viewport->Actor) ? Viewport->Actor->GetLevel() : nullptr;
		if (!Level || MMTime::LockStep <= 0.0 || GMMOnline)
		{
			MMTime::LevelOf = nullptr;
			Ar.Logf(TEXT("%ls: level time left alone (no take clock)"), MM_LOG);
			return 1;
		}
		if (ParseCommand(&Cmd, TEXT("KEEP")))
		{
			MMTime::LevelOf = Level;
			MMTime::LevelAt = Level->TimeSeconds;
		}
		else if (ParseCommand(&Cmd, TEXT("BACK")) && MMTime::LevelOf == Level)
		{
			MMTime::LevelOf = nullptr;
			Level->TimeSeconds = MMTime::LevelAt;
			Level->GetLevelInfo()->TimeSeconds = MMTime::LevelAt.GetFloat();
		}
		Ar.Logf(TEXT("%ls: level time %f"), MM_LOG, Level->TimeSeconds.GetFloat());
		return 1;
	}
	// MOVIEDICE START <moment> CLOCK=<seconds>   a take begins (see "The same take
	// twice"): all that is to be the same in every take of this moment starts
	// from it, the clock the pictures are drawn by from CLOCK
	// MOVIEDICE <moment> [n]   its next step: the demo is about to be read to that
	// moment, or stands there and the world goes on without it for the n-th step
	// MOVIEDICE AGAIN   in the update of a take's level, after the map's own actors
	// MOVIEDICE SEEK [<moment> [AGAIN]]   outside a take, a step of a seek; without
	// a moment, before its first
	// MOVIEDICE SEEK <moment> NEXT   a seek of udemo's is about to be made, in this
	// frame or as the next one begins
	if (ParseCommand(&Cmd, TEXT("MOVIEDICE")))
	{
		if (ParseCommand(&Cmd, TEXT("AGAIN")))
		{
			MMTime::Dice(3);
			return 1;
		}
		if (ParseCommand(&Cmd, TEXT("SEEK")))
		{
			TCHAR* Rest = nullptr;
			const QWORD To = (QWORD)Max<INT>(appStrtoi(Cmd, &Rest, 10), 0);
			const TCHAR* Then = Rest;
			if (!GMMInDemo || MMTime::LockStep > 0.0)
				return 1;
			if (Rest == Cmd)
			{
				MMTime::Named();
				return 1;
			}
			const UBOOL Again = Then && ParseCommand(&Then, TEXT("AGAIN"));
			MMTime::Landed = MMTime::LandedPictures;
			MMTime::SeekRoll = (To << 19) + (Again ? 5 : 4);
			MMTime::SeekNext = Then && ParseCommand(&Then, TEXT("NEXT"));
			MMTime::Roll(MMTime::SeekRoll);
			return 1;
		}
		ULevel* Level = (Viewport && Viewport->Actor) ? Viewport->Actor->GetLevel() : nullptr;
		const UBOOL Begins = ParseCommand(&Cmd, TEXT("START"));
		if (!Level || MMTime::LockStep <= 0.0)
			return 1;
		TCHAR* Rest = nullptr;
		const QWORD At = (QWORD)Max<INT>(appStrtoi(Cmd, &Rest, 10), 0);
		MMTime::Moment = At << 16;
		if (Begins)
		{
			FLOAT Clock = 0.f;
			Parse(Cmd, TEXT("CLOCK="), Clock);
			MMTime::Same = MMTime::Fresh = 1;
			MMTime::Shift = (DOUBLE)Clock - Level->TimeSeconds.GetDouble();
			if (MMTime::TexTime >= 0.0)
			{
				const DOUBLE Glow = 0.78539816339744831;   // (a turn of the sine)
				DOUBLE On = appFmod(Clock - MMTime::TexTime, Glow);
				if (On < 0.0)
					On += Glow;
				MMTime::TexTime += On;
				for (TObjectIterator<UTexture> It; It; ++It)
					if (It->AnimNext)
					{
						It->AnimCur = nullptr;
						It->Accumulator = 0.f;
						It->LastUpdateTime = FTime(MMTime::TexTime);
					}
			}
			MMTime::FilmTime = Clock;
			MMTime::Named();
		}
		else if (Rest)
			MMTime::Moment += (QWORD)Max<INT>(appStrtoi(Rest, nullptr, 10), 0);
		MMTime::Dice(1);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIECLOCK")))
	{
		MMTimeSetup();
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
		{
			DOUBLE Fps = appAtof(Cmd);
			if (Fps > 0.0 && GMMOnline)
			{
				Say(Ar, FString::Printf(TEXT("%ls: the take clock is not used in a net game"), MM_LOG));
				return 1;
			}
			if (Fps > 0.0 && !MMTime::Hooked)
			{
				Say(Ar, FString::Printf(TEXT("%ls: the take clock is not available (engine tick not hooked)"), MM_LOG));
				return 1;
			}
			if (Fps <= 0.0)
			{
				MMTime::TexRate = MMTime::FilmRate = 1.0;
				MMTime::TakePace = 0.0;
			}
			MMTime::LockFPS  = (Fps > 0.0) ? Fps : 0.0;
			MMTime::LockStep = (Fps > 0.0) ? 1.0 / Fps : 0.0;
			MMTime::Same = MMTime::Fresh = 0;
			if (Fps > 0.0)
				MMTime::LockedFrames = 0;   // counted from each lock; kept after unlocking to report
			MMTime::Next = 0.0;
			debugf(TEXT("%ls: take clock %s"), MM_LOG, *(MMTime::LockStep > 0.0 ? FString::Printf(TEXT("locked at %f fps"), MMTime::LockFPS) : FString(TEXT("off (real time)"))));
		}
		Say(Ar, FString::Printf(TEXT("%ls: take clock %s, %d frames locked, paced limit %f, hooked %d"), MM_LOG,
			MMTime::LockStep > 0.0 ? TEXT("on") : TEXT("off"), (INT)MMTime::LockedFrames, FrameLimit, MMTime::Hooked ? 1 : 0));
		return 1;
	}
	// MOVIESTATS: how evenly the last frames (up to 1200) went to the screen.
	if (ParseCommand(&Cmd, TEXT("MOVIESTATS")))
	{
		if (ParseCommand(&Cmd, TEXT("RESET")))
		{
			MMTime::StatCount = MMTime::StatHead = 0;
			MMQueue::WaitCount = MMQueue::WaitHead = 0;
			MMPresentStatsReset();
			Say(Ar, FString::Printf(TEXT("%ls: frame stats cleared"), MM_LOG));
			return 1;
		}
		INT N = MMTime::StatCount;
		if (N < 10)
		{
			Say(Ar, FString::Printf(TEXT("%ls: not enough frames yet"), MM_LOG));
			return 1;
		}
		// (A plain array: no standard containers in files that include the
		// engine headers - see MM_Capture.h.)
		static DOUBLE V[MMTime::StatMax];
		DOUBLE Sum = 0.0;
		for (INT i = 0; i < N; i++)
		{
			V[i] = MMTime::StatTimes[i] * 1000.0;
			Sum += V[i];
		}
		std::sort(V, V + N);
		DOUBLE Mean = Sum / N, Var = 0.0;
		for (INT i = 0; i < N; i++)
			Var += (V[i] - Mean) * (V[i] - Mean);
		Say(Ar, FString::Printf(TEXT("%ls: last %d frames: mean %.3f ms (%.2f fps), spread %.3f ms, 1%% %.3f, 50%% %.3f, 99%% %.3f, longest %.3f ms (limit %.2f)"), MM_LOG,
			N, Mean, 1000.0 / Mean, appSqrt(Var / N), V[N / 100], V[N / 2], V[N * 99 / 100], V[N - 1], FrameLimit));
		// the frame-queue limit's waits, while it is on
		const INT QN = MMQueue::WaitCount;
		if (QN >= 10)
		{
			DOUBLE QSum = 0.0;
			for (INT i = 0; i < QN; i++)
			{
				V[i] = MMQueue::Wait[i] * 1000.0;
				QSum += V[i];
			}
			std::sort(V, V + QN);
			Say(Ar, FString::Printf(TEXT("%ls: waits for the graphics card (MaxFramesQueued %d), last %d frames: mean %.3f ms, 50%% %.3f, 99%% %.3f, longest %.3f ms"), MM_LOG,
				Clamp(MaxFramesQueued, 0, 2), QN, QSum / QN, V[QN / 2], V[QN * 99 / 100], V[QN - 1]));
		}
		MMPresentStats(Ar);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIELIMIT")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			FrameLimit = Max(0.0f, (FLOAT)appAtof(Cmd));
		Say(Ar, FString::Printf(TEXT("%ls: paced limit %f"), MM_LOG, FrameLimit));
		return 1;
	}
	return 0;
}

// The take clock's frames per second (0 while it is off): video files take
// their frame rate from it.
DOUBLE MMTimeLockedFPS()
{
	return MMTime::LockFPS;
}

/*-----------------------------------------------------------------------------
	The render clock: while a demo's take runs on the take clock (or with
	MMGL_RENDERCLOCK=1 for tests).

	The game's mesh renderer (Render.dll) reads the real time through Core's
	appSecondsNew. Given this clock instead, whatever it times by that - stats,
	and possibly the mesh lighting's fade - goes by the take clock in a take
	and stands still while the level is paused.
-----------------------------------------------------------------------------*/

static DOUBLE MMRenderSeconds()
{
	if (MMTime::RenderTime < 0.0)
		return appSecondsNew();
	return MMTime::RenderTime;
}

static void*  GRenderClockOriginal = nullptr;   // Render.dll's own appSecondsNew, while patched
static UBOOL  GRenderClockOn = 0;
static UBOOL  GRenderClockFailed = 0;

UBOOL MMRenderClockOn()
{
	return GRenderClockOn || GRenderClockFailed;   // (a failed attempt is not tried again every frame)
}

static void** RenderClockSlot();

// Render.dll's import of appSecondsNew pointed at MMRenderSeconds, or back.
UBOOL MMRenderClockSet(UBOOL On)
{
	void** Slot = RenderClockSlot();
	if (!Slot)
	{
		GRenderClockFailed = On;
		return 0;
	}
#ifdef _WIN32
	DWORD Old;
	if (!VirtualProtect(Slot, sizeof(void*), PAGE_READWRITE, &Old))
	{
		GRenderClockFailed = On;
		return 0;
	}
	if (On)
	{
		if (*Slot != (void*)&MMRenderSeconds)
			GRenderClockOriginal = *Slot;
		*Slot = (void*)&MMRenderSeconds;
	}
	else if (GRenderClockOriginal)
		*Slot = GRenderClockOriginal;
	VirtualProtect(Slot, sizeof(void*), Old, &Old);
#endif
	GRenderClockOn = On;
	GRenderClockFailed = 0;
	return 1;
}

// The slot in Render.dll's import table that holds appSecondsNew.
static void** RenderClockSlot()
{
#ifdef _WIN32
	HMODULE Mod = GetModuleHandleW(L"Render.dll");
	if (!Mod)
		return nullptr;
	BYTE* Base = (BYTE*)Mod;
	IMAGE_DOS_HEADER* Dos = (IMAGE_DOS_HEADER*)Base;
	IMAGE_NT_HEADERS* Nt = (IMAGE_NT_HEADERS*)(Base + Dos->e_lfanew);
	IMAGE_DATA_DIRECTORY Dir = Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!Dir.VirtualAddress)
		return nullptr;
	for (IMAGE_IMPORT_DESCRIPTOR* D = (IMAGE_IMPORT_DESCRIPTOR*)(Base + Dir.VirtualAddress); D->Name; D++)
	{
		if (_stricmp((const char*)(Base + D->Name), "Core.dll") != 0)
			continue;
		IMAGE_THUNK_DATA* Names = (IMAGE_THUNK_DATA*)(Base + (D->OriginalFirstThunk ? D->OriginalFirstThunk : D->FirstThunk));
		IMAGE_THUNK_DATA* Slots = (IMAGE_THUNK_DATA*)(Base + D->FirstThunk);
		for (; Names->u1.AddressOfData; Names++, Slots++)
		{
			if (IMAGE_SNAP_BY_ORDINAL(Names->u1.Ordinal))
				continue;
			IMAGE_IMPORT_BY_NAME* N = (IMAGE_IMPORT_BY_NAME*)(Base + Names->u1.AddressOfData);
			if (strcmp((const char*)N->Name, "?appSecondsNew@@YANXZ") != 0)
				continue;
			return (void**)&Slots->u1.Function;
		}
	}
#endif
	return nullptr;
}
