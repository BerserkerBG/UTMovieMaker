//=============================================================================
// MM_Core - the recorder of UTMovieMaker (the Movie Maker tab): frame-locked
// takes of a demo. Other mods (a camera, a weapon, the Repeater) find it in
// the level by its class name, MM_Core.
//
// A take steps the demo by exactly 1/fps of demo time a frame and saves each
// frame, so two takes of the same demo give the same frames however long
// each frame takes to make:
//   - the demo is read forward by the take itself (udemo's driver paused),
//     the world moved by the same step through the level's speed, both in
//     the same frame and before it is drawn (see the order of a take's
//     frame, above Tick);
//   - with the MMOpenGL renderer the engine's clock is locked to
//     one step a frame (the take clock), and the renderer saves the frames
//     itself, in the format and folder set on the Movie Maker tab;
//   - with any other renderer the speed is corrected each frame from how
//     long the last one took, and frames are saved with "shot"/"sshot".
// The demo clock is udemo's (or any driver publishing DemoTimeNow). With
// BersCam's world float the demo stands and the world runs: a take captures
// that (see Tick).
//=============================================================================
class MM_Core extends Actor config(UTMovieMaker);

var config float CaptureFrameRate;   // output frames per demo second
var config bool  bUseShot;           // True: "shot" (PNG). False: "sshot"

var PlayerPawn Spec;
var bool   bRecording;
var bool   bRecordingNow;         // (in the class defaults) a take runs: BM_Watch sends the frame tag every frame
var float  NextDue, SavedSpeed, SavedDil;
var bool   bInStep;                // re-entry guard (kept for safety)
var float  StepT;                  // the demo time of the picture being made: published before its frame's
                                   // update (AfterLevel), the demo read to it at the end of that update
                                   // (Tick). BersCam, Demo Smoothing and BersWeapons run a take on it.
var float  StepLost;               // what rounding has taken from StepT, given back with the next step
var int    FloatSteps;             // steps so far in which the demo stood and only the world went on
var float  DemoDil;                // world seconds in one demo second: the demo's own dilation (see StartRec)
var float  WorldStep, RawLast;     // world seconds per frame, and the engine's last raw delta
var bool   bSkipErrOnce;
var Actor  CamCore;                // BersCam's core, if present (read by name only)
var bool   bFloatNow, bWasFloat;
var float  StepInterval;           // demo seconds of the step being made, 0 in a frame that makes none - published for BersCam
var bool   bWasMenu;               // the UT menu was open last tick
var bool   bFrozen, bWasFrozen;     // the demo paused during the take with bUnpauseOnRecord off: frames are saved, nothing moves
var string FrozenBy;               // who paused it
var int    StartFrames;            // updates still to go by before the take steps (see Tick)
var bool   bHeldLast;              // the last update was one of those: this frame's time is no measurement
var float  RawEma;                 // running average real frame time while capturing
var int    CollapseRun;            // consecutive frames whose frame time collapsed
var float  StepPrev;               // the world step planned for the frame being updated (0: a held frame)
var float  WorldErr;               // world time owed: the steps planned so far, less what the world was given
var float  TickDil;                // the dilation the next actor tick must use
var byte   SavedMode;              // the driver's playback mode before the take
var string SavedPauser;            // and who had the level paused then, if anyone
var bool   bHear;                  // the demo's recorder is lent the window for this read (MOVIEAUDIO HEAR)
var bool   bFloatAtStart;          // BersCam's world float was engaged when the take began
var float  LastSpd;
var float  TexRateSent;            // the texture rate last sent to the renderer (take clock)
var float  FilmRateSent;           // and how much of a frame of the video the picture is
var int    Jitter;                 // frames whose world step missed by >5% (raw delta varied)
var int    Frames, Missed;
var string LastSaid;               // the last message (Say), for batch mode's report (MM_Batch)
var config bool bDetailedLog;      // one line per tick while recording
var bool bScaleTextures;           // rate-limited animated textures follow the world step (always, in a take)
// The take clock. With the MMOpenGL renderer the world can
// be moved by exactly one step a frame however long the frame takes: the take
// asks the renderer for it at the start and gives it back at the end. With
// any other renderer the request goes unanswered and nothing changes.
var config bool bUseMovieClock;    // ask the renderer for the take clock (on unless switched off here)
var bool   bClock;                 // the renderer said yes: the clock is locked for this take
// The renderer's own capture. MMOpenGL saves the frames
// itself: in the format, folder and naming set in its settings
// (..\MovieMakerRecordings\<take>\<take>-Main-000000000.png by default; a take is named after the demo and the date and time it began), with
// brightness and gamma as on screen, encoded on other threads. With any other
// renderer the take uses "shot"/"sshot".
var config bool bUseMovieCapture;  // let the renderer save the frames (on unless switched off here)
// What the renderer saves them as, sent with each take (the Movie Maker tab
// sets them; the renderer's own settings are used by anything else).
var config byte   CaptureFormat;   // 255: none picked yet, the best this computer has (SettleFormat); 0 PNG, 1 QOI, 2 JPG, 3 TGA, 4 BMP; video: 5 MagicYUV, 6 UTVideo, 7 FFV1, 8 ProRes, 9 DNxHR, 10-12 H.264/H.265/AV1 on NVIDIA, 13 MPEG-4, 14-15 H.264/H.265 through Windows, 16-18 H.264/H.265/AV1 on AMD/Intel (AMD's encoder on Windows, VA-API on Linux; 19-21 the same) (the renderer's own numbers)
var config int    CaptureQuality;  // JPG quality, 1-100
var config string CapturePath;     // where the take folders go
var config string CapturePattern;  // each take's name, with codes the renderer fills in (L level, Y year, M month, D day, H hour, O min, S sec): empty is Capture1, Capture2...
var config byte   TakeSpeed;       // 0 as fast as it goes, 1 real time
// MOTION BLUR. Each frame of the take is the average of BlurSamples pictures
// taken across the shutter: BlurShutter degrees of the frame's time (180:
// half of it, as a film camera). The pictures between are added up by the
// renderer (MOVIEACCUM), the last one saved with them averaged (MOVIESHOT);
// with passes, each pass is blurred by itself. The depth map is not blurred:
// it is taken from the middle picture.
var config bool   bMotionBlur;
var config int    BlurSamples;     // 2-64
var config float  BlurShutter;     // 1-360 degrees
var config byte   BlurCurve;       // how the pictures across the shutter count: 0 soft ends, 1 bell (softer still), 2 even (all alike, a box), 3 a fading trail (the newest most), 4 wide gaussian (as other blur tools' gaussian_sym: the ends at 0.6)
var config byte   BlurFrameBlending; // what the pictures are mixed as: 0 the picture's colours (as compositing programs), 1 light (as a camera), 2 a gamma of one's own (BlurGamma)
var config float  BlurGamma;       // with BlurFrameBlending 2: the gamma the pictures are mixed with, 1-10 (8: bright things dominate the smear, as "blur gamma 8" elsewhere)
// The fill: each picture smeared by the renderer along the way its pixels
// moved, over its own share of the shutter, so fast movement is a smooth
// streak rather than separate copies (the renderer's MOVIEFILL; each
// picture's MOVIEACCUM / MOVIESHOT ... FILL=<its share of the time since
// the last>). Needs the renderer in OpenGL 3 mode.
var config bool   bBlurFill;
// With the fill, how far (in the picture's pixels) one picture of a frame
// may cover of what moves while the shutter is open: a frame gets as many
// pictures as that takes, at least 2 and at most BlurSamples (see NewCount).
// 0: always BlurSamples.
var config float  FillSpan;
var bool   bFillTake;              // the fill is on for this take
// The take's sound, on the take's clock (the MMOpenAL driver), as the Movie
// Maker tab's Record sound has it: 0 off, 1 inside the video (with an images
// format: as a .wav next to the frames), 2 a separate .wav file.
var config byte   RecordSound;
// Music timing (demo takes with sound): where the song is when a take
// starts. 0 off (it goes on from where it was), 1 the demo clock (time since
// the demo began), 2 match time (the game's own elapsed time, which only
// counts up, overtime too), 3 from its start.
var config byte   MusicTiming;
var config bool   bHearTake;       // the take's sound on the speakers too, as it is made (MMOpenAL)
var config bool   bHideSeekMessages;   // udemo's lines on where a seek landed stay off the screen (BM_Core.SeekFrame; Extras tab)
var config bool   bKeepPauseOnMenu;    // a paused demo stays paused when the menus close (BM_Core.MenuPauseFrame; Extras tab)
var config bool   bWorldFloat;         // a demo does not end: it stands at its end, the world runs (BM_Core.FloatFrame; Extras tab)
var config bool   bFixGameClock;       // the match clock put right after a seek (BM_Core.ClockFrame; Extras tab)
var config bool   bSilenceNPLoader;    // NPLoader's client code silenced in a demo (BM_NPLGuard; Extras tab)
var config bool   bHoldPoses;          // IG+'s own animations kept right in pauses and takes (BM_AnimHold; Extras tab)
var config bool   bSkipButtons;        // -10s and +10s beside Pause (BM_Footer)
var config bool   bToolButtons;        // BersCam's Play Camera and Seek Point 1 there too, if it is installed
var config bool   bToolAside;          // BersCam's path, points and HUD stay out of recordings (BM_Core.RenderFrame, MMOpenGL's MOVIEASIDE)
var config bool   bUnpauseOnRecord; // a paused demo plays as the take begins; off: the take records it paused until it is unpaused
var config bool   bAllHardware;    // every processor thread at normal priority while recording (the renderer's THREADS=ALL)
var config bool   bCustomRes;      // takes at a resolution of their own (ResW x ResH), not the game window's
var config int    ResW, ResH;      // that resolution (0 until the Movie Maker tab first opens: then the game window's)
var config bool   bHudLock;        // HUD Lock: at a custom resolution larger than the window, the HUD laid out at the window's size and scaled up
var config byte   HudFilter;       // ... scaled 0 smooth, 1 crisp, 2 nearest neighbour
// END CONDITIONS. A take stops by itself when EndWhen says - then after
// EndHold more seconds of film (for 0 and 1): 0 when the demo ends, 1 when
// BersCam's camera path ends (its run finishes, or starts over when it
// loops), 2 after EndLength seconds of film, 3 only when stopped by hand.
// At the demo's end a World float holds the demo with the world running, so
// a take goes on filming it. With none the demo would close there, and the
// take with it: the take holds it itself (bEndHeld) and stops, whatever its
// setting. Either way the sounds playing at the demo's end are let out
// first (SoundAtFrame): the announcer's "You are the winner" starts as the
// match ends, and a demo often stops a second later.
var config byte   EndWhen;
var config float  EndHold;         // seconds of film after the condition (0-3600)
var config float  EndLength;       // seconds of film, for EndWhen 2
var int    EndAtFrame;             // the frame count the take stops at; -1: not yet
var int    SoundAtFrame;           // the frame count the last sound of the demo's end is out at; -1: not there yet
var bool   bEndHeld;               // the demo is held at its end by the take, not by a World float
var bool   bCamArmed;              // its path has been seen playing during the take
var float  CamLastT;               // its PathT last frame (a loop goes back)
var bool   bBlurTake;              // this take is blurred
var int    BlurN, SubIdx;          // the most pictures a frame (1 without blur), and which one the frame being drawn is
var int    FrameN;                 // the pictures of the frame being drawn (BlurN, or fewer with the fill: NewCount)
var float  Speed;                  // with the fill: how fast the picture last moved, in pixels a frame (-1: not known)
var int    PendingN;               // the next frame's count, once decided (0: not yet; see NextPicture)
var float  FrameOff;               // where the frame's first picture is, after the frame's start (a share of a frame)
var int    CountFrames;            // frames made, and their pictures added up (for the take's report)
var int    CountPictures;
var int    SwapSent;               // the last MOVIESWAP sent in this take (-1: none yet)
var float  SubFrac;                // a picture's share of the frame's time
var float  StepFrac;               // the share of a frame's time the next step takes
var bool   bCapture;               // the renderer is saving this take's frames
var string CaptureSay;             // what the renderer said at the start (folder, format)
var string StopWhy;                // what stopped the take, when not asked (for the note)
var bool   bSound;                 // the audio driver is recording this take's sound (MOVIEAUDIO)
var string ShotSay;                // what it said of the last frame
// PASSES (see BM_PassSettings). A take with passes draws each of its frames
// once per pass at one moment: the frames after the first of a step are
// "held" - no demo read, the world all but standing, the texture clock still.
var bool   bPassTake;              // this take makes passes
var int    PassCount, PassIdx;     // how many, and the one the frame being drawn is for
var bool   bHoldNext;              // the frame being drawn is a held one (another pass of the last step)
// THE NEXT FRAME (see PlanNext and AfterLevel).
var MM_Anchor Anchor;              // owns this actor during a take, so its update comes last (see MM_Anchor)
var Actor  SavedOwner;             // its owner before the take
var bool   bCommitted;             // the next picture's step is under way: owed to the world and published, not read yet
var float  CommitWorld, CommitAdd; // its world time, and the demo time added to StepT for it
var float  CommitTex;              // the texture rate sent for it
var bool   bTexAhead;              // a step taken back had its texture step already: the next one leaves it out
var bool   bPublish;               // AfterLevel has the next frame's step to publish
var float  PubAdd, PubInterval;    // what it publishes: demo time to add to StepT, and StepInterval
var bool   bPubSound;              // and the sound mixed up to its picture: frame PubFrames, PubSub of one
var int    PubFrames;
var float  PubSub;
var float  RollT, RollLost;        // StepT and StepLost before the last publish (see Rollback)
var int    NotReadyRun;            // frames in a row the renderer said the frame drawn was not yet this pass's (see FrameTag)
var int    Unsure;                 // frames of this take saved after waiting in vain for their pass's frame (the take's report says so)
var string UnsureWhy;              // the renderer's word on the first of them
var bool   SavedMatteOn, SavedXRayOn, SavedRepOn;   // the effects' Enable boxes before the take

