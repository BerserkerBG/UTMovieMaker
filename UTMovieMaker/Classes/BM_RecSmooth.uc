//=============================================================================
// BM_RecSmooth - smooths the demo recorder's movement and rotation in playback,
// and can capture what the demo delivers about the recorder, frame by frame.
//
// Why only the recorder looks stepped: every other player is simulated between
// its updates - the engine moves it on its own velocity each frame. The
// recorder is not; it stands still between the demo's frames, so each rendered
// frame shows it wherever the last demo frame put it. Those frames land
// unevenly on the rendered ones, and every position in them is rounded to a
// whole unit on each axis, which draws a shallow diagonal walk as a staircase.
//
// What this does instead: it keeps the recorder's recent snapshots together
// with the demo time each one was taken at, and every frame shows him at one
// moment a set number of the demo's frames behind the newest one (Frames
// behind, RecLowFrames, 1 to 4), on a clock that advances by each frame's own
// time step, so the recorder moves at an even pace whatever the frame rate.
// It does not wait for the snapshots after that moment, so it takes the shape
// of his movement from the velocity the demo stores for every frame: each
// frame moved him by its own velocity, so a velocity sits at the middle of
// its frame and runs straight to the next one, and the path it traces is
// exact but for where it sits. Where it sits comes from the snapshots - the
// mean of how far each one is off the path over the last tenth of a second,
// a straight line through them over the last twentieth for the height - so
// the rounding averages out. The pose depends on that demo moment and the
// snapshots before it, so the same moment gives the same pose, to a small
// fraction of a unit: a camera path run twice sees the same recorder. See
// LowLoc and LowRot.
//
// Z is worked out apart from X and Y, in pieces that end where the recorder
// steps up or down or leaves or touches the ground (udemo's own test: Base is
// None in the air). Across such a boundary the height is joined in a straight
// line between the pieces, so a landing never dips below the floor and a
// stair never becomes a ramp. A teleport or respawn cuts every channel.
//
// On a lift or any other mover he is carried on to where the mover is drawn
// now: shown a moment in the past on a lift that is shown as it is now, he
// would sink into it going up and float above it coming down.
//
// While a frame-locked capture steps the demo (the core's bRecorderStepping),
// the clock is the capture's own: the demo time it has read the demo to, which
// moves on by one exact step with every captured frame (see StepNow). BersCam's
// camera goes by the same clock (the core's RecorderTime). And the pose is
// written after the capture has read the frame's part of the demo, or the
// demo's own values would be drawn (see OrderLate).
//
// Rotation - the view's yaw and pitch, which first person shows, and the
// body's, which the model shows - is a weighted curve through the demo's own
// over the last few hundredths of a second (the demo's own, straight between
// two, where there are too few for a curve), shown at the movement's demo
// moment: the view is a pose he really had, so aim he holds on one spot while
// he moves stays on it. Movement on its own shows the demo's aim, not
// fitted, at the movement's moment (see Place).
// Roll - the tilt a weapon's kick or a hit gives the view - is left as the
// demo has it, or held level with Remove view roll.
//
// Smooth steps works out the first-person camera height - body and eye height
// together - as one, in pieces that end only at a take-off, a landing or a
// cut. The game lowers the eye as a step raises the body and brings it back
// over a moment, and one frame after a step down it clamps the eye to the
// collision height: in a demo recorded at a high frame rate that clamp drops
// the view several units in a few milliseconds. Fitted as one, the camera
// height rises and falls smoothly across steps, within a few units of the
// demo's own; the eye height shown is that height less the body's. Around a
// step, a take-off or a landing, the height and the camera height are joined
// as above, and on a mover it all works relative to the mover.
//
// Steady eye height leaves out what the demo's eye height does besides
// crouching and swimming: the dip a shot's kick gives it, and the lower eye
// height the game gives him in the air - a dodge's bump, the dip on landing.
// The eye height shown moves towards standing height - the demo's own while
// he crouches, seven tenths of standing height in water - at the game's own
// pace, and gives a step back the way the game does (see SteadyEye). With
// Smooth steps, after a landing the camera stays where he settles, not where
// the landing sank him into the floor (see LandCheck). It is worked out from
// the snapshots in demo time, so slomo slows it with the rest.
//
// A UTPure-style player - IG+ among them - records its own copy of the view,
// yaw, pitch and eye height, into the demo, and draws first person from that
// copy at the last moment, after this has run. Its copy of the eye height is
// a frame behind the position. For such a player the eye height is read from
// udemo's copy of the demo's own value, and after every frame its flag for a
// new copy is lowered, so it draws from the view this writes. The demo raises
// the flag again with the next copy. A player without that flag is left alone.
//
// Nothing the demo delivers is changed: the pose written here stays on the
// recorder only until the next demo frame overwrites it. A value equal to what
// was written last frame is our own, not a new snapshot - that is how the
// demo's values are told apart from ours. While movement is smoothed, udemo's
// own recorder smoothing is switched off for the session and put back after.
//
// The recorder has an update of its own every frame, and it moves the eye
// height: the game's smoothing of a step, which udemo keeps from changing
// anything by setting its target, BaseEyeHeight, to the eye height at the
// start of the frame. This has to work after that update. Before it, the
// smoothed eye height would be pulled back towards the demo's own, and read
// back the next frame as a new snapshot - the camera height would shake.
// The work is done from BM_RecLate, which the recorder owns: an actor whose
// owner has not updated yet waits for it. And each write leaves that update
// nothing to change - BaseEyeHeight is set to the eye height written, and
// IG+'s own eye height model is emptied (see CalmOwnEye) - so, but for the
// game's swimming model, the eye height shown holds whatever the order.
//
// In UTMovieMaker: this is BersCam's recorder smoothing (its
// BC_RecSmooth and BC_RecLate), moved in here whole, so a demo's recorder is
// smoothed without BersCam. "The frame-locked capture" above is the
// Movie Maker tab's take (MM_Core): while it steps the demo the
// smoothing goes by its clock and works after it, as in BersCam (StepActor,
// Stepping). What is said about "the core" and BersCam's camera is BersCam's
// and does not apply here. BM_Core makes one of these in every
// level where udemo plays a demo. The Movie Maker tab has its box and its
// Frames behind; the other parts are lines in UTMovieMaker.ini,
// [UTMovieMaker.BM_RecSmooth]. Its defaults are BersCam's.
//
// Only one smoothing may work on the recorder: each one tells its own writes
// from the demo's by what it wrote last, and the other's writes would be read
// as the demo's. So while BersCam runs here with its own recorder smoothing
// on, this one stands aside - leaves the recorder as the demo has it - and
// BersCam's settings decide how he is smoothed (see OtherSmoothing). Without
// BersCam, or with its smoothing off, this one does it.
//=============================================================================
class BM_RecSmooth extends Actor
	config(UTMovieMaker);

// ---- settings (BersCam.ini, [BersCam.BM_RecSmooth]) ------------------------
// Settings tab: "Smooth demo recorder" switches all of it; the Advanced
// window has the parts.
var config bool  bSmoothRecorder;
var config bool  bRecMovement;     // Movement
var config bool  bRecRotation;     // Rotation
var config bool  bRecSteps;        // Smooth steps (see LowLoc)
var config bool  bRecSteadyEye;    // Steady eye height (see SteadyEye)
var config bool  bRecNoRoll;       // Remove view roll
var config float RecLowFrames;     // Frames behind: how far behind he is shown, in demo frames, 1 to 4 (see LowLoc)

var DemoPlaybackSpec Spec;         // udemo's playback spectator
var PlayerPawn       Rec;          // the recorder (udemo's PlayerLinked)
var BM_RecLate       Late;         // does the work every frame, after the recorder (see Tick)
var MM_Core          Take;         // the Movie Maker tab's take actor, while there is one (see StepActor)
var Actor            Other;        // BersCam's smoothing, when it is in the level (see OtherSmoothing)
var bool             bOtherOn;     // ... and has the recorder
var PlayerPawn       LateFor;      // the recorder Late was spawned for
var int              LateIdle;     // frames since Late last did the work
var bool             bVRPawn;      // the recorder draws first person from its own view copy (see ReadFrameValues)
var bool             bOwnEye;      // it keeps IG+'s eye height model (see CalmOwnEye)
var bool             bCopySeen;    // the recorder has had a view copy in this demo (see FindRecorder)

// ---- snapshots ------------------------------------------------------------
// Rings of 256, newest at the head. Times are demo seconds since T0. A new
// entry is taken when the demo changes a value, and a repeat of the last one
// when it has held still for a while (see TakeSamples), so a stop looks like one.
var float PT[256], PX[256], PY[256], PZ[256];
var float PE[256];       // eye height, taken with the position so both join the same way
var float PES[256];      // the eye height Steady eye height gives the snapshot (see SteadyEye)
var int   PSeg[256];     // X/Y piece: changes at a teleport
var int   PSegZ[256];    // Z piece: also changes at a step, a take-off, a landing
var int   PSegC[256];    // camera height piece: a teleport, a take-off, a landing - not a step
var byte  PAir[256];     // 1: the snapshot's camera height piece is in the air
var Mover PMov[256];     // the mover he stood on, if any (see MoverCarry)
var float PMX[256], PMY[256], PMZ[256];   // where that mover was then
var float PLX[256], PLY[256], PLZ[256];   // first snapshot off a mover: where it was then
var int   PHead, PCount;
// Rotation, unwrapped so a turn past 360 degrees stays continuous: view yaw and
// pitch, body yaw and pitch.
var float RT[256], RVY[256], RVP[256], RBY[256], RBP[256];
var int   RSeg[256];
var int   RHead, RCount;
// Low delay's own, per position snapshot (see LowLoc): the demo's velocity,
// per second of the demo (the game speed applied); the middle of its frame,
// halfway from the snapshot before; and per channel - 1 X and Y, 2 Z, 4 the
// camera height - the velocity path at that middle and the piece: a new one
// starts where the Z or camera height piece does, at a teleport, and where
// the mover under him changes. LowNew holds the channels this snapshot starts.
var float PVX[256], PVY[256], PVZ[256];
var float PMid[256];
var float PDX[256], PDY[256], PDZ[256], PDC[256];
var int   LowXY[256], LowZ[256], LowC[256];
var byte  LowNew[256];
var int   LowXYN, LowZN, LowCN;     // the newest piece of each channel

// ---- what the demo last delivered (the recorder may be showing ours) -----
var bool    bHaveRawLoc, bRawAir, bHaveRawRot, bHaveRawEye;
var vector  RawLoc;
var int     RawVP, RawVY, RawBP, RawBY;
var float   UVY, UVP, UBY, UBP;          // running unwrapped rotation
var float   RawEye;
var vector  RawVel;                      // the demo's velocity at the last read, per second of the demo
var bool    bHaveRawVel;
var float   VelScale;                    // game seconds per demo second, from ordinary playback (see GameSpeed)
var bool    bHaveVelScale;
var float   FGameSpd;                    // the one TakeSamples used this frame
var Mover   RawMover;                    // under him at the newest demo frame
// The mover under him at the end of last frame, and where it was. A mover
// carries what stands on it before this runs, so this frame's carry is taken
// back off what is read: what is left is the demo's own value.
var Mover   TrackMover;
var vector  TrackLoc;
var float   LastPT, LastRT;              // time of the newest entry per ring
var float   ZMovedT;                     // when his height last changed
var int     Seg, SegZ, SegC, RSegN;

// ---- what we wrote last frame --------------------------------------------
var bool    bWroteLoc, bWroteRot, bWroteEye;
var vector  WLoc;
var int     WVP, WVY, WBP, WBY;
var float   WEye;

// ---- the clock ------------------------------------------------------------
// ClockAcc adds up each frame's demo advance, which is known exactly: the
// frame's time step times the demo speed over the time dilation. The demo's
// own clock is ClockAcc plus a fixed offset. Every frame bounds that offset
// from below - the newest demo frame read cannot be later than the demo
// clock - and the highest bound of the last quarter to half second is the
// estimate, so it follows a drift in either direction.
var bool    bPrimed;
var float   T0, ClockAcc, Off, OffEst;
var float   ClockComp;       // what rounding took from ClockAcc, given back next frame
var float   CurMax, PrevMax, BucketAcc;
var int     LastFrame;
var float   LastSpt;
var float   TauP, TauR;      // the demo moments shown now: position, rotation
var bool    bHaveTau;
// A guard against something else driving the demo in a way the frame's time
// step does not show: over three-second stretches the demo's own advance is
// compared with the clock's, and a difference of more than 3% in two stretches
// running scales the clock, until one comes within 1.5%. Ordinary playback
// stays inside that margin and is never scaled.
var float   RateSumA, RateSumS, RateFix, RatePend, RateLast, RateSpeed;
var byte    RateMode;
// The level clamps an actor's time step to 0.0005..0.4 s, but not the level's
// own clock. Where the step was clamped - deep slomo at a high frame rate, or
// a long hitch - the level clock's step is used instead, averaged over a few
// frames at the low end, where it is small enough for the float to show.
var float   LastLT, SmDLT, SmDil;
var bool    bHaveLT;

// ---- delays -----------------------------------------------------------------
// The demo's frame interval, measured, decides the delays once per level, so
// the recorder keeps one timing for the whole demo.
var float   IRecBuf[32];
var int     IRecN;
var float   IRec;
var bool    bDelaySet;
// The delays in use. They move to a new value at a tenth of the demo's pace, so
// a change - from the first guess to the measured delay, or from none after a
// seek (ResetHistory) - is a brief change of pace, not a jump.
var float   DCurP, DCurR;   // none until the demo has played a little (ResetHistory)
var float   LastStepNow;     // the capture's demo time last frame (Place)
var float   FAdv;            // this frame's demo advance

