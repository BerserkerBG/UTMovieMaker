//=============================================================================
// BM_Core - UTMovieMaker in a demo that is being played: finds who is who, and
// runs the effects, once a frame.
//
// BM_Keeper makes one in every level where udemo plays a demo, and in no
// other level: no effect of UTMovieMaker is ever put into a game, on this
// machine or on a server. BM_Watch calls Frame once a frame, after the
// level's own update and before the frame is drawn.
//
// The effects are actors of their own, made here: BM_Repeater (the echoes of
// the recorder), BM_Matte (the black world with white players) and BM_Clean
// (the clean plate). Their order in a frame matters (see Frame). And X-ray
// (BM_XRay), last.
//
// And the recorder's smoothing (BM_RecSmooth), made here once and left to
// itself: it does its work in its own update, earlier in the frame, so the
// effects see the recorder where it is drawn.
//
// And the other players' (PlayersFrame), which is the renderer's work. A mod
// that puts something before a player's eyes in the level's own update - a gun
// of its own in his hand - can have it done before that (see Trigger).
//
// And the player the spectator watches, watched again after a seek back
// (KeepView).
//
// And the sounds a seek back would leave playing, stopped (SeekSounds).
//
// And the Extras tab's: World float (FloatFrame), udemo's lines on where a
// seek landed kept off the screen (SeekFrame), and a paused demo kept paused
// when the menus close (MenuPauseFrame).
//=============================================================================
class BM_Core extends Actor;

var PlayerPawn Viewer;          // whoever's screen this is
var DemoPlaybackSpec Spec;      // the same actor, when it is udemo's spectator
var PlayerPawn Rec;             // the player who recorded the demo (None in a server's demo)
var BM_Repeater Repeater;
var BM_Matte Matte;
var BM_Clean Clean;
var BM_XRay XRay;               // X-ray, while it is on (see XRayFrame)
var BM_RecSmooth Smooth;        // the recorder's smoothing (see the top)
var BM_NPLGuard NPLGuard;       // keeps NPLoader's client code out of a demo (see Frame)
var BM_AnimHold AnimHold;       // IG+'s own animations in pauses and takes (see AnimFrame)
var int Serial;                 // this core's number, given by BM_Watch (see BM_MatteState)
var string SentHud, SentGrade, SentAside;  // what the renderer was told last (MOVIEHUD, MOVIEGRADE, MOVIEASIDE)
var string SentPlayers, SentPoses, SentFades;  // ... of the players' smoothing (PlayersFrame)
var bool bTimed;                    // this demo was looked at once: played by time, not by frames
var bool bPlaced;                   // the players have been put in place for this frame already (Trigger)
var int KeepID;                 // PlayerID of the player watched, -1 for none (see KeepView)
var bool bKeepBehind;           // whether he was watched from behind
var bool bInSeek;               // udemo was seeking last frame
var float KeepUntil;            // demo time he is looked for until after a seek, 0 when not looking
var BM_SeekHUD SeekHUD;         // lent to the spectator while a seek lands (SeekFrame)
var bool bHeldPause;            // udemo's SetPause shut while the menus are open over a paused demo (MenuPauseFrame)

// World float (FloatFrame)
var bool  bFloating;            // engaged: the driver stands at the demo's end, the world runs (MM_Core.WorldFloating reads it; BersCam does, by name)
var bool  bFloatInCharge;       // this float is the one used: on, and not standing down for BersCam's (read by name by a BersCam that follows it)
var float FloatAt;              // udemo's packet time when it engaged (a seek landing before it ends the float)
var float ReadEst;              // where udemo's reading clock is, as followed here (see FloatFrame)
var float ReadRate;             // its seconds per level second, measured over the demo (0: not yet)
var DemoPlaybackSpec LastSpec;  // whose demo ReadRate is
var float RateLevel0, RatePacket0;  // the start of the measuring
var float LastLevelT;           // Level.TimeSeconds last frame (-1: start again)
var float AdvAvg;               // what the reading clock goes on by in a frame, on average lately
var bool  bWorldPaused;         // the world paused while floating (by the pause key or the footer), as of last frame
var bool  bFloatSeek;           // a seek began while floating (FloatFrame decides once it lands)
var bool  bAirHalved;           // the spectator's AirSpeed halved while floating
var float SavedAirSpeed;
var float StopT;                // the level's time at the last StopWatched
var float TakeStep;             // the take's last step (FloatFrame)
var MM_Core TakeActor;          // the recorder (TakeCore)
var Actor CamCore;              // BersCam's core, if there is one (read by name)

// ClockFrame
var BM_ClockWatch ClockWatch;   // samples the clock through a seek (ClockSample)
var GameReplicationInfo ClockGRI;
var DemoPlaybackSpec ClockSpec; // whose demo the clock below is of
var bool  bEmu;                 // the clock below is known
var bool  bEmuSeed;             // the stream started over: taken from the new GameReplicationInfo
var bool  bEmuSeek;             // a seek is being followed: put on the game's clock once it lands
var float EmuT;                 // the packet time it is at
var float EmuLo, EmuHi;         // RemainingTime is between these
var float EmuE;                 // ElapsedTime as the client would count it
var bool  bEmuStop;             // the countdown stopped (replicated)
var int   EmuRM;                // RemainingMinute as last seen (replicated, a whole minute's value)
var int   SeenR;                // the game's RemainingTime as last seen
var float SeenSC;               // and its SecondCount: moves on only as the client counts
var bool  bEmuBack;             // the stream started over in this seek
var bool  bClockEnd;            // the demo time the countdown ends at is known
var float ClockEnd;

// SeekSounds
var DemoPlaybackSpec SnapSpec;  // whose level the snapshot is of
var Actor SnapA[512];           // the level's own replicated actors...
var Sound SnapS[512];           // ...and their AmbientSound as the demo began
var int   SnapN;
var bool  bSeekDone;            // this seek has been seen to
var int   CamLook;              // frames until it is looked for again
// BackFrame
var float LastRead;             // SeekTo: how far the demo is read once udemo's seek is made
var bool  bBackClean;           // a seek back is being made: see BackClean
var BM_SeekDice Dice;           // the marks a seek makes, alike every time
var DemoPlaybackSpec BackSpec;  // whose demo the values below are of
var class<HUD> KeptHUD;         // the HUD the viewer had in play (another mod's swap)
var bool  bBackSeeking;         // a seek is going on
var float PlayT;                // the demo time of the last frame played
var float LandT;                // where the last seek landed
var bool  bBackHUD;             // the kept HUD is to be put back (paused)
var HUD   MOTDHUD;              // the HUD whose match info was seen to last