// ---- animated textures ----
// A texture's animation runs on REAL render time, not the dilated level
// clock. Two kinds:
//   MaxFrameRate == 0  -> ConstantTimeTick: exactly one step per rendered
//                          frame. We render one frame per 1/fps of demo time,
//                          so these are ALREADY correct in the output. Left
//                          alone. (This is the "0 looks like 60" you saw: at
//                          a 60 fps display, one-per-frame IS 60.)
//   MaxFrameRate  > 0  -> rate-limited on real seconds: ~0.45s of real time
//                          per captured frame, so a 10 fps sign advances 4.5
//                          frames per output frame. Both Min and Max are
//                          scaled by K = worldStep / realFrameTime from a
//                          saved baseline, and restored on stop.
// Enumeration: UnrealScript has no object iterator and cannot see BSP
// surfaces, but "obj list class=Texture" lists every LOADED texture and
// ConsoleCommand returns its output - so the whole map, BSP included, is
// reachable by name.
var Texture TexList[600];
var float   TexMin[600], TexMax[600];
var int     TexCount;
var float   TexK;                  // the scale currently applied
var float  LastWallStamp;          // Level.TimeSeconds is dilated; use it only for stamps
var int    TickNo;
var Actor  Probe;                  // an animating actor to watch (the flag if there is one)
var float  ProbeFrameLast;
var string DevClass;               // the renderer's class, once asked (Dev)

// ---- singleton ----
static function MM_Core Get(Actor Ctx)
{
	local MM_Core C;

	foreach Ctx.AllActors(class'MM_Core', C)
		return C;
	C = Ctx.Spawn(class'MM_Core');
	// Found by this name by the mods that follow a take.
	C.Tag = 'MM_Core';
	return C;
}

function PlayerPawn FindSpec()
{
	local PlayerPawn P;

	foreach AllActors(class'PlayerPawn', P)
		if (Viewport(P.Player) != None)
			return P;
	return None;
}

// ---- the demo clock, from whatever driver is running ----
function float DemoTime()
{
	local DemoPlaybackSpec D;
	local string S;

	if (Spec == None)
		return -1.0;
	D = DemoPlaybackSpec(Spec);
	if (D != None && D.Driver != None)
		return D.Driver.GetCurrentTime();
	S = Spec.GetPropertyText("DemoTimeNow");
	if (S != "")
		return float(S);
	return -1.0;
}

// The UT menu / UWindow console. Read by name so MM_Core needs no
// dependency on the UWindow package.
// Is the world held in float - by UTMovieMaker's own World float (BM_Core,
// the Extras tab), or BersCam's? BersCam's is read by name, so MM_Core needs
// no dependency on BersCam and works exactly the same without it.
//
// In float the demo is frozen at its end and the WORLD is what is running.
// There is no demo time left to step, so stepping is skipped entirely and
// the world step alone drives the take - which is all a float recording is.
function bool WorldFloating()
{
	local BM_Core C;

	foreach AllActors(class'BM_Core', C)
		if (C.bFloating)
			return true;
	if (CamCore == None || CamCore.bDeleteMe)
	{
		CamCore = None;
		foreach AllActors(class'Actor', CamCore)
			if (CamCore.IsA('BersCamCore'))
				break;
		if (CamCore != None && !CamCore.IsA('BersCamCore'))
			CamCore = None;
	}
	if (CamCore == None)
		return false;
	// (read as a bool, not compared with the word "True": the text of a bool
	// is the game language's word for it)
	return bool(CamCore.GetPropertyText("bFloating"));
}

// What keeps IG+'s own animations right through a take, or None: BM_Core makes
// it, by the Extras tab.
function BM_AnimHold AnimHold()
{
	local BM_AnimHold H;

	if (default.bHoldPoses)
		foreach AllActors(class'BM_AnimHold', H)
			if (!H.bDeleteMe)
				return H;
	return None;
}

// The game's menus or a window opened in quick-key mode (the window key's,
// BersCam's), tested as WindowConsole does: bUWindowActive || bQuickKeyEnable.
// Either would be drawn into the frames.
function bool MenuOpen()
{
	if (Spec == None || Spec.Player == None || Spec.Player.Console == None)
		return false;
	return bool(Spec.Player.Console.GetPropertyText("bUWindowActive"))
		|| bool(Spec.Player.Console.GetPropertyText("bQuickKeyEnable"));
}

function bool InDemo()
{
	return Spec != None && Spec.IsA('DemoPlaybackSpec');
}

// The demo clock advances by RAW wall time x the driver's Speed. TimeDilation
// never touches it (udemo's TickDispatch: DeltaTime *= Speed, on an undilated
// Delta). So slowing the ENGINE slowed the world to a crawl while the demo
// raced on at 100% - the slideshow with realtime sound. The knob is the
// driver's speed. udemo's SetSpeed sets both speed and dilation together so
// the world stays in step with the demo.
function float DemoSpeed()
{
	local DemoPlaybackSpec D;
	local string S;

	D = DemoPlaybackSpec(Spec);
	if (D != None && D.Driver != None)
		return D.Driver.mySpeed;
	S = Spec.GetPropertyText("DemoSpeedNow");
	if (S != "")
		return float(S);
	return 1.0;
}

function SetDemoSpeed(float V)
{
	local DemoPlaybackSpec D;

	D = DemoPlaybackSpec(Spec);
	if (D != None && D.Driver != None)
		D.Driver.SetSpeed(V);            // native, no console spam
	else
		Spec.ConsoleCommand("slomo" @ V); // any other driver
}

// ---- control ----
// Two takes begun at the same moment are the same: what the game carries over from
// before a take, and what it leaves to chance, begins anew with it, from the demo's
// time. The renderer sees to the random numbers, the light on the actors and the clock
// the pictures are drawn by (MOVIEDICE, MMOpenGL's MM_Time.cpp); here the pickups,
// which have turned further with every seek, and the HUD's blinking numbers.
function SameStart()
{
	local Inventory I;
	local rotator R;

	Spec.ConsoleCommand("MOVIEDICE START" @ int(StepT * 10000.0) @ "CLOCK=" $ StepT * DemoDil);
	foreach AllActors(class'Inventory', I)
		if (I.Physics == PHYS_Rotating && I.bFixedRotationDir && I.RotationRate.Yaw != 0)
		{
			R = I.Rotation;
			R.Yaw = int(I.RotationRate.Yaw * StepT * DemoDil) & 65535;
			I.SetRotation(R);
		}
	if (ChallengeHUD(Spec.myHUD) != None)
		ChallengeHUD(Spec.myHUD).TutIconBlink = (StepT * DemoDil) % 0.5;
}

function StartRec()
{
	local DemoPlaybackSpec D;
	local BM_AnimHold Hold;
	local string S;

	if (bRecording)
		return;
	Spec = FindSpec();
	// Takes are made with our renderer only: its take clock, texture
	// clock and frame saving are what make them exact.
	if (RendererNext(Spec) == "")
	{
		NotStarted("takes need the MMOpenGL renderer - it is not the one in use");
		return;
	}
	SettleFormat(Spec);
	// A video format needs the renderer's video libraries, and the NVIDIA
	// ones a card that has that encoder: asked before anything is changed.
	if (IsVideo(default.CaptureFormat))
	{
		S = Spec.ConsoleCommand("MOVIECAPTURE CHECK" @ TakeOptions());
		if (Left(Said(S), 2) != "ok")
		{
			if (Ours(S))
				S = Said(S);
			NotStarted(S);
			return;
		}
	}
	if (!InDemo() || DemoTime() < 0.0)
	{
		NotStarted("play a demo first: takes are made of demos");
		return;
	}
	D = DemoPlaybackSpec(Spec);
	if (D == None || D.Driver == None)
	{
		NotStarted("takes need the udemo demo driver (DemoRecordingDevice=udemo.uDemoDriver)");
		return;
	}
	// The settings as the Movie Maker tab has them now (it writes the class's
	// defaults; this actor may have been made before).
	CaptureFrameRate = default.CaptureFrameRate;
	bUseShot = default.bUseShot;
	bUseMovieClock = default.bUseMovieClock;
	bUseMovieCapture = default.bUseMovieCapture;
	bScaleTextures = true;
	if (CaptureFrameRate < 1.0)
		CaptureFrameRate = 60.0;

	SavedSpeed = DemoSpeed();
	SavedDil = Level.TimeDilation;
	SavedPauser = Level.Pauser;
	bFloatAtStart = WorldFloating();

	// STEP MODE. The engine's own frame is made to advance the world by
	// ~nothing: driver paused (so no packets arrive to reset dilation) and
	// Pauser cleared (so the world is not frozen by the pause), with a tiny
	// dilation that now HOLDS. Every unit of motion then comes from
	// ReadCache in our tick - an exact 1/fps of demo time and an exact
	// fixed level tick - which is a fixed timestep, MovieUnreal's method,
	// through udemo's own native.
	// PLAYBACK MODE 2 for the take. In modes 0/1 udemo's SetSpeed writes
	// TimeDilation = speed * 1.1 as a side effect, and ReadTo multiplies the
	// replicated dilation by speed. Both fought our pin: a console slomo
	// cost one frame at 28x (measured), and BersCam's per-frame slomo ramp
	// made it every frame. In mode 2 neither write happens. Everything else
	// mode 2 changes lives in TickDispatch, which never runs while the
	// driver is paused - so during a take it changes exactly those two
	// things. Restored on stop.
	SavedMode = D.Driver.PlayBackMode;
	// THE DEMO'S OWN DILATION. The world step is demo time times the
	// dilation the demo was recorded at (1.1 on a hardcore server). Not
	// Level.TimeDilation as the take begins: in modes 0/1 that is the demo's
	// dilation TIMES udemo's playback speed (SetSpeed and the packet reader
	// both keep it there), and a take begun at speed 0.5 would have a world
	// step of half what it should be while the demo itself stepped correctly. udemo holds the real value (RealDilation) natively and
	// writes it into TimeDilation on the switch INTO mode 2 - so make that
	// switch happen, coming from mode 2 as well, and read it right there.
	if (SavedMode == 2)
		D.Driver.SetPlayBackMode(0);
	D.Driver.SetPlayBackMode(2);
	DemoDil = Level.TimeDilation;
	// Not a dilation any game runs at: something else is writing the level's
	// speed. Fall back on what the older builds used.
	if (DemoDil < 0.1 || DemoDil > 10.0)
		DemoDil = FMax(SavedDil, 0.1);
	D.Driver.PauseDemo(true);
	Level.Pauser = "";
	// a paused demo stays paused with bUnpauseOnRecord off (see bFrozen)
	if (!default.bUnpauseOnRecord && SavedPauser != "")
		Level.Pauser = SavedPauser;
	bWasFrozen = false;
	// The engine's own frame is the ONLY thing that ticks the actors
	// (ReadCache's level tick advanced TimeSeconds but skipped every actor -
	// the once-per-frame guard - which is why meshes and movers crawled while
	// positions, which come from packets, were perfect). So the frame has to
	// advance the world by exactly one step: dilation = worldStep / rawDelta.
	// With the driver paused no packet can reset it, so it HOLDS. The raw
	// delta is what the last frame took, capture included, and 0.4 s is the
	// first guess at it. (The engine does not hold it to 0.4 s, as this used
	// to say: the logs show frames of 0.44 to 0.48 s, taken as they are.)
	WorldStep = DemoDil / FMax(CaptureFrameRate, 1.0);   // 1.1/60 on a hardcore server
	RawLast = 0.4;
	// THE TAKE CLOCK. If the renderer locks the clock, every frame
	// is one capture frame long to the engine, whatever it really took: the
	// speed set below then gives exactly one world step a frame, slow frames
	// and all. Its answer says whether it did; anything else is not ours.
	// THE RENDERER'S CAPTURE. Begun here, a frame or more before
	// the first shot (the start frames below), so it has a finished frame to
	// give by then.
	bCapture = false;
	CaptureSay = "";
	if (bUseMovieCapture)
	{
		class'BM_DepthSettings'.static.Sync(Spec, class'BM_DepthSettings'.static.ViewWanted(true));
		// the take's own resolution (the renderer draws it that big, the
		// window shows it fitted in)
		// (in a demo only: in a game the picture is the game's own)
		if (InDemo() && default.bCustomRes && default.ResW > 0 && default.ResH > 0)
			Spec.ConsoleCommand("MOVIERES" @ Clamp(default.ResW, 64, 16384) @ Clamp(default.ResH, 64, 16384)
				@ "HUDLOCK=" $ int(default.bHudLock) @ "HUDFILTER=" $ Min(default.HudFilter, 2));
		CaptureSay = Spec.ConsoleCommand("MOVIECAPTURE BEGIN" @ TakeOptions());
		bCapture = InStr(Said(CaptureSay), "capture ") == 0;
		if (!bCapture)
			CaptureSay = "";
		else
			SoundBegin();
	}
	bClock = false;
	if (bUseMovieClock && InStr(Spec.ConsoleCommand("MOVIECLOCK" @ CaptureFrameRate), "take clock on") >= 0)
	{
		bClock = true;
		RawLast = 1.0 / FMax(CaptureFrameRate, 1.0);
	}
	// Until the first step the world all but stands: see the start frames in Tick.
	Level.TimeDilation = 0.0001;
	StepInterval = 0.0;

	StepT = DemoTime();
	StepLost = 0.0;
	NextDue = StepT;            // first frame is the current state
	FloatSteps = 0;
	if (bClock && InDemo())
		SameStart();
	TexK = 0.0;
	// Animated textures go by real time. With the take clock the renderer
	// moves them by the take's own time (its texture clock: see
	// MMOpenGL's MM_Time.cpp), so they are left alone here; it is
	// told the take's playback speed instead (PlanNext). Without the clock their
	// rates are scaled to the world's pace each frame, as before.
	TexRateSent = -1.0;
	if (bScaleTextures && !bClock)
	{
		TexScan();
		TexApply(WorldStep / RawLast);
	}
	LastSpd = 1.0;
	WorldErr = 0.0;
	StepPrev = 0.0;
	bCommitted = false;
	bPublish = false;
	bTexAhead = false;
	bWasMenu = false;
	bWasFloat = false;
	// The frame this take began in moved the world at playback speed, or by
	// next to nothing: not the take's to count.
	bSkipErrOnce = true;
	StartFrames = 2;
	bHeldLast = false;
	RawEma = 0.0;
	CollapseRun = 0;

	Frames = 0;
	EndAtFrame = -1;
	SoundAtFrame = -1;
	bEndHeld = false;
	bCamArmed = false;
	Missed = 0;
	Jitter = 0;
	NotReadyRun = 0;
	Unsure = 0;
	UnsureWhy = "";
	TickNo = 0;
	PassesBegin();
	// in a demo only: a game cannot wait for the many pictures a frame takes
	bBlurTake = InDemo() && default.bMotionBlur && default.BlurSamples >= 2;
	BlurN = 1;
	if (bBlurTake)
		BlurN = Clamp(default.BlurSamples, 2, 64);
	SubFrac = FClamp(default.BlurShutter, 1.0, 360.0) / 360.0 / BlurN;
	SubIdx = 0;
	FrameN = BlurN;
	PendingN = 0;
	FrameOff = 0.0;
	Speed = -1.0;
	CountFrames = 0;
	CountPictures = 0;
	SwapSent = -1;
	SendSwap();
	StepFrac = 1.0;
	if (bBlurTake)
	{
		Say("Recording: motion blur," @ BlurN @ "pictures a frame over" @ int(default.BlurShutter) @ "degrees");
		if (bCapture)
		{
			if (default.BlurFrameBlending == 2)
				Spec.ConsoleCommand("MOVIEBLUR SPACE=0 GAMMA=" $ FClamp(default.BlurGamma, 1.0, 10.0));
			else
				Spec.ConsoleCommand("MOVIEBLUR SPACE=" $ (1 - Min(default.BlurFrameBlending, 1)) @ "GAMMA=0");
		}
		bFillTake = bCapture && default.bBlurFill;
		if (bFillTake)
			Spec.ConsoleCommand("MOVIEFILL 1");
		if (bFillTake && default.FillSpan > 0.0)
			Say("Recording: motion-vector fill on: each frame gets as many of the" @ BlurN @ "pictures as its motion needs (at least 2)");
	}
	// No faster than the Movie Maker tab's take speed: real time spares the
	// processor and graphics card the heat of racing ahead. The renderer
	// paces each picture it draws, and a frame of the film is one picture
	// for every pass and every motion blur picture: so many times the
	// frame rate.
	if (bClock)
		Spec.ConsoleCommand("MOVIEPACE" @ PaceOf(default.TakeSpeed) * FrameN * Max(PassCount, 1));
	// With motion blur the renderer adds the pictures up on the graphics card
	// and needs only each frame's average back: the others are not read back
	// (until the capture ends).
	if (bBlurTake && bCapture)
		Spec.ConsoleCommand("MOVIEREADBACK 0");
	// This actor's update after everyone else's for the take (see MM_Anchor).
	SavedOwner = Owner;
	Anchor = Spawn(class'MM_Anchor');
	if (Anchor != None)
	{
		Anchor.Core = self;
		SetOwner(Anchor);
		// and after those BM_AnimHold keeps waiting
		Hold = AnimHold();
		if (Hold != None && Hold.Turn != None)
			Anchor.SetOwner(Hold.Turn);
	}
	else
		Log("MMCORE: no anchor - the take's update keeps its place in the level's list");
	bRecording = true;
	default.bRecordingNow = true;
	if (bDetailedLog)
	{
		Log("UTMOVIEMAKER: start v103 STEP" $ " clock=" $ bClock $ " capture=" $ bCapture $ " fps=" $ CaptureFrameRate $ " savedSpeed=" $ SavedSpeed $ " savedDil=" $ SavedDil $ " demoDil=" $ DemoDil $ " demoT=" $ StepT);
		Log("MMCORE: dump total=" $ D.Driver.GetTotalTime() $ " start=" $ D.Driver.GetStartTime()
			$ " playbackMode=" $ D.Driver.PlayBackMode $ " useShot=" $ bUseShot
			$ " scaleTextures=" $ bScaleTextures $ " levelT=" $ Level.TimeSeconds
			$ " pauser='" $ Level.Pauser $ "' spec=" $ Spec $ " view=" $ Spec.ViewTarget);
	}
	if (bCapture)
		Say("Recording:" @ Said(CaptureSay));
	Note("REC KEEP FOR=8 | Recording | Saving to" @ NoteFolder() $ " | " $ NoteSettings());
	if (bClock)
		Say("Recording: step recording" @ int(CaptureFrameRate) @ "fps, take clock locked by the renderer");
	else
		Say("Recording: step recording" @ int(CaptureFrameRate) @ "fps (fixed timestep via ReadCache)");
}