var bool    bNativeOff;      // udemo's recorder smoothing is off because of us

// ---- capture ------------------------------------------------------------------
var bool    bCapture;
var int     CapFrame;
var vector  FLoc, FVel;      // this frame's recorder values before anything is written
var vector  FTickCarry;      // how far a mover carried him this frame (taken off FLoc)
var rotator FView, FBody;
var float   FEye;
var float   FBaseEye;        // BaseEyeHeight: udemo's copy of the eye height at the start of the frame (none while its driver is paused, unless a frame-locked capture makes it)
var int     FVR;             // the recorder's own view copy: 0 it keeps none, 1 no new one this frame, 2 a new one
var bool    bFPrime;         // this frame starts the timeline over
var bool    bFLocFresh, bFRotFresh, bFEyeFresh, bFNew;
var string  FNote;           // what happened this frame, for the capture line
var float   FDelta;          // this frame's time step
var float   StarveAdv;       // demo time read while held at the newest snapshot
var float   FStep;           // demo time read this frame
var vector  FCarry;          // this frame's carry by a mover
var bool    bFStepping;      // a frame-locked capture is stepping the demo
var bool    bWasStepping;    // and was, the last time he was placed (see Place)
var bool    bFSteps;         // Smooth steps is in use this frame
var bool    bFSteady;        // Steady eye height is in use this frame
var bool    bFLow;           // Low delay is in use this frame
var float   FNow;            // the demo moment the clock is at this frame (see Place)
var float   FTarget;         // the eye height Steady eye height moves towards (see SteadyTarget)
var bool    bFTargetDemo;    // FTarget is the demo's own eye height: he crouches
// the landing near the moment shown, this frame (see LandCheck)
var bool    bFLand;
var int     LandG, LandSegC;
var float   LandR, LandEnd, LandW;

// =============================================================================
// Every frame
// =============================================================================

// The work itself is done from BM_RecLate, which must update after the
// recorder does. The recorder owns it, and an actor whose owner has not
// updated yet waits until it has - wherever the two are in the level's list.
// A backward seek rebuilds the recorder, so a new one is spawned for each
// recorder this follows, before the old one goes. Should it go three frames
// without an update, the next is owned by nothing, stays so, and updates
// where it is in the list. Only if none can be spawned is the work done from
// here. While a frame-locked capture runs it must also come after the
// capture's own update, and is owned by that where that comes later: see
// OrderLate.
event Tick(float Delta)
{
	local PlayerPawn P;
	local BM_RecLate Old;

	P = LinkedRecorder();
	// an owner that is gone no longer updates, and would hold it back on
	// every other frame
	if (Late != None && !Late.bDeleteMe && Late.Owner != None && Late.Owner.bDeleteMe)
		Late.SetOwner(None);
	if (Late == None || Late.bDeleteMe || (P != None && P != LateFor) || LateIdle > 2)
	{
		Old = Late;
		if (LateIdle > 2 && P == LateFor)
			Late = Spawn(class'BM_RecLate');
		else
			Late = Spawn(class'BM_RecLate', P);
		if (Late != None)
		{
			Late.Smooth = self;
			Late.bLoose = (LateIdle > 2 && P == LateFor);
			LateFor = P;
		}
		if (Old != None && !Old.bDeleteMe && Old != Late)
			Old.Destroy();
		LateIdle = 0;
	}
	if (Late == None)
		RunFrame(Delta);
	else
		LateIdle++;
}

function RunFrame(float Delta)
{
	local bool bMove, bRot, bNoRoll;

	bMove = default.bSmoothRecorder && default.bRecMovement;
	bRot = default.bSmoothRecorder && default.bRecRotation;
	bNoRoll = default.bSmoothRecorder && default.bRecNoRoll;
	bFSteps = bMove && default.bRecSteps;
	bFSteady = bMove && default.bRecSteadyEye;
	bFLow = LowOn();
	FDelta = Delta;
	if (OtherSmoothing())
	{
		bMove = false;
		bRot = false;
		bNoRoll = false;
	}
	if (!FindRecorder() || (!bMove && !bRot && !bNoRoll && !bCapture))
	{
		Release();
		if (bPrimed)
			ResetHistory();
		TrackMover = None;
		return;
	}
	// udemo's own smoothing stays off while movement is smoothed, through a
	// seek too: it would move the recorder on from the frame the seek lands on.
	ServiceNative(bMove);
	// udemo is replaying the demo to reach a seek target. Nothing shown is
	// meant to be seen, and the timeline starts over where it lands.
	if (Spec.bSeeking || Spec.SeekTick > 0)
	{
		RestoreValues();
		ResetHistory();
		TrackMover = None;
		if (bCapture)
			Log("BCREC seek");
		return;
	}
	FNote = "";
	Observe(Delta);
	// A UTPure-style player's own view has no roll, and drawn from ours it
	// keeps none.
	if (bVRPawn && (bMove || bRot))
		bNoRoll = true;
	Place(bMove, bRot, bNoRoll);
	// It draws its own view copy while its flag says one has arrived; lowered,
	// it draws the view written here. The demo raises it with the next copy.
	if (bVRPawn && (bMove || bRot))
	{
		Rec.SetPropertyText("zzbRepVRData", "False");
		if (bOwnEye)
			CalmOwnEye();
	}
	TrackMover = Mover(Rec.Base);
	if (TrackMover != None)
		TrackLoc = TrackMover.Location;
}

// Whether BersCam's own recorder smoothing is in this level and has the
// recorder: then this one leaves him alone (see the top of this file). Its
// actor is looked for by its class's name, so nothing here depends on
// BersCam's being installed, and its settings are read with the game's "get",
// which gives the ones in use. Looked at every frame before anything is
// written, so the two write in the same frame at most once: in the frame
// BersCam's starts.
function bool OtherSmoothing()
{
	local Actor A;
	local PlayerPawn P;

	if (Other != None && Other.bDeleteMe)
		Other = None;
	if (Other == None)
		foreach AllActors(class'Actor', A)
			if (A.IsA('BC_RecSmooth') && !A.bDeleteMe)
			{
				Other = A;
				break;
			}
	bOtherOn = false;
	if (Other == None)
		return false;
	P = Spec;
	if (P == None)
		P = LinkedRecorder();
	if (P == None)
		return false;   // no demo: nothing to stand aside from
	if (!(P.ConsoleCommand("get BersCam.BC_RecSmooth bSmoothRecorder") ~= "True"))
		return false;
	// with all its parts off it does nothing, and this one does the work
	bOtherOn = P.ConsoleCommand("get BersCam.BC_RecSmooth bRecMovement") ~= "True"
		|| P.ConsoleCommand("get BersCam.BC_RecSmooth bRecRotation") ~= "True"
		|| P.ConsoleCommand("get BersCam.BC_RecSmooth bRecNoRoll") ~= "True";
	return bOtherOn;
}

// BM_RecLate has to work after the recorder's own update (see the top of this
// file) and, while a frame-locked capture is capturing, after the capture's
// too: that one reads the demo forward, and what it reads puts the recorder
// where the demo has him. A pose written before that read is gone before the
// frame is drawn, and the frame is captured with the demo's own values, not
// smoothed.
// The level gives an actor its update only after its owner has had one. So
// while a capture runs, BM_RecLate is owned by whichever of the two has its
// update later in the frame: when its turn comes and the other one has yet to
// have its update, that one becomes its owner, and from the next frame on it
// waits for it. One frame settles it, and a capture that holds for two frames
// before its first step is followed from that step on; one that steps in the
// very frame it begins in has its first frame or two drawn with the demo's
// values.
// With no capture running the recorder owns it, as ever. The capture's actor
// has its update in a paused level as well and BM_RecLate has not, and by the
// old engine source an actor waiting for such an owner is passed over in the
// first frame after some pauses: in playback that frame would show the demo's
// own values.
// Not done by spawning a new BM_RecLate behind the capture's actor: where a
// new actor lands in the level's list is not relied on here.
function OrderLate(BM_RecLate L)
{
	local Actor A, R;

	A = StepActor();
	if (A != None && (A.bDeleteMe || !bool(A.GetPropertyText("bRecording"))))
		A = None;
	if (LateFor != None && !LateFor.bDeleteMe)
		R = LateFor;
	if (A == None)
	{
		if (L.Owner != R)
			L.SetOwner(R);
	}
	else if (A != L.Owner && A.bTicked != L.bTicked)
		L.SetOwner(A);
	else if (R != None && R != L.Owner && R.bTicked != L.bTicked)
		L.SetOwner(R);
}

// The frame-locked capture's actor in the level, or None. The core finds it.
function Actor StepActor()
{
	local MM_Core R;

	if (Take != None && !Take.bDeleteMe)
		return Take;
	Take = None;
	foreach AllActors(class'MM_Core', R)
		if (!R.bDeleteMe)
		{
			Take = R;
			break;
		}
	return Take;
}

// A take is stepping the demo (the Movie Maker tab's take, MM_Core).
function bool Stepping()
{
	local Actor A;

	A = StepActor();
	return A != None && MM_Core(A).bRecording;
}

// The demo time a frame-locked capture has read the demo to (its StepT):
// the clock while it steps the demo. The demo's own clock is the time
// of the newest demo frame read, which falls short of the step by up to one
// demo frame, differently on every captured frame - the moment shown would
// move on unevenly, and he with it, by his speed times that. The demo's own
// clock still serves where the capture gives no time, or one behind it.
function float StepNow()
{
	local Actor A;
	local float T;

	A = StepActor();
	if (A == None || A.bDeleteMe)
		return LastSpt;
	T = float(A.GetPropertyText("StepT"));
	if (T < LastSpt - 0.001)
		return LastSpt;
	return T;
}

// Finds udemo's spectator and the recorder it is linked to. A different
// recorder - a backward seek rebuilds it - voids everything known.
function bool FindRecorder()
{
	local PlayerPawn P;

	if (!FindSpec())
		return false;
	P = LinkedRecorder();
	if (P != Rec)
	{
		RestoreValues();
		ResetHistory();
		Rec = P;
		bCopySeen = false;
	}
	if (Rec == None)
		return false;
	// The flag that says a new view copy has arrived, and IG+'s eye height
	// model - "" where the recorder has none. Read every frame, so neither
	// depends on seeing the recorder change. A recorder that has the flag
	// but has had no copy yet draws its own ViewRotation like any other: some
	// demos never send one (a spectator, a version that does not), and read
	// as a copy player, his view would be held at its first value for good.
	// The flag is up from the frame a copy arrives until it is lowered here.
	if (Rec.GetPropertyText("zzbRepVRData") ~= "True")
		bCopySeen = true;
	bVRPawn = bCopySeen;
	bOwnEye = bVRPawn && Rec.GetPropertyText("EyeHeightOffset") != "";
	return true;
}

function bool FindSpec()
{
	local DemoPlaybackSpec S;

	if (Spec == None || Spec.bDeleteMe)
	{
		Spec = None;
		foreach AllActors(class'DemoPlaybackSpec', S)
		{
			Spec = S;
			break;
		}
	}
	return Spec != None && Spec.Driver != None;
}

// The recorder udemo's spectator is linked to, while it exists.
function PlayerPawn LinkedRecorder()
{
	if (!FindSpec() || Spec.PlayerLinked == None || Spec.PlayerLinked.bDeleteMe)
		return None;
	return Spec.PlayerLinked;
}

// udemo's own recorder smoothing moves the recorder on its velocity between
// demo frames - it would push our pose along every frame. Switched through
// the driver's live value only, never the saved setting.
function ServiceNative(bool bMove)
{
	if (bMove)
	{
		// udemo copies its saved setting back whenever it re-links the recorder,
		// so this is checked every frame, not once.
		if (Spec.Driver.GetPropertyText("SmoothRecorderMovement") != "Smooth_None")
		{
			Spec.Driver.SetPropertyText("SmoothRecorderMovement", "Smooth_None");
			bNativeOff = true;
		}
	}
	else
		RestoreNative();
}

function RestoreNative()
{
	if (bNativeOff && Spec != None && Spec.Driver != None)
		Spec.Driver.SmoothRecorderMovement = class'DemoSettings'.default.SmoothRecorderMovement;
	bNativeOff = false;
}

// Stops writing, and puts udemo's own recorder smoothing back.
function Release()
{
	RestoreValues();
	if (Spec != None && Spec.Driver != None)
		RestoreNative();
}

// Puts the demo's own values back on whatever still shows ours - turning
// smoothing off leaves the recorder exactly where the demo has it.
function RestoreValues()
{
	local rotator R;
	local bool bOldCW;

	if (Rec != None && !Rec.bDeleteMe)
	{
		if (bWroteLoc && bHaveRawLoc && Rec.Location == WLoc)
		{
			bOldCW = Rec.bCollideWorld;
			Rec.bCollideWorld = false;
			Rec.SetLocation(RawLoc);
			Rec.bCollideWorld = bOldCW;
		}
		if (bWroteEye && bHaveRawEye && Rec.EyeHeight == WEye)
		{
			Rec.EyeHeight = RawEye;
			Rec.BaseEyeHeight = RawEye;
		}
		if (bWroteRot && bHaveRawRot)
		{
			if (Rec.ViewRotation.Pitch == WVP && Rec.ViewRotation.Yaw == WVY)
			{
				R = Rec.ViewRotation;
				R.Pitch = RawVP;
				R.Yaw = RawVY;
				Rec.ViewRotation = R;
			}
			if (Rec.Rotation.Pitch == WBP && Rec.Rotation.Yaw == WBY)
			{
				R = Rec.Rotation;
				R.Pitch = RawBP;
				R.Yaw = RawBY;
				Rec.SetRotation(R);
			}
		}
		if (bWroteLoc || bWroteRot)
			FollowTrailers();
	}
	ForgetWrites();
}