// In a take: the random numbers again, now that the map's own actors have been
// updated (MOVIEDICE, MMOpenGL's MM_Time.cpp). This actor is there from the
// demo's beginning, and what the demo brings in after every seek comes after it.
// And nothing is left out, however long the take's steps are: by a frame's length
// the engine tells the level to save on detail, and marks and pieces go sooner.
// The same in a seek, which runs the level through its last seconds.
event Tick(float Delta)
{
	if (Spec == None)
		return;
	if (class'MM_Core'.default.bRecordingNow)
		Spec.ConsoleCommand("MOVIEDICE AGAIN");
	else if (Spec.bSeeking && Spec.Driver != None)
	{
		if (bBackClean)
			BackClean();
		Spec.ConsoleCommand("MOVIEDICE SEEK" @ int(Spec.Driver.GetCurrentTime() * 10000.0) @ "AGAIN");
	}
	else
		return;
	Level.bDropDetail = false;
	Level.bAggressiveLOD = false;
}

// Once a frame, from BM_Watch.
//
// Matte dresses players up for the frame to be drawn, and takes the dress
// off again at the start of the next frame's work (Undress), before anything
// here looks at them. So the Repeater, which comes next, notes the recorder
// as he really looks, and Matte dresses him and his echoes alike. Clean
// Plate does the same with what it leaves out (Restore, then Frame, last).
function Frame(BM_Watch W)
{
	FindDemo();
	AnimFrame();
	if (!bPlaced)
		PlayersFrame();
	bPlaced = false;
	KeepView();
	SeekSounds();
	FloatFrame();
	SeekFrame();
	BackFrame();
	ClockFrame();
	MenuPauseFrame();
	RenderFrame();
	if (Spec != None && (Smooth == None || Smooth.bDeleteMe))
		Smooth = Spawn(class'BM_RecSmooth');
	// only in a demo: a game that uses NPLoader needs it
	if (Spec != None && class'MM_Core'.default.bSilenceNPLoader)
	{
		if (NPLGuard == None || NPLGuard.bDeleteMe)
			NPLGuard = Spawn(class'BM_NPLGuard');
	}
	else if (NPLGuard != None)
	{
		if (!NPLGuard.bDeleteMe)
			NPLGuard.Destroy();
		NPLGuard = None;
	}
	if (Spec != None && (Dice == None || Dice.bDeleteMe))
	{
		Dice = Spawn(class'BM_SeekDice');
		if (Dice != None)
			Dice.Core = self;
	}
	if (Matte == None || Matte.bDeleteMe)
	{
		Matte = Spawn(class'BM_Matte');
		if (Matte != None)
			Matte.Core = self;
	}
	if (Repeater == None || Repeater.bDeleteMe)
	{
		Repeater = Spawn(class'BM_Repeater');
		if (Repeater != None)
			Repeater.Core = self;
	}
	if (Clean == None || Clean.bDeleteMe)
	{
		Clean = Spawn(class'BM_Clean');
		if (Clean != None)
			Clean.Core = self;
	}
	if (Clean != None)
		Clean.Restore();
	if (Matte != None)
		Matte.Undress();
	if (Repeater != None)
		Repeater.Frame();
	if (Matte != None)
		Matte.Frame(W);
	if (Clean != None)
		Clean.Frame();
	XRayFrame();
}

// IG+'s own animations in a pause and in a take (BM_AnimHold). First of the
// frame's work: the effects see the players so.
function AnimFrame()
{
	if (Spec == None || Spec.Driver == None || !class'MM_Core'.default.bHoldPoses)
	{
		if (AnimHold != None && !AnimHold.bDeleteMe)
			AnimHold.Destroy();
		AnimHold = None;
		return;
	}
	if (AnimHold == None || AnimHold.bDeleteMe)
		AnimHold = Spawn(class'BM_AnimHold');
	if (AnimHold != None)
		AnimHold.Frame(Spec);
}

// Asked for by a mod that needs the players where the picture will have them
// before Frame has put them there: at the end of the level's update, once
// everything in it has had its own.
event Trigger(Actor Other, Pawn EventInstigator)
{
	if (Spec == None || Spec.bDeleteMe || Viewer != Spec)
		return;
	PlayersFrame();
	bPlaced = true;
}

// Smooth players: MMOpenGL reads the demo a little ahead and puts everyone
// but the recorder where a smooth line through his places has him, for the
// picture only (MOVIEPLAYERS). Before the effects and before any camera is
// worked out, so all of them see the players there. And smooth animations
// (MOVIEPOSES) and effects (MOVIEFADES).
function PlayersFrame()
{
	local string S;
	local MM_Core T;

	if (Viewer == None)
		return;
	S = "MOVIEPOSES OFF";
	if (Spec != None && class'BM_RecSmooth'.default.bSmoothAnims)
		S = "MOVIEPOSES ON";
	if (S != SentPoses)
	{
		SentPoses = S;
		Viewer.ConsoleCommand(S);
	}
	S = "MOVIEFADES OFF";
	if (Spec != None && class'BM_RecSmooth'.default.bSmoothFx)
		S = "MOVIEFADES ON";
	if (S != SentFades)
	{
		SentFades = S;
		Viewer.ConsoleCommand(S);
	}
	S = "MOVIEPLAYERS OFF";
	if (Spec != None && Spec.Driver != None && class'BM_RecSmooth'.default.bSmoothPlayers)
		S = "MOVIEPLAYERS ON SMOOTH=" $ Clamp(class'BM_RecSmooth'.default.PlayerSmoothing, 0, 100);
	if (S != SentPlayers)
	{
		SentPlayers = S;
		Viewer.ConsoleCommand(S);
	}
	if (Spec == None || Spec.Driver == None || Spec.bSeeking || Spec.SeekTick > 0)
		return;
	// Started Frame based (what demoplay does without ?timebased), it is
	// drawn one picture for each of the server's, however many more the game
	// could: nothing there to be smooth. Time based then, once: what is picked
	// in udemo's own window after that stays.
	if (!bTimed)
	{
		bTimed = True;
		if (S != "MOVIEPLAYERS OFF" && Spec.Driver.PlayBackMode == 1 && class'MM_Core'.static.RendererNext(Viewer) != "")
			Spec.Driver.SetPlayBackMode(0);
	}
	// udemo turns the view of a player it watches by a smoothing of its own, a
	// little late: told that the last turn took no time at all, it shows this one
	// as it is
	if (S != "MOVIEPLAYERS OFF")
	{
		Spec.TimePassed = 0;
		Spec.TotalTimeR = 0;
		Spec.UpdateTimes = 0;
	}
	// (sent with all of it off too: the renderer goes by a take's clock for more)
	// a take goes by a clock of its own, a little past the last packet it has read
	S = "MOVIEPLAYERS FRAME";
	T = TakeCore();
	if (T != None && T.bRecording)
		S = S @ "AHEAD=" $ FClamp(T.StepT - Spec.Driver.GetCurrentTime(), 0.0, 0.5);
	Viewer.ConsoleCommand(S);
}