function StopRec()
{
	local DemoPlaybackSpec D;

	if (!bRecording)
		return;
	bRecording = false;
	default.bRecordingNow = false;
	bPublish = false;
	bCommitted = false;
	if (Owner == Anchor)
		SetOwner(SavedOwner);
	if (Anchor != None && !Anchor.bDeleteMe)
		Anchor.Destroy();
	Anchor = None;
	ClockBack();
	if (bFillTake && default.FillSpan > 0.0 && CountFrames > 0)
		Say("Recording: motion blur took" @ FormatAvg(float(CountPictures) / CountFrames) @ "pictures a frame on average (up to" @ BlurN $ ")");
	CaptureEnd();
	PassesEnd();
	FillEnd();
	Level.TimeDilation = SavedDil;
	TexRestore();
	D = DemoPlaybackSpec(Spec);
	if (D != None && D.Driver != None)
	{
		// BersCam's world float keeps the driver paused at the end of the demo
		// with the world running. That pause is the float's: let go of here,
		// the driver would read on - in time-based playback by the real time
		// of the last captured frame, most of half a second and past the end -
		// and the demo would close. A take begun within the float leaves the
		// world as it found it - running, or paused there by BersCam.
		if (WorldFloating())
		{
			if (bFloatAtStart)
				Level.Pauser = SavedPauser;
			else
				Level.Pauser = "";
		}
		else
			D.Driver.PauseDemo(false);   // Paused=false, Pauser=""
		if (SavedMode != 2)
			D.Driver.SetPlayBackMode(SavedMode);   // sets TimeDilation = real*speed itself
		D.Driver.SetSpeed(SavedSpeed);
		// stopped while recording a pause: the demo stays paused
		if (bWasFrozen && !WorldFloating())
		{
			D.Driver.PauseDemo(true);
			Level.Pauser = FrozenBy;
		}
	}
	Level.TimeDilation = SavedDil;
	if (bDetailedLog)
		Log("MMCORE: stop frames=" $ Frames $ " missed=" $ Missed);
	if (Unsure > 0)
		Say("Recording: stopped -" @ Frames @ "frames;" @ Unsure @ "pictures were saved after waiting in vain for their pass (" $ Mid(UnsureWhy, InStr(UnsureWhy, ": ") + 2) $ ")");
	else if (Missed > 0)
		Say("Recording: stopped -" @ Frames @ "frames," @ Missed @ "of them in a hole in the demo (no demo frame for over a quarter second)");
	else if (Jitter > 0)
		Say("Recording: stopped -" @ Frames @ "frames," @ Jitter @ "with world-step jitter: set your renderer's FrameRateLimit below the capture rate for exact steps");
	else
		Say("Recording: stopped -" @ Frames @ "frames, every step exact");
	// stopped by a fault (a failed file, a full disk...): what happened, under
	// "Recording stopped"
	if (StopWhy != "")
		Note("FAIL FOR=10 | Recording stopped | " $ Cause(StopWhy) $ " | Saved in" @ NoteFolder());
	else
		Note("STOP FOR=6 | Recording saved | Saved in" @ NoteFolder());
	StopWhy = "";
}

// The renderer's reason, for the note: without its " - take stopped" and
// with a capital first letter.
static function string Cause(string S)
{
	if (InStr(S, " - take stopped") >= 0)
		S = Left(S, InStr(S, " - take stopped"));
	return Caps(Left(S, 1)) $ Mid(S, 1);
}

// Where the take goes, for the note.
function string NoteFolder()
{
	local string S;

	// "MMOpenGL: capture <take> to <folder> (<format>, <n> threads)"
	S = CaptureSay;
	if (InStr(S, " to ") < 0)
		return default.CapturePath;
	S = Mid(S, InStr(S, " to ") + 4);
	if (InStr(S, " (") > 0)
		S = Left(S, InStr(S, " ("));
	return S;
}

// The note's third: what is being made.
function string NoteSettings()
{
	local string S;

	S = int(CaptureFrameRate) @ "fps," @ FormatTitle(default.CaptureFormat);
	if (bBlurTake)
		S = S $ ", motion blur";
	if (SoundMode() == 1)
		S = S $ ", sound in the video";
	else if (SoundMode() == 2)
		S = S $ ", sound as .wav";
	if (PassCount > 1)
		S = S $ "," @ PassCount @ "passes:" @ PassList();
	return S;
}

// The renderer's clock back to real time.
function ClockBack()
{
	local PlayerPawn P;

	if (!bClock)
		return;
	bClock = false;
	if (Spec != None)
		Spec.ConsoleCommand("MOVIECLOCK 0");
	else
		foreach AllActors(class'PlayerPawn', P)
			if (Viewport(P.Player) != None)
			{
				P.ConsoleCommand("MOVIECLOCK 0");
				break;
			}
}

// What a take asks the renderer for: format, quality and folder.
static function string FormatName(int F)
{
	switch (F)
	{
		case 1: return "QOI";
		case 2: return "JPG";
		case 3: return "TGA";
		case 4: return "BMP";
		case 5: return "MagicYUV";
		case 6: return "UTVideo";
		case 7: return "FFV1";
		case 8: return "ProRes";
		case 9: return "DNxHR";
		case 10: return "H264_NVENC";
		case 11: return "HEVC_NVENC";
		case 12: return "AV1_NVENC";
		case 13: return "MPEG4";
		case 14: return "H264_MF";
		case 15: return "HEVC_MF";
		case 16: return "H264_AMF";
		case 17: return "HEVC_AMF";
		case 18: return "AV1_AMF";
		case 19: return "H264_VAAPI";
		case 20: return "HEVC_VAAPI";
		case 21: return "AV1_VAAPI";
	}
	return "PNG";
}

static function string TakeOptions()
{
	local string P;

	P = default.CapturePath;
	if (P == "")
		P = "..\\MovieMakerRecordings";
	return "FORMAT=" $ FormatName(default.CaptureFormat) @ "QUALITY=" $ Clamp(default.CaptureQuality, 1, 100)
		@ "THREADS=" $ ThreadsWord() @ "FPS=" $ int(FClamp(default.CaptureFrameRate, 1.0, 1000.0) + 0.5)
		@ "DEPTH=" $ int(class'BM_DepthSettings'.static.InTakes())
		@ "PATH=\"" $ P $ "\""
		@ PatternOption();
}

// A live recording's options (the renderer's MOVIELIVE, and MOVIEREC
// outside a demo): the takes' folder, name, video format, frame rate and
// quality. The format is the Output Format when that is a video one; with an
// image format the renderer picks the video format the machine encodes best
// (a live recording is a video file). UNPAUSE=1: a paused single-player game
// plays as the recording starts (bUnpauseOnRecord). RES=<W>x<H>: the custom
// resolution, with its HUD lock, as for a demo's take (MOVIERES).
static function string LiveOptions()
{
	local string P, F;

	P = default.CapturePath;
	if (P == "")
		P = "..\\MovieMakerRecordings";
	F = "AUTO";
	if (IsVideo(default.CaptureFormat))
		F = FormatName(default.CaptureFormat);
	return "FORMAT=" $ F @ "QUALITY=" $ Clamp(default.CaptureQuality, 1, 100)
		@ "THREADS=" $ ThreadsWord() @ "FPS=" $ int(FClamp(default.CaptureFrameRate, 10.0, 240.0) + 0.5)
		@ "UNPAUSE=" $ int(default.bUnpauseOnRecord)
		@ ResOption()
		@ "PATH=\"" $ P $ "\""
		@ PatternOption();
}

// RES=<W>x<H> HUDLOCK= HUDFILTER= with a custom resolution, else nothing.
static function string ResOption()
{
	if (!default.bCustomRes || default.ResW <= 0 || default.ResH <= 0)
		return "";
	return "RES=" $ Clamp(default.ResW, 64, 16384) $ "x" $ Clamp(default.ResH, 64, 16384)
		@ "HUDLOCK=" $ int(default.bHudLock) @ "HUDFILTER=" $ Min(default.HudFilter, 2);
}

// THREADS=: ALL with Use all hardware resources (every thread, normal
// priority), else AUTO (all but one, below the game).
static function string ThreadsWord()
{
	if (default.bAllHardware)
		return "ALL";
	return "AUTO";
}

// PATTERN="<Output Name>" (nothing when it is empty: the renderer then
// numbers the takes Capture1, Capture2...).
static function string PatternOption()
{
	if (default.CapturePattern == "")
		return "";
	return "PATTERN=\"" $ default.CapturePattern $ "\"";
}

// Whether the frame just drawn is not yet the one set up for (see step 0 of
// Tick); if not, this frame is held: nothing moves, nothing is saved.
// (The update that finds this has already moved the world by the step of
// the picture after it. That step stands: its demo read is made once the
// frame has been saved. The frame saved then shows the world and the camera
// one step on, and the demo's packets where they were. Takes wait only when
// the game does not draw, as with its window hidden.)
function bool WaitForFrame()
{
	local string S;

	// The picture first: it must be this pass's. The depth map (with the
	// first pass) after it, on a shorter rope.
	S = Spec.ConsoleCommand("MOVIEREADY TAG=" $ class'BM_PassSettings'.default.FrameTag);
	if (InStr(S, "not ready") < 0 && class'BM_DepthSettings'.static.InTakes() && PassIdx == 0 && NotReadyRun < 30)
		S = Spec.ConsoleCommand("MOVIEREADY TAG=" $ class'BM_PassSettings'.default.FrameTag @ "DEPTH");
	if (InStr(S, "not ready") < 0)
	{
		NotReadyRun = 0;
		return false;
	}
	NotReadyRun++;
	// Waited too long (a hidden window, say): save this frame as it is and
	// count it. The next frame waits afresh, so passes never mix.
	if (NotReadyRun > 120)
	{
		Unsure++;
		if (UnsureWhy == "")
			UnsureWhy = S;
		Log("MMCORE: frame" @ Frames @ "of" @ PassName() @ "saved without its frame being ready -" @ S);
		NotReadyRun = 0;
		return false;
	}
	if (bDetailedLog)
		Log("MMCORE: waiting for the frame of" @ PassName() @ "-" @ S);
	bHeldLast = true;
	if (!bFrozen)
		Level.Pauser = "";
	HoldFrame();
	return true;
}

