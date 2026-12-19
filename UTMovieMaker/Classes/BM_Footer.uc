//=============================================================================
// BM_Footer - the strip at the bottom of the UTMovieMaker window: the demo's
// timeline and its buttons, under every tab.
//
// On its own it is the demo's timeline, -15s, Pause and +15s, through udemo:
// the position read from udemo's driver, a seek asked for as typing "seekto"
// in the console does (the two jumps too, from where the demo is), the pause
// set on udemo's spectator.
//
// A camera path tool can add to it, unasked. Each frame the footer looks for
// an actor in the level that publishes the timeline's state as plain values
// (TimelineSpanOn, TimelineSpanA, TimelineSpanB, TimelineRun - read by name,
// so no class of another package is named here). While one does, the path's
// span is drawn on the bar as a line with its sweep, and the row gains Play
// Camera and Seek Point 1, which summon the keybind actions it names
// (TimelinePlay, TimelineSeek); Pause then goes through it too
// (TimelinePause), as it knows states the plain pause does not. Without one, nothing of this shows: the footer is the
// timeline and its three buttons alone.
//
// While a take records, nothing here is enabled: a seek or a pause would be
// in the frames. With no demo playing the strip is not shown at all and the
// tabs take its room (BM_Client.BeforePaint asks InDemo).
//=============================================================================
class BM_Footer extends UWindowDialogClientWindow;

var UWindowSmallButton PauseBtn, PlayBtn, SeekBtn;
var UWindowSmallButton BackBtn, FwdBtn;   // -15s and +15s, either side of Pause
var UWindowSmallCloseButton CloseBtn;
var BM_TabButton PlayStuck;   // PlayBtn, as the button type that can be held down

// ---- the timeline ----
var bool  bDragging;
var float DragFrac;        // 0..1 while dragging, shown instead of the live position
var bool  bHoldFrac;       // keep showing the requested spot until the seek lands
var float TrackL, TrackR;  // the track's extent, worked out each paint
var float Marker;          // 0..1 mouse position over the bar, -1 when away

// The bar's row: 2..22, the buttons under it from 24.
const BARY     = 2;
const BARH     = 20;
const BARINSET = 2;
var color ColText, ColTrack, ColFill, ColFillSeek;

// ---- a path tool's span on the bar, and its sweep ----
const SPANH      = 4;
const SNAKELEN   = 20.0;   // one band, tail to head
const SNAKEGAP   = 24.0;   // from one band's head to the next band's tail
const SWEEPFAST  = 60.0;   // units a second while the camera moves
const SWEEPWAIT  = 24.0;   // ...while it waits at its first point - right to left
const SWEEPIDLE  = 18.0;   // ...while it stands by
const SWEEPSTEPS = 5;      // shades from the span's orange up to white
var color ColSpan, ColHead;
var float SweepOffset;
var int   SweepState;      // the tool's TimelineRun

// ---- the path tool, when there is one ----
var Actor  Tool;           // the actor publishing the timeline's state
var float  NextLook;       // when to look for one again (real time)
var float  RealNow;        // real seconds, from Tick
var bool   bToolRow;       // the row has the tool's buttons

function Created()
{
	Super.Created();
	WinHeight = 44;
	Marker = -1.0;

	PauseBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 4, 24, 60, 16));
	PauseBtn.SetText("Pause");
	PauseBtn.SetFont(F_Normal);
	PauseBtn.SetHelpText("Pause or unpause the demo.");

	BackBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 4, 24, 40, 16));
	BackBtn.SetText("-15s");
	BackBtn.SetFont(F_Normal);
	BackBtn.SetHelpText("Back 15 seconds.");

	FwdBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 4, 24, 40, 16));
	FwdBtn.SetText("+15s");
	FwdBtn.SetFont(F_Normal);
	FwdBtn.SetHelpText("Forward 15 seconds.");

	PlayStuck = BM_TabButton(CreateControl(class'BM_TabButton', 68, 24, 84, 16));
	PlayBtn = PlayStuck;
	PlayBtn.SetText("Play Camera");
	PlayBtn.SetFont(F_Normal);
	PlayBtn.SetHelpText("Plays the camera along the path, as its Play keybind does. Pressed while the camera runs.");

	SeekBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 156, 24, 76, 16));
	SeekBtn.SetText("Seek Point 1");
	SeekBtn.SetFont(F_Normal);
	SeekBtn.SetHelpText("Seeks to the path's first point and plays the camera from there, as its Seek keybind does.");

	PlayBtn.HideWindow();
	SeekBtn.HideWindow();

	// Close at the right edge (see Resized), in front of the other buttons.
	CloseBtn = UWindowSmallCloseButton(CreateControl(class'UWindowSmallCloseButton', 4, 24, 48, 16));
	CloseBtn.bAlwaysOnTop = true;
	CloseBtn.SetFont(F_Normal);

	ColText.R     = 0;   ColText.G     = 0;   ColText.B     = 0;
	ColTrack.R    = 40;  ColTrack.G    = 40;  ColTrack.B    = 40;
	ColFill.R     = 40;  ColFill.G     = 110; ColFill.B     = 200;
	ColFillSeek.R = 160; ColFillSeek.G = 75;  ColFillSeek.B = 0;
	ColSpan.R = 255; ColSpan.G = 175; ColSpan.B = 83;
	ColHead.R = 255; ColHead.G = 255; ColHead.B = 255;
}