// Fix game clock (MM_Core.bFixGameClock): the match clock right after a seek.
//
// A server sends a client the game's RemainingTime and ElapsedTime once,
// when its GameReplicationInfo first arrives; the client counts on by
// itself, a second at a time (GameReplicationInfo.Timer): the elapsed time
// always, the remaining time while the countdown runs (bStopCountDown, which
// is replicated), set to the server's own at each whole minute
// (RemainingMinute, replicated) and at the match's start. A seek reads the
// demo without running the level: nothing counts. Back, the stream starts
// over with a new GameReplicationInfo and the demo's start clock; forward,
// the clock stays where it was - until the next whole minute for the
// remaining time, for good for the elapsed time.
//
// So the client's counting is done here instead, through the seek: udemo
// keeps its packet time current as it reads, and every actor the stream
// spawns comes here (BM_ClockWatch), with what the stream has set so far.
// Those moments can be far apart, so the remaining time is kept as a range:
// counted down between two of them, and narrowed by every value the server
// set in between - a whole minute, the countdown's start or stop, and the
// remaining time itself, which some mods send again every few seconds (IG+
// to its spectators, a demo's recorder among them). The demo time the
// countdown ends at, noted whenever such a value is seen as it comes, tells
// the second within the range. Once the seek lands the game's clock is set
// to it - for every seek: udemo's own (the bar, -10s, +10s, seekto),
// BersCam's. While the demo plays, the game's own clock is taken as it is.
// (Demo time is real time, and so are the match's seconds at any game
// speed: a second is a second here.)
function ClockFrame()
{
	local GameReplicationInfo G;
	local float T;

	if (Spec == None || Spec.Driver == None || !class'MM_Core'.default.bFixGameClock)
	{
		if (ClockWatch != None)
			ClockWatch.Destroy();
		ClockWatch = None;
		ClockSpec = None;
		bEmu = false;
		bEmuSeek = false;
		return;
	}
	if (ClockWatch == None || ClockWatch.bDeleteMe)
	{
		ClockWatch = Spawn(class'BM_ClockWatch');
		if (ClockWatch != None)
			ClockWatch.Core = self;
	}
	if (Spec != ClockSpec)
	{
		ClockSpec = Spec;
		bEmu = false;
		bEmuSeek = false;
		bClockEnd = false;
	}
	T = Spec.Driver.GetCurrentTime();
	if (Spec.SeekTick != 0 || Spec.bSeeking)
	{
		// (the frames udemo's flag stays up: the clock as counted, on show;
		// also when nothing was spawned on the way)
		if (bEmu && Abs(T - EmuT) > 0.5)
			bEmuSeek = true;
		if (bEmuSeek)
		{
			ClockStep(T, None);
			if (!bEmuSeed)
				ClockPut(false);
		}
		return;
	}
	G = ClockOf(None);
	if (G == None)
		return;
	ClockView(G);
	if (bEmuSeek)
	{
		bEmuSeek = false;
		ClockStep(T, None);
		if (bEmu && !bEmuSeed)
			ClockPut(true);
	}
	// playing: the game's own clock (and what the server sets, noted)
	else if (bEmu && !bEmuSeed && T >= EmuT)
	{
		if (!bClockEnd && !bEmuStop && !G.bStopCountDown && EmuRM == 0 && G.RemainingTime == SeenR - 1 && T - EmuT < 0.6)
		{
			bClockEnd = true;
			ClockEnd = T + G.RemainingTime;
		}
		ClockStep(T, None);
	}
	ClockTake(G, T);
	EmuLo = G.RemainingTime;
	EmuHi = EmuLo;
	bEmuBack = false;
}

// An actor the stream spawned (BM_ClockWatch): through a seek, the clock
// counted on to this moment of the demo.
function ClockSample(Actor Spawned)
{
	if (Spec == None || Spec.Driver == None || !(Spec.SeekTick != 0 || Spec.bSeeking))
		return;
	if (!bEmuSeek)
	{
		// (a seek before the clock was seen: taken from the game's
		// GameReplicationInfo as it comes)
		if (!bEmu)
		{
			bEmu = true;
			bEmuSeed = true;
		}
		bEmuSeek = true;
	}
	// the stream's own clock coming (it started over): its first values come
	// after this, with the next actor
	if (GameReplicationInfo(Spawned) != None)
	{
		ClockGRI = GameReplicationInfo(Spawned);
		bEmuSeed = true;
		return;
	}
	ClockStep(Spec.Driver.GetCurrentTime(), Spawned);
}

// The game's GameReplicationInfo: the one the stream last spawned
// (ClockSample), or the newest in the level, but Skip.
function GameReplicationInfo ClockOf(Actor Skip)
{
	local GameReplicationInfo G;

	if (ClockGRI != None && !ClockGRI.bDeleteMe && ClockGRI != Skip)
		return ClockGRI;
	ClockGRI = None;
	foreach AllActors(class'GameReplicationInfo', G)
		if (!G.bDeleteMe && G != Skip)
			ClockGRI = G;
	return ClockGRI;
}

// The game's clock as it is now, taken as seen at packet time T.
function ClockTake(GameReplicationInfo G, float T)
{
	bEmu = true;
	bEmuSeed = false;
	EmuT = T;
	EmuE = G.ElapsedTime;
	bEmuStop = G.bStopCountDown;
	EmuRM = G.RemainingMinute;
	SeenR = G.RemainingTime;
	SeenSC = G.SecondCount;
}

// The clock counted on to packet time T, the way GameReplicationInfo.Timer
// counts, with what the stream has set by then. The stream gone back (a
// seek back started it over): taken anew from its GameReplicationInfo once
// that has come with its first values (not the moment it is spawned).
function ClockStep(float T, Actor Spawned)
{
	local GameReplicationInfo G;
	local float D;
	local int R;
	local bool bCounts;

	if (!bEmu)
		return;
	if (T < EmuT - 0.5)
		bEmuSeed = true;
	G = ClockOf(Spawned);
	if (G == None || G == Spawned)
		return;
	R = G.RemainingTime;
	if (bEmuSeed)
	{
		ClockTake(G, T);
		EmuHi = R;
		EmuLo = R;
		bEmuBack = true;
		// (seen late only: the start's value may stand there still)
		if (T > 1.5 && !bEmuStop)
		{
			EmuE += T;
			EmuHi = Max(R, EmuRM);
			EmuLo = FMax(0, FMin(EmuLo, EmuHi - T));
		}
		return;
	}
	D = FMax(0, T - EmuT);
	EmuE += D;
	// (started or stopped since: at some moment in between)
	if (!bEmuStop || !G.bStopCountDown)
		EmuLo = FMax(0, EmuLo - D);
	if (!bEmuStop && !G.bStopCountDown)
		EmuHi = FMax(0, EmuHi - D);
	// a whole minute the server set
	if (G.RemainingMinute != 0 && G.RemainingMinute != EmuRM)
		ClockSet(G.RemainingMinute, D, T, true);
	// The remaining time the server set: a change while the client's own
	// counting stood still, or one it cannot have made (it only goes down,
	// at most five times a second when it has fallen behind).
	bCounts = G.SecondCount != SeenSC;
	if (EmuRM == G.RemainingMinute && R != SeenR
		&& (!bCounts || R > SeenR + 1 || SeenR - R > 10 + 5.5 * FMin(D, 10.0)))
		ClockSet(R, D, T, !bCounts);
	EmuT = FMax(EmuT, T);
	bEmuStop = G.bStopCountDown;
	EmuRM = G.RemainingMinute;
	SeenR = R;
	SeenSC = G.SecondCount;
}