// The weight of picture i of a frame's n in the motion blur (BlurCurve).
static function float BlurWeight(int i, int n)
{
	local float t;

	t = (i + 0.5) / n;
	if (default.BlurCurve == 1)
		return FMax(0.02, Exp(-0.5 * Square((t - 0.5) / 0.18)));   // a bell: most in the middle, tails faint
	if (default.BlurCurve == 2)
		return 1.0;                        // even: every picture alike
	if (default.BlurCurve == 3)
		return FMax(0.05, t * t);          // the newest most: a trail fading behind
	if (default.BlurCurve == 4)
		return Exp(-0.5 * Square(2.0 * t - 1.0));   // wide gaussian (standard deviation 1 over 0-2): the ends at 0.61
	return FMax(0.05, Sin(t * Pi));        // fades in and out across the shutter
}

// The formats that keep an alpha channel (Alpha cutout): PNG, QOI, TGA;
// MagicYUV, UTVideo, FFV1, ProRes (the renderer's own numbers).
static function bool AlphaFormat(int F)
{
	return F == 0 || F == 1 || F == 3 || (F >= 5 && F <= 8);
}

// A video format: one file per pass for the whole take, not one per frame.
// The format as the Output Format list names it.
static function string FormatTitle(int F)
{
	switch (F)
	{
		case 0: return "PNG images";
		case 1: return "QOI images";
		case 2: return "JPG images";
		case 3: return "TGA images";
		case 4: return "BMP images";
		case 5: return "MagicYUV video (.avi)";
		case 6: return "UT Video video (.avi)";
		case 7: return "FFV1 video (.mkv)";
		case 8: return "ProRes 4444 video (.mov)";
		case 9: return "DNxHR 444 video (.mov)";
		case 10: return "H.264 video, NVIDIA (.mp4)";
		case 11: return "H.265 video, NVIDIA (.mp4)";
		case 12: return "AV1 video, NVIDIA RTX 40+ (.mp4)";
		case 13: return "MPEG-4 video (.mp4)";
		case 14: return "H.264 video (.mp4)";
		case 15: return "H.265 video (.mp4)";
		case 16: case 19: return "H.264 video, AMD/Intel (.mp4)";
		case 17: case 20: return "H.265 video, AMD/Intel (.mp4)";
		case 18: case 21: return "AV1 video, AMD 7000+/Intel Arc (.mp4)";
	}
	return "PNG images";
}

// Whether format F can record on this computer, asked of the renderer, which
// opens the encoder on a small picture and closes it again: the same test a
// take makes before it starts, so it answers for this card, its driver,
// this system and the video libraries all at once. "" when it can, or when
// there is no renderer of ours to ask (nothing then can be said); else why not.
// Images always can.
static function string FormatProblem(PlayerPawn P, int F)
{
	local string S;

	if (P == None || !IsVideo(F))
		return "";
	S = P.ConsoleCommand("MOVIECAPTURE CHECK FORMAT=" $ FormatName(F));
	if (!Ours(S) || Left(Said(S), 2) == "ok")
		return "";
	// "cannot record <format> - <why> - <the video library's own words>":
	// the plain why is kept; the rest is in the log
	S = Said(S);
	if (InStr(S, " - ") > 0)
		S = Mid(S, InStr(S, " - ") + 3);
	if (InStr(S, " - ") > 0)
		S = Left(S, InStr(S, " - "));
	return S;
}

// The format to begin with, or to fall back on when one cannot record here: H.265 on
// an NVIDIA card's own encoder, or H.264 if it is too old for that; H.264 on
// AMD's or Intel's (AMD's on Windows, VA-API on Linux), then through
// Windows, then MPEG-4, which any computer makes; PNG when no video can be
// made at all.
static function int WorkingFormat(PlayerPawn P)
{
	if (FormatProblem(P, 11) == "")
		return 11;
	if (FormatProblem(P, 10) == "")
		return 10;
	if (FormatProblem(P, 16) == "")
		return 16;
	if (FormatProblem(P, 14) == "")
		return 14;
	if (FormatProblem(P, 13) == "")
		return 13;
	return 0;
}

// The Output Format of somebody who has not picked one yet.
static function SettleFormat(PlayerPawn P)
{
	if (default.CaptureFormat != 255 || P == None || RendererNext(P) == "")
		return;
	default.CaptureFormat = WorkingFormat(P);
	StaticSaveConfig();
}

static function bool IsVideo(int F)
{
	return F >= 5 && F <= 21;
}

// The formats that use CaptureQuality: JPG and the NVIDIA video ones.
static function bool UsesQuality(int F)
{
	return F == 2 || (F >= 10 && F <= 18);
}

// How fast a take may go, as a part of real time (0: no limit).
static function float PaceOf(int S)
{
	switch (S)
	{
		case 0: return 0.0;
	}
	return 1.0;
}

// What the renderer is: "" if it is not ours, else its answer
// about the next take ("next Capture3 in C:\...\MovieMakerRecordings").
static function string RendererNext(PlayerPawn P)
{
	local string S;

	if (P == None)
		return "";
	S = P.ConsoleCommand("MOVIECAPTURE NEXT" @ TakeOptions());
	return Said(S);
}

// The renderer starts its answers with its name, "MMOpenGL: ". Ours: whether
// S is such an answer; Said: S without the name ("" if it is not one).
static function bool Ours(string S)
{
	return InStr(S, "MMOpenGL: ") == 0;
}

static function string Said(string S)
{
	if (!Ours(S))
		return "";
	return Mid(S, InStr(S, ": ") + 2);
}

// The renderer's class, for its settings ("MMOpenGL.MMOpenGLRenderDevice");
// "" with another renderer. Asked once: it stays until the game restarts.
static function string Dev(PlayerPawn P)
{
	local string S;

	if (default.DevClass != "" || P == None)
		return default.DevClass;
	S = Said(P.ConsoleCommand("MOVIERENDERER"));
	if (InStr(S, ".") > 0)
		default.DevClass = S;
	return default.DevClass;
}

//-----------------------------------------------------------------------------
// The take's sound. With the MMOpenAL driver (the game's audio
// device set to it), the sound is not played while a take runs but mixed on
// the take's clock into a .wav next to the take: exactly as long as the
// video, in step with it frame for frame, however fast or slow the take runs.
// The driver is told how far the movie has got before every step (SoundTo).

// Our player, to send the driver its commands.
function PlayerPawn SoundPlayer()
{
	local PlayerPawn P;

	if (Spec != None)
		return Spec;
	foreach AllActors(class'PlayerPawn', P)
		if (Viewport(P.Player) != None)
			return P;
	return None;
}

// What Record sound is set to (0-2, see RecordSound).
static function int SoundMode()
{
	return Min(default.RecordSound, 2);
}

// MOVIEAUDIO BEGIN's MUSICAT (see MusicTiming): demo takes only.
function string MusicAt()
{
	local float T;
	local GameReplicationInfo G;

	if (!InDemo() || Spec == None)
		return "";
	switch (Min(default.MusicTiming, 3))
	{
		case 1:
			T = DemoTime();
			break;
		case 2:
			T = -1.0;
			foreach AllActors(class'GameReplicationInfo', G)
			{
				// whole seconds, counted on by the timer: and the part of
				// the second since
				T = G.ElapsedTime + FClamp((Level.TimeSeconds - G.SecondCount) / FMax(Level.TimeDilation, 0.01), 0.0, 1.0);
				break;
			}
			break;
		case 3:
			T = 0.0;
			break;
		default:
			return "";
	}
	if (T < 0.0)
		return "";
	return " MUSICAT=" $ int(T * 1000.0);
}

function SoundBegin()
{
	local PlayerPawn P;
	local string Folder, Name, S;
	local int i;

	local int M;
	local bool bWav, bInVideo;

	bSound = false;
	M = SoundMode();
	bInVideo = IsVideo(default.CaptureFormat) && M == 1;
	bWav = M == 2 || (M == 1 && !IsVideo(default.CaptureFormat));
	if (!bWav && !bInVideo)
		return;
	P = SoundPlayer();
	if (P == None)
		return;
	if (InStr(P.ConsoleCommand("MOVIEAUDIO"), "MMOpenAL:") != 0)
	{
		Say("Recording: no sound - the game's audio device is not MMOpenAL (Preferences, Audio)");
		return;
	}
	// the take's folder, from what the renderer said: "capture <name> to <folder> (..."
	S = Mid(CaptureSay, InStr(CaptureSay, " to ") + 4);
	i = InStr(S, " (");
	if (i >= 0)
		Folder = Left(S, i);
	else
		Folder = S;
	Name = Folder;
	while (InStr(Name, "\\") >= 0)
		Name = Mid(Name, InStr(Name, "\\") + 1);
	while (InStr(Name, "/") >= 0)
		Name = Mid(Name, InStr(Name, "/") + 1);
	S = "MOVIEAUDIO BEGIN FILE=\"" $ Folder $ "\\" $ Name $ "-Sound.wav\"";
	if (!bWav)
		S = S @ "NOWAV";     // only into the video file
	else if (!bInVideo)
		S = S @ "NOVIDEO";   // only the .wav (MMOpenAL)
	// heard while it records (in step at real time; faster or slower, as
	// much as keeps pace)
	if (default.bHearTake)
		S = S @ "LIVE";
	S = S $ MusicAt();
	S = P.ConsoleCommand(S);
	bSound = InStr(S, "MMOpenAL: recording") == 0;
	if (InStr(S, "MMOpenAL: ") == 0)
		Say("Recording:" @ Mid(S, Len("MMOpenAL: ")));
}

// The sound mixed up to frame F (and Sub of a frame more) of the take.
function SoundTo(int F, float Sub)
{
	local PlayerPawn P;

	P = SoundPlayer();
	if (P != None)
		P.ConsoleCommand("MOVIEAUDIO TO FRAME=" $ F @ "SUB=" $ Sub @ "FPS=" $ CaptureFrameRate);
}

// Pulse bead impact sounds for takes of client demos. PlasmaSphere plays its
// impact only on the server (BlowUp), and a take of a client demo receives no
// such sound, so each bead that went off client-side is given it here, on the
// step after (the same take sample: that step's sound is not mixed yet).
// Workaround until the missing path is found; see the audio logs.
function LostSounds()
{
	local PlasmaSphere B;

	if (DemoPlaybackSpec(Spec) == None || DemoPlaybackSpec(Spec).PlayerLinked == None)
		return;
	foreach AllActors(class'PlasmaSphere', B)
		if (B.bExplosionEffect && B.Role < ROLE_Authority && B.Tag != 'BRHeard')
		{
			B.Tag = 'BRHeard';
			if (B.EffectSound1 != None)
				B.PlaySound(B.EffectSound1, , 7.0);
		}
}

// The sound up to the end of the last frame saved, and the file finished.
function SoundEnd()
{
	local PlayerPawn P;
	local string S;

	if (!bSound)
		return;
	bSound = false;
	P = SoundPlayer();
	if (P == None)
		return;
	P.ConsoleCommand("MOVIEAUDIO TO FRAME=" $ Frames @ "SUB=0 FPS=" $ CaptureFrameRate);
	S = P.ConsoleCommand("MOVIEAUDIO END");
	if (InStr(S, "MMOpenAL: ") == 0)
		Say("Recording:" @ Mid(S, Len("MMOpenAL: ")));
}

// The renderer's capture done: it waits for the last files and says how it went.
function CaptureEnd()
{
	local PlayerPawn P;
	local string S;

	if (!bCapture)
		return;
	bCapture = false;
	SoundEnd();
	if (Spec != None)
	{
		S = Spec.ConsoleCommand("MOVIECAPTURE END");
		Spec.ConsoleCommand("MOVIERES 0 0");
		Spec.ConsoleCommand("MOVIESWAP 1");
	}
	else
		foreach AllActors(class'PlayerPawn', P)
			if (Viewport(P.Player) != None)
			{
				S = P.ConsoleCommand("MOVIECAPTURE END");
				P.ConsoleCommand("MOVIERES 0 0");
				P.ConsoleCommand("MOVIESWAP 1");
				break;
			}
	if (Ours(S))
		Say("Recording:" @ Said(S));
	// files that failed at the end (the last ones written)
	if (StopWhy == "" && InStr(S, ", last failed: ") >= 0)
		StopWhy = "Writing failed:" @ Mid(S, InStr(S, ", last failed: ") + Len(", last failed: "));
}

// A take cut short by the level going away (a map change, the demo closing)
// gives the clock back as well.
event Destroyed()
{
	default.bRecordingNow = false;
	ClockBack();
	CaptureEnd();
	PassesEnd();
	FillEnd();
}

// Whether the picture about to be drawn is shown on the screen. Only the
// first pass is (the others are still drawn and saved, not flashed); with
// motion blur only the last picture of each frame is - showing every one
// would make the take wait for the screen (its refresh, with vsync) once per
// picture instead of once per frame.
function SendSwap()
{
	local int Show;

	if (Spec == None)
		return;
	Show = 1;
	if (bPassTake && PassIdx != 0)
		Show = 0;
	if (bBlurTake && SubIdx != FrameN - 1)
		Show = 0;
	if (Show != SwapSent)
		Spec.ConsoleCommand("MOVIESWAP" @ Show);
	SwapSent = Show;
}