// ---------------------------------------------------------------- udemo --

// A demo is playing: the footer is wanted.
function bool InDemo()
{
	return Spec() != None;
}

function DemoPlaybackSpec Spec()
{
	local DemoPlaybackSpec S;

	S = DemoPlaybackSpec(GetPlayerOwner());
	if (S == None || S.Driver == None)
		return None;
	return S;
}

function float StartTime()
{
	if (Spec() == None)
		return 0.0;
	return Spec().Driver.GetStartTime();
}

// The playable length and position, from the demo's own start time: a demo
// whose clock begins at 40s still fills the bar from end to end.
function float PlayLength()
{
	if (Spec() == None)
		return 1.0;
	return FMax(1.0, Spec().Driver.GetTotalTime() - StartTime());
}

function float PlayPos()
{
	if (Spec() == None)
		return 0.0;
	return FClamp(Spec().Driver.GetCurrentTime() - StartTime(), 0.0, PlayLength());
}

// From the seek command to the tick that closes it (udemo's SeekTick).
function bool Seeking()
{
	return Spec() != None && (Spec().SeekTick > 0 || Spec().bSeeking);
}

function bool Paused()
{
	return GetPlayerOwner() != None && GetPlayerOwner().Level.Pauser != "";
}

// A take is recording: the footer leaves the demo alone.
function bool Taking()
{
	local MM_Core R;

	if (GetPlayerOwner() == None)
		return false;
	foreach GetPlayerOwner().AllActors(class'MM_Core', R)
		return R.bRecording;
	return false;
}

// One second short of the end: udemo ignores a target past it.
function SeekFrac(float F)
{
	local float T;

	if (Spec() == None || Seeking())
		return;
	T = StartTime() + FClamp(F, 0.0, 1.0) * PlayLength();
	T = FClamp(T, StartTime(), StartTime() + PlayLength() - 1.0);
	GetPlayerOwner().ConsoleCommand("seekto" @ T);
}

// From where the demo is, by D seconds, as a click on the bar there would.
function SeekBy(float D)
{
	if (Spec() == None || Seeking() || Taking())
		return;
	DragFrac = FClamp((PlayPos() + D) / PlayLength(), 0.0, 1.0);
	bHoldFrac = true;
	SeekFrac(DragFrac);
}

function TogglePause()
{
	if (Spec() == None)
		return;
	if (Tool != None)
		ToolAction("TimelinePause");
	else
		Spec().SetPause(!Paused());
}

// ---------------------------------------------------------- the path tool --

// The actor that publishes the timeline's state, looked for twice a second
// while there is none, and let go when it goes.
function FindTool()
{
	local Actor A;

	if (Tool != None && (Tool.bDeleteMe || Tool.Level != GetPlayerOwner().Level))
		Tool = None;
	if (Tool != None || RealNow < NextLook || GetPlayerOwner() == None)
		return;
	NextLook = RealNow + 0.5;
	foreach GetPlayerOwner().AllActors(class'Actor', A)
	{
		if (A.GetPropertyText("TimelineRun") == "")
			continue;
		Tool = A;
		return;
	}
}