// The server set the remaining time to R at some moment of the last D
// seconds before T (bSure: to just that, nothing counted off it yet).
function ClockSet(int R, float D, float T, bool bSure)
{
	local float Lo;

	Lo = R;
	if (!bEmuStop || !ClockGRI.bStopCountDown)
		Lo = FMax(0, R - D);
	if (EmuLo > R + 1.5 || EmuHi < Lo - 1.5)
	{
		EmuLo = Lo;
		EmuHi = R;
	}
	else
	{
		EmuLo = FClamp(EmuLo, Lo, R);
		EmuHi = FClamp(EmuHi, Lo, R);
	}
	if (bSure && D < 0.6 && !ClockGRI.bStopCountDown && R > 0)
	{
		bClockEnd = true;
		ClockEnd = T + R - 0.5 * D;
	}
}

// The remaining time at packet time T, out of the range: by the countdown's
// end when that is known. A range left wide without it (hardly anything
// seen on the way): after a seek forward the game's own clock, after a seek
// back, which leaves that one at the start's, counted from the start.
function float ClockNow(float T)
{
	if (bClockEnd && !bEmuStop && ClockEnd - T > EmuLo - 1.5 && ClockEnd - T < EmuHi + 1.5)
		return FMax(0, ClockEnd - T);
	if (EmuHi - EmuLo < 3.0)
		return 0.5 * (EmuLo + EmuHi);
	if (!bEmuBack && SeenR > EmuLo - 1.5 && SeenR < EmuHi + 1.5)
		return SeenR;
	return EmuLo;
}

// After a seek back the spectator can be left pointing at the
// GameReplicationInfo the stream had before it started over, gone now: its
// scoreboard then shows that one's leftovers (an elapsed time of the whole
// session). Pointed at the game's.
function ClockView(GameReplicationInfo G)
{
	if (Spec.GameReplicationInfo != G && (Spec.GameReplicationInfo == None || Spec.GameReplicationInfo.bDeleteMe))
		Spec.GameReplicationInfo = G;
}

// The game's clock set to the one counted (bSay: the log told).
function ClockPut(bool bSay)
{
	local GameReplicationInfo G;

	G = ClockOf(None);
	if (G == None)
		return;
	ClockView(G);
	G.ElapsedTime = int(EmuE + 0.5);
	G.RemainingTime = int(ClockNow(EmuT) + 0.5);
	G.RemainingMinute = 0;
	G.SecondCount = Level.TimeSeconds;
	EmuRM = 0;
	SeenR = G.RemainingTime;
	SeenSC = G.SecondCount;
	if (bSay && bEmuStop)
		Log("UTMovieMaker: game clock put right after a seek to" @ int(EmuT) $ "s:" @ G.ElapsedTime $ "s elapsed," @ G.RemainingTime $ "s remaining (countdown stopped)");
	else if (bSay)
		Log("UTMovieMaker: game clock put right after a seek to" @ int(EmuT) $ "s:" @ G.ElapsedTime $ "s elapsed," @ G.RemainingTime $ "s remaining");
}

// Right after a seek. A seek back starts the demo over and gives the viewer
// a new HUD, as at the demo's start:
// - every new HUD shows the match info (server, game, map, author) for its
//   first seconds, as when a demo begins: after a seek back, whenever a mod
//   puts its own HUD in place later on, and after a seek forward made in
//   those first seconds (the read does not tick the HUD on). With Hide seek
//   messages on, it is kept to what the demo's start would show at this
//   point: nothing, past its first seconds.
// - the HUD is the game type's own: a mod that put its own HUD in place (IG+
//   gives a server demo UTPure's HUD with its match timer) does so again on
//   its next tick, which never comes while the demo is paused - the timer
//   stays off until the demo plays. With Fix game clock after seeks on, the
//   HUD the viewer had is put back then, as the mod puts it (only one made
//   from the new one's class: a swap like the mod's, never another HUD).
// BersCam's and UTMovieMaker's own stand-in HUDs are never kept.
function BackFrame()
{
	local float T;
	local HUD H;
	local string C;

	if (Spec == None || Spec.Driver == None)
	{
		BackSpec = None;
		return;
	}
	if (Spec != BackSpec)
	{
		BackSpec = Spec;
		KeptHUD = None;
		bBackSeeking = false;
		bBackHUD = false;
		MOTDHUD = None;
		PlayT = 0;
	}
	T = Spec.Driver.GetCurrentTime();
	if (Spec.SeekTick != 0 || Spec.bSeeking)
	{
		// (the frames udemo holds a landing: the new HUD shows already)
		bBackSeeking = true;
		BackMOTD(Spec.myHUD, T);
		return;
	}
	if (bBackSeeking)
	{
		bBackSeeking = false;
		LandT = T;
		MOTDHUD = None;
		if (T < PlayT - 0.5)
			bBackHUD = class'MM_Core'.default.bFixGameClock && KeptHUD != None;
	}
	PlayT = T;
	if (T > LandT + 2.0)
		bBackHUD = false;
	H = Spec.myHUD;
	if (H == None || H.bDeleteMe)
		return;
	if (bBackHUD && H.Class != KeptHUD && ClassIsChildOf(KeptHUD, H.Class)
		&& (Spec.Driver.IsPaused() != 0 || Level.Pauser != ""))
	{
		H = Spec.Spawn(KeptHUD, Spec);
		if (H != None)
		{
			H.HUDMutator = Spec.myHUD.HUDMutator;
			Spec.myHUD.Destroy();
			Spec.myHUD = H;
			Spec.HUDType = KeptHUD;
			if (Spec.Scoring != None)
				Spec.Scoring.OwnerHUD = H;
			Log("UTMovieMaker: the viewer's HUD put back after a seek back (" $ KeptHUD $ ")");
		}
		bBackHUD = false;
		H = Spec.myHUD;
	}
	// (a new HUD, or the frames right after a landing)
	if (H != MOTDHUD || T < LandT + 2.0)
		BackMOTD(H, T);
	MOTDHUD = H;
	if (!bBackHUD)
	{
		C = string(H.Class);
		if (Left(C, 13) != "UTMovieMaker." && Left(C, 8) != "BersCam.")
			KeptHUD = H.Class;
	}
}