// Passes on: every effect a pass shows is switched on for the whole take
// (the Repeater forgets the recorder's past when off), the others off, and
// the first pass's hide flags set (see BM_PassSettings).
function PassesBegin()
{
	local string S;

	PassIdx = 0;
	bHoldNext = false;
	// The Matte pass drawn behind the scenes, with the first pass's frame
	// (the renderer draws the world a second time, by Alpha Matte's rules,
	// into a picture of its own): no frame of its own, nothing flashing on
	// the screen, nothing that could get out of step with it.
	// With Alpha cutout ticked, as a cutout on transparency (what is kept is
	// then named to the renderer as the game draws it: see BM_MatteSettings).
	class'BM_PassSettings'.default.bBgMatte = false;
	class'BM_PassSettings'.default.bBgAlpha = false;
	if (class'BM_PassSettings'.default.PassOn[1] != 0 && Spec != None)
	{
		S = "MOVIEMATTEBG 1";
		// (only in a format that keeps alpha: in any other the matte stays
		// the white-on-black one)
		if (class'BM_PassSettings'.default.bMatteAlpha && AlphaFormat(default.CaptureFormat))
			S = S $ " ALPHA=1";
		S = Spec.ConsoleCommand(S);
		if (InStr(S, "background matte on") >= 0)
		{
			class'BM_PassSettings'.default.bBgMatte = true;
			class'BM_PassSettings'.default.bBgAlpha = InStr(S, "alpha cutout") >= 0;
			if (class'BM_PassSettings'.default.bMatteAlpha && !AlphaFormat(default.CaptureFormat))
				Say("Recording: Alpha cutout off - this format has no alpha channel, so the Matte is the white one (PNG, MagicYUV, UTVideo, FFV1 or ProRes keep alpha)");
		}
	}
	// (which of the custom shaders get a pass each, asked once: it stays so for the take)
	class'BM_PassSettings'.static.AskShaders(Spec);
	PassCount = class'BM_PassSettings'.static.Count();
	bPassTake = class'BM_PassSettings'.static.RowOf(0) >= 0;
	if (!bPassTake)
	{
		PassCount = 1;
		return;
	}
	SavedMatteOn = class'BM_MatteSettings'.default.bEnabled;
	SavedXRayOn = class'BM_XRaySettings'.default.bEnabled;
	SavedRepOn = class'BM_RepeaterSettings'.default.bEnabled;
	class'BM_MatteSettings'.default.bEnabled = class'BM_PassSettings'.static.AnyWants(0);
	class'BM_XRaySettings'.default.bEnabled = class'BM_PassSettings'.static.AnyWants(1);
	class'BM_RepeaterSettings'.default.bEnabled = class'BM_PassSettings'.static.AnyWants(2);
	class'BM_PassSettings'.default.bInTake = true;
	class'BM_PassSettings'.static.ShowPass(0);
	SendDepth();
	Say("Recording:" @ PassCount @ "passes:" @ PassList());
}

// The effects as they were, nothing hidden.
function PassesEnd()
{
	class'BM_PassSettings'.default.bBgAlpha = false;
	if (class'BM_PassSettings'.default.bBgMatte)
	{
		class'BM_PassSettings'.default.bBgMatte = false;
		if (Spec != None)
			Spec.ConsoleCommand("MOVIEMATTEBG 0");
	}
	class'BM_PassSettings'.static.HideNone();
	class'BM_PassSettings'.default.bInTake = false;
	SendDepth();
	if (!bPassTake)
		return;
	bPassTake = false;
	class'BM_MatteSettings'.default.bEnabled = SavedMatteOn;
	class'BM_XRaySettings'.default.bEnabled = SavedXRayOn;
	class'BM_RepeaterSettings'.default.bEnabled = SavedRepOn;
}

// The renderer told whether the next frame is the depth view, when that changes:
// BM_DepthSettings, which BM_Core also keeps up every frame.
function SendDepth()
{
	local PlayerPawn P;

	P = Spec;
	if (P == None)
		foreach AllActors(class'PlayerPawn', P)
			if (Viewport(P.Player) != None)
				break;
	class'BM_DepthSettings'.static.Sync(P, class'BM_DepthSettings'.static.ViewWanted(Spec != None));
}

// The pass names, for the message at the start: "Main, Matte".
function string PassList()
{
	local int k;
	local string S;

	for (k = 0; k < PassCount; k++)
	{
		if (S != "")
			S = S $ ", ";
		S = S $ class'BM_PassSettings'.static.RowName(class'BM_PassSettings'.static.RowOf(k));
		if (k == 0 && class'BM_PassSettings'.default.bBgMatte)
		{
			if (!class'BM_PassSettings'.static.SaveSlot(0))
				S = S $ " (not saved)";
			S = S $ " + Matte drawn with it";
		}
	}
	return S;
}

// What else the frame's shot saves: the matte drawn with it, and NOSAVE when
// the pass's own picture is not wanted (Main drawn only for the matte).
function string ShotExtra()
{
	if (!bPassTake || !class'BM_PassSettings'.default.bBgMatte || class'BM_PassSettings'.static.RowOf(PassIdx) != 0)
		return "";
	if (!class'BM_PassSettings'.static.SaveSlot(0))
		return " MATTE NOSAVE";
	return " MATTE";
}

// With the fill: the picture's share of the shutter over the time since the
// pass's last picture (the step that led here) - how far the renderer
// smears it along its motion.
function string FillExtra()
{
	if (!bFillTake || StepFrac <= 0.0)
		return "";
	return " FILL=" $ FClamp(SubFrac / StepFrac, 0.0, 4.0) @ "GAP=" $ StepFrac;
}

// A number with one decimal.
static function string FormatAvg(float V)
{
	local int T;

	T = int(V * 10.0 + 0.5);
	return (T / 10) $ "." $ (T - (T / 10) * 10);
}

// HOW MANY PICTURES A FRAME NEEDS, with the fill. The fill smears each
// picture along its motion over its share of the shutter, so a frame needs
// only as many pictures as it takes for no picture to cover more than
// FillSpan pixels of what moves while the shutter is open: few when the
// picture is calm, all of BlurSamples in fast action. The renderer says how
// far a recent picture of the first pass moved (MOTION=, the strongest
// motion on the screen) and hands back the step that led to it (GAP=, sent
// with each picture, see FillExtra): the two make how fast the picture
// moves, in pixels a frame.
function NoteMotion(string Reply)
{
	local int i;
	local float M, G;

	i = InStr(Reply, "MOTION=");
	if (i < 0)
		return;
	M = float(Mid(Reply, i + Len("MOTION=")));
	i = InStr(Reply, "GAP=");
	if (i < 0)
		return;
	G = float(Mid(Reply, i + Len("GAP=")));
	if (M >= 0.0 && G > 0.0)
		Speed = M / G;
}

// The count for the next frame: from the motion last known (a picture or
// two before the frame begins). More at once when the picture speeds up;
// fewer by at most half a frame at a time when it calms, so a lull of a
// frame or two does not leave the next burst short.
function int NewCount()
{
	local float Shutter;
	local int N;

	if (!bFillTake || default.FillSpan <= 0.0 || Speed < 0.0)
		return BlurN;
	Shutter = FClamp(default.BlurShutter, 1.0, 360.0) / 360.0;
	N = Clamp(int(Speed * Shutter / FMax(default.FillSpan, 1.0) + 0.999), 2, BlurN);
	return Max(N, (FrameN + 1) / 2);
}

// One picture's share of a frame, for a frame of N pictures.
function float SubOf(int N)
{
	return FClamp(default.BlurShutter, 1.0, 360.0) / 360.0 / Max(N, 1);
}

// The frame about to be drawn has N pictures: their spacing, and the take's
// pace (a frame of the film takes at least 1/fps s whatever its count).
function SetCount(int N)
{
	if (N == FrameN)
		return;
	FrameN = N;
	SubFrac = SubOf(FrameN);
	if (bClock)
		Spec.ConsoleCommand("MOVIEPACE" @ PaceOf(default.TakeSpeed) * FrameN * Max(PassCount, 1));
}

// The fill off again, after a take.
function FillEnd()
{
	if (!bFillTake)
		return;
	bFillTake = false;
	if (Spec != None)
		Spec.ConsoleCommand("MOVIEFILL 0");
}

// The name the frame just drawn is saved under.
function string PassName()
{
	if (!bPassTake)
		return "Main";
	return class'BM_PassSettings'.static.RowName(class'BM_PassSettings'.static.RowOf(PassIdx));
}

function Toggle()
{
	if (bRecording)
		StopRec();
	else
		StartRec();
}

// Closing the window unpauses the demo (WindowConsole.CloseUWindow calls
// SetPause(false), which udemo passes on to its driver). Left so, the driver
// reads the demo for one frame of real time before the take's update pauses
// it again, and the players start that far ahead of the take while
// everything that goes by the take's time (a camera path) does not. Called
// right after the window is closed: the driver never runs. A demo paused as
// the take began stays paused with bUnpauseOnRecord off (see bFrozen).
function KeepDemoHeld()
{
	local DemoPlaybackSpec D;

	D = DemoPlaybackSpec(Spec);
	if (!bRecording || D == None || D.Driver == None)
		return;
	D.Driver.PauseDemo(true);
	Level.Pauser = "";
	if (!default.bUnpauseOnRecord && SavedPauser != "")
		Level.Pauser = SavedPauser;
}