function ForgetWrites()
{
	bWroteLoc = false;
	bWroteRot = false;
	bWroteEye = false;
}

// Everything that describes the demo's timeline. What was measured about the
// demo itself - its frame interval and the delays - is kept. What the recorder
// shows now is taken as the demo's, whoever put it there.
function ResetHistory()
{
	ForgetWrites();
	// Shown from scratch: at the demo's own moment, with no delay, which then
	// eases in (Place). There is no history from before a seek - or from
	// before the smoothing was switched on - to show him a little in the past
	// with; drawn from a guess, he would stand off where the demo has him, and
	// from a different guess after each seek.
	DCurP = 0.0;
	DCurR = 0.0;
	PHead = -1;
	PCount = 0;
	RHead = -1;
	RCount = 0;
	bHaveRawLoc = false;
	bHaveRawRot = false;
	bHaveRawEye = false;
	bHaveRawVel = false;
	RawMover = None;
	TrackMover = None;
	Seg = 0;
	SegZ = 0;
	SegC = 0;
	RSegN = 0;
	bPrimed = false;
	bHaveTau = false;
	ClockAcc = 0.0;
	// The newest snapshot times and the last change of height, from before:
	// left as they were, the first snapshots after a seek are read against
	// them - a step taken where there is none, a speed from a gap that is not
	// there - and differently after each seek. As in a new demo.
	LastPT = 0.0;
	LastRT = 0.0;
	ZMovedT = 0.0;
	Off = 0.0;
	OffEst = 0.0;
	StarveAdv = 0.0;
	RateSumA = 0.0;
	RateSumS = 0.0;
	RatePend = 0.0;
	RateLast = 0.0;
	ClockComp = 0.0;
	bHaveLT = false;
}

// =============================================================================
// Reading the demo
// =============================================================================

function Observe(float Delta)
{
	local float Spt, St, Adv, LB, Step;
	local int Frame, NFr;
	local bool bNew, bPrimeNow;

	Spt = Spec.Driver.GetCurrentTime();
	Frame = Spec.Driver.GetCurrentFrame();
	// A jump the seek flags did not show: a backward demo frame, or far more
	// demo time than one frame can hold.
	if (bPrimed && (Frame < LastFrame || Spt < LastSpt - 0.001 || Spt > LastSpt + 1.0))
	{
		RestoreValues();
		ResetHistory();
		FNote = FNote $ "jump,";
	}
	if (!bPrimed)
	{
		bPrimed = true;
		// whole seconds, so moving it on (ShiftTimes) is exact
		T0 = float(int(Spt));
		LastFrame = Frame;
		LastSpt = Spt;
		bNew = true;
		bPrimeNow = true;
		NFr = 0;
		FNote = FNote $ "prime,";
	}
	else
	{
		bNew = (Frame != LastFrame);
		NFr = Frame - LastFrame;
	}
	St = Spt - T0;
	bFNew = bNew;
	bFPrime = bPrimeNow;
	FStep = 0.0;
	if (bNew && Spt > LastSpt)
		FStep = FMin(Spt - LastSpt, 0.1);

	// ---- the clock
	Step = LevelStep(Delta);
	if (Level.Pauser != "" || Spec.Driver.IsPaused() != 0)
		Adv = 0.0;   // world float pauses the driver but not the level
	else if (Spec.Driver.PlayBackMode == 2)
		Adv = FMax(Spt - LastSpt, 0.0);   // "as fast as possible" reads one demo frame per frame
	else
		Adv = Step * Spec.Driver.mySpeed / FMax(Level.TimeDilation, 0.000001);
	GuardRate(Adv, Spt, bNew);
	Adv *= RateFix;
	AddClock(Adv);
	FAdv = Adv;
	LB = St - ClockAcc;
	if (bPrimeNow)
	{
		CurMax = LB;
		PrevMax = LB;
		BucketAcc = 0.0;
		Off = LB;
	}
	CurMax = FMax(CurMax, LB);
	BucketAcc += Adv;
	if (BucketAcc >= 0.25)
	{
		PrevMax = CurMax;
		CurMax = LB;
		BucketAcc = 0.0;
	}
	OffEst = FMax(PrevMax, CurMax);
	// The offset in use follows the estimate at a rate proportional to the
	// gap, so a correction is a brief change of pace rather than a jump: a
	// millisecond off changes the pace by a fifth of a percent.
	Off += (OffEst - Off) * FMin(1.0, 2.0 * Adv);

	if (bNew)
	{
		MeasureInterval(Spt - LastSpt, NFr);
		TakeSamples(St, NFr);
	}
	else
		ReadFrameValues();
	LastFrame = Frame;
	LastSpt = Spt;
	if (ClockAcc > 300.0)
		ShiftTimes(256.0);
}

// ClockAcc += Adv, with the rounding carried to the next frame. Deep in slomo
// a frame's advance is a few ten-thousandths of a second, small enough next to
// ClockAcc that plain addition would round it the same way every frame and
// run the clock fast or slow.
function AddClock(float Adv)
{
	local float Y, Sum;

	Y = Adv - ClockComp;
	Sum = ClockAcc + Y;
	ClockComp = (Sum - ClockAcc) - Y;
	ClockAcc = Sum;
}

// The time step this frame really had, dilation included: Delta, unless the
// level clamped it - then the level clock's own step. Called every frame, so
// the level clock is always tracked.
function float LevelStep(float Delta)
{
	local float DLT;

	DLT = Level.TimeSeconds - LastLT;
	LastLT = Level.TimeSeconds;
	if (!bHaveLT || DLT < 0.0 || DLT > 5.0)
	{
		// first frame, or udemo moved the level clock (a seek does)
		bHaveLT = true;
		SmDLT = Delta;
		SmDil = Level.TimeDilation;
		return Delta;
	}
	// A new speed is a new step: the average starts from it. (Left to itself
	// it held the old speed's step for ten frames - after a drop to a tenth of
	// the speed, a clock running half as fast again for that long.)
	if (Level.TimeDilation != SmDil)
	{
		SmDil = Level.TimeDilation;
		SmDLT = Delta;
	}
	// The level clock is read as a float: a step smaller than its last digit
	// reads as 0 on some frames and one digit on others. Averaged over about
	// ten frames, the zeros are part of the right answer.
	SmDLT += (FMin(DLT, 0.05) - SmDLT) * 0.1;
	if (Delta <= 0.0005001)
		return FMin(SmDLT, 0.0005);
	if (Delta >= 0.3999)
		return FMax(DLT, Delta);
	return Delta;
}

// Keeps the times small, where a float is precise: every time is demo seconds
// since T0, so moving T0 on by By and every time back by By changes nothing
// else.
function ShiftTimes(float By)
{
	local int k, i;

	T0 += By;
	ClockAcc -= By;
	LastPT -= By;
	LastRT -= By;
	ZMovedT -= By;
	TauP -= By;
	TauR -= By;
	for (k = 0; k < PCount; k++)
	{
		i = (PHead - k) & 255;
		PT[i] -= By;
		PMid[i] -= By;
	}
	for (k = 0; k < RCount; k++)
	{
		i = (RHead - k) & 255;
		RT[i] -= By;
	}
}

// The clock time since the last demo read is only counted when the next read
// comes, and a read after a gap (a hitch, a stall) is left out of both sums -
// so the two sums always cover the same stretch of the demo.
function GuardRate(float Adv, float Spt, bool bNew)
{
	local float Ratio, Step;

	if (RateFix <= 0.0)
		RateFix = 1.0;
	// a new speed or playback mode is a new relation between the two clocks
	if (Spec.Driver.mySpeed != RateSpeed || Spec.Driver.PlayBackMode != RateMode)
	{
		RateSpeed = Spec.Driver.mySpeed;
		RateMode = Spec.Driver.PlayBackMode;
		RateFix = 1.0;
		RateLast = 0.0;
		RateSumA = 0.0;
		RateSumS = 0.0;
		RatePend = 0.0;
	}
	RatePend += Adv;
	if (!bNew)
		return;
	Step = Spt - LastSpt;
	if (Step > 0.0 && Step < 2.0 * RatePend + 0.05 && RatePend < 2.0 * Step + 0.05)
	{
		RateSumA += RatePend;
		RateSumS += Step;
	}
	RatePend = 0.0;
	if (RateSumA < 3.0)
		return;
	Ratio = RateSumS / RateSumA;
	RateSumA = 0.0;
	RateSumS = 0.0;
	if (Abs(Ratio - 1.0) < 0.015 || Ratio < 0.25 || Ratio > 4.0)
	{
		RateLast = 0.0;
		RateFix = 1.0;
		return;
	}
	if (RateFix != 1.0)
		RateFix = Ratio;   // engaged: keep following it
	else if (Abs(Ratio - 1.0) > 0.03 && RateLast > 0.0 && Abs(Ratio / RateLast - 1.0) < 0.1)
	{
		// two stretches in a row, agreeing within 10%, before the clock is scaled
		FNote = FNote $ "rate,";
		RateFix = Ratio;
	}
	RateLast = Ratio;
}

// The demo's frame interval is the demo time between two reads over the demo
// frames between them. The median of the first 32 decides the delays: the
// straight-line fit needs a few snapshots either side of the moment it shows,
// and those arrive later the slower the demo was recorded.
function MeasureInterval(float DT, int NFr)
{
	local float E, Tmp;
	local int i, j;

	if (bDelaySet || NFr <= 0 || NFr >= 50 || DT <= 0.0)
		return;
	E = DT / NFr;
	if (E > 0.1)
		return;
	IRecBuf[IRecN] = E;
	IRecN++;
	if (IRecN < 32)
		return;
	for (i = 1; i < 32; i++)
	{
		Tmp = IRecBuf[i];
		j = i - 1;
		while (j >= 0 && IRecBuf[j] > Tmp)
		{
			IRecBuf[j + 1] = IRecBuf[j];
			j--;
		}
		IRecBuf[j + 1] = Tmp;
	}
	IRec = (IRecBuf[15] + IRecBuf[16]) * 0.5;
	bDelaySet = true;
	Log("UTMovieMaker: recorder smoothing - demo frame interval" @ IRec @ "s, shown" @ LowDelay() @ "s behind");
}

// How far behind the demo movement and aim are shown: Frames behind (see
// LowDelay), the same for both.
function float DelayPos()
{
	return LowDelay();
}

function float DelayRot()
{
	return LowDelay();
}

// Whether the smoothing is on (its box).
function bool LowOn()
{
	return default.bSmoothRecorder;
}

// Low delay's delay: its frames behind at the demo's measured frame interval.
// Until that is measured, a guess on the safe side - three hundredths of a
// second at least - that moves to the measured delay the way the delays do.
function float LowDelay()
{
	local float F;

	F = FClamp(default.RecLowFrames, 1.0, 4.0);
	if (bDelaySet)
		return F * IRec;
	return FMax(F * 0.008, 0.03);
}

function float Interval()
{
	if (bDelaySet)
		return IRec;
	return 0.008;
}

// This frame's recorder values, and which of them the demo delivered - a value
// equal to what we wrote last frame is ours. Carried by a mover, ours comes
// back moved by the carry, and taking the carry off again can differ from it
// in the last digits - hence the twentieth of a unit there. On a mover the
// demo's next position can come that close to ours as well, and read as ours
// it would be lost; but the demo's positions are whole units, and ours are as
// good as never whole on all three axes at once, so one that is was the demo's.
function ReadFrameValues()
{
	FTickCarry = vect(0,0,0);
	if (TrackMover != None && Rec.Base == TrackMover && !TrackMover.bDeleteMe)
		FTickCarry = TrackMover.Location - TrackLoc;
	FLoc = Rec.Location - FTickCarry;
	FVel = Rec.Velocity;
	FView = Rec.ViewRotation;
	FBody = Rec.Rotation;
	FEye = Rec.EyeHeight;
	FBaseEye = Rec.BaseEyeHeight;
	FVR = 0;
	if (bVRPawn)
	{
		// A UTPure-style player: udemo copies its view copy's yaw and pitch
		// into ViewRotation at the start of the frame, and its eye height into
		// EyeHeight - a frame behind the position, and its own update may move
		// it again. The demo's own eye height, which lines up, is in udemo's
		// copy from the start of the frame; on the first frame after a seek
		// udemo has not made that copy yet, and the view copy is read instead
		// - when there is one.
		FVR = 1;
		if (bool(Rec.GetPropertyText("zzbRepVRData")))
			FVR = 2;
		if (bFPrime && FVR == 2)
		{
			FEye = float(Rec.GetPropertyText("zzRepVREye"));
			FView.Yaw = int(Rec.GetPropertyText("zzRepVRYaw"));
			FView.Pitch = int(Rec.GetPropertyText("zzRepVRPitch"));
		}
		else
			FEye = FBaseEye;
	}
	// Any other recorder, on the first frame after a seek: ViewRotation is not
	// yet the demo's - it is what the seek's run of the level left in it, which
	// depends on where the seek came from, and can be degrees off. The
	// demo's own view of him (the game's DemoViewPitch/Yaw) is right from the
	// start; on every other frame the two agree.
	else if (bFPrime && Rec.GetPropertyText("DemoViewYaw") != "")
	{
		FView.Yaw = int(Rec.GetPropertyText("DemoViewYaw"));
		FView.Pitch = int(Rec.GetPropertyText("DemoViewPitch"));
	}
	bFLocFresh = !(bWroteLoc && (Rec.Location == WLoc
		|| (FTickCarry != vect(0,0,0) && VSize(FLoc - WLoc) < 0.05 && !WholeUnits(FLoc))));
	bFRotFresh = !(bWroteRot && FView.Pitch == WVP && FView.Yaw == WVY && FBody.Pitch == WBP && FBody.Yaw == WBY);
	bFEyeFresh = !(bWroteEye && FEye == WEye);
}