// The match info of HUD H kept to what the demo's start shows at time T.
function BackMOTD(HUD H, float T)
{
	local string C;

	if (H == None || H.bDeleteMe || !class'MM_Core'.default.bHideSeekMessages)
		return;
	C = H.GetPropertyText("MOTDFadeOutTime");
	if (C != "" && float(C) > FMax(0, 350 - 55 * T))
		H.SetPropertyText("MOTDFadeOutTime", string(FMax(0, 350 - 55 * T)));
}

// A seek back: udemo starts the demo over and reads to the point, but the
// level's own actors (bNoDelete: a flag base, a mover) live through it as
// they were, and a property that was at its default when the demo began is
// never sent again. So an ambient sound one had then - a flag base's alarm,
// say, which runs for five seconds after a flag is taken, and endlessly
// while a World float holds the demo - plays on for good. Each of those
// actors' AmbientSound is put back as it was when the demo began, just before
// the jump (the reading to the point then sets whatever it sets), and the
// sounds still playing are stopped (STOPALLSOUNDS, the audio's own command):
// a looping one played by an actor that outlives the jump would go on too.
function SeekSounds()
{
	local Actor A;
	local int i;

	if (Spec == None || Spec.Driver == None)
	{
		SnapSpec = None;
		return;
	}
	if (Spec != SnapSpec)
	{
		SnapSpec = Spec;
		SnapN = 0;
		foreach AllActors(class'Actor', A)
			if (A.bNoDelete && !A.bStatic && A.Role < ROLE_Authority && SnapN < ArrayCount(SnapA))
			{
				SnapA[SnapN] = A;
				SnapS[SnapN] = A.AmbientSound;
				SnapN++;
			}
	}
	if (Spec.SeekTick == 0)
	{
		bSeekDone = false;
		return;
	}
	// (1 and 2: before the jump; 3: after it)
	if (bSeekDone || Spec.SeekTick == 3)
		return;
	bSeekDone = true;
	if (Spec.SeekTime >= Spec.Driver.GetCurrentTime())
		return;
	for (i = 0; i < SnapN; i++)
		if (SnapA[i] != None && !SnapA[i].bDeleteMe)
			SnapA[i].AmbientSound = SnapS[i];
	Spec.ConsoleCommand("STOPALLSOUNDS");
}

// World float (MM_Core.bWorldFloat): a demo does not end. Just before
// udemo's driver reads the last of the file it is paused, and the level's
// pause taken off again, so the world goes on (projectiles fly, effects play)
// with the demo standing at its end; a seek back plays on from there.
//
// When. udemo reads by time: each tick, every packet up to its reading clock,
// and the demo ends the tick it finds no more (UuDemoDriver.TickDispatch).
// What script sees of that clock (GetCurrentTime, GetCurrentFrame) is the
// last packet read, which stands still between packets - for a while at a
// demo's sparse end - and then jumps. So the reading clock is followed here
// itself: on by the level's time times its rate (measured against the packet
// times over a second or more, and so right for any speed - both move with
// it - and the demo's own game speed), never behind the last packet. Engaged
// once the end (GetTotalTime, the last packet's time) is within six frames'
// reading, so a few stray unpauses (each reads on one frame) are absorbed.
// Never while udemo seeks, nor when the demo's length is unknown.
//
// While it floats:
// - a seek back ends it: the demo plays on from where the seek lands; one
//   to the end again floats on;
// - anything that unpauses the driver (udemo's pause key the second time, a
//   menu closing with Keep demo paused off - MenuPauseFrame holds then too)
//   is undone at once, the world left running;
// - the pause key the first time pauses the world (udemo's PauseDemo sets
//   the level's pause): left so, until the key again;
// - udemo ticks its spectator itself while its driver is paused, and the
//   level ticks it too with the level's pause off: the free camera would fly
//   at twice its speed, so its AirSpeed is halved (see AirFrame for
//   BersCam).
// One float at a time with BersCam. A BersCam that follows this float (its
// core's bFloatAware) leaves it in charge, reads bFloatInCharge and
// bFloating, and floats itself only while this one is off. One that does not
// has its own World float ticked and is left to it: this one stands down
// (see below for one already floating). Unticked, this lets go: the demo
// then plays to its end.
function FloatFrame()
{
	local float LevelNow, Delta, Adv, Packet, Total, Margin;
	local MM_Core Take;
	local bool bCamFloat;

	if (Spec == None || Spec.Driver == None)
	{
		bFloating = false;
		bFloatInCharge = false;
		bFloatSeek = false;
		bAirHalved = false;
		LastLevelT = -1;
		return;
	}
	if (Spec != LastSpec)
	{
		// another demo: its pace is measured again
		LastSpec = Spec;
		ReadRate = 0;
		AdvAvg = 0;
	}
	if (!class'MM_Core'.default.bWorldFloat)
	{
		bFloatInCharge = false;
		if (bFloating)
			ReleaseFloat();
		LastLevelT = -1;
		return;
	}
	bCamFloat = CamFloatOn();
	bFloatInCharge = !bCamFloat;
	// BersCam's float is the one used. One already floating here (BersCam
	// opened at the end) is handed over without letting the demo go - let go,
	// the driver would read the last of the file before BersCam's engages:
	// held until BersCam's has engaged (on the demo standing at its end), or
	// on as before if it never does.
	if (bCamFloat)
	{
		if (!bFloating || CamCore.GetPropertyText("bFloating") ~= "True")
		{
			if (bFloating)
			{
				bFloating = false;
				bFloatSeek = false;
				AirFrame();
			}
			LastLevelT = -1;
			return;
		}
	}
	// A seek: udemo takes the float's pause for the user's, and pauses the
	// demo where the seek lands. Anywhere before the float's moment, the float
	// ends: the demo plays on from there (or stays paused, the world having
	// been paused), to float again at the end; at that moment again, it floats
	// on.
	if (Spec.SeekTick != 0 || Spec.bSeeking)
	{
		if (bFloating)
			bFloatSeek = true;
		LastLevelT = -1;
		AirFrame();
		return;
	}
	if (bFloatSeek)
	{
		bFloatSeek = false;
		if (Spec.Driver.GetCurrentTime() < FloatAt - 0.05)
		{
			bFloating = false;
			if (!bWorldPaused)
				Spec.Driver.PauseDemo(false);
		}
		else if (!bWorldPaused)
			Level.Pauser = "";
	}
	if (bFloating)
	{
		HoldFloat();
		AirFrame();
		StopWatched();
		return;
	}
	AirFrame();
	StopT = Level.TimeSeconds;

	// A take steps the demo itself, its driver paused, read to the take's own
	// clock (StepT) one step a captured frame: the end is judged by that, four
	// steps ahead, so the take sees the float (MM_Core.WorldFloating) before it
	// would read the end - and goes on filming the world, to its end setting.
	Take = TakeCore();
	if (Take != None && Take.bRecording)
	{
		LastLevelT = -1;
		if (Take.StepInterval > 0)
			TakeStep = Take.StepInterval;
		Total = Spec.Driver.GetTotalTime();
		if (Total > 0 && Total - FMax(Take.StepT, Spec.Driver.GetCurrentTime()) <= FClamp(4.0 * TakeStep, 0.05, 2.5))
			EngageFloat();
		return;
	}
	TakeStep = 0;

	// following udemo's reading clock while the demo plays
	Packet = Spec.Driver.GetCurrentTime();
	LevelNow = Level.TimeSeconds;
	if (Spec.Driver.IsPaused() != 0 || Level.Pauser != "" || LastLevelT < 0 || LevelNow < LastLevelT)
	{
		LastLevelT = LevelNow;
		ReadEst = Packet;
		RateLevel0 = LevelNow;
		RatePacket0 = Packet;
		return;
	}
	if (LevelNow - RateLevel0 >= 1.0 && Packet > RatePacket0)
		ReadRate = (Packet - RatePacket0) / (LevelNow - RateLevel0);
	if (LevelNow - RateLevel0 > 4.0)
	{
		// the measuring moves on, so a change of speed is followed
		RateLevel0 = LevelNow;
		RatePacket0 = Packet;
	}
	// (a long frame - a hitch, or udemo moving the level's time on with a
	// seek - is not taken for the reading's pace)
	Delta = LevelNow - LastLevelT;
	LastLevelT = LevelNow;
	if (Delta > 0.3 * FMax(Level.TimeDilation, 0.01))
	{
		ReadEst = FMax(ReadEst, Packet);
		return;
	}
	// (until it is measured: udemo's speed over the level's, which comes out
	// a little faster than measured - the safe side)
	if (ReadRate > 0)
		Adv = Delta * ReadRate;
	else
		Adv = Delta * Spec.Driver.mySpeed / FMax(Level.TimeDilation, 0.01);
	ReadEst = FMax(ReadEst + Adv, Packet);
	if (AdvAvg <= 0)
		AdvAvg = Adv;
	else
		AdvAvg += (Adv - AdvAvg) * 0.1;
	Total = Spec.Driver.GetTotalTime();
	if (Total <= 0)
		return;
	Margin = FClamp(6.0 * AdvAvg, 0.05, 2.5);
	if (Total - ReadEst <= Margin)
		EngageFloat();
}