// THE ORDER OF A TAKE'S FRAME. A frame of the game updates every actor, the
// world moving by the frame's time step, and then draws. A take makes each
// frame's picture at one moment of the demo, T: the world moved to T and the
// demo read to T, with the camera placed for T.
//   - This actor's update comes after everyone else's (MM_Anchor owns it
//     for the take). In it the frame drawn last is saved, and the demo is
//     read to this frame's T (StepT).
//   - The world's step to T is the level's speed (TimeDilation) as the
//     frame began, so it is set one frame ahead, at the end of the update
//     before (PlanNext), for the picture after the one being made.
//   - StepT is published before the frame begins as well (AfterLevel, from
//     BM_Watch once the level's update is over), so BersCam's camera and
//     all else that goes by StepT place themselves for T in their own
//     updates, wherever they are in the level.
// Every actor has then moved by its step before the demo's packets for T put
// it where the demo has it, and the frame is drawn with all of it at T.
function Tick(float Delta)
{
	local DemoPlaybackSpec D;
	local float Interval, Before, After, DilIn, Raw, LevelAdv, Spd, EmaWas, PrevWant, NFrac, Total;
	local bool bMeasure, bPlannedHold;
	local int NPass, NSub, NFrames;
	local BM_AnimHold Hold;

	if (!bRecording || bInStep)
		return;
	// The publish BM_Watch makes: made here, late, if it did not.
	if (bPublish)
		AfterLevel();
	// What the update just made was planned as (PlanNext): a step of the
	// world, or a held frame.
	PrevWant = StepPrev;
	bPlannedHold = StepPrev <= 0.0;
	if (Spec == None || Spec.Player == None)
	{
		StopRec();
		return;
	}
	D = DemoPlaybackSpec(Spec);
	if (D == None || D.Driver == None)
	{
		StopRec();
		return;
	}
	// PLAYBACK SPEED. The driver is paused, so its Speed is just a number -
	// and that makes it the perfect channel for "how fast should this take
	// play": BersCam's per-point slomo sets it through SetSpeed, a console
	// slomo sets it, and we read it. At 0.5, one output frame advances the
	// demo AND the world by half a frame's worth: a demo second becomes 120
	// frames - slow motion, which is what slomo means in a recording. Every
	// frame is still exact, just spaced differently in demo time. (A change
	// counts from the next step planned.)
	Spd = FClamp(D.Driver.mySpeed, 0.01, 10.0);
	if (bDetailedLog && Abs(Spd - LastSpd) > 0.0005)
	{
		Log("MMCORE: SPEED " $ LastSpd $ " -> " $ Spd $ " at t=" $ TickNo $ " demoT=" $ StepT);
		LastSpd = Spd;
	}
	// What the world was given in the update just made: its time step, or
	// nothing in a paused level. (Not read off the level clock, as the
	// difference from the update before. After a step that read
	// no demo frame - slow motion, a demo with fewer frames than the take -
	// that clock was no measure of it: the script's copy had been set back
	// before the read and was only put right by a packet, so with none the
	// next frame counted the engine's steps since the last packet all over
	// again. Worked out from udemo's source.)
	DilIn = Level.TimeDilation;
	LevelAdv = Delta;
	if (Level.Pauser != "")
		LevelAdv = 0.0;
	Raw = Delta / FMax(DilIn, 0.000001);         // the engine's raw delta this frame

	// MENU OPEN: hold the take completely.
	//
	// The screenshot exec is the fragile part. With the UT menu up (or after
	// it closes, or on alt-tab) the viewport is not in a normal render state:
	// "shot" either costs nothing - frames collapse from ~0.45s to ~0.02s,
	// the controller reads that as "frames are cheap", and the world runs at
	// near real time - or it allocates a zero-sized buffer and takes the
	// engine down (the alt-tab crash: UViewport::Exec <- execConsoleCommand
	// <- MM_Core.Tick, "Assertion failed: size > 0").
	//
	// So while the menu is open: capture nothing, step nothing, and freeze
	// the world outright. The take resumes where it paused - but for the one
	// frame after the menu closes, in which udemo's driver runs unpaused
	// before this can pause it again (see below): one demo frame is read and
	// the world has one frame at about playback speed, which with a frame
	// limiter is several steps.
	if (MenuOpen())
	{
		// A REAL pause, not a slow one. Tiny dilation left physics running at
		// a crawl, so pawns kept extrapolating from their last velocity with
		// no packets arriving - the players drifting away in mid-air. Pauser
		// stops the level outright: nothing moves, nothing drifts, and the
		// take resumes on exactly the state it left.
		//
		// Safe against stranding: bAlwaysTick keeps this actor running while
		// the level is paused, and even if it did not, the menu's own close
		// path calls SetPause(False), which clears Pauser - so closing the
		// menu always restores normal ticking whatever happens here.
		//
		// And the driver stays paused while the take is held. A
		// pause button in the menu - BersCam's window has one - sees the level
		// paused and unpauses, which lets udemo's driver go: it reads the demo
		// on behind the menu, a frame of it for every frame drawn, and the
		// take would come back to a demo that had run ahead of it.
		Charge(LevelAdv);
		// The step planned for this frame is taken back: the camera goes back
		// to the picture not saved yet, and the step is planned again after.
		Rollback();
		if (D.Driver.IsPaused() != 2)
			D.Driver.PauseDemo(true);
		Level.Pauser = "UTMovieMaker";
		HoldFrame();
		// NOT bQuickKeyEnable. Setting it to skip the menu's unpause put
		// UWindow into a state it never produces on its own - its open path
		// sets bUWindowActive = !bQuickKeyEnable, so the two are always
		// opposites - and with both true the console re-entered the window
		// state a few frames after every close: the menu reopening itself,
		// unclosable. The per-tick re-pause below already covers the
		// unpause; one frame of exposure is not worth reaching into another
		// package's state machine.
		if (!bWasMenu)
		{
			bWasMenu = true;
			Say("Recording: menu open - recording held");
			Log("MMCORE: HOLD (menu) at t=" $ TickNo);
		}
		return;
	}
	if (bWasMenu)
	{
		bWasMenu = false;
		Level.Pauser = "";
		if (bWasFrozen)
			Level.Pauser = FrozenBy;
		// The frame just updated is not the take's: udemo's driver ran it
		// (see above). Not charged, and not a measurement of capture cost.
		bSkipErrOnce = true;
		// and the followers get their two frames again (see the start frames)
		StartFrames = 2;
		Say("Recording: recording resumed");
		Log("MMCORE: RESUME (menu closed) at t=" $ TickNo);
	}

	// RE-ASSERT THE PAUSE, EVERY TICK.
	//
	// Closing the UT menu UNPAUSES the demo - the close path calls
	// SetPause(false), which udemo routes to Driver.PauseDemo(false). The
	// driver then runs its own TickDispatch again: reading packets in real
	// time and writing TimeDilation = RealDilation + (packet - now), its
	// catch-up formula. Measured after one ESC: we wrote 0.021 and the next
	// frame read 0.687, every frame, world advancing 0.286 against a 0.018
	// target while we kept stepping on top. Two clocks driving the world at
	// once - that is the "realtime animations", not a capture problem.
	//
	// The pause belongs to the take. Take it back, every frame.
	if (D.Driver.IsPaused() != 2)
	{
		D.Driver.PauseDemo(true);
		Level.Pauser = "";
		Log("MMCORE: driver was unpaused (menu?) - re-paused at t=" $ TickNo $ ", demo at" @ DemoTime() $ ", take at" @ StepT);
		// Before the first picture, or as a paused take goes on, the take
		// goes on from where the demo now is: the players come from the demo,
		// so the take's time has to be the demo's. (KeepDemoHeld keeps this
		// from happening when the window closes for the take; an unpause
		// lets the driver read its next demo frame first.)
		if ((Frames == 0 || bWasFrozen) && DemoTime() > StepT)
		{
			StepT = DemoTime();
			NextDue = StepT;
		}
	}

	// SOMEBODY ELSE PAUSED THE LEVEL: the pause key, BersCam's own
	// pause. A paused level gives the recorder and the smoothers no update
	// while this one steps the demo all the same, and the frame would be
	// captured with the demo's own values. A take is not paused that way: the
	// pause is lifted and the take holds for its two frames, as at the start.
	// The world had no step in the paused frame, and the step planned for it
	// is taken back and planned again after the hold. (A pause set from inside
	// the level's update, after part of the world has had that step, gives
	// that part one too many.)
	// With bUnpauseOnRecord off a pause is the take's: it goes on saving
	// frames of the paused demo - nothing moves but what moves in a pause
	// (a free camera) - until it is unpaused. Then the followers get their
	// two frames again, as after the menu.
	bFrozen = !default.bUnpauseOnRecord && Level.Pauser != "" && Level.Pauser != "UTMovieMaker";
	if (Level.Pauser != "" && !bFrozen)
	{
		Level.Pauser = "";
		StartFrames = 2;
		Rollback();
	}
	if (bFrozen && !bWasFrozen)
		Say("Recording: demo paused - recording the paused moment");
	if (bWasFrozen && !bFrozen)
		StartFrames = 2;
	bWasFrozen = bFrozen;
	if (bFrozen)
	{
		FrozenBy = Level.Pauser;
		Spd = 0.0;
	}
	Charge(LevelAdv);

	// THE START FRAMES. The first two updates of a take, and the
	// first two after the menu has held it, capture nothing and step nothing.
	// The world all but stands - a ten-thousandth of the frame's real time -
	// and the frames are drawn as they are, with bRecording up and StepT where
	// the take is. The first image is the second of them, so the images are
	// what they always were, two frames later.
	// They are there for whoever follows the take by name - BersCam's camera
	// path, the recorder smoothers, BersWeapons. Those find out that a take is
	// running from their own updates, and the update order is the level's:
	// one that has had its turn before the take was started knows nothing of
	// it until the next frame, and a smoother then needs one more to move its
	// own update behind this one. A first step taken at once could be drawn
	// with some of them still on the playback clock, or with the smoothed
	// recorder written and then overwritten by the step. This way each has
	// seen the take, and had a frame to act on it, before anything moves. After a pause it is the smoothers
	// again: by the old engine source, one whose update waits for this one
	// can be passed over in the first frame after a paused level.
	// The last of them plans the first step: the frame after it moves the
	// world for it and saves the second.
	if (StartFrames > 0)
	{
		StartFrames--;
		bHeldLast = true;
		if (!bFrozen)
			Level.Pauser = "";
		if (StartFrames > 0)
			HoldFrame();
		else
			PlanNext(Spd);
		return;
	}

	Interval = Spd / FMax(CaptureFrameRate, 1.0);
	TickNo++;

	// Not every frame says what a capture frame costs: the first of a take
	// and the one after a start frame carried no capture.
	// (A take started from inside the level's own update - which input does
	// that depends on the input system in use - has the frame it was started
	// in: timed at playback speed and read at the take's, some 24 times too
	// long.)
	bMeasure = !bHeldLast && TickNo > 1;
	// The engine never ticks the actors by less than 0.00005 s, whatever the
	// speed. A frame held near that floor says nothing of its own length:
	// read back through the speed it comes out seconds long (5 s, and the
	// next frames all but stand still).
	if (LevelAdv < 0.0001)
		bMeasure = false;
	bHeldLast = false;
	// A running average of what a capture frame really costs. Only frames in
	// family shape it, so a 3 ms menu-close frame cannot drag it down.
	// On the first three it also follows a shorter frame down at once: begun
	// on a long frame - the first capture may have more to set up - it would
	// never count the ordinary ones as family. What is taken for the next
	// frame's time further down is judged by the average as it stood before
	// this frame, so a short frame after the first does not pass on its own.
	// (The first capture frame is taken as it is, short or long.)
	EmaWas = RawEma;
	if (bMeasure)
	{
		if (RawEma <= 0.0 || (TickNo <= 4 && Raw < RawEma))
			RawEma = Raw;
		else if (TickNo > 3 && Raw > 0.4 * RawEma)
			RawEma += (Raw - RawEma) * 0.05;
	}

	// 0. Only a frame drawn after everything for it was set up is saved: the
	// renderer knows which frame it drew by the tag BM_Watch sent before it
	// (BM_PassSettings.FrameTag). Not that one yet - the pass before, or the
	// game did not draw since: everything stays as it is and the frame is
	// drawn again, the world standing (as on a held frame). After 120 in a
	// row it goes on regardless, and says so.
	if (bCapture && WaitForFrame())
		return;

	// 1. Capture the frame the engine just rendered.
	if (bCapture)
	{
		// The renderer says when a take cannot go on: the disk nearly full
		// (its CaptureMinFreeMB), or a file that could not be written.
		// The depth map once a step, with its first pass (the same scene in all);
		// with motion blur from the middle picture, not blurred.
		// With motion blur all but the last picture of a frame are added up
		// (MOVIEACCUM) and the last saves the average (MOVIESHOT).
		if (class'BM_DepthSettings'.static.InTakes() && PassIdx == 0 && bBlurTake && SubIdx == FrameN / 2)
			Spec.ConsoleCommand("MOVIEDEPTH" @ Frames);
		if (bBlurTake)
		{
			if (SubIdx < FrameN - 1)
				ShotSay = Spec.ConsoleCommand("MOVIEACCUM" @ PassName() @ "W=" $ BlurWeight(SubIdx, FrameN) $ FillExtra() $ ShotExtra());
			else
				ShotSay = Spec.ConsoleCommand("MOVIESHOT" @ PassName() @ Frames @ "W=" $ BlurWeight(SubIdx, FrameN) $ FillExtra() $ ShotExtra());
			if (bFillTake && PassIdx == 0)
				NoteMotion(ShotSay);
		}
		else if (class'BM_DepthSettings'.static.InTakes() && PassIdx == 0 && !bBlurTake)
			ShotSay = Spec.ConsoleCommand("MOVIESHOT" @ PassName() @ Frames @ "DEPTH" $ ShotExtra());
		else
			ShotSay = Spec.ConsoleCommand("MOVIESHOT" @ PassName() @ Frames $ ShotExtra());
		if (InStr(ShotSay, "take stopped") >= 0)
		{
			if (InStr(ShotSay, "no shot - ") >= 0)
				StopWhy = Mid(ShotSay, InStr(ShotSay, "no shot - ") + Len("no shot - "));
			else
				StopWhy = Mid(ShotSay, InStr(ShotSay, "not added - ") + Len("not added - "));
			Say("Recording:" @ StopWhy);
			StopRec();
			return;
		}
	}
	else if (bUseShot)
		Spec.ConsoleCommand("shot");
	else
		Spec.ConsoleCommand("sshot");
	// The picture this frame makes: another pass of this moment (held), or
	// the first pass of the next step. A frame number counts steps, not
	// passes. With motion blur the next step is to the next picture of this
	// frame, or - after the last - on to the first picture of the next frame:
	// the shutter's closed part and one picture's share.
	NextPicture(NPass, NSub, NFrames, NFrac);
	bHoldNext = NPass > 0;
	PassIdx = NPass;
	if (bBlurTake && NFrames != Frames)
	{
		// a new frame: how many pictures it gets (its first is at the frame's
		// start whatever the count; the step to its second, planned below,
		// goes by the new count)
		CountFrames++;
		CountPictures += FrameN;
		if (PendingN <= 0)
			PendingN = NewCount();
		FrameOff += 0.5 * (SubOf(PendingN) - SubFrac);
		SetCount(PendingN);
		PendingN = 0;
	}
	SubIdx = NSub;
	Frames = NFrames;
	if (!bHoldNext)
		StepFrac = NFrac;
	if (bPassTake)
	{
		class'BM_PassSettings'.static.ShowPass(PassIdx);
		SendDepth();
	}
	// the next frame is the next one to save (see WaitForFrame)
	class'BM_PassSettings'.default.FrameTag++;
	SendSwap();

	// 2. Packets only: the demo read to this picture's moment, StepT, which
	//    was published for it before this frame began (see PlanNext).
	//    Positions, rotations, events land exactly; the world has had its
	//    step in this frame's update already. No level tick in here.
	bFloatNow = bEndHeld || WorldFloating();
	if (bClock && !bHoldNext)
	{
		if (bFloatNow)
			FloatSteps++;
		Spec.ConsoleCommand("MOVIEDICE" @ int(StepT * 10000.0) @ FloatSteps);
	}
	Before = DemoTime();
	if (bHoldNext)
	{
		// another pass of the same moment: nothing is read
		After = Before;
	}
	else if (bFloatNow)
	{
		// world-only: the demo does not move, the world does
		After = Before;
		if (!bWasFloat)
		{
			bWasFloat = true;
			if (!bEndHeld)
				Say("Recording: world float - recording the live world (demo frozen)");
			Log("MMCORE: FLOAT stepping at t=" $ TickNo);
		}
	}
	else
	{
		if (bWasFloat)
		{
			bWasFloat = false;
			Log("MMCORE: float ended at t=" $ TickNo);
		}
		// (The level clock is not set back here to where the last read left
		// it: udemo's ReadTo starts from the engine's master clock, which
		// script cannot write, and writes script's copy afresh with every
		// packet. Setting it would only leave the copy wrong after a step with
		// no packet - see LevelAdv above.)
		// Sounds the server sent the demo's recorder arrive in this read. The
		// engine only plays them for a player with a viewport; udemo lends the
		// recorder the viewport in its own playback, so the audio driver does
		// the same around the take's read (MOVIEAUDIO HEAR).
		bHear = D.PlayerLinked != None;
		if (bHear)
			SoundPlayer().ConsoleCommand("MOVIEAUDIO HEAR NAME=" $ D.PlayerLinked.Name);
		// (nor is an animation of IG+'s to be on a player as the demo sets his)
		Hold = AnimHold();
		if (Hold != None)
			Hold.BeforeRead(D);
		// The level's clock has had this step already (see LEVEL TIME below).
		if (bClock)
			Spec.ConsoleCommand("MOVIELEVELTIME KEEP");
		bInStep = true;
		D.Driver.ReadTo(StepT);
		bInStep = false;
		if (bClock)
			Spec.ConsoleCommand("MOVIELEVELTIME BACK");
		if (Hold != None)
			Hold.AfterRead(D);
		if (bHear)
			SoundPlayer().ConsoleCommand("MOVIEAUDIO HEAR OFF");
		After = DemoTime();
		// WHAT UDEMO DOES AFTER ITS OWN READ. In playback udemo's
		// driver ends every frame's read by calling the spectator's PlayerTick
		// with a negative time, and the spectator then makes the recorder's eye
		// height the game's own target for it (BaseEyeHeight = EyeHeight) and
		// puts a UTPure-style recorder's real view into ViewRotation. The
		// driver is paused all through a take, so none of that happens on its
		// own: the recorder's own update would ease the eye height the demo
		// had just delivered back to the old target, at once in a frame this
		// long. Done here, by udemo's own code.
		if (D.PlayerLinked != None)
			D.PlayerTick(0.0 - FMax(Delta, 0.001));
		// And with Follow my cam on (udemo's own setting, on by default), the
		// spectator's update places its camera after the read: in a take that
		// update came before it. See FollowCam.
		if (class'DemoSettings'.default.FollowMyCam && !D.bSeeking)
			FollowCam(D);
		// What follows a pawn was moved with it in the level's update; the
		// read may have moved the pawn since.
		FollowOwners();
		// A step that finds no demo frame is nothing wrong: in slow motion, or
		// with a demo recorded at the capture's frame rate or below, a take has
		// more frames than the demo has. Counted are only the steps into a
		// real hole: no demo frame for over a quarter second.
		if (After < StepT - FMax(Interval, 0.25))
			Missed++;
	}
	if (!bHoldNext)
		bCommitted = false;

	// LEVEL TIME has two writers in a take. udemo's ReadTo advances the level
	// clock by the demo time it read times the demo's dilation. The engine's
	// frame adds its own step as well, the same amount. Both landed: measured
	// 2.2x over 477 ticks (levelT +17.49 s over 7.95 demo seconds), BT's timer
	// racing ahead and every recorded sync RPC dragging it back ~0.3 s, and
	// IG+'s own animations and smoothing, which go by it, twice as fast.
	// TimeSeconds lives twice: the engine's native master (ULevel) and the
	// LevelInfo copy script can write, which the master overwrites with the
	// next frame. So the renderer puts the master back to where it stood
	// before the read (MOVIELEVELTIME above): the frame's own step is left.
	// Without the take clock it does not, and udemo is asked: bFixLevelTime
	// has the driver rewind the master by the next frame's step, then clears
	// itself. (It is declared const; udemo's own script assigns it. Set by
	// name here, which is refused while it is const.)
	if (!bClock)
		D.Driver.SetPropertyText("bFixLevelTime", "True");

	// 3. The frame's real time, for the next step's speed (see PlanNext).
	// The first tick's raw delta is the PRE-recording frame - a few ms -
	// which sent dilation to its upper limit and lurched the world 0.9s on
	// frame two. Learn the raw delta only from frames that carried a capture.
	if (Raw > 0.0001 && bMeasure && (EmaWas <= 0.0 || Raw > 0.4 * EmaWas))
		RawLast = Raw;
	// CAPTURE WATCHDOG. If the real frame time collapses far below what
	// capture has been costing, the capture is not happening - the take is
	// being silently ruined. Stop and say so rather than write a broken
	// sequence. (A genuinely fast encoder is fine: the average follows it.)
	if (bMeasure && TickNo > 8 && Raw < 0.25 * RawEma)
	{
		CollapseRun++;
		if (CollapseRun >= 5)
		{
			Say("Recording: capture stopped responding (" $ int(1000.0 * Raw) $ "ms frames) - recording stopped");
			Log("MMCORE: capture collapse at t=" $ TickNo $ " raw=" $ Raw $ " ema=" $ RawEma);
			StopRec();
			return;
		}
	}
	else
		CollapseRun = 0;

	// (From the eleventh update on: the first frames give back what the first
	// captured step was out by, which is the correction at work, not jitter.)
	if (TickNo > 10 && bMeasure && !bPlannedHold && Abs(LevelAdv - PrevWant) > 0.05 * PrevWant)
		Jitter++;
	// The demo's end: the next step would read its last packet - or a World
	// float, which holds the demo a little before that and only ever at its
	// end: a float begun during the take is the demo's end. (A take begun in
	// float films the float: its demo had ended before.)
	Total = D.Driver.GetTotalTime();
	if (bFloatNow)
		EndCheck(!bHoldNext && !bFloatAtStart);
	else
		EndCheck(!bHoldNext && Total > 0 && FMax(StepT, After) + Interval >= Total - 0.001);
	if (bRecording)
		PlanNext(Spd);
	if (bDetailedLog)
	{
		Log("MMCORE: t=" $ TickNo
			$ " demoRawAtShot=" $ Left(string(Before), 10)
			$ " delta=" $ Left(string(Delta), 6)
			$ " raw=" $ Left(string(Raw), 6)
			$ " dilIn=" $ Left(string(DilIn), 6)
			$ " dilOut=" $ Left(string(Level.TimeDilation), 6)
			$ " worldAdv=" $ Left(string(LevelAdv), 7)
			$ " wantWorld=" $ Left(string(PrevWant), 7)
			$ " worldErr=" $ Left(string(WorldErr), 8)
			$ " spd=" $ Left(string(Spd), 5)
			$ " stepTo=" $ Left(string(StepT), 9)
			$ " reached=" $ Left(string(After), 9)
			$ " levelT=" $ Left(string(Level.TimeSeconds), 9)
			$ " frames=" $ Frames
			$ " missed=" $ Missed
			$ LateCount()
			$ ProbeLine());
	}
}

