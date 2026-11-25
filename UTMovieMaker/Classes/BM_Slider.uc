//=============================================================================
// BM_Slider - a slider for a number with decimals.
//
// The game's slider counts in whole steps: a click beside the knob or an
// arrow key moves it by one, which for a number of seconds is far too much.
// This one snaps to a step of its own (Quantum) when it is dragged or stepped, jumps to where the bar
// is clicked and drags from there, and can show a value typed to the
// hundredth next to it without snapping it (PutValue).
//
// When the mouse lets go after a drag that changed the value it sends one
// more change, with bSliding already off: the window saves to the ini then, not
// once for every value the knob passed on its way. A press that changed
// nothing sends nothing, so it cannot put the slider's own value - which is
// held to the slider's ends - over a number typed beyond them.
//
// It takes the keyboard only from the click on it until something else is
// clicked, so the arrow keys never move a slider nobody is looking at.
//
// Its name is a label of its own in front of its number box (BM_Kit), which
// greys with it (SetTextColor); the knob is drawn two pixels wider than the
// game's, and takes the mouse as wide.
//=============================================================================
class BM_Slider extends UWindowHSliderControl;

var float Quantum;   // values are snapped to a multiple of this
var bool bExact;     // set while a value goes in that must not be snapped
var bool bOff;       // greyed out, and deaf to the mouse and the keys
var float Grab;      // where on the knob the mouse took hold of it
var float DownX;     // where the mouse went down
var bool bMoved;     // the mouse has moved since
var bool bDirty;     // a change went out during this press
var UWindowLabelControl Label;   // the row's name (BM_Kit), coloured with the slider

function Created()
{
	Super.Created();
	CancelAcceptsFocus();
}

function float CheckValue(float Test)
{
	if (!bExact && Quantum > 0.0)
	{
		if (Test >= 0.0)
			Test = int(Test / Quantum + 0.5) * Quantum;
		else
			Test = int(Test / Quantum - 0.5) * Quantum;
	}
	return FClamp(Test, MinValue, MaxValue);
}

// Show V as it is, and tell nobody.
function PutValue(float V)
{
	bExact = true;
	SetValue(V, true);
	bExact = false;
}

// The value the knob stands for with the mouse at X.
function float ValueAt(float X)
{
	return (X - Grab - SliderDrawX) / (SliderWidth - TrackWidth) * (MaxValue - MinValue) + MinValue;
}

// A click on the knob takes hold of it where it is; a click on the bar
// brings the knob there first. A click alone, with no move after it, leaves
// a value that was typed in as it is.
// A right-click: the tab puts the setting back to its default (BM_Kit).
function RMouseDown(float X, float Y)
{
	if (bOff)
		return;
	Notify(DE_RClick);
}

function LMouseDown(float X, float Y)
{
	if (bOff)
		return;
	SetAcceptsFocus();
	Super(UWindowDialogControl).LMouseDown(X, Y);
	if (X < SliderDrawX || X > SliderDrawX + SliderWidth)
		return;
	// Sliding from here on, so the jump to the click is not saved by itself.
	bSliding = True;
	bDirty = False;
	DownX = X;
	bMoved = False;
	if (X >= TrackStart - 1 && X <= TrackStart + TrackWidth + 1)
		Grab = X - TrackStart;
	else
	{
		Grab = TrackWidth / 2;
		SetValue(ValueAt(X));
	}
	Root.CaptureMouse();
}

function MouseMove(float X, float Y)
{
	Super(UWindowDialogControl).MouseMove(X, Y);
	if (bSliding && bMouseDown && !bOff)
	{
		if (X != DownX)
			bMoved = True;
		if (bMoved)
			SetValue(ValueAt(X));
	}
	else
		bSliding = False;
}

function LMouseUp(float X, float Y)
{
	local bool bWas;

	bWas = bSliding && bDirty;
	bSliding = False;
	bDirty = False;
	Super.LMouseUp(X, Y);
	if (bWas)
		Notify(DE_Change);
}

function Notify(byte E)
{
	if (E == DE_Change && bSliding)
		bDirty = True;
	Super.Notify(E);
}

function KeyDown(int Key, float X, float Y)
{
	local PlayerPawn P;

	if (bOff)
		return;
	P = GetPlayerOwner();
	if (Key == P.EInputKey.IK_Left)
		SetValue(Value - Quantum);
	else if (Key == P.EInputKey.IK_Right)
		SetValue(Value + Quantum);
	else
		Super(UWindowDialogControl).KeyDown(Key, X, Y);
}

function FocusOtherWindow(UWindowWindow W)
{
	Super.FocusOtherWindow(W);
	CancelAcceptsFocus();
}

// The game's own, but without the knob when greyed out.
function Paint(Canvas C, float X, float Y)
{
	local float S;
	local Texture T;
	local Region R;

	if (Root.GUIScale > 1)
		S = float(int(Root.GUIScale)) / Root.GUIScale;
	else
		S = 1;
	T = GetLookAndFeelTexture();
	if (Text != "")
	{
		C.DrawColor = TextColor;
		ClipText(C, TextX, TextY, Text);
		C.DrawColor.R = 255;
		C.DrawColor.G = 255;
		C.DrawColor.B = 255;
	}
	R = LookAndFeel.HLine;
	DrawStretchedTextureSegment(C, SliderDrawX, SliderDrawY, SliderWidth, R.H * S, R.X, R.Y, R.W, R.H, T);
	if (!bOff)
		DrawUpBevel(C, TrackStart - 1, SliderDrawY - 4, TrackWidth + 2, 10, T);
}

// With no text of its own it is still a line of text high, so the knob has
// room and the mouse something to take.
function BeforePaint(Canvas C, float X, float Y)
{
	local float W, H;

	Super.BeforePaint(C, X, Y);
	if (Text == "")
	{
		TextSize(C, "A", W, H);
		WinHeight = H + 1;
		SliderDrawY = (WinHeight - 2) / 2;
	}
	// The knob's bevel reaches a pixel past the track each way: the track
	// is kept a pixel inside the window, so the knob is whole at either end.
	if (SliderDrawX < 1 || SliderDrawX + SliderWidth > WinWidth - 1)
	{
		SliderWidth = FMin(SliderWidth, WinWidth - 2);
		SliderDrawX = FClamp(SliderDrawX, 1, WinWidth - 1 - SliderWidth);
		TrackStart = SliderDrawX + (SliderWidth - TrackWidth) * ((Value - MinValue) / (MaxValue - MinValue));
	}
}

function SetTextColor(color NewColor)
{
	Super.SetTextColor(NewColor);
	if (Label != None)
		Label.SetTextColor(NewColor);
}

defaultproperties
{
	Quantum=0.050000
}