function MM_Core TakeCore()
{
	local MM_Core R;

	if (TakeActor != None && !TakeActor.bDeleteMe)
		return TakeActor;
	TakeActor = None;
	foreach AllActors(class'MM_Core', R)
	{
		TakeActor = R;
		break;
	}
	return TakeActor;
}

// BersCam's own World float is ticked (its core read by name: no dependency).
function bool CamFloatOn()
{
	local Actor A;

	if (CamCore == None || CamCore.bDeleteMe)
	{
		CamCore = None;
		if (--CamLook > 0)
			return false;
		CamLook = 60;
		foreach AllActors(class'Actor', A)
			if (A.IsA('BersCamCore') && !A.bDeleteMe)
			{
				CamCore = A;
				break;
			}
		if (CamCore == None)
			return false;
	}
	// (one that says it follows this float - bFloatAware - leaves it in
	// charge, its own float standing by for when this one is off)
	if (CamCore.GetPropertyText("bFloatAware") ~= "True")
		return false;
	return bool(CamCore.GetPropertyText("bWorldFloat"));
}

function EngageFloat()
{
	Spec.Driver.PauseDemo(true);   // the driver stops reading (and sets the level's pause)
	Level.Pauser = "";             // the world goes on
	bFloating = true;
	bWorldPaused = false;
	FloatAt = Spec.Driver.GetCurrentTime();
	AirFrame();
	if (!class'BM_Footer'.static.RecordingIn(self))
	{
		if (!class'MM_Core'.default.bHideSeekMessages)
			Spec.ClientMessage("Demo ended - World float holds it. Seek back to play on.");
		else if (Spec.Player != None && Spec.Player.Console != None)
			Spec.Player.Console.Message(None, "Demo ended - World float holds it. Seek back to play on.", 'Event');
	}
}

// Whatever unpaused the driver is undone; a pause of the world is left.
function HoldFloat()
{
	if (Spec.Driver.IsPaused() == 0)
	{
		Spec.Driver.PauseDemo(true);
		Level.Pauser = "";
	}
	bWorldPaused = Level.Pauser != "";
}

// The player who is watched through his eyes. Everyone else comes to a stop when
// the demo has nothing more to say about them, but this one the game keeps going
// at the speed he had, on through the walls and out of the level: he is slowed
// down as the others are. (The recorder has no movement of his own.)
function StopWatched()
{
	local Pawn P;
	local float Delta;

	Delta = FClamp(Level.TimeSeconds - StopT, 0.0, 0.1);
	StopT = Level.TimeSeconds;
	P = Pawn(Spec.ViewTarget);
	if (P == None || P.bDeleteMe || P == Rec || Spec.bBehindView || P.Role >= ROLE_AutonomousProxy)
		return;
	P.Velocity *= Exp(-8.0 * Delta);
	P.Velocity.Z = 0.0;
}

// The box unticked (or BersCam's float taken up): the demo plays to its end,
// unless the world was paused here.
function ReleaseFloat()
{
	bFloating = false;
	bFloatSeek = false;
	AirFrame();
	if (Level.Pauser == "")
		Spec.Driver.PauseDemo(false);
}

// Half the free camera's speed while it would fly twice (see FloatFrame) -
// unless BersCam is there and says it sets the free camera's speed for this
// float itself (bFloatAware: then it halves it with its own slow and fast
// keys; one that does not say so has its speed halved here).
function AirFrame()
{
	local bool bWant;

	bWant = bFloating && Level.Pauser == "" && !(CamCore != None && CamCore.GetPropertyText("bFloatAware") ~= "True");
	if (bWant && !bAirHalved)
	{
		SavedAirSpeed = Spec.AirSpeed;
		Spec.AirSpeed = SavedAirSpeed * 0.5;
		bAirHalved = true;
	}
	else if (!bWant && bAirHalved)
	{
		Spec.AirSpeed = SavedAirSpeed;
		bAirHalved = false;
	}
}

// The footer's Pause while floating: the world's pause, never the driver's.
function FloatTogglePause()
{
	if (Level.Pauser != "")
		Level.Pauser = "";
	else
		Spec.Driver.PauseDemo(true);
}