// The picture the frame after the one being drawn makes: another pass of the
// same moment (NPass above 0), or the first pass of the next step - the next
// picture of the shutter, or the first of the next frame. NFrac is the share
// of a frame's time that step takes.
function NextPicture(out int NPass, out int NSub, out int NFrames, out float NFrac)
{
	NSub = SubIdx;
	NFrames = Frames;
	NFrac = 0.0;
	if (bPassTake && PassIdx < PassCount - 1)
	{
		NPass = PassIdx + 1;
		return;
	}
	NPass = 0;
	if (SubIdx < FrameN - 1)
	{
		NSub = SubIdx + 1;
		NFrac = SubFrac;
	}
	else
	{
		// On to the next frame's first picture. With the fill the next frame
		// may have another count (decided here, when its first step is
		// planned, and kept for it): its pictures are spread so that the
		// middle of them is where every frame's is - half a picture in from
		// each end of the open shutter, as far as the count allows - so a
		// change of count does not move the frame in time. With the same
		// count this is the step it always was.
		NSub = 0;
		NFrames = Frames + 1;
		if (PendingN <= 0)
		{
			PendingN = NewCount();
			if (bDetailedLog)
				Log("MMCORE: frame" @ NFrames @ "gets" @ PendingN @ "pictures (" $ Speed @ "pixels a frame)");
		}
		NFrac = 1.0 - (FrameN - 0.5) * SubFrac + 0.5 * SubOf(PendingN);
	}
}

// THE NEXT FRAME. Planned at the end of each update, for the picture after
// the one this frame draws (see the order of a take's frame, above Tick).
// A held frame (another pass of the same moment): the world all but stands.
// A step: its world time is owed to the world, which is given what it is
// owed at the start of the next frame - the step, and what earlier frames
// were short or over - through the level's speed; its demo time is added to
// StepT before the next frame begins (AfterLevel), and the demo is read to
// it in the next update.
function PlanNext(float Spd)
{
	local int NPass, NSub, NFrames;
	local float NFrac, Interval, Want;

	Interval = Spd / FMax(CaptureFrameRate, 1.0);
	WorldStep = DemoDil * Interval;
	if (!bCommitted)
	{
		NextPicture(NPass, NSub, NFrames, NFrac);
		if (NPass > 0)
		{
			HoldFrame();
			return;
		}
		bCommitted = true;
		CommitWorld = WorldStep * NFrac;
		WorldErr += CommitWorld;
		// A float holds the demo where it is: the world steps alone.
		CommitAdd = 0.0;
		if (!bEndHeld && !WorldFloating())
			CommitAdd = Interval * NFrac;
		PubAdd = CommitAdd;
		PubInterval = Interval * NFrac;
		// The take's sound up to this picture, before its step starts
		// anything new: a sound the step starts begins exactly at the first
		// picture that shows what made it.
		bPubSound = true;
		PubFrames = NFrames;
		if (NFrames != Frames)
			PubSub = FrameOff + 0.5 * (SubOf(PendingN) - SubFrac);   // the next frame's first picture
		else
			PubSub = FrameOff + NSub * SubFrac;
		// The renderer's texture clock at the take's playback speed (slow
		// motion slows the textures too, as it does the world), the step's
		// share of a frame: a picture's, with motion blur.
		if (bScaleTextures)
			CommitTex = Spd * NFrac;
		else
			CommitTex = 1.0;
		if (bTexAhead)
			SendTexRate(0.0);
		else
			SendTexRate(CommitTex, NFrac);
		bTexAhead = false;
	}
	else
	{
		// A step already under way (not read when a hold came between):
		// only what the world is still owed of it.
		PubAdd = 0.0;
		PubInterval = 0.0;
		bPubSound = false;
		SendTexRate(0.0);
	}
	Want = CommitWorld;
	// INTEGRAL CORRECTION. The world's animation phase is integrated, so any
	// per-frame error is permanent unless it is paid back: what a frame was
	// short or over stays in WorldErr and the next step is aimed at the step
	// plus that. Cumulative world time then tracks cumulative demo time
	// within a fraction of a frame, and never drifts.
	// The error is measured against the TRUE step, never against the
	// corrected target: comparing to the corrected target let a deficit
	// become permanent (the world 10-30% slow), and integrates the slow
	// growth of capture time on top of it.
	// All of it is paid back on the next frame: held to a few steps, a frame
	// that took far longer than the one before - a slow write, a hitch -
	// would leave the world steps ahead or behind for good, and two takes of
	// the same demo would move their animations differently.
	// The lower limit is low: in deep slow motion at a high capture rate the
	// step wanted is smaller than a thousandth of the frame's real time - 240
	// fps at a twentieth of the speed, with frames of 0.45 s. The engine takes
	// steps of 0.0003 s as they come.
	// No upper limit but a sane one: a frame that has to make up for a long
	// one before it may need the world to run many times its pace.
	// And no step below 0.0002 s, four times the engine's floor: a frame that
	// went too far is paid back down to that, and what is left on the next.
	// The raw delta of the next frame is taken to be this one's (what a
	// capture costs; with the take clock, exactly one capture frame).
	TickDil = FClamp(WorldErr / RawLast, FMin(0.0002, 0.5 * Want) / RawLast, 1000.0);
	StepPrev = Want;
	// One writer, one value: the recording step is set here and stays.
	// HUD timers that divide by Level.TimeDilation read wrong during a take;
	// that is cosmetic. Never restore the dilation for the HUD and rely on a
	// callback to put the step back: if the HUD stops drawing (the ESC menu),
	// the world runs at the wrong speed.
	Level.TimeDilation = TickDil;
	if (!bFrozen)
		Level.Pauser = "";
	// without the take clock: textures animate on real frame time, their
	// rates kept in step
	if (bScaleTextures && TexCount > 0 && !bClock)
		TexApply(WorldStep / RawLast);
	bPublish = true;
}

// A frame in which the world all but stands: the engine's least step (what
// it moves is owed back with the next step), the texture clock still, and no
// step for BersCam to go by.
function HoldFrame()
{
	TickDil = 0.0001;
	StepPrev = 0.0;
	Level.TimeDilation = TickDil;
	PubAdd = 0.0;
	PubInterval = 0.0;
	bPubSound = false;
	bPublish = true;
	SendTexRate(0.0);
}

// The step planned for the frame just updated, taken back when the take is
// held instead (the menu, a paused level): StepT back to the picture not
// saved yet, and the step's world time no longer owed - the world may have
// had it, and what it had is paid back by the step planned again. Its
// texture step was taken as the frame began: the next is left out.
function Rollback()
{
	if (!bCommitted)
		return;
	bCommitted = false;
	WorldErr -= CommitWorld;
	bTexAhead = bClock && CommitTex > 0.0;
	if (bPublish)
		bPublish = false;
	else if (CommitAdd > 0.0)
	{
		StepT = RollT;
		StepLost = RollLost;
	}
	StepInterval = 0.0;
}

// What the world was given in the update just made, off what it is owed.
function Charge(float Adv)
{
	if (bSkipErrOnce)
		bSkipErrOnce = false;
	else
		WorldErr -= Adv;
}

// THE PUBLISH, once the level's update is over and before the frame is
// drawn: BM_Watch calls this from the entry level, which the game updates
// after the level being played. Everything that updates in the next frame -
// the camera first - then finds StepT at the moment that frame shows. (Not at
// the end of this actor's update: the recorder smoothers have theirs after
// it, and go by the moment of the demo read just made.)
function AfterLevel()
{
	local float StepAdd, StepSum;

	if (!bPublish)
		return;
	bPublish = false;
	if (!bRecording)
		return;
	if (PubAdd > 0.0)
	{
		// StepT += PubAdd, with the rounding carried to the next step.
		// StepT is a float: half an hour into a demo it can only
		// hold steps of about a ten-thousandth of a second, and a plain add
		// rounds every step the same way: at 60 fps there, a take at normal
		// speed would run its demo up to 0.4% off its
		// world, one at a fortieth of the speed 12% slow, and at a hundredth
		// and 240 fps the demo would not move at all. What each add loses is
		// kept and given back with the next, so the steps come out a shade
		// uneven but add up to the right time.
		RollT = StepT;
		RollLost = StepLost;
		StepAdd = PubAdd - StepLost;
		StepSum = StepT + StepAdd;
		StepLost = (StepSum - StepT) - StepAdd;
		StepT = StepSum;
	}
	StepInterval = PubInterval;
	if (bPubSound && bSound)
	{
		LostSounds();
		SoundTo(PubFrames, PubSub);
	}
	// (what came after this actor's update must not have changed it)
	Level.TimeDilation = TickDil;
}

// The renderer's texture clock (MOVIETEXRATE: texture seconds per take-clock
// second), from the next frame on. Sent when it changes.
function SendTexRate(float R, optional float Film)
{
	if (!bClock || (Abs(R - TexRateSent) <= 0.0001 && Abs(Film - FilmRateSent) <= 0.0001))
		return;
	Spec.ConsoleCommand("MOVIETEXRATE" @ R @ "FILM=" $ Film);
	TexRateSent = R;
	FilmRateSent = Film;
}

// The spectator's camera placed for the demo just read, as udemo's own
// update does it in playback (Follow my cam). udemo eases the view of a
// player watched in first person between his demo updates, and only in the
// first calculation of the view after the level clock moves; the weapon it
// draws later in the frame is aimed by the next one, which has nothing to
// ease and takes his own view. In playback its update makes that first
// calculation, so the camera and the weapon both take his view. In a take
// the read moves the level clock after that update, so the camera was eased
// and the weapon was not: it swung about on the screen, the more with View
// Bob, at the beat of the take's frames against the demo's.
function FollowCam(DemoPlaybackSpec D)
{
	local Actor Cam;
	local vector CamLoc;
	local rotator CamRot;

	D.PlayerCalcView(Cam, CamLoc, CamRot);
	if (Cam != D)
	{
		D.SetLocation(CamLoc);
		D.SetRotation(CamRot);
		D.ViewRotation = CamRot;
	}
}