// Within a hundredth of a unit of whole units on every axis.
function bool WholeUnits(vector V)
{
	return OffWhole(V.X) < 0.01 && OffWhole(V.Y) < 0.01 && OffWhole(V.Z) < 0.01;
}

// How far F is from the nearest whole number.
function float OffWhole(float F)
{
	local float D;

	D = Abs(F - float(int(F)));
	return FMin(D, 1.0 - D);
}

// Called on frames that read demo data. A changed value becomes a snapshot at
// the newest demo frame's time; an unchanged one is repeated once it has held
// for three demo frames, so a stop is known to be a stop. A change between
// demo frames came from something else (a mover carrying the recorder, say)
// and is ignored: the next frame writes over it.
//
// A read can take in several demo frames - a slower frame rate than the demo
// was recorded at, fast playback, a hitch - and only the last one's state can
// be seen. So a change gets two kinds of extra snapshot: the old values, at
// the previous read, which the demo still showed then; and the frames skipped
// in between, on a straight line from there. Without them the fit could find
// no snapshot ahead of the moment it shows, and would hold the recorder still
// until the next one came into reach.
function TakeSamples(float St, int NFr)
{
	local bool bAir, bVFresh, bBFresh, bLocNew, bEyeNew, bHadLoc, bSplit;
	local float Dist, DT, Hold, DZ, DE, PrevT, OldEye, F, OldT, VE;
	local float OVY, OVP, OBY, OBP;
	local int DVY, DVP, DBY, DBP, NVP, NVY, NBP, NBY, k, N;
	local vector Own, MV, OldLoc, OldM, NewM, NewVel, OldVel;

	ReadFrameValues();
	bAir = (Rec.Base == None);
	RawMover = Mover(Rec.Base);
	Hold = FMax(3.0 * Interval(), 0.02);
	PrevT = LastSpt - T0;
	N = Min(NFr - 1, 8);
	// The demo's velocity is in game seconds; the snapshots' times are the
	// demo's, which run slower by the game speed (see GameSpeed). Each
	// snapshot keeps it: the newest read's for this one, the last read's for
	// the old values at its time, straight between for the frames skipped in
	// between.
	FGameSpd = GameSpeed();
	NewVel = FVel * FGameSpd;
	OldVel = NewVel;
	if (bHaveRawVel)
		OldVel = RawVel;

	// A UTPure-style player's view copy holds the eye height its previous
	// frame ended with, the one it saw. The demo's own value for that frame
	// agrees, but for the odd frame where it holds the standing eye height;
	// there the copy puts the snapshot right. With frames skipped in between,
	// the copy is a later frame's, and replaces only that standing value.
	if (FVR == 2 && !bFPrime && PCount > 0 && Abs(PT[PHead] - PrevT) < 0.0005)
	{
		VE = float(Rec.GetPropertyText("zzRepVREye"));
		if (Abs(VE - PE[PHead]) > 0.001
			&& (NFr == 1 || (PE[PHead] == Rec.default.BaseEyeHeight && Abs(VE - PE[PHead]) > 2.0)))
		{
			PE[PHead] = VE;
			RawEye = VE;
			// Steady eye height worked that snapshot out from the value replaced
			FTarget = SteadyTarget(bRawAir, PT[PHead]);
			if (PCount > 1)
				PES[PHead] = SteadyEye((PHead - 1) & 255, PT[PHead], PZ[PHead]);
			else
				PES[PHead] = FTarget;
			FNote = FNote $ "eyefix,";
		}
	}

	// ---- position and eye height
	OldLoc = RawLoc;
	OldEye = RawEye;
	bHadLoc = bHaveRawLoc;
	bLocNew = bFLocFresh && (!bHaveRawLoc || FLoc != RawLoc);
	bEyeNew = bFEyeFresh && (!bHaveRawEye || FEye != RawEye);
	DE = 0.0;
	if (bEyeNew && bHaveRawEye)
		DE = FEye - RawEye;
	if (bEyeNew || !bHaveRawEye)
	{
		RawEye = FEye;
		bHaveRawEye = true;
	}
	if (bLocNew)
	{
		if (bHaveRawLoc)
		{
			Dist = VSize(FLoc - RawLoc);
			DT = FMax(St - LastPT, 0.0001);
			DZ = FLoc.Z - RawLoc.Z;
			// his own move, apart from what a mover under him did
			Own = FLoc - RawLoc;
			if (RawMover != None && PCount > 0 && PMov[PHead] == RawMover)
			{
				MV = MoverAt(RawMover, St);
				Own.X -= MV.X - PMX[PHead];
				Own.Y -= MV.Y - PMY[PHead];
				Own.Z -= MV.Z - PMZ[PHead];
			}
			if (Dist > 64.0 + 3000.0 * DT)
			{
				// teleporter, translocator, respawn: no smoothing across it
				Seg++;
				SegZ++;
				SegC++;
				RSegN++;
				bSplit = true;
				FNote = FNote $ "cut,";
			}
			else if (bAir != bRawAir)
			{
				SegZ++;
				SegC++;
				bSplit = true;
				FNote = FNote $ "air,";
			}
			else if (Abs(Own.Z) > 4.0
				&& (Abs(Own.Z) > 4.0 + VSize(Own * vect(1,1,0)) || PrevT - ZMovedT >= Interval())
				&& (!bAir || Abs(DE + DZ) < 0.5 * Abs(DZ)))
			{
				// A step: a rise steeper than any slope he can walk - or, when
				// the read covers so much ground that the slope cannot tell, a
				// rise out of ground that had been level. Taken on the ground,
				// or with the eye height giving most of it back, which the game
				// does only for a walking player: a demo without Base still
				// has its steps.
				SegZ++;
				bSplit = true;
				FNote = FNote $ "step,";
			}
			if (Abs(Own.Z) >= 0.5 || bSplit)
				ZMovedT = St;
		}
		else
			ZMovedT = St;
		RawLoc = FLoc;
		bRawAir = bAir;
		bHaveRawLoc = true;
	}
	// what Steady eye height moves towards, for the snapshots taken now
	FTarget = SteadyTarget(bAir, St);
	if (bLocNew || (bEyeNew && bHaveRawLoc) || (bHaveRawLoc && St - LastPT > Hold))
	{
		if (RawMover != None)
			NewM = MoverAt(RawMover, St);
		if ((bLocNew || bEyeNew) && bHadLoc && !bSplit && PCount > 0 && PMov[PHead] == RawMover
			&& PrevT >= LastPT && St - PrevT > 0.0005)
		{
			// the mover's own track, on a straight line from the last snapshot
			// (its time taken now: every push moves LastPT on)
			OldT = LastPT;
			OldM.X = PMX[PHead];
			OldM.Y = PMY[PHead];
			OldM.Z = PMZ[PHead];
			if (PrevT > OldT + 0.0005)
				PushP(PrevT, OldLoc, OldEye, OldM + (NewM - OldM) * ((PrevT - OldT) / (St - OldT)), OldVel);
			for (k = 1; k <= N; k++)
			{
				F = float(k) / float(N + 1);
				PushP(PrevT + (St - PrevT) * F, OldLoc + (RawLoc - OldLoc) * F, OldEye + (RawEye - OldEye) * F,
					OldM + (NewM - OldM) * ((PrevT + (St - PrevT) * F - OldT) / (St - OldT)), OldVel + (NewVel - OldVel) * F);
			}
		}
		PushP(St, RawLoc, RawEye, NewM, NewVel);
	}
	RawVel = NewVel;
	bHaveRawVel = true;

	// ---- rotation: view and body, each the demo's when it is not ours
	bVFresh = !(bWroteRot && FView.Pitch == WVP && FView.Yaw == WVY);
	bBFresh = !(bWroteRot && FBody.Pitch == WBP && FBody.Yaw == WBY);
	// a UTPure-style player's view is its view copy's: no new copy, no new view
	if (FVR == 1)
		bVFresh = false;
	if (!bHaveRawRot)
	{
		RawVP = FView.Pitch & 65535;
		RawVY = FView.Yaw & 65535;
		RawBP = FBody.Pitch & 65535;
		RawBY = FBody.Yaw & 65535;
		UVP = RawVP;
		UVY = RawVY;
		UBP = RawBP;
		UBY = RawBY;
		bHaveRawRot = true;
		PushR(St, UVY, UVP, UBY, UBP);
		return;
	}
	NVP = RawVP;
	NVY = RawVY;
	NBP = RawBP;
	NBY = RawBY;
	if (bVFresh)
	{
		NVP = FView.Pitch & 65535;
		NVY = FView.Yaw & 65535;
	}
	if (bBFresh)
	{
		NBP = FBody.Pitch & 65535;
		NBY = FBody.Yaw & 65535;
	}
	if (NVP != RawVP || NVY != RawVY || NBP != RawBP || NBY != RawBY)
	{
		// Unwrapped values grow with every full turn; bring the whole ring
		// back near zero long before a float runs out of precision.
		if (Abs(UVY) > 1048576.0 || Abs(UBY) > 1048576.0)
			Rebase();
		OVY = UVY;
		OVP = UVP;
		OBY = UBY;
		OBP = UBP;
		DVP = ShortTurn(NVP - RawVP);
		DVY = ShortTurn(NVY - RawVY);
		DBP = ShortTurn(NBP - RawBP);
		DBY = ShortTurn(NBY - RawBY);
		DT = FMax(St - LastRT, 0.0001);
		UVP += DVP;
		UVY += DVY;
		UBP += DBP;
		UBY += DBY;
		RawVP = NVP;
		RawVY = NVY;
		RawBP = NBP;
		RawBY = NBY;
		// faster than any hand turns - 5000 degrees a second - is a cut: a
		// respawn or a teleport facing a new way
		if (FMax(Abs(DVY), Abs(DVP)) > FMax(8192.0, 910222.0 * DT))
		{
			RSegN++;
			FNote = FNote $ "rotcut,";
		}
		else if (PrevT >= LastRT && St - PrevT > 0.0005)
		{
			if (PrevT > LastRT + 0.0005)
				PushR(PrevT, OVY, OVP, OBY, OBP);
			for (k = 1; k <= N; k++)
			{
				F = float(k) / float(N + 1);
				PushR(PrevT + (St - PrevT) * F, OVY + (UVY - OVY) * F, OVP + (UVP - OVP) * F,
					OBY + (UBY - OBY) * F, OBP + (UBP - OBP) * F);
			}
		}
		PushR(St, UVY, UVP, UBY, UBP);
	}
	else if (St - LastRT > Hold)
		PushR(St, UVY, UVP, UBY, UBP);
}

// Game seconds per demo second: the game speed the demo was recorded at
// (Hardcore's 1.1, say). udemo keeps TimeDilation at that times the demo
// speed - but not with no frame cap, where TimeDilation is the game speed
// plus a catch-up towards the demo, nor while a frame-locked capture steps
// the demo and sets TimeDilation itself. There the last value from ordinary
// playback holds. Before there is one: under a capture the game speed the
// capture itself gives by name (its DemoDil), or 1 where it gives none; with
// no frame cap, TimeDilation itself.
function float GameSpeed()
{
	local float S;

	if (Spec.Driver.PlayBackMode != 2 && !Stepping())
	{
		S = Level.TimeDilation / FMax(Spec.Driver.mySpeed, 0.000001);
		// a value no game speed has: something else wrote TimeDilation
		if (S > 0.05 && S < 20.0)
		{
			VelScale = S;
			bHaveVelScale = true;
		}
	}
	if (bHaveVelScale)
		return VelScale;
	if (Stepping())
	{
		S = 0.0;
		if (StepActor() != None)
			S = float(StepActor().GetPropertyText("DemoDil"));
		if (S > 0.05 && S < 20.0)
			return S;
		return 1.0;
	}
	if (Spec.Driver.PlayBackMode == 2)
		return Level.TimeDilation;
	return 1.0;
}

// The shortest signed turn between two rotator values.
function int ShortTurn(int D)
{
	D = D & 65535;
	if (D >= 32768)
		D -= 65536;
	return D;
}