// A seek of UTMovieMaker's own - the footer's bar, -10s, +10s, the queue of
// takes: the console's seekto.
function SeekTo(float T)
{
	if (Spec == None)
		return;
	BeforeSeek(T);
	if (Spec.Driver != None && Spec.Driver.IsPaused() == 2 && T - 0.1 > Spec.Driver.GetStartTime())
	{
		LastRead = T;
		T -= 0.1;
	}
	Spec.ConsoleCommand("seekto" @ T);
}

// What a seek of udemo's begins with, so that two of them to one moment leave the
// level looking the same: random numbers of that moment's (see Tick), and, going
// back, nothing from after it. udemo clears away what the level made by itself, but
// neither what the demo brought in and let go of nor what was left of players.
function BeforeSeek(float T)
{
	local Actor A;

	if (Spec.Driver == None)
		return;
	Spec.ConsoleCommand("MOVIEDICE SEEK");
	Spec.ConsoleCommand("MOVIEDICE SEEK" @ int(T * 10000.0) @ "NEXT");
	if (Spec.Driver.GetCurrentTime() - T < 0.5)
		return;
	bBackClean = true;
	foreach AllActors(class'Actor', A)
		if ((Carcass(A) != None || Decal(A) != None || Projectile(A) != None || Effects(A) != None)
			&& !A.bStatic && !A.bNoDelete)
			A.Tag = 'UTMMBefore';
}

// Those, taken away in the seek's first step: the demo is at its beginning again
// and has let go of all it held. Before that, one could still belong to a channel
// of the demo, which udemo then removes a second time, and the game stops.
function BackClean()
{
	local Actor A;

	bBackClean = false;
	foreach AllActors(class'Actor', A, 'UTMMBefore')
		A.Destroy();
}

// Hide Seek Messages (MM_Core.bHideSeekMessages), for every seek, the
// console's seekto too. udemo's spectator jumps in its PlayerTick (SeekTick
// 1 -> 3) and ends the seek as that frame is drawn (EndSeek, SeekTick back
// to 0), with two client messages on where it landed (CurTime, Now). Its
// ClientMessage drops messages while it seeks, but the driver has cleared
// that by then. This runs between the two (after the level's update), so it
// sees 3: the spectator gets a stand-in HUD that keeps no message
// (BM_SeekHUD) for that frame, and its own back at 0. Not across the jump
// itself: a jump back resets the demo and makes the HUD again, and has no HUD
// at 3 - the stand-in then fills the empty place and leaves it empty again.
//
// A seek typed while the demo plays is seen before it is made as well (see
// BeforeSeek), in a paused demo it is not.
//
// Back in a paused demo: udemo ends a seek with a run of the level, and lets it run
// for one more frame, as long as the seek took, before it pauses. Both move every
// moving player on from where the demo has him. So the pause comes at once, and the
// last tenth of a second of a seek of our own is read without running (SeekTo).
function SeekFrame()
{
	if (Spec == None)
		return;
	if (Spec.SeekTick == 1)
		BeforeSeek(Spec.SeekTime);
	if (Spec.SeekTick == 3 && Spec.oldPaused && Spec.Driver != None)
	{
		// (not where udemo has made no seek: one past the demo's end)
		if (LastRead > Spec.Driver.GetCurrentTime() && LastRead < Spec.Driver.GetCurrentTime() + 0.7)
		{
			Spec.bSeeking = true;
			Spec.Driver.ReadTo(LastRead);
			Spec.bSeeking = false;
		}
		Spec.Driver.PauseDemo(true);
	}
	if (Spec.SeekTick == 3 || Spec.SeekTick == 0)
		LastRead = 0.0;
	if (Spec.SeekTick == 0)
	{
		if (SeekHUD != None && !SeekHUD.bDeleteMe && SeekHUD.bLent)
			SeekHUD.Restore();
		return;
	}
	if (Spec.SeekTick != 3 || !class'MM_Core'.default.bHideSeekMessages)
		return;
	if (SeekHUD == None || SeekHUD.bDeleteMe)
		SeekHUD = Spawn(class'BM_SeekHUD', Spec);
	if (SeekHUD != None)
		SeekHUD.Lend(Spec);
}

// Keep Demo Paused When Closing Menus (MM_Core.bKeepPauseOnMenu). In a demo
// the menus never pause, but closing them unpauses (WindowConsole.
// CloseUWindow: Viewport.Actor.SetPause(False)). udemo's spectator ignores
// SetPause while its oldPaused is set (it keeps the pause through a seek so),
// so while the menus are up over a demo paused by the user (the driver's
// IsPaused 2), oldPaused is held set: the close then leaves the pause alone -
// no unpause at all, not even for a frame. Let go as soon as the menus are
// down or the demo plays, and never touched while udemo seeks (its own use).
// The window key's mode (quick key) never unpauses: nothing to hold there.
function MenuPauseFrame()
{
	local WindowConsole WC;
	local bool bHold;

	if (Spec == None || Spec.Driver == None)
	{
		bHeldPause = false;
		return;
	}
	if (Spec.SeekTick != 0 || Spec.bSeeking)
		return;
	if (Spec.Player != None)
		WC = WindowConsole(Spec.Player.Console);
	// (held through a float whatever the setting: an unpause there reads on
	// towards the end)
	bHold = (class'MM_Core'.default.bKeepPauseOnMenu || bFloating) && WC != None && WC.bUWindowActive
		&& !WC.bQuickKeyEnable && Spec.Driver.IsPaused() == 2;
	if (bHold)
	{
		Spec.oldPaused = true;
		bHeldPause = true;
	}
	else if (bHeldPause)
	{
		Spec.oldPaused = false;
		bHeldPause = false;
	}
}

// The renderer's depth view, as the Depth tab wants it (never in a take's
// passes), while a demo plays. Only what has changed is sent.
//
// And the HUD: left out (MOVIEHUD 0) in frames with Alpha Matte, Clean Plate or
// the depth view - not with X-ray, which draws over the picture as the HUD does.
function RenderFrame()
{
	local bool bView, bMatte, bXRay, bClean;
	local string S;

	if (Viewer == None)
		return;
	bView = class'BM_DepthSettings'.static.ViewWanted(Spec != None);
	class'BM_DepthSettings'.static.Sync(Viewer, bView);
	bMatte = Spec != None && class'BM_MatteSettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideMatte;
	bXRay = Spec != None && class'BM_XRaySettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideXRay;
	bClean = class'BM_CleanSettings'.static.Active(Spec != None);
	if ((bView || bMatte || bClean) && !bXRay)
		S = "MOVIEHUD 0";
	else
		S = "MOVIEHUD 1";
	if (S != SentHud)
	{
		SentHud = S;
		Viewer.ConsoleCommand(S);
	}
	// Alpha Matte is a mask: no colour grade on it (the renderer leaves it off by
	// itself for the depth view).
	if (bMatte && !bXRay)
		S = "MOVIEGRADE 0";
	else
		S = "MOVIEGRADE 1";
	if (S != SentGrade)
	{
		SentGrade = S;
		Viewer.ConsoleCommand(S);
	}
	// what BersCam draws, in a take's file or only on the screen (the Extras tab)
	S = "MOVIEASIDE IN=" $ int(!class'MM_Core'.default.bToolAside);
	if (S != SentAside)
	{
		SentAside = S;
		Viewer.ConsoleCommand(S);
	}
}