function bool ToolSpan(out float A, out float B)
{
	if (Tool == None || Tool.GetPropertyText("TimelineSpanOn") != "1")
		return false;
	A = FClamp(float(Tool.GetPropertyText("TimelineSpanA")), 0.0, 1.0);
	B = FClamp(float(Tool.GetPropertyText("TimelineSpanB")), A, 1.0);
	return true;
}

function int ToolRun()
{
	if (Tool == None)
		return 0;
	return int(Tool.GetPropertyText("TimelineRun"));
}

// One of the keybind actions the tool names (Which: the property naming it).
function ToolAction(string Which)
{
	local string A;

	if (Tool == None || GetPlayerOwner() == None)
		return;
	A = Tool.GetPropertyText(Which);
	if (A != "" && InStr(A, " ") < 0)
		GetPlayerOwner().ConsoleCommand("summon" @ A);
}

// ------------------------------------------------------------- the timeline --
// Painted rather than a slider: the stock slider reports every step of a
// drag, and each report would be a seek. Here the handle follows the mouse
// and one seek is asked for, on release.
function float TimelineFrac()
{
	if (bDragging || bHoldFrac)
		return DragFrac;
	if (Spec() == None)
		return 0.0;
	return FClamp(PlayPos() / PlayLength(), 0.0, 1.0);
}

function float FracFromX(float X)
{
	if (TrackR - TrackL <= 0.0)
		return 0.0;
	return FClamp((X - TrackL) / (TrackR - TrackL), 0.0, 1.0);
}

function bool OnTrack(float X, float Y)
{
	return Y >= BARY && Y <= BARY + BARH && X >= TrackL && X <= TrackR;
}

function LMouseDown(float X, float Y)
{
	Super.LMouseDown(X, Y);
	if (Spec() == None || Seeking() || Taking() || !OnTrack(X, Y))
		return;
	// anywhere on the track grabs it: click and drag are one gesture
	bDragging = true;
	DragFrac = FracFromX(X);
	Root.CaptureMouse(Self);
}

function MouseMove(float X, float Y)
{
	Super.MouseMove(X, Y);
	if (bDragging)
		DragFrac = FracFromX(X);
	if (bDragging || OnTrack(X, Y))
		Marker = FracFromX(X);
	else
		Marker = -1.0;
}

function MouseLeave()
{
	Super.MouseLeave();
	Marker = -1.0;
}

function LMouseUp(float X, float Y)
{
	Super.LMouseUp(X, Y);
	if (!bDragging)
		return;
	bDragging = false;
	Root.bMouseCapture = False;
	if (Spec() == None || Seeking() || Taking())
		return;
	DragFrac = FracFromX(X);
	bHoldFrac = true;   // the handle stays there until the seek lands
	SeekFrac(DragFrac);
}

// The wheel over the footer does nothing, and goes no further.
function bool MouseWheelDown(float Delta)
{
	return True;
}

function bool MouseWheelUp(float Delta)
{
	return True;
}

function string Clock(float T)
{
	local int M, S;

	if (T < 0)
		T = 0;
	M = int(T) / 60;
	S = int(T) % 60;
	if (S < 10)
		return M $ ":0" $ S;
	return M $ ":" $ S;
}

// The read-out centred on the bar: where the demo is, then its length - or,
// with the mouse over the bar, the time under it, in yellow. A one-pixel
// shadow keeps it readable over the filled and the empty part alike.
function DrawBarText(Canvas C, string L, string R, bool bHot)
{
	local float WL, WR, H, HR, X0, Y0;

	C.Font = Root.Fonts[F_Bold];
	TextSize(C, L, WL, H);
	TextSize(C, R, WR, HR);
	X0 = int((TrackL + TrackR - (WL + WR)) / 2);
	Y0 = int(BARY + (BARH - H) / 2);

	C.DrawColor.R = 0; C.DrawColor.G = 0; C.DrawColor.B = 0;
	ClipText(C, X0 + 1, Y0 + 1, L);
	ClipText(C, X0 + WL + 1, Y0 + 1, R);

	C.DrawColor.R = 255; C.DrawColor.G = 255; C.DrawColor.B = 255;
	ClipText(C, X0, Y0, L);
	if (bHot)
	{
		C.DrawColor.R = 255; C.DrawColor.G = 220; C.DrawColor.B = 0;
	}
	ClipText(C, X0 + WL, Y0, R);
	C.Font = Root.Fonts[F_Normal];
}