// A position snapshot at demo time T: position L, eye height E, M, where the
// mover under him (RawMover, if any) was then, and Vel, the demo's velocity
// per second of the demo.
function PushP(float T, vector L, float E, vector M, vector Vel)
{
	local int Prev, Starts;
	local float H;
	local vector V, R;

	Prev = PHead;
	PHead = (PHead + 1) & 255;
	PT[PHead] = T;
	PX[PHead] = L.X;
	PY[PHead] = L.Y;
	PZ[PHead] = L.Z;
	PE[PHead] = E;
	PSeg[PHead] = Seg;
	PSegZ[PHead] = SegZ;
	PSegC[PHead] = SegC;
	PMov[PHead] = RawMover;
	PMX[PHead] = M.X;
	PMY[PHead] = M.Y;
	PMZ[PHead] = M.Z;
	if (PCount > 0 && PMov[Prev] != None && PMov[Prev] != RawMover)
	{
		V = MoverAt(PMov[Prev], T);
		PLX[PHead] = V.X;
		PLY[PHead] = V.Y;
		PLZ[PHead] = V.Z;
	}
	PES[PHead] = SteadyEye(Prev, T, L.Z);
	if (bRawAir)
		PAir[PHead] = 1;
	else
		PAir[PHead] = 0;

	// Low delay's velocity path (see LowLoc): each channel's is the last
	// snapshot's plus the area under the velocity between the two middles -
	// or, where the channel starts a piece, the snapshot itself, taken
	// relative to the mover under him.
	PVX[PHead] = Vel.X;
	PVY[PHead] = Vel.Y;
	PVZ[PHead] = Vel.Z;
	Starts = 0;
	if (PCount == 0 || PSeg[Prev] != Seg || PMov[Prev] != RawMover)
		Starts = Starts | 1;
	if (PCount == 0 || PSegZ[Prev] != SegZ || PMov[Prev] != RawMover)
		Starts = Starts | 2;
	if (PCount == 0 || PSegC[Prev] != SegC || PMov[Prev] != RawMover)
		Starts = Starts | 4;
	if ((Starts & 1) != 0)
		LowXYN++;
	if ((Starts & 2) != 0)
		LowZN++;
	if ((Starts & 4) != 0)
		LowCN++;
	LowNew[PHead] = byte(Starts);
	LowXY[PHead] = LowXYN;
	LowZ[PHead] = LowZN;
	LowC[PHead] = LowCN;
	if (PCount == 0)
		PMid[PHead] = T;
	else
		PMid[PHead] = 0.5 * (PT[Prev] + T);
	R = L;
	if (RawMover != None)
		R = L - M;
	if ((Starts & 1) != 0)
	{
		PDX[PHead] = R.X;
		PDY[PHead] = R.Y;
	}
	else
	{
		H = PMid[PHead] - MidOf(Prev, 1);
		PDX[PHead] = PDX[Prev] + 0.5 * (PVX[Prev] + Vel.X) * H;
		PDY[PHead] = PDY[Prev] + 0.5 * (PVY[Prev] + Vel.Y) * H;
	}
	if ((Starts & 2) != 0)
		PDZ[PHead] = R.Z;
	else
		PDZ[PHead] = PDZ[Prev] + 0.5 * (PVZ[Prev] + Vel.Z) * (PMid[PHead] - MidOf(Prev, 2));
	if ((Starts & 4) != 0)
		PDC[PHead] = R.Z;
	else
		PDC[PHead] = PDC[Prev] + 0.5 * (PVZ[Prev] + Vel.Z) * (PMid[PHead] - MidOf(Prev, 4));

	if (PCount < 256)
		PCount++;
	LastPT = T;
}

// Steady eye height: the eye height a snapshot at demo time T, height Z,
// gets. It moves towards FTarget by the same share of the gap per second as
// the game's own eye height does, from the previous snapshot's - three times
// that while FTarget is the demo's own eye height, which has had the game's
// easing already. Where a step raises or lowers the body (a new Z piece
// within the same camera height piece) it first gives the step back, as the
// game does, so the camera does not jump; across a take-off, a landing or a
// cut it does not - the body's own height carries the camera. Only a
// teleport or a respawn starts it over.
function float SteadyEye(int Prev, float T, float Z)
{
	local float E, K, DZ;

	if (PCount == 0 || PSeg[Prev] != PSeg[PHead])
		return FTarget;
	if (bFTargetDemo)
		K = Exp(-30.0 * FMax(T - PT[Prev], 0.0));
	else
		K = Exp(-10.0 * FMax(T - PT[Prev], 0.0));
	DZ = 0.0;
	if (PSegZ[Prev] != PSegZ[PHead] && PSegC[Prev] == PSegC[PHead])
	{
		DZ = Z - PZ[Prev];
		// a step taken on a mover: the mover's own rise is not his
		if (PMov[PHead] != None && PMov[PHead] == PMov[Prev])
			DZ -= PMZ[PHead] - PMZ[Prev];
	}
	E = (PES[Prev] - DZ) * K + FTarget * (1.0 - K);
	return FMax(E, -0.5 * Rec.CollisionHeight);
}

// Standing height (the class's own BaseEyeHeight); seven tenths of it in
// water, as the game sets it while he swims; and on the ground while he
// crouches - a crouching animation, or an eye height held low with his height
// not changing - the demo's own eye height, held between the ground and the
// height the game gives him while he stands up. The eye height has to be low
// as well: the game plays a crouching animation in the air, and it can still
// show in the first frame after a landing.
function float SteadyTarget(bool bAir, float St)
{
	local float B;

	B = Rec.default.BaseEyeHeight;
	bFTargetDemo = false;
	if (Rec.Region.Zone != None && Rec.Region.Zone.bWaterZone)
		return 0.7 * B;
	if (!bAir && RawEye < 0.5 * B
		&& ((Rec.Mesh != None && Rec.GetAnimGroup(Rec.AnimSequence) == 'Ducking')
			|| (RawEye < 0.4 * B && St - ZMovedT > 0.25)))
	{
		bFTargetDemo = true;
		return FClamp(RawEye, 0.0, 0.4 * B);
	}
	return B;
}

// Where mover M was at demo time St - the newest demo frame, which the clock
// passed during this frame: between where it was at the end of last frame and
// where it is now.
function vector MoverAt(Mover M, float St)
{
	local float F;

	if (M != TrackMover || FAdv <= 0.0)
		return M.Location;
	F = FClamp(1.0 - (ClockAcc + Off - St) / FAdv, 0.0, 1.0);
	return TrackLoc + (M.Location - TrackLoc) * F;
}

function PushR(float T, float VY, float VP, float BY, float BP)
{
	RHead = (RHead + 1) & 255;
	RT[RHead] = T;
	RVY[RHead] = VY;
	RVP[RHead] = VP;
	RBY[RHead] = BY;
	RBP[RHead] = BP;
	RSeg[RHead] = RSegN;
	if (RCount < 256)
		RCount++;
	LastRT = T;
}

// Moves every unwrapped yaw by whole turns. The fit reads differences, so
// nothing it shows changes.
function Rebase()
{
	local float Shift;
	local int k, i;

	Shift = 65536.0 * int(UVY / 65536.0);
	UVY -= Shift;
	for (k = 0; k < RCount; k++)
	{
		i = (RHead - k) & 255;
		RVY[i] -= Shift;
	}
	Shift = 65536.0 * int(UBY / 65536.0);
	UBY -= Shift;
	for (k = 0; k < RCount; k++)
	{
		i = (RHead - k) & 255;
		RBY[i] -= Shift;
	}
}

// =============================================================================
// The fit: a weighted straight line through the snapshots near Tau, read at
// Tau. The weight falls smoothly to nothing at Hb before Tau and Hf after it,
// so a snapshot entering or leaving never makes a jump, and the result is
// held to the range of the snapshots it used, so it never overshoots them.
// With fewer than two snapshots in reach - across a gap the demo left, say -
// it declines, and the caller joins the snapshots either side in a straight
// line instead.
// =============================================================================

function float Weight(float D, float Hb, float Hf)
{
	local float U;

	if (D < 0.0)
		U = -D / Hb;
	else
		U = D / Hf;
	if (U >= 1.0)
		return 0.0;
	U = 1.0 - U * U * U;
	return U * U * U;
}

// The camera height - Z and eye height together - from the snapshots in
// camera height piece Want, relative to snapshot Ref's. The eye height is
// EyeOf's, written out here for speed.
function bool FitC(float Tau, float Hb, float Hf, int Want, int Ref, out float OC)
{
	local float S0, S1, S2, SC, TC, LoC, HiC, D, W, Den, CV, ERef, E;
	local int k, i, N;

	LoC = 1000000.0;
	HiC = -1000000.0;
	ERef = EyeOf(Ref);
	for (k = 0; k < PCount; k++)
	{
		i = (PHead - k) & 255;
		D = PT[i] - Tau;
		if (D <= -Hb)
			break;
		if (D >= Hf || PSegC[i] != Want)
			continue;
		W = Weight(D, Hb, Hf);
		if (W <= 0.0)
			continue;
		if (bFSteady)
		{
			E = PES[i];
			if (bFLand && PSegC[i] == LandSegC && PT[i] < LandEnd)
				E += FMax(LandR - PZ[i] - E, 0.0) * LandW;
		}
		else
			E = PE[i];
		CV = (PZ[i] - PZ[Ref]) + (E - ERef);
		N++;
		S0 += W;
		S1 += W * D;
		S2 += W * D * D;
		SC += W * CV;
		TC += W * D * CV;
		LoC = FMin(LoC, CV);
		HiC = FMax(HiC, CV);
	}
	if (N < 2)
		return false;
	Den = S0 * S2 - S1 * S1;
	if (Den > 0.000001 * S0 * S2)
		OC = (S2 * SC - S1 * TC) / Den;
	else
		OC = SC / S0;
	OC = PZ[Ref] + ERef + FClamp(OC, LoC, HiC);
	return true;
}

// Snapshot i's eye height: the demo's, or Steady eye height's while that is
// in use - raised, for a ground snapshot before he settles after a landing,
// to hold the camera where he settles (see LandCheck).
function float EyeOf(int i)
{
	if (!bFSteady)
		return PE[i];
	if (bFLand && PSegC[i] == LandSegC && PT[i] < LandEnd)
		return PES[i] + FMax(LandR - PZ[i] - PES[i], 0.0) * LandW;
	return PES[i];
}

// =============================================================================
// Showing it
// =============================================================================

// Landing floor, part of Steady eye height with Smooth steps. UT lands a
// falling player only once he has sunk into the floor - the deeper the faster
// he falls - and walking lifts him back out over the next frame or two: the
// body stops a few units low and pops up. The game's own eye height gave that
// back as it gives a step; with Steady eye height the body carries the
// camera, so here the camera is held where he settles instead.
//
// LandR is the highest camera height (Z plus Steady eye height) among the
// ground piece's snapshots within two and a half demo frames of the landing.
// The ground snapshots before that one are raised to it for the camera -
// EyeOf and FitC; the eye height takes the difference, not the body - and
// until the landing the camera is kept at or above it (LowLoc). Only for a
// real landing: he comes down into it, and the sink is no deeper than a
// landing's - a little over a hundredth of the fall speed, and four units.
// Both the raise and the hold come in over a hundredth of a second from the
// moment shown at which the snapshots that decide LandR have surely arrived,
// so LandR never changes while it is used. A landing he comes into from
// below LandR - more than a unit below when the hold is in - is left as it
// is: holding it would lift him.
//
// Tau is the moment shown, J the newest snapshot at or before it, Nx the one
// after (-1: none), Hb and Hf the fit's reach. Sets bFLand and, with it,
// LandG (the landing's first ground snapshot), LandSegC, LandEnd, LandR and
// LandW (how far the raise and the hold have come in).
function LandCheck(float Tau, int J, int Nx, float Hb, float Hf)
{
	local int a, g, b, i, s, n, ka, kg, p;
	local float Ts, V, CV, MinC, LowToS, T1, C1;

	// the camera height fit carries it: with Smooth steps only
	if (!bFSteady || !bFSteps || PCount < 3)
		return;
	Ts = 2.5 * FMax(Interval(), 0.001);
	if (PAir[J] != 0)
	{
		// in the air: the next camera height piece
		if (Nx < 0)
			return;
		a = J;
		g = Nx;
		while (PSegC[g] == PSegC[J])
		{
			if (g == PHead)
				return;
			a = g;
			g = (g + 1) & 255;
		}
	}
	else
	{
		// on the ground: the first snapshot of this piece, while its raised
		// snapshots can still be in a fit's reach
		g = J;
		kg = (PHead - g) & 255;
		while (kg + 1 < PCount && PSegC[(g - 1) & 255] == PSegC[J] && PT[g] >= Tau - Ts - Hb)
		{
			g = (g - 1) & 255;
			kg++;
		}
		if (kg + 1 >= PCount || PT[g] < Tau - Ts - Hb)
			return;
		a = (g - 1) & 255;
		if (PAir[a] == 0)
			return;
	}
	// from the air onto the ground, no teleport in between
	if (PAir[g] != 0 || PSeg[g] != PSeg[a])
		return;
	// coming down into it: the latest earlier snapshot of the air piece at
	// another height is higher
	ka = (PHead - a) & 255;
	b = a;
	for (n = 0; n < 16 && ka + n + 1 < PCount; n++)
	{
		p = (b - 1) & 255;
		if (PSegC[p] != PSegC[a])
			break;
		b = p;
		if (PZ[b] != PZ[a])
			break;
	}
	if (PZ[b] <= PZ[a])
		return;
	V = (PZ[b] - PZ[a]) / FMax(PT[a] - PT[b], 0.0001);
	// where he settles, and how deep he sank before it
	LandR = PZ[g] + PES[g];
	s = g;
	MinC = FMin(LandR, PZ[a] + PES[a]);
	LowToS = MinC;
	i = g;
	while (i != PHead)
	{
		i = (i + 1) & 255;
		if (PSegC[i] != PSegC[g] || PT[i] > PT[g] + Ts)
			break;
		CV = PZ[i] + PES[i];
		MinC = FMin(MinC, CV);
		if (CV > LandR)
		{
			LandR = CV;
			s = i;
			LowToS = MinC;
		}
	}
	if (LandR - LowToS < 0.05 || LandR - LowToS > 0.012 * V + 4.0)
		return;
	// where the approach is when the hold is in (bFLand is still false, so
	// FitC reads the plain snapshots)
	T1 = PT[g] + Ts - DCurP + 0.01;
	if (T1 < PT[g])
	{
		if (!FitC(T1, Hb, Hf, PSegC[a], a, C1))
			C1 = PZ[a] + PES[a];
		if (C1 < LandR - 1.0)
			return;
	}
	LandG = g;
	LandSegC = PSegC[g];
	LandEnd = PT[s];
	LandW = FClamp((Tau - (PT[g] + Ts - DCurP)) / 0.01, 0.0, 1.0);
	bFLand = true;
}