// What follows a pawn about (PHYS_Trailer: a shield's glow, a power-up's
// shell) put back on it. Moved with the level's update before the demo read,
// it would be left where its pawn was until the next frame. (Only what does
// not collide: moving that is the engine's business.)
function FollowOwners()
{
	local Actor A;

	foreach AllActors(class'Actor', A)
		if (A.Physics == PHYS_Trailer && A.Owner != None && !A.bDeleteMe && !A.bCollideActors)
		{
			if (A.bTrailerPrePivot)
				A.SetLocation(A.Owner.Location + A.PrePivot);
			else
				A.SetLocation(A.Owner.Location);
			if (A.bTrailerSameRotation)
				A.SetRotation(A.Owner.Rotation);
		}
}

// For the detailed log: actors that have not had their update yet in this
// frame. This actor's comes after everyone's but those that wait for it
// (MM_Anchor): any other named here updates after the demo read.
function string LateCount()
{
	local Actor A;
	local int N;
	local string S;

	if (TickNo > 3 && TickNo % 300 != 0)
		return "";
	foreach AllActors(class'Actor', A)
		if (!A.bStatic && !A.bDeleteMe && A != self && A.bTicked != bTicked)
		{
			N++;
			if (N <= 8)
				S = S $ "," $ A.Class.Name;
		}
	return " notYet=" $ N $ S;
}

// The end conditions (see EndWhen), once a tick.
function EndCheck(bool bDemoEnd)
{
	local bool bMet;
	local int StopAt;

	if (bDemoEnd && SoundAtFrame < 0)
	{
		SoundAtFrame = Frames + SoundLeft();
		// (nothing holds the demo at its end: one more read would close it)
		if (!bFloatNow)
			bEndHeld = true;
	}
	if (EndAtFrame < 0)
	{
		switch (default.EndWhen)
		{
			case 0: bMet = bDemoEnd; break;
			case 1: bMet = PathEnded(); break;
			case 2: bMet = Frames >= int(FMax(default.EndLength, 0.0) * CaptureFrameRate + 0.5); break;
		}
		if (!bMet && !bEndHeld)
			return;
		EndAtFrame = Frames;
		if (bMet && default.EndWhen <= 1)
			EndAtFrame += int(FClamp(default.EndHold, 0.0, 3600.0) * CaptureFrameRate + 0.5);
		if (EndAtFrame > Frames)
			Say("Recording:" @ EndName() @ "- holding" @ class'BM_Kit'.static.Fmt(default.EndHold) @ "s more");
		else if (SoundAtFrame > Frames && !(bMet && default.EndWhen == 2))
			Say("Recording:" @ EndName() @ "- going on until its last sounds are out (" $ class'BM_Kit'.static.Fmt((SoundAtFrame - Frames) / CaptureFrameRate) @ "s)");
	}
	// (a length asked for is kept to the frame)
	StopAt = EndAtFrame;
	if (default.EndWhen != 2 || bEndHeld)
		StopAt = Max(StopAt, SoundAtFrame);
	if (default.EndWhen == 2)
		StopAt = Min(StopAt, int(FMax(default.EndLength, 0.0) * CaptureFrameRate + 0.5));
	// at a whole frame: every pass and every picture of the last one taken
	if (Frames >= StopAt && !bHoldNext && SubIdx == 0)
	{
		Say("Recording: stopped -" @ EndName());
		StopRec();
	}
}

// How many frames of film until the sounds playing now are out, and a little
// after them: none when the take has no sound, or a long one (over 10 s)
// plays.
function int SoundLeft()
{
	local PlayerPawn P;
	local float T;

	P = SoundPlayer();
	if (!bSound || P == None)
		return 0;
	T = float(P.ConsoleCommand("MOVIEAUDIO LEFT MAX=10"));
	if (T <= 0)
		return 0;
	return int((FMin(T, 10.0) + 0.4) * CaptureFrameRate) + 1;
}

function string EndName()
{
	if (bEndHeld)
		return "end of demo";
	switch (default.EndWhen)
	{
		case 0: return "end of demo";
		case 1: return "the camera path ended";
		case 2: return "take length reached";
	}
	return "";
}

// Whether BersCam's camera path has ended during the take: it was seen
// playing, and now is not, or it went back to its start (a looping path).
// Its core is found by its class name and read by property name, so this
// works with any BersCam that has them and does nothing without one.
function bool PathEnded()
{
	local Actor A;
	local bool bPlay;
	local float T;

	if (CamCore == None || CamCore.bDeleteMe)
	{
		CamCore = None;
		foreach AllActors(class'Actor', A)
			if (A.IsA('BersCamCore') && !A.bDeleteMe)
			{
				CamCore = A;
				break;
			}
		if (CamCore == None)
			return false;
	}
	bPlay = CamCore.GetPropertyText("bPlaying") ~= "True";
	T = float(CamCore.GetPropertyText("PathT"));
	if (bPlay && !bCamArmed)
	{
		bCamArmed = true;
		CamLastT = T;
		return false;
	}
	if (!bCamArmed)
		return false;
	if (!bPlay || T < CamLastT - 0.5)
		return true;
	CamLastT = T;
	return false;
}

// Watch one looping mesh animation - the CTF flag if the map has one, else
// the first animating actor found - and report how far its AnimFrame moved
// this tick. At 60 fps a flag animation should move a small, EVEN amount per
// tick; a big or wildly uneven step is the animation running on the wrong
// clock, on paper.
function string ProbeLine()
{
	local Actor A;
	local float Step;
	local string S;

	if (Probe == None || Probe.bDeleteMe)
	{
		Probe = None;
		foreach AllActors(class'Actor', A)
			if (A.IsA('CTFFlag') && A.AnimRate != 0.0)
			{
				Probe = A;
				break;
			}
		if (Probe == None)
			foreach AllActors(class'Actor', A)
				if (A.AnimRate != 0.0 && A.bAnimLoop && Pawn(A) == None)
				{
					Probe = A;
					break;
				}
		if (Probe != None)
			ProbeFrameLast = Probe.AnimFrame;
	}
	if (Probe == None)
		return " probe=none";
	Step = Probe.AnimFrame - ProbeFrameLast;
	if (Step < -0.5)
		Step += 1.0;   // looped past 1.0
	S = " probe=" $ Probe.Class.Name $ " seq=" $ Probe.AnimSequence
		$ " rate=" $ Left(string(Probe.AnimRate), 5)
		$ " frame=" $ Left(string(Probe.AnimFrame), 6)
		$ " step=" $ Left(string(Step), 7);
	ProbeFrameLast = Probe.AnimFrame;
	return S;
}

// Find every loaded rate-limited animated texture and remember its baseline.
function TexScan()
{
	local string Out, Rest, Name;
	local int P, Sp, Seen, Shown;
	local Texture T;

	TexCount = 0;
	if (Spec == None)
		return;
	// "obj list class=Texture" lists EVERY loaded texture in the client -
	// stock, mod, and the current map's own - which is exactly the set
	// that can be animating on screen. The returned string has no line
	// breaks: entries are "<Class> <Pkg.Name> <bytes> <bytes> <flags8>"
	// glued end to end, so the flags fuse onto the next class name
	// ("600F0004Texture "). Every texture class name ends in "Texture", so
	// the token after each "Texture " is an object name. Robust to the glue.
	Out = Spec.ConsoleCommand("obj list class=Texture");
	if (Len(Out) < 10)
	{
		Say("Recording: texture scan: 'obj list' returned nothing on this build");
		return;
	}
	while (Len(Out) > 0 && TexCount < 600)
	{
		P = InStr(Out, "Texture ");
		if (P < 0)
			break;
		Rest = Mid(Out, P + 8);
		Sp = InStr(Rest, " ");
		if (Sp < 0)
		{
			Name = Rest;
			Out = "";
		}
		else
		{
			Name = Left(Rest, Sp);
			Out = Mid(Rest, Sp + 1);
		}
		if (InStr(Name, ".") < 0)
			continue;                       // the header's "Object" token etc.
		Seen++;
		T = Texture(DynamicLoadObject(Name, class'Texture', true));
		if (T == None)
			continue;
		if (T.MaxFrameRate <= 0.0)
			continue;                       // constant-time: one step per frame, already right
		if (T.AnimNext == None && !T.IsA('FractalTexture'))
			continue;                       // not animated
		TexList[TexCount] = T;
		TexMin[TexCount]  = T.MinFrameRate;
		TexMax[TexCount]  = T.MaxFrameRate;
		TexCount++;
		if (Shown < 12)
		{
			Log("MMCORE: will scale " $ Name $ " min=" $ T.MinFrameRate $ " max=" $ T.MaxFrameRate $ " animNext=" $ (T.AnimNext != None));
			Shown++;
		}
	}
	Log("MMCORE: texture scan: " $ Seen $ " loaded, " $ TexCount $ " rate-limited animated (first " $ Min(Shown, 12) $ " listed above)");
}

function string TrimWS(string S)
{
	while (Len(S) > 0 && (Left(S, 1) == " " || Left(S, 1) == Chr(13) || Left(S, 1) == Chr(9)))
		S = Mid(S, 1);
	while (Len(S) > 0 && (Right(S, 1) == " " || Right(S, 1) == Chr(13) || Right(S, 1) == Chr(9)))
		S = Left(S, Len(S) - 1);
	return S;
}

function TexApply(float K)
{
	local int i;

	K = FClamp(K, 0.00001, 1.0);
	if (Abs(K - TexK) < 0.02 * K)
		return;            // unchanged within 2%: leave the accumulators alone
	TexK = K;
	for (i = 0; i < TexCount; i++)
	{
		if (TexList[i] == None)
			continue;
		// never write 0: that flips the texture into the constant-time
		// branch, which runs once per frame - the opposite of slowing it.
		// (The floor is low: in deep slow motion at a high capture rate a
		// texture wants less than 0.01.)
		TexList[i].MinFrameRate = FMax(TexMin[i] * K, 0.0001);
		TexList[i].MaxFrameRate = FMax(TexMax[i] * K, 0.0001);
	}
}

function TexRestore()
{
	local int i;

	for (i = 0; i < TexCount; i++)
	{
		if (TexList[i] == None)
			continue;
		TexList[i].MinFrameRate = TexMin[i];
		TexList[i].MaxFrameRate = TexMax[i];
	}
	TexK = 0.0;
	TexCount = 0;
}

// To the console and the log - not the game's messages on the HUD: what
// the player sees of a take is the renderer's note (Note).
function Say(string S)
{
	if (Spec != None && Spec.Player != None && Spec.Player.Console != None)
		Spec.Player.Console.AddString(S);
	Log(S);
	LastSaid = S;
}

// A note at the top of the window, drawn by the renderer and never recorded:
// "[REC|STOP] [KEEP] [FOR=<s>] | <title> | <line> ..." (see its MOVIENOTE).
// Nothing with another renderer.
function Note(string S)
{
	if (Spec != None)
		Spec.ConsoleCommand("MOVIENOTE" @ S);
}

// Why a take cannot be made, in a note as well.
function NotStarted(string Why)
{
	Say("Recording:" @ Why);
	Note("FOR=5 | Recording not started | " $ Why);
}

// Why a tab (Who) is locked: our renderer or MMOpenAL is not the driver
// in use (bGL, bAL: each is). "" with both. bButtons: the box shows Change
// Video Renderer / Change Audio Driver (the game can restart itself).
static function string WhyLocked(PlayerPawn P, string Who, bool bGL, bool bAL, bool bButtons)
{
	local string S, R;

	if (P == None || (bGL && bAL))
		return "";
	R = "the MMOpenGL renderer";
	if (bButtons)
	{
		if (!bGL && !bAL)
			S = Who @ "needs" @ R @ "and the MMOpenAL audio driver. Press Change Video Renderer, then Change Audio Driver: each restarts the game and asks which to use. Tick Show all devices to see the renderer in the list.";
		else if (!bGL)
			S = Who @ "needs" @ R $ ". Press Change Video Renderer: the game restarts and asks which renderer to use. Tick Show all devices to see it in the list.";
		else
			S = Who @ "needs the MMOpenAL audio driver. Press Change Audio Driver: the game restarts and asks which audio driver to use.";
	}
	else if (!bGL && !bAL)
		S = Who @ "needs" @ R @ "and the MMOpenAL audio driver. Pick them in Preferences: Video, Renderer; and Audio, Audio Device. Then start the game again.";
	else if (!bGL)
		S = Who @ "needs" @ R $ ": pick it in Preferences, Video, Renderer, then start the game again.";
	else
		S = Who @ "needs the MMOpenAL audio driver: pick it in Preferences, Audio, Audio Device, then start the game again.";
	return S @ "Already picked and still not in use? Then it could not load: put its files from the package back in System.";
}

// Whether the game's audio device is MMOpenAL.
static function bool HasAudio(PlayerPawn P)
{
	return P != None && InStr(P.ConsoleCommand("MOVIEAUDIO"), "MMOpenAL:") == 0;
}

defaultproperties
{
	MusicTiming=1
	bHudLock=True
	CaptureFrameRate=60.000000
	bUseShot=True
	bDetailedLog=False
	bUseMovieClock=True
	RecordSound=1
	bUseMovieCapture=True
	CaptureFormat=255
	bMotionBlur=False
	BlurSamples=10
	EndLength=10.000000
	BlurShutter=200.000000
	BlurCurve=1
	BlurFrameBlending=2
	BlurGamma=6.000000
	bUnpauseOnRecord=True
	bHideSeekMessages=True
	bSkipButtons=True
	bToolButtons=True
	bToolAside=True
	bFixGameClock=True
	bSilenceNPLoader=True
	bHoldPoses=True
	bKeepPauseOnMenu=True
	bWorldFloat=True
	bBlurFill=True
	FillSpan=12.000000
	CapturePattern="L__Y-M-D__H-O"
	CaptureQuality=70
	CapturePath="..\\MovieMakerRecordings"
	TakeSpeed=1
	bAlwaysTick=True
	bHidden=True
	RemoteRole=ROLE_None
}