function PaintTimeline(Canvas C)
{
	local float Len, F, InnerW, InnerH, SpanA, SpanB, X0, X1, SL, SW, SY;
	local Texture T;
	local bool bHot;

	TrackL = 4;
	TrackR = WinWidth - 4;
	if (TrackR <= TrackL)
		return;
	if (Spec() == None)
	{
		C.Font = Root.Fonts[F_Normal];
		C.DrawColor = ColText;
		ClipText(C, 4, 6, "No demo playing.");
		return;
	}

	T = Texture'UWindow.WhiteTexture';
	InnerW = (TrackR - TrackL) - 2 * BARINSET;
	InnerH = BARH - 2 * BARINSET;
	Len = PlayLength();
	F = TimelineFrac();

	DrawMiscBevel(C, TrackL, BARY, TrackR - TrackL, BARH, LookAndFeel.Misc, 2);
	C.DrawColor = ColTrack;
	DrawStretchedTexture(C, TrackL + BARINSET, BARY + BARINSET, InnerW, InnerH, T);
	// orange while a seek runs: the game is about to stop while udemo rebuilds the world
	if (Seeking())
		C.DrawColor = ColFillSeek;
	else
		C.DrawColor = ColFill;
	DrawStretchedTexture(C, TrackL + BARINSET, BARY + BARINSET, InnerW * F, InnerH, T);

	// a path tool's span: a line along the bottom edge, a square dot if too short to see
	if (ToolSpan(SpanA, SpanB))
	{
		X0 = TrackL + BARINSET + InnerW * SpanA;
		X1 = TrackL + BARINSET + InnerW * SpanB;
		SL = X0;
		SW = X1 - X0;
		if (SW < SPANH)
		{
			SL = (X0 + X1) / 2 - SPANH / 2;
			SW = SPANH;
		}
		SY = BARY + BARINSET + InnerH - SPANH;
		C.DrawColor = ColSpan;
		DrawStretchedTexture(C, SL, SY, SW, SPANH, T);
		if (SweepState > 0)
			DrawSweep(C, SL, SY, SW, T, SweepState == 3);
	}

	bHot = Marker >= 0.0 && !Seeking();
	if (Seeking())
		DrawBarText(C, "SEEKING " $ Clock(TimelineFrac() * Len) $ "...", "", false);
	else if (bHot)
		DrawBarText(C, Clock(PlayPos()) $ " / ", Clock(Marker * Len), true);
	else
		DrawBarText(C, Clock(PlayPos()) $ " / ", Clock(Len), false);
}

// Bright bands moving along the span while the camera runs, each fading from
// the span's orange at its tail to white at its head; right to left while
// the camera waits for the demo at its first point.
function DrawSweep(Canvas C, float SL, float SY, float SW, Texture T, bool bReverse)
{
	local int k;
	local float Head, A, B, Tail;

	Head = SL + SweepOffset - (SNAKELEN + SNAKEGAP);
	while (Head - SNAKELEN < SL + SW)
	{
		for (k = 0; k < SWEEPSTEPS; k++)
		{
			Tail = SNAKELEN * float(SWEEPSTEPS - k) / SWEEPSTEPS;
			if (bReverse)
			{
				A = FMax(Head, SL);
				B = FMin(Head + Tail, SL + SW);
			}
			else
			{
				A = FMax(Head - Tail, SL);
				B = FMin(Head, SL + SW);
			}
			if (B <= A)
				continue;
			C.DrawColor = MixCol(ColSpan, ColHead, float(k + 1) / SWEEPSTEPS);
			DrawStretchedTexture(C, A, SY, B - A, SPANH, T);
		}
		Head += SNAKELEN + SNAKEGAP;
	}
}

function color MixCol(color A, color B, float F)
{
	local color M;

	F = FClamp(F, 0.0, 1.0);
	M.R = byte(float(A.R) + (float(B.R) - float(A.R)) * F);
	M.G = byte(float(A.G) + (float(B.G) - float(A.G)) * F);
	M.B = byte(float(A.B) + (float(B.B) - float(A.B)) * F);
	return M;
}