// How far a mover under the recorder has moved between Tau and now - or, if
// he has left it, the moment he left. Added to his position at Tau, it keeps
// him standing on the mover as it is drawn now. J is the newest snapshot at or
// before Tau (the oldest, if Tau is before them all). It starts from nothing
// the frame he lands on a mover and ends at nothing where he leaves it, so it
// never jumps: landing on a moving lift, he is carried before the moment
// shown reaches the landing; leaving one, he parts from it where he left it.
function vector MoverCarry(float Tau, int J)
{
	local int F, Last, k;
	local float A;
	local Mover M;
	local vector E, T;

	// the mover J stands on, or else the next one he lands on
	F = J;
	while (PMov[F] == None)
	{
		if (F == PHead)
			return vect(0,0,0);
		F = (F + 1) & 255;
	}
	M = PMov[F];
	if (M.bDeleteMe)
		return vect(0,0,0);
	Last = F;
	while (Last != PHead && PMov[(Last + 1) & 255] == M)
		Last = (Last + 1) & 255;
	// where the mover is taken to: where it is now while he is on it, where
	// it was when he left once he has
	if (Last == PHead)
		E = M.Location;
	else
	{
		k = (Last + 1) & 255;
		E.X = PLX[k];
		E.Y = PLY[k];
		E.Z = PLZ[k];
	}
	// where it was at Tau: before he landed, where it was when he did
	T.X = PMX[F];
	T.Y = PMY[F];
	T.Z = PMZ[F];
	if (F == J)
	{
		k = (J + 1) & 255;
		if (J != Last)
		{
			A = FClamp((Tau - PT[J]) / FMax(PT[k] - PT[J], 0.000001), 0.0, 1.0);
			T.X += (PMX[k] - PMX[J]) * A;
			T.Y += (PMY[k] - PMY[J]) * A;
			T.Z += (PMZ[k] - PMZ[J]) * A;
		}
		else if (Last != PHead)
		{
			// between his last snapshot on it and his first off it
			A = FClamp((Tau - PT[J]) / FMax(PT[k] - PT[J], 0.000001), 0.0, 1.0);
			T.X += (PLX[k] - PMX[J]) * A;
			T.Y += (PLY[k] - PMY[J]) * A;
			T.Z += (PLZ[k] - PMZ[J]) * A;
		}
	}
	return E - T;
}

// The demo's own rotation at Tau, not fitted: exact at each snapshot and a
// straight line between two - a held one would step, while the position
// moves on between the demo's frames, and swing aim held on a spot about it.
function bool HeldRot(float Tau, out float OVY, out float OVP, out float OBY, out float OBP)
{
	local int k, i, J, Nx;
	local float A;

	J = -1;
	Nx = -1;
	for (k = 0; k < RCount; k++)
	{
		i = (RHead - k) & 255;
		if (RT[i] <= Tau)
		{
			J = i;
			break;
		}
		Nx = i;
	}
	if (J < 0)
	{
		if (Nx < 0)
			return false;
		J = Nx;
		Nx = -1;
	}
	OVY = RVY[J];
	OVP = RVP[J];
	OBY = RBY[J];
	OBP = RBP[J];
	if (Nx >= 0 && RSeg[Nx] == RSeg[J])
	{
		A = FClamp((Tau - RT[J]) / FMax(RT[Nx] - RT[J], 0.000001), 0.0, 1.0);
		OVY += (RVY[Nx] - RVY[J]) * A;
		OVP += (RVP[Nx] - RVP[J]) * A;
		OBY += (RBY[Nx] - RBY[J]) * A;
		OBP += (RBP[Nx] - RBP[J]) * A;
	}
	return true;
}

// =============================================================================
// Low delay (see the class header). Its channels are numbered as bits: 1 X
// and Y, 2 Z, 4 the camera height (Z and eye height together).
// =============================================================================

// Where snapshot i's velocity sits for a channel: the middle of its frame, or
// its own time where it starts the channel's piece.
function float MidOf(int i, int Chan)
{
	if ((LowNew[i] & Chan) != 0)
		return PT[i];
	return PMid[i];
}

// Snapshot i's piece in a channel.
function int LowPiece(int i, int Chan)
{
	if (Chan == 1)
		return LowXY[i];
	if (Chan == 2)
		return LowZ[i];
	return LowC[i];
}

// The snapshot after i, or -1.
function int NextP(int i)
{
	if (i == PHead)
		return -1;
	return (i + 1) & 255;
}

// The velocity path of J's piece at T, J its newest snapshot at or before T.
// The velocity runs straight from one frame's middle to the next, so the path
// bends smoothly between them; past the piece's newest middle it carries on
// at the newest velocity. OA is X and OB Y in channel 1; OA the height in 2
// and 4.
function PathAt(int Chan, int J, float T, out float OA, out float OB)
{
	local int B, N, Q;
	local float X, H;

	B = J;
	X = T - MidOf(J, Chan);
	Q = -1;
	N = NextP(J);
	if (N >= 0 && LowPiece(N, Chan) == LowPiece(J, Chan))
	{
		if (T <= PMid[N])
			Q = N;
		else
		{
			B = N;
			X = T - PMid[N];
			Q = NextP(N);
			if (Q >= 0 && LowPiece(Q, Chan) != LowPiece(N, Chan))
				Q = -1;
		}
	}
	if (Q >= 0)
		H = 2.0 * FMax(PMid[Q] - MidOf(B, Chan), 0.000001);
	if (Chan == 1)
	{
		OA = PDX[B] + PVX[B] * X;
		OB = PDY[B] + PVY[B] * X;
		if (Q >= 0)
		{
			OA += (PVX[Q] - PVX[B]) / H * X * X;
			OB += (PVY[Q] - PVY[B]) / H * X * X;
		}
		return;
	}
	if (Chan == 2)
		OA = PDZ[B] + PVZ[B] * X;
	else
		OA = PDC[B] + PVZ[B] * X;
	if (Q >= 0)
		OA += (PVZ[Q] - PVZ[B]) / H * X * X;
	OB = 0.0;
}

// How far snapshot i is off its channel's path at its own time - relative to
// the mover under him, as the path is. The camera height takes the eye height
// EyeOf gives the snapshot.
function Resid(int Chan, int i, out float RA, out float RB)
{
	local float X;
	local vector R;

	R.X = PX[i];
	R.Y = PY[i];
	R.Z = PZ[i];
	if (PMov[i] != None)
	{
		R.X -= PMX[i];
		R.Y -= PMY[i];
		R.Z -= PMZ[i];
	}
	X = PT[i] - MidOf(i, Chan);
	RB = 0.0;
	if (Chan == 1)
	{
		RA = R.X - (PDX[i] + PVX[i] * X);
		RB = R.Y - (PDY[i] + PVY[i] * X);
	}
	else if (Chan == 2)
		RA = R.Z - (PDZ[i] + PVZ[i] * X);
	else
		RA = R.Z + EyeOf(i) - (PDC[i] + PVZ[i] * X);
}

// Where J's piece sits against its path at T: how far its snapshots are off
// it, weighted as the fit weighs them - a mean over the last tenth of a
// second for X and Y, a straight line over the last twentieth for the
// heights, which a slope or the eye height moves - held to their range. With
// none in reach, J's own.
function Drift(int Chan, int J, float T, float Hf, out float OA, out float OB)
{
	local float Hb, D, W, S0, S1, S2, SA, TA, SB, LoA, HiA, LoB, HiB, RA, RB, Den;
	local int k, i, N, Want;

	Want = LowPiece(J, Chan);
	Hb = 0.05;
	if (Chan == 1)
		Hb = 0.1;
	LoA = 1000000.0;
	LoB = 1000000.0;
	HiA = -1000000.0;
	HiB = -1000000.0;
	for (k = 0; k < PCount; k++)
	{
		i = (PHead - k) & 255;
		D = PT[i] - T;
		if (D <= -Hb)
			break;
		if (D >= Hf || LowPiece(i, Chan) != Want)
			continue;
		W = Weight(D, Hb, Hf);
		if (W <= 0.0)
			continue;
		Resid(Chan, i, RA, RB);
		N++;
		S0 += W;
		S1 += W * D;
		S2 += W * D * D;
		SA += W * RA;
		TA += W * D * RA;
		SB += W * RB;
		LoA = FMin(LoA, RA);
		HiA = FMax(HiA, RA);
		LoB = FMin(LoB, RB);
		HiB = FMax(HiB, RB);
	}
	if (N == 0)
	{
		Resid(Chan, J, OA, OB);
		return;
	}
	OA = SA / S0;
	OB = SB / S0;
	if (Chan != 1 && N >= 2)
	{
		Den = S0 * S2 - S1 * S1;
		if (Den > 0.000001 * S0 * S2)
			OA = (S2 * SA - S1 * TA) / Den;
	}
	OA = FClamp(OA, LoA, HiA);
	OB = FClamp(OB, LoB, HiB);
}

// Where the mover under J's piece was at T: straight between J and the
// piece's next snapshot. Nothing off a mover.
function vector MoverPosAt(int Chan, int J, float T)
{
	local vector M;
	local int N;
	local float A;

	if (PMov[J] == None)
		return vect(0,0,0);
	M.X = PMX[J];
	M.Y = PMY[J];
	M.Z = PMZ[J];
	N = NextP(J);
	if (N < 0 || LowPiece(N, Chan) != LowPiece(J, Chan))
		return M;
	A = FClamp((T - PT[J]) / FMax(PT[N] - PT[J], 0.000001), 0.0, 1.0);
	M.X += (PMX[N] - PMX[J]) * A;
	M.Y += (PMY[N] - PMY[J]) * A;
	M.Z += (PMZ[N] - PMZ[J]) * A;
	return M;
}

// A channel's value at T from J's piece, where it was in the world then.
function PieceVal(int Chan, int J, float T, float Hf, out float OA, out float OB)
{
	local float PA, PB, DA, DB;
	local vector M;

	PathAt(Chan, J, T, PA, PB);
	Drift(Chan, J, T, Hf, DA, DB);
	M = MoverPosAt(Chan, J, T);
	if (Chan == 1)
	{
		OA = PA + DA + M.X;
		OB = PB + DB + M.Y;
		return;
	}
	OA = PA + DA + M.Z;
	OB = 0.0;
}

// A channel at Tau, J the newest snapshot at or before it and Nx the one
// after (-1: none), A how far Tau is from J to Nx. Across a new piece between
// the two - a step, a take-off or a landing, a mover under him or not - each
// side's own value at its end of the gap, joined in a straight line; across
// a teleport, J's piece carries on.
function ChanAt(int Chan, float Tau, int J, int Nx, float A, float Hf, out float OA, out float OB)
{
	local float AA, AB, BA, BB;

	if (Nx >= 0 && LowPiece(Nx, Chan) != LowPiece(J, Chan) && PSeg[Nx] == PSeg[J])
	{
		PieceVal(Chan, J, PT[J], Hf, AA, AB);
		PieceVal(Chan, Nx, PT[Nx], Hf, BA, BB);
		OA = AA + (BA - AA) * A;
		OB = AB + (BB - AB) * A;
		return;
	}
	PieceVal(Chan, J, Tau, Hf, OA, OB);
}

// The position and eye height at Tau, with the landing floor (LandCheck) and
// the mover carry (MoverCarry). Hb and Hf are the fit's reach,
// for LandCheck; the channels reach ahead of Tau up to the clock, where the
// newest snapshots are.
function bool LowLoc(float Tau, float Hb, float Hf, bool bSteps, out vector L, out float OE)
{
	local int k, i, J, Nx;
	local float A, HfL, FX, FY, FZ, CF, Spare;
	local vector C;

	J = -1;
	Nx = -1;
	for (k = 0; k < PCount; k++)
	{
		i = (PHead - k) & 255;
		if (PT[i] <= Tau)
		{
			J = i;
			break;
		}
		Nx = i;
	}
	bFLand = false;
	if (J >= 0)
		LandCheck(Tau, J, Nx, Hb, Hf);
	if (J < 0)
	{
		if (Nx < 0)
			return false;
		J = Nx;
		Nx = -1;
	}
	A = 0.0;
	if (Nx >= 0)
		A = FClamp((Tau - PT[J]) / FMax(PT[Nx] - PT[J], 0.000001), 0.0, 1.0);
	HfL = FMax(FNow - Tau, 0.25 * FMax(Interval(), 0.001));
	ChanAt(1, Tau, J, Nx, A, HfL, FX, FY);
	ChanAt(2, Tau, J, Nx, A, HfL, FZ, Spare);
	L.X = FX;
	L.Y = FY;
	L.Z = FZ;
	C = MoverCarry(Tau, J);
	L += C;
	FCarry = C;
	if (bSteps)
	{
		ChanAt(4, Tau, J, Nx, A, HfL, CF, Spare);
		OE = CF - FZ;
	}
	else
	{
		OE = EyeOf(J);
		if (Nx >= 0 && PSeg[Nx] == PSeg[J])
			OE += (EyeOf(Nx) - EyeOf(J)) * A;
	}
	// coming down into a landing: never below where he settles
	if (bFLand && Tau < PT[LandG])
		OE += FMax(LandR - (FZ + OE), 0.0) * LandW;
	return true;
}