// A new level: the renderer is told everything again.
event PostBeginPlay()
{
	class'BM_DepthSettings'.default.SentSet = "";
	class'BM_DepthSettings'.default.SentView = "";
}

// X-ray (BM_XRay) is made while X-ray is on and taken away when it is
// switched off. Like everything here, only where udemo plays a demo: this
// core is made nowhere else, finds out every frame whether a demo still
// plays (FindDemo: Spec), and goes with its level, its actors with it.
// BM_XRay checks all of that again for itself, every frame.
function XRayFrame()
{
	if (class'BM_XRaySettings'.default.bEnabled && Spec != None)
	{
		if (XRay != None && XRay.bDeleteMe)
			XRay = None;
		if (XRay == None)
			XRay = Spawn(class'BM_XRay', self);
	}
	else if (XRay != None)
	{
		if (!XRay.bDeleteMe)
			XRay.Destroy();
		XRay = None;
	}
}

// The demo that is playing: udemo's spectator, and the player who recorded
// it if there is one.
function FindDemo()
{
	local PlayerPawn P;

	if (Viewer == None || Viewer.bDeleteMe || Viewport(Viewer.Player) == None)
	{
		Viewer = None;
		foreach AllActors(class'PlayerPawn', P)
			if (!P.bDeleteMe && Viewport(P.Player) != None)
			{
				Viewer = P;
				break;
			}
	}
	Spec = DemoPlaybackSpec(Viewer);
	Rec = None;
	if (Spec == None || Spec.Driver == None || class'udnative'.static.DemoActive(XLevel) != 2)
	{
		Spec = None;
		return;
	}
	// A demo recorded by a server has no such player.
	Rec = Spec.PlayerLinked;
	if (Rec != None && Rec.bDeleteMe)
		Rec = None;
}

// The player watched before a seek, watched again after it.
//
// After a seek back udemo looks for the player it showed once, one tick
// after the seek, by PlayerID alone (DemoPlaybackSpec.EndSeek). The demo
// has made the players again by then, but near its start a pawn's
// PlayerReplicationInfo can still be unlinked (the link comes a frame or
// more later). And udemo's own spectator has PlayerID 0, as has the first
// one who joined the server. Either way the view falls to the spectator's
// own camera, or stays on the player's copy from before the seek.
//
// So the player is noted every frame, and after a seek he is looked for
// every frame until he is watched again, for 2 seconds of the demo (any
// time while it is paused). His PlayerReplicationInfo already points at
// his new pawn (Owner) on the frame the seek lands, so he is found then,
// paused or not. Spectators and udemo's spectator are left out. A player
// the user picks meanwhile is kept. Not while the view is locked on the
// recorder (bLockOn): udemo keeps that one itself.
function KeepView()
{
	local Pawn P, Found;
	local float T;

	if (Spec == None || Spec.bLockOn)
	{
		KeepID = -1;
		KeepUntil = 0.0;
		bInSeek = false;
		return;
	}
	if (Spec.bSeeking || Spec.SeekTick > 0)
	{
		bInSeek = true;
		return;
	}
	T = Spec.Driver.GetCurrentTime();
	if (bInSeek)
	{
		bInSeek = false;
		if (KeepID >= 0)
			KeepUntil = T + 2.0;
	}
	if (KeepUntil > 0.0)
	{
		if (Watchable(Spec.ViewTarget) || T > KeepUntil)
			KeepUntil = 0.0;
		else
		{
			foreach AllActors(class'Pawn', P)
				if (Watchable(P) && InfoOf(P).PlayerID == KeepID)
				{
					Found = P;
					break;
				}
			if (Found == None)
				return;
			Spec.ViewTarget = Found;
			Spec.bBehindView = bKeepBehind;
			KeepUntil = 0.0;
		}
	}
	P = Pawn(Spec.ViewTarget);
	if (Watchable(P))
	{
		KeepID = InfoOf(P).PlayerID;
		bKeepBehind = Spec.bBehindView;
	}
	else
		KeepID = -1;
}

// A pawn's PlayerReplicationInfo, linked or (just after a seek back) not
// linked yet: then the one that points at the pawn.
function PlayerReplicationInfo InfoOf(Pawn P)
{
	local PlayerReplicationInfo R;

	if (P.PlayerReplicationInfo != None)
		return P.PlayerReplicationInfo;
	foreach AllActors(class'PlayerReplicationInfo', R)
		if (R.Owner == P && !R.bDeleteMe)
			return R;
	return None;
}

// A player the spectator can watch: in the level, not a spectator, not
// udemo's spectator itself.
function bool Watchable(Actor A)
{
	local Pawn P;
	local PlayerReplicationInfo R;

	P = Pawn(A);
	if (P == None || P.bDeleteMe || P == Spec)
		return false;
	R = InfoOf(P);
	return R != None && !R.bIsSpectator;
}

// BM_Keeper calls this before the level goes: everything back as it was.
function Shutdown()
{
	// the renderer's depth view off: nothing of it outside a demo
	if (Viewer != None)
	{
		class'BM_DepthSettings'.static.Sync(Viewer, false);
		Viewer.ConsoleCommand("MOVIEHUD 1");
		Viewer.ConsoleCommand("MOVIEGRADE 1");
		SentHud = "";
		SentGrade = "";
		SentAside = "";
	}
	if (Matte != None && !Matte.bDeleteMe)
		Matte.Shutdown();
	if (Repeater != None && !Repeater.bDeleteMe)
		Repeater.Shutdown();
	if (Clean != None && !Clean.bDeleteMe)
		Clean.Shutdown();
	if (XRay != None && !XRay.bDeleteMe)
		XRay.Destroy();
	XRay = None;
}

event Destroyed()
{
	if (Matte != None && !Matte.bDeleteMe)
		Matte.Destroy();
	if (Repeater != None && !Repeater.bDeleteMe)
		Repeater.Destroy();
	if (Clean != None && !Clean.bDeleteMe)
		Clean.Destroy();
	if (XRay != None && !XRay.bDeleteMe)
		XRay.Destroy();
	Super.Destroyed();
}

defaultproperties
{
	KeepID=-1
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bGameRelevant=True
}