// UWindow ticks with the real frame time, so the bands keep moving while the
// demo is paused.
function Tick(float Delta)
{
	local float P;

	Super.Tick(Delta);
	RealNow += Delta;
	if (SweepState == 2)
		SweepOffset += Delta * SWEEPFAST;
	else if (SweepState == 3)
		SweepOffset -= Delta * SWEEPWAIT;
	else if (SweepState == 1)
		SweepOffset += Delta * SWEEPIDLE;
	else
		SweepOffset = 0.0;
	P = SNAKELEN + SNAKEGAP;
	SweepOffset -= P * int(SweepOffset / P);
	if (SweepOffset < 0.0)
		SweepOffset += P;
}

// When the bands turn round, each stays where it is and only its head
// changes ends.
function SetSweepState(int St)
{
	if (SweepState > 0 && St > 0 && ((SweepState == 3) != (St == 3)))
	{
		if (St == 3)
			SweepOffset -= SNAKELEN;
		else
			SweepOffset += SNAKELEN;
	}
	SweepState = St;
}

// ---------------------------------------------------------------- buttons --

function BeforePaint(Canvas C, float X, float Y)
{
	local bool bOff, bWant;
	local float BX;

	Super.BeforePaint(C, X, Y);
	FindTool();
	if (bHoldFrac && !Seeking())
		bHoldFrac = false;

	// the tool's buttons, only while it has a path on the demo
	bWant = Tool != None && Tool.GetPropertyText("TimelineSpanOn") == "1";
	if (bWant != bToolRow)
	{
		bToolRow = bWant;
		if (bWant)
		{
			PlayBtn.ShowWindow();
			SeekBtn.ShowWindow();
		}
		else
		{
			PlayBtn.HideWindow();
			SeekBtn.HideWindow();
		}
	}
	SetSweepState(ToolRun());
	PlayStuck.SetStuck(SweepState > 0);

	bOff = Spec() == None || Taking();
	PauseBtn.bDisabled = bOff;
	BackBtn.bDisabled = bOff;
	FwdBtn.bDisabled = bOff;
	PlayBtn.bDisabled = bOff;
	SeekBtn.bDisabled = bOff;
	if (Paused())
		PauseBtn.SetText("Unpause");
	else
		PauseBtn.SetText("Pause");

	C.Font = Root.Fonts[F_Normal];
	BX = 4;
	if (bToolRow)
		BX = PlaceBtn(C, PlayBtn, BX, "Play Camera", "");
	BX = PlaceBtn(C, BackBtn, BX, "-15s", "");
	BX = PlaceBtn(C, PauseBtn, BX, "Unpause", "Pause");
	BX = PlaceBtn(C, FwdBtn, BX, "+15s", "");
	if (bToolRow)
		BX = PlaceBtn(C, SeekBtn, BX, "Seek Point 1", "");
}

// Sized for the wider of its labels, measured in the bold the held-down Play
// Camera is drawn in, so the row never shifts.
function float PlaceBtn(Canvas C, UWindowSmallButton Btn, float X, string LabelA, string LabelB)
{
	local float W, W2, H;

	C.Font = Root.Fonts[F_Bold];
	TextSize(C, LabelA, W, H);
	if (LabelB != "")
	{
		TextSize(C, LabelB, W2, H);
		if (W2 > W)
			W = W2;
	}
	C.Font = Root.Fonts[F_Normal];
	Btn.WinLeft  = X;
	Btn.WinTop   = 24;
	Btn.WinWidth = W + 14;
	return X + W + 14 + 4;
}

function Paint(Canvas C, float X, float Y)
{
	Super.Paint(C, X, Y);
	PaintTimeline(C);
}

function Notify(UWindowDialogControl C, byte E)
{
	Super.Notify(C, E);
	if (E != DE_Click)
		return;
	if (UWindowButton(C) != None && UWindowButton(C).bDisabled)
		return;
	if (C == PauseBtn)
		TogglePause();
	else if (C == BackBtn)
		SeekBy(-15.0);
	else if (C == FwdBtn)
		SeekBy(15.0);
	else if (C == PlayBtn)
		ToolAction("TimelinePlay");
	else if (C == SeekBtn)
		ToolAction("TimelineSeek");
}

function Resized()
{
	Super.Resized();
	WinHeight = 44;
	if (CloseBtn != None)
	{
		CloseBtn.WinLeft = WinWidth - 52;
		CloseBtn.WinTop = 24;
	}
}

defaultproperties
{
	Marker=-1.000000
}