// Low delay's aim and body turn at Tau: a curve (FitRotQ) through the demo's
// own over the last few hundredths of a second - two demo frames at least -
// and ahead up to the clock. With too few snapshots for it, the demo's own,
// straight between two (HeldRot).
function bool LowRot(float Tau, out float OVY, out float OVP, out float OBY, out float OBP)
{
	local int k, i, J, Nx;
	local float IE;

	J = -1;
	Nx = -1;
	for (k = 0; k < RCount; k++)
	{
		i = (RHead - k) & 255;
		if (RT[i] <= Tau)
		{
			J = i;
			break;
		}
		Nx = i;
	}
	if (J < 0)
	{
		if (Nx < 0)
			return false;
		J = Nx;
		Nx = -1;
	}
	IE = FMax(Interval(), 0.001);
	if (FitRotQ(Tau, FMax(0.033, 2.0 * IE), FMax(FNow - Tau, 0.25 * IE), RSeg[J], J, OVY, OVP, OBY, OBP))
		return true;
	return HeldRot(Tau, OVY, OVP, OBY, OBP);
}

// A weighted quadratic through the rotation snapshots in piece Want within Hb
// before Tau and Hf after it, read at Tau and held to the range of the values
// it used. Time is taken over Hb and every value relative to snapshot Ref's,
// so the sums stay small for a float; the equations are solved by Cramer's
// rule. It declines with fewer than three snapshots carrying real weight, or
// where they cannot tell a curve.
function bool FitRotQ(float Tau, float Hb, float Hf, int Want, int Ref, out float OVY, out float OVP, out float OBY, out float OBP)
{
	local float D, W, U, U2, S0, S1, S2, S3, S4, Det, K0, K1, K2;
	local float TA0, TA1, TA2, TB0, TB1, TB2, TC0, TC1, TC2, TD0, TD1, TD2;
	local float VA, VB, VC, VD, LoA, HiA, LoB, HiB, LoC, HiC, LoD, HiD;
	local int k, i, N;

	LoA = 100000000.0;
	LoB = 100000000.0;
	LoC = 100000000.0;
	LoD = 100000000.0;
	HiA = -100000000.0;
	HiB = -100000000.0;
	HiC = -100000000.0;
	HiD = -100000000.0;
	for (k = 0; k < RCount; k++)
	{
		i = (RHead - k) & 255;
		D = RT[i] - Tau;
		if (D <= -Hb)
			break;
		if (D >= Hf || RSeg[i] != Want)
			continue;
		W = Weight(D, Hb, Hf);
		if (W <= 0.0)
			continue;
		if (W > 0.01)
			N++;
		U = D / Hb;
		U2 = U * U;
		S0 += W;
		S1 += W * U;
		S2 += W * U2;
		S3 += W * U2 * U;
		S4 += W * U2 * U2;
		VA = RVY[i] - RVY[Ref];
		VB = RVP[i] - RVP[Ref];
		VC = RBY[i] - RBY[Ref];
		VD = RBP[i] - RBP[Ref];
		TA0 += W * VA;
		TA1 += W * U * VA;
		TA2 += W * U2 * VA;
		TB0 += W * VB;
		TB1 += W * U * VB;
		TB2 += W * U2 * VB;
		TC0 += W * VC;
		TC1 += W * U * VC;
		TC2 += W * U2 * VC;
		TD0 += W * VD;
		TD1 += W * U * VD;
		TD2 += W * U2 * VD;
		LoA = FMin(LoA, VA);
		HiA = FMax(HiA, VA);
		LoB = FMin(LoB, VB);
		HiB = FMax(HiB, VB);
		LoC = FMin(LoC, VC);
		HiC = FMax(HiC, VC);
		LoD = FMin(LoD, VD);
		HiD = FMax(HiD, VD);
	}
	if (N < 3)
		return false;
	// the first column's cofactors of [S0 S1 S2; S1 S2 S3; S2 S3 S4]
	K0 = S2 * S4 - S3 * S3;
	K1 = S1 * S4 - S3 * S2;
	K2 = S1 * S3 - S2 * S2;
	Det = S0 * K0 - S1 * K1 + S2 * K2;
	if (Det <= 0.000001 * S0 * S2 * S4)
		return false;
	OVY = RVY[Ref] + FClamp((TA0 * K0 - S1 * (TA1 * S4 - S3 * TA2) + S2 * (TA1 * S3 - S2 * TA2)) / Det, LoA, HiA);
	OVP = RVP[Ref] + FClamp((TB0 * K0 - S1 * (TB1 * S4 - S3 * TB2) + S2 * (TB1 * S3 - S2 * TB2)) / Det, LoB, HiB);
	OBY = RBY[Ref] + FClamp((TC0 * K0 - S1 * (TC1 * S4 - S3 * TC2) + S2 * (TC1 * S3 - S2 * TC2)) / Det, LoC, HiC);
	OBP = RBP[Ref] + FClamp((TD0 * K0 - S1 * (TD1 * S4 - S3 * TD2) + S2 * (TD1 * S3 - S2 * TD2)) / Det, LoD, HiD);
	return true;
}

function Place(bool bMove, bool bRot, bool bNoRoll)
{
	local float DP, DR, IE, Hf, Hb, Hfr, Hbr, NewestP, NewestR, TP, TR, OE, Now, A;
	local float OVY, OVP, OBY, OBP;
	local vector L;
	local rotator R;
	local bool bHaveL, bHaveR, bHeld, bOldCW;

	FCarry = vect(0,0,0);
	bFLand = false;
	bFStepping = Stepping();
	if (PCount == 0 || RCount == 0)
	{
		if (bCapture)
			CaptureLine(false, false, L, 0, 0, 0, 0, 0);
		return;
	}
	// At a tenth of the demo's pace: while a capture steps the demo the driver
	// is paused and the clock adds nothing (Observe), and the pace is the step.
	A = FAdv;
	if (bFStepping)
	{
		A = 0.0;
		if (bWasStepping)
			A = FClamp(StepNow() - LastStepNow, 0.0, 0.1);
		LastStepNow = StepNow();
	}
	DCurP += FClamp(DelayPos() - DCurP, -0.1 * A, 0.1 * A);
	DCurR += FClamp(FMin(DelayRot(), DCurP) - DCurR, -0.1 * A, 0.1 * A);
	DP = DCurP;
	DR = DCurR;
	IE = FMax(Interval(), 0.001);

	// ---- the moments shown
	// A frame-locked capture makes each rendered frame one exact demo step, and
	// the clock is the demo time it has read to (StepNow): the moment of the
	// demo the frame is drawn with.
	if (bFStepping)
	{
		Now = StepNow() - T0;
		StarveAdv = 0.0;
	}
	else
	{
		// The capture has just stopped. While it stepped the demo the driver was
		// paused, and a paused driver adds nothing to the clock here (Observe):
		// it is where it was when the capture began, the whole of it behind. Left
		// to close that gap at its own gentle pace, he would stand still after a
		// capture and then run to catch up - for 0.7 s after one of three
		// seconds, by the mirror of this code; not seen in a game. Taken back to
		// what the demo says, he carries on from where the capture left him.
		if (bWasStepping)
		{
			Off = LastSpt - T0 - ClockAcc;
			OffEst = Off;
			CurMax = Off;
			PrevMax = Off;
			BucketAcc = 0.0;
			StarveAdv = 0.0;
			FNote = FNote $ "relock,";
		}
		Now = ClockAcc + Off;
	}
	bWasStepping = bFStepping;
	FNow = Now;
	TP = Now - DP;
	NewestP = PT[PHead];
	if (TP > NewestP)
	{
		// Past the newest snapshot: hold there. A gap in the demo resolves itself
		// when its next frame arrives. Held on for a quarter second while demo
		// frames keep coming, the clock itself is off: take it back to what the
		// demo says. Holding keeps that from ever showing as a jump back.
		TP = NewestP;
		if (!bFStepping)
			StarveAdv += FStep;
		if (StarveAdv > 0.25)
		{
			Off = LastSpt - T0 - ClockAcc;
			OffEst = Off;
			CurMax = Off;
			PrevMax = Off;
			BucketAcc = 0.0;
			StarveAdv = 0.0;
			FNote = FNote $ "relock,";
		}
	}
	else
		StarveAdv = 0.0;
	if (bHaveTau && TP < TauP)
		TP = TauP;
	// The aim is shown at the movement's moment, so the view is a pose he
	// really had: aimed from where he stood then. At another moment it would
	// be drawn from where he was a little before or after he aimed, and aim
	// he holds on one spot would slide off it while he moves - by his speed
	// times the difference. Rotation without Movement shows it at its own,
	// shorter delay: the position is then the demo's own. From the clock, not
	// from TP: TP holds while the recorder stands still and its snapshots come
	// only now and then, and a turn on the spot must not hold with it.
	if (bMove)
		TR = Now - DP;
	else
		TR = Now - DR;
	NewestR = RT[RHead];
	if (TR > NewestR)
		TR = NewestR;
	if (bHaveTau && TR < TauR)
		TR = TauR;
	TauP = TP;
	TauR = TR;
	bHaveTau = true;

	// ---- the fits: the window reaches back twice as far as it reaches ahead
	// (LandCheck reads these; Low delay's own channels reach to the clock)
	Hf = FMax(DP - IE, 2.0 * IE);
	Hb = FMax(2.0 * Hf, 0.04);
	bHaveL = LowLoc(TP, Hb, Hf, bFSteps, L, OE);
	// the aim's own reach, wherever its moment is
	Hfr = FMax(DR - IE, 1.5 * IE);
	Hbr = FMax(2.0 * Hfr, 0.02);
	bHaveR = LowRot(TR, OVY, OVP, OBY, OBP);
	// Movement without Rotation: the demo's own aim, not fitted, from the
	// movement's moment
	bHeld = false;
	if (bMove && !bRot)
		bHeld = HeldRot(TR, OVY, OVP, OBY, OBP);

	if (bCapture)
	{
		if (bHeld)
			FNote = FNote $ "held,";
		CaptureLine(bHaveL, bHaveR, L, OE, OVY, OVP, OBY, OBP);
	}

	// ---- movement
	if (bMove && bHaveL)
	{
		// Placed with world collision off: the fit can sit a fraction of a unit
		// inside a wall the snapshots touched, and a refused move would leave
		// the demo's own value showing for a frame.
		bOldCW = Rec.bCollideWorld;
		Rec.bCollideWorld = false;
		Rec.SetLocation(L);
		Rec.bCollideWorld = bOldCW;
		WLoc = Rec.Location;
		bWroteLoc = true;
		Rec.EyeHeight = OE;
		// The recorder's own update moves EyeHeight towards BaseEyeHeight plus
		// ShakeVert, and udemo sets BaseEyeHeight to EyeHeight at the start of
		// every frame, and clears ShakeVert, so that the update keeps the demo's
		// value. Set so here as well, it keeps ours, should that update ever
		// come after this one.
		Rec.BaseEyeHeight = OE;
		Rec.ShakeVert = 0.0;
		WEye = Rec.EyeHeight;
		bWroteEye = true;
	}
	else if (!bMove && (bWroteLoc || bWroteEye))
		ReleaseMove();
	// A UTPure-style player whose own view copy is no longer drawn (RunFrame)
	// shows EyeHeight and ViewRotation: the eye height, not smoothed, as its
	// copy has it now. (Its aim, not smoothed, is held below.)
	if (!bMove && bRot && bVRPawn && bHaveRawEye)
	{
		Rec.EyeHeight = RawEye;
		Rec.BaseEyeHeight = RawEye;
		Rec.ShakeVert = 0.0;
	}

	// ---- rotation (roll stays the demo's unless it is held level)
	if ((bRot && bHaveR) || bHeld)
	{
		R = Rec.ViewRotation;
		R.Yaw = int(OVY) & 65535;
		R.Pitch = int(OVP) & 65535;
		if (bNoRoll)
			R.Roll = 0;
		Rec.ViewRotation = R;
		R = Rec.Rotation;
		R.Yaw = int(OBY) & 65535;
		R.Pitch = int(OBP) & 65535;
		Rec.SetRotation(R);
		WVP = Rec.ViewRotation.Pitch;
		WVY = Rec.ViewRotation.Yaw;
		WBP = Rec.Rotation.Pitch;
		WBY = Rec.Rotation.Yaw;
		bWroteRot = true;
	}
	else
	{
		if (!bRot && bWroteRot)
			ReleaseRot();
		// udemo works the replayed kick into the roll again every frame
		if (bNoRoll && Rec.ViewRotation.Roll != 0)
		{
			R = Rec.ViewRotation;
			R.Roll = 0;
			Rec.ViewRotation = R;
		}
	}

	if ((bMove && bHaveL) || (bRot && bHaveR) || bHeld)
		FollowTrailers();
}

// Movement turned off with the demo still going: the demo's own position back.
function ReleaseMove()
{
	local bool bOldCW;

	if (bWroteLoc && bHaveRawLoc && Rec.Location == WLoc)
	{
		bOldCW = Rec.bCollideWorld;
		Rec.bCollideWorld = false;
		Rec.SetLocation(RawLoc);
		Rec.bCollideWorld = bOldCW;
	}
	if (bWroteEye && bHaveRawEye && Rec.EyeHeight == WEye)
	{
		Rec.EyeHeight = RawEye;
		Rec.BaseEyeHeight = RawEye;
	}
	bWroteLoc = false;
	bWroteEye = false;
	FollowTrailers();
}

function ReleaseRot()
{
	local rotator R;

	if (bHaveRawRot)
	{
		if (Rec.ViewRotation.Pitch == WVP && Rec.ViewRotation.Yaw == WVY)
		{
			R = Rec.ViewRotation;
			R.Pitch = RawVP;
			R.Yaw = RawVY;
			Rec.ViewRotation = R;
		}
		if (Rec.Rotation.Pitch == WBP && Rec.Rotation.Yaw == WBY)
		{
			R = Rec.Rotation;
			R.Pitch = RawBP;
			R.Yaw = RawBY;
			Rec.SetRotation(R);
		}
	}
	bWroteRot = false;
	FollowTrailers();
}

// IG+ keeps an eye height model of its own, which the recorder's update runs:
// a sudden rise of the body, and any change of BaseEyeHeight, it takes into
// an offset it gives back over a moment. Coming after a write, that update
// would take the written changes for those - and pull the eye height away
// from what was written, which the next frame would read back. Left with the
// position and BaseEyeHeight as written and nothing to give back, it keeps
// the eye height as written. Before a write it changes nothing that is read.
// Its shake term is cleared with it, as udemo clears it every frame. In water
// it hands over to the game's own model, which also reads where he was when
// the frame began - that cannot be set from here.
function CalmOwnEye()
{
	Rec.ShakeVert = 0.0;
	Rec.SetPropertyText("EyeHeightOffset", "0");
	Rec.SetPropertyText("OldZ", string(Rec.Location.Z));
	Rec.SetPropertyText("OldBaseEyeHeight", string(Rec.BaseEyeHeight));
	Rec.SetPropertyText("OldShakeVert", "0");
}

// Effects that trail the recorder - the shield belt, powerup glows - follow it
// in their own physics, which may already have run this frame. Put them where
// that physics puts them, on the pose just written.
function FollowTrailers()
{
	local Actor A;

	if (Rec == None)
		return;
	foreach Rec.ChildActors(class'Actor', A)
	{
		if (A.Physics != PHYS_Trailer)
			continue;
		if (A.bTrailerPrePivot)
			A.SetLocation(Rec.Location + A.PrePivot);
		else
			A.SetLocation(Rec.Location);
		if (A.bTrailerSameRotation)
			A.SetRotation(Rec.Rotation);
	}
}

event Destroyed()
{
	Release();
	if (Late != None && !Late.bDeleteMe)
		Late.Destroy();
	Super.Destroyed();
}

// =============================================================================
// Capture: one log line per frame with everything the demo gave the recorder
// and what was made of it. For analysis - see ToggleCapture.
// =============================================================================

function ToggleCapture()
{
	if (bCapture)
	{
		bCapture = false;
		Log("BCREC end frames=" $ CapFrame);
		Say("Recorder capture stopped -" @ CapFrame @ "frames written to the log");
		return;
	}
	if (!FindRecorder())
	{
		Say("Recorder capture needs a demo recorded by a player (a client demo)");
		return;
	}
	bCapture = true;
	CapFrame = 0;
	Log("BCREC begin version=" $ "UTMovieMaker"
		@ "demo=" $ NoSpaces(DemoLabel())
		@ "recorder=" $ Rec.Class.Name
		@ "lockon=" $ Spec.bLockOn
		@ "move=" $ (default.bSmoothRecorder && default.bRecMovement)
		@ "rot=" $ (default.bSmoothRecorder && default.bRecRotation)
		@ "steps=" $ (default.bSmoothRecorder && default.bRecMovement && default.bRecSteps)
		@ "steady=" $ (default.bSmoothRecorder && default.bRecMovement && default.bRecSteadyEye)
		@ "noroll=" $ (default.bSmoothRecorder && default.bRecNoRoll)
		@ "low=" $ LowOn()
		@ "frames=" $ FClamp(default.RecLowFrames, 1.0, 4.0)
		@ "viewcopy=" $ bVRPawn
		@ "native=" $ Spec.Driver.GetPropertyText("SmoothRecorderMovement")
		@ "mode=" $ Spec.Driver.PlayBackMode
		@ "speed=" $ Spec.Driver.mySpeed
		@ "netfreq=" $ Rec.NetUpdateFrequency);
	Log("BCREC cols f dt ltime tdil spd paused seek spt frame new note lx ly lz lfresh velx vely velz phys base eye efresh vwp vwy vwr rfresh dvp dvy bdp bdy bdr role"
		@ "vt bv camt play clk taup taur ox oy oz oe ovp ovy obp oby dpos drot irec rate stp bz cz tcz ord beye vr steps steady ftgt anim lown land lr"
		@ "low lowf gspd sord sown wpn wanim wfr fire afire shake ammo");
	Say("Recorder capture started - one line per frame goes to the log (BCREC).");
}

function CaptureLine(bool bHaveL, bool bHaveR, vector L, float OE, float OVY, float OVP, float OBY, float OBP)
{
	local string S, BaseName;
	local Actor A;

	CapFrame++;
	BaseName = "None";
	if (Rec.Base != None)
		BaseName = string(Rec.Base.Name);
	S = "BCREC" @ CapFrame
		@ FDelta
		@ Level.TimeSeconds
		@ Level.TimeDilation
		@ Spec.Driver.mySpeed
		@ Spec.Driver.IsPaused()
		@ Spec.SeekTick
		@ LastSpt
		@ LastFrame
		@ Bit(bFNew)
		@ NoteText();
	S = S @ (FLoc.X + FTickCarry.X) @ (FLoc.Y + FTickCarry.Y) @ (FLoc.Z + FTickCarry.Z) @ Bit(bFLocFresh)
		@ FVel.X @ FVel.Y @ FVel.Z
		@ Txt(Rec.GetPropertyText("Physics"))
		@ BaseName
		@ FEye @ Bit(bFEyeFresh);
	S = S @ FView.Pitch @ FView.Yaw @ FView.Roll @ Bit(bFRotFresh)
		@ Txt(Rec.GetPropertyText("DemoViewPitch")) @ Txt(Rec.GetPropertyText("DemoViewYaw"))
		@ FBody.Pitch @ FBody.Yaw @ FBody.Roll
		@ Txt(Rec.GetPropertyText("Role"));
	S = S @ ViewName() @ Bit(Spec.bBehindView);
	// camt and clk: the camera's clock and this one's, each as in use - while a
	// frame-locked capture steps the demo both are the capture's own time (the
	// camera's from before the frame's step where the core has its update first)
	S = S @ "- -";
	if (bFStepping)
		S = S @ StepNow() @ (TauP + T0) @ (TauR + T0);
	else
		S = S @ (ClockAcc + Off + T0) @ (TauP + T0) @ (TauR + T0);
	if (bHaveL)
		S = S @ L.X @ L.Y @ L.Z @ OE;
	else
		S = S @ "- - - -";
	if (bHaveR)
		S = S @ OVP @ OVY @ OBP @ OBY;
	else
		S = S @ "- - - -";
	S = S @ DCurP @ DCurR @ Interval() @ RateFix @ Bit(bFStepping);
	if (Rec.Base != None)
		S = S @ Rec.Base.Location.Z;
	else
		S = S @ "-";
	// ord: the recorder has had its update this frame - its bTicked has caught
	// up with this actor's, which updated earlier in the frame. lown: the
	// recorder owns the actor this runs from. land: a landing floor is held
	// (see LandCheck), lr its height. low: Low delay is in use, lowf its
	// frames behind. gspd: the game speed the last read took the demo's
	// velocity at (see GameSpeed).
	S = S @ FCarry.Z @ FTickCarry.Z @ Bit(Rec.bTicked == bTicked) @ FBaseEye @ FVR @ Bit(bFSteps)
		@ Bit(bFSteady) @ FTarget @ AnimText() @ Bit(Late != None && Late.Owner == Rec);
	if (bFLand)
		S = S @ "1" @ LandR;
	else
		S = S @ "0 -";
	S = S @ Bit(bFLow) @ FClamp(default.RecLowFrames, 1.0, 4.0) @ FGameSpd;
	// sord: a frame-locked capture's actor has had its update this frame, before
	// the actor this runs from; sown: it owns that actor (see OrderLate)
	A = StepActor();
	S = S @ Bit(A != None && Late != None && A.bTicked == Late.bTicked)
		@ Bit(A != None && Late != None && Late.Owner == A);
	Log(S @ WeaponText());
}

// For finding his shots in a capture: his weapon, the animation it plays and
// how far in, the fire buttons, the view kick's timer (the game starts it for a
// shot, and for a hit) and the ammo left.
function string WeaponText()
{
	local Weapon W;
	local string S;

	W = Rec.Weapon;
	if (W == None)
		S = "None - -";
	else
		S = string(W.Class.Name) @ Txt(string(W.AnimSequence)) @ W.AnimFrame;
	S = S @ Rec.bFire @ Rec.bAltFire @ Rec.shaketimer;
	if (W != None && W.AmmoType != None)
		return S @ W.AmmoType.AmmoAmount;
	return S @ "-";
}

// The recorder's animation group - Steady eye height reads it for crouching.
function string AnimText()
{
	if (Rec.Mesh == None)
		return "-";
	return Txt(string(Rec.GetAnimGroup(Rec.AnimSequence)));
}

// What the demo spectator is looking through: the recorder, the camera, a
// point - or itself.
function string ViewName()
{
	if (Spec.ViewTarget == None)
		return "self";
	if (Spec.ViewTarget == Rec)
		return "recorder";
	return string(Spec.ViewTarget.Class.Name);
}

function string DemoLabel()
{
	return Level.Title;
}

function string NoSpaces(string S)
{
	local int i;

	i = InStr(S, " ");
	while (i >= 0)
	{
		S = Left(S, i) $ "_" $ Mid(S, i + 1);
		i = InStr(S, " ");
	}
	return S;
}

function string NoteText()
{
	if (FNote == "")
		return "-";
	return Left(FNote, Len(FNote) - 1);
}

// A capture column is never empty - an empty one would shift every column after it.
function string Txt(string S)
{
	if (S == "")
		return "-";
	return S;
}

function string Bit(bool B)
{
	if (B)
		return "1";
	return "0";
}

function Say(string Msg)
{
	Log("UTMovieMaker:" @ Msg);
}

// Two lines for the Advanced window: what was measured about this demo's
// recorder, and anything that changes what is shown.
function RecInfo(out string A, out string B)
{
	local bool bMove, bRot;
	local string F, M, R, Fr;
	local string Need[2];
	local int N;

	A = "";
	B = "";
	if (LinkedRecorder() == None)
	{
		A = "No recorder here: only a demo recorded by a player has one.";
		return;
	}
	bMove = default.bSmoothRecorder && default.bRecMovement;
	bRot = default.bSmoothRecorder && default.bRecRotation;
	if (bDelaySet && IRec > 0.0)
	{
		F = "Recorded at about" @ int(1.0 / IRec + 0.5) @ "fps";
		M = string(int(DelayPos() * 1000.0 + 0.5));
		R = string(int(FMin(DelayRot(), DelayPos()) * 1000.0 + 0.5));
		// Low delay's frames behind, after the delay
		if (LowOn())
		{
			Fr = FramesText(FClamp(default.RecLowFrames, 1.0, 4.0));
			if (Fr == "1")
				Fr = " (1 frame)";
			else
				Fr = " (" $ Fr @ "frames)";
		}
		// the delays in use, as Place picks the aim's moment
		if (bMove)
			A = F $ ": movement and aim shown" @ M @ "ms behind" $ Fr $ ".";
		else if (bRot)
			A = F $ ": aim shown" @ R @ "ms behind" $ Fr $ ".";
		else
			A = F $ ".";
	}
	else if (bPrimed)
		A = "Measuring the demo's frame rate - it takes the first 32 demo frames.";
	else
		A = "Not measured yet: it is measured while something is smoothed.";
	// the ticked boxes that do nothing without Movement, in the window's order
	if (!default.bRecMovement)
	{
		if (default.bRecSteps)
		{
			Need[N] = "Smooth steps";
			N++;
		}
		if (default.bRecSteadyEye)
		{
			Need[N] = "Steady eye height";
			N++;
		}
	}
	if (!default.bSmoothRecorder)
		B = "Smooth the recorder is off on the Movie Maker tab.";
	else if (!default.bRecMovement && default.bRecRotation)
		B = "Without Movement, aim held on a spot drifts off it while he moves.";
	else if (N == 1)
		B = Need[0] @ "needs Movement.";
	else if (N == 2)
		B = Need[0] @ "and" @ Need[1] @ "need Movement.";
	else if (!default.bRecMovement && !default.bRecRotation && !default.bRecNoRoll)
		B = "Nothing is ticked above.";
	else if (bVRPawn && (default.bRecMovement || default.bRecRotation))
		B = "IG+ (UTPure-style) demo: its own view is replaced by the smoothed one.";
}

// A number of frames as it reads best: "2", "1.5". The Advanced window's box
// shows Frames behind this way too.
static function string FramesText(float F)
{
	local string S;

	S = string(F);
	if (InStr(S, ".") < 0)
		return S;
	while (Right(S, 1) == "0")
		S = Left(S, Len(S) - 1);
	if (Right(S, 1) == ".")
		S = Left(S, Len(S) - 1);
	return S;
}

// Reset Defaults on the Settings tab: the recorder box and everything in its
// Advanced window.
static function ResetSmoothing()
{
	default.bSmoothRecorder = true;
	default.bRecMovement = true;
	default.bRecRotation = true;
	default.bRecSteps = true;
	default.bRecSteadyEye = true;
	default.bRecNoRoll = true;
	default.RecLowFrames = 3.0;
	StaticSaveConfig();
}

defaultproperties
{
	bSmoothRecorder=True
	bRecMovement=True
	bRecRotation=True
	bRecSteps=True
	bRecSteadyEye=True
	bRecNoRoll=True
	RecLowFrames=3.000000
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	PHead=-1
	RHead=-1
	RateFix=1.000000
}
