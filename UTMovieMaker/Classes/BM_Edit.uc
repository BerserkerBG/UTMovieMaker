//=============================================================================
// BM_Edit - a label with a box to type in: the number next to a slider, or a
// name. It is the game's edit control with BM_EditBox as its box.
//
// A number box has a spinner at its right end (inside its width, the look's
// scroll-bar arrows: BM_SpinUp, BM_SpinDown): a press adds SpinStep or
// takes it off, held it repeats. The new number goes to the owner as if
// typed (DE_Change), so it is checked and kept to its range as a typed one is.
//=============================================================================
class BM_Edit extends UWindowEditControl;

const SpinW = 11;
var float SpinStep;     // what a step adds or takes off (the owner may change it)
var BM_SpinUp   SpinU;
var BM_SpinDown SpinD;

// The game's Created makes its own kind of box; this is the same but for the
// class of the box.
function Created()
{
	Super(UWindowDialogControl).Created();

	EditBox = UWindowEditBox(CreateWindow(class'BM_EditBox', 0, 0, WinWidth, WinHeight));
	EditBox.NotifyOwner = Self;
	EditBox.bSelectOnFocus = True;
	EditBox.bDelayedNotify = True;

	EditBoxWidth = WinWidth / 2;

	SetEditTextColor(LookAndFeel.EditBoxTextColor);

	// the spinner, shown with a number box (BeforePaint)
	SpinU = BM_SpinUp(CreateWindow(class'BM_SpinUp', 0, 0, SpinW, 8));
	SpinD = BM_SpinDown(CreateWindow(class'BM_SpinDown', 0, 8, SpinW, 8));
	SpinU.HideWindow();
	SpinD.HideWindow();
}

function SetNumber(bool bNumber)
{
	BM_EditBox(EditBox).bNumber = bNumber;
}

function bool HasSpin()
{
	return BM_EditBox(EditBox).bNumber && SpinStep > 0;
}

// The box drawn SpinW narrower, at the left, the spinner in the space left.
// EditBoxWidth is the owner's, and is never left changed between frames.
function BeforePaint(Canvas C, float X, float Y)
{
	local float W;

	W = EditBoxWidth;
	if (HasSpin())
		EditBoxWidth = W - SpinW;
	Super.BeforePaint(C, X, Y);
	EditBoxWidth = W;
	if (!HasSpin())
	{
		if (SpinU.bWindowVisible)
		{
			SpinU.HideWindow();
			SpinD.HideWindow();
		}
		return;
	}
	EditAreaDrawX -= SpinW;
	EditBox.WinLeft -= SpinW;
	if (!SpinU.bWindowVisible)
	{
		SpinU.ShowWindow();
		SpinD.ShowWindow();
	}
	SpinU.WinLeft = EditAreaDrawX + W - SpinW;
	SpinD.WinLeft = SpinU.WinLeft;
	SpinU.WinTop = 0;
	SpinD.WinTop = WinHeight - 8;
	SpinU.WinWidth = SpinW;
	SpinD.WinWidth = SpinW;
	SpinU.WinHeight = 8;
	SpinD.WinHeight = 8;
	SpinU.bDisabled = !EditBox.bCanEdit;
	SpinD.bDisabled = !EditBox.bCanEdit;
	SpinU.SetHelpText(HelpText);
	SpinD.SetHelpText(HelpText);
}

function Paint(Canvas C, float X, float Y)
{
	local float W;

	W = EditBoxWidth;
	if (HasSpin())
		EditBoxWidth = W - SpinW;
	Super.Paint(C, X, Y);
	EditBoxWidth = W;
}

// A spinner half W: a bevel, raised or pressed in (bDown), with an arrow
// pointing up (Dir -1) or down (1). The arrow is laid down a screen pixel
// row at a time, so it is sharp at any GUI scale - the look's scroll-bar
// arrow is 12 x 10 and would be cut off in a half 8 high.
static function DrawSpin(UWindowWindow W, Canvas C, int Dir, bool bDown, bool bOff)
{
	local float Px, H, Bw, X0, Y0, Row;
	local int i, N;

	W.DrawMiscBevel(C, 0, 0, W.WinWidth, W.WinHeight, W.LookAndFeel.Misc, int(bDown));
	Px = 1.0 / FMax(W.Root.GUIScale, 1.0);
	H = 3.0;                    // the arrow's height
	Bw = 5.0;                   // and its base
	N = Max(int(H / Px + 0.5), 1);
	X0 = W.WinWidth / 2;
	Y0 = (W.WinHeight - H) / 2 + int(bDown);
	if (bOff)
	{
		C.DrawColor.R = 120;
		C.DrawColor.G = 120;
		C.DrawColor.B = 120;
	}
	else
	{
		C.DrawColor.R = 0;
		C.DrawColor.G = 0;
		C.DrawColor.B = 0;
	}
	for (i = 0; i < N; i++)
	{
		// up: narrow at the top; down: narrow at the bottom
		if (Dir < 0)
			Row = Bw * (i + 1) / N;
		else
			Row = Bw * (N - i) / N;
		W.DrawStretchedTexture(C, X0 - Row / 2, Y0 + i * Px, Row, Px, Texture'UWindow.WhiteTexture');
	}
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

// The number one step up or down, handed to the owner as typed.
function Spin(int Dir)
{
	local float V;

	if (!EditBox.bCanEdit)
		return;
	V = float(GetValue()) + Dir * SpinStep;
	// on the step's grid, so 0.33 goes to 0.4 and not 0.43
	V = int(V / SpinStep + 0.5 * Sgn(V)) * SpinStep;
	EditBox.Value = Fmt(V);
	EditBox.bChangePending = False;
	Notify(DE_Change);
}

// V with as many decimals as SpinStep needs.
function string Fmt(float V)
{
	local int D, N, P;
	local string S, F;

	if (SpinStep >= 1.0)
		return string(int(V + 0.5 * Sgn(V)));
	D = 1;
	if (SpinStep < 0.1)
		D = 2;
	if (SpinStep < 0.01)
		D = 3;
	P = int(10 ** D);
	N = int(Abs(V) * P + 0.5);
	// the decimals in whole numbers: UnrealScript's % is a float operator,
	// and string() of a float has decimals of its own
	F = string(N - (N / P) * P);
	while (Len(F) < D)
		F = "0" $ F;
	S = string(N / P) $ "." $ F;
	if (V < 0 && N != 0)
		S = "-" $ S;
	return S;
}

// -1, 0 or 1.
static function float Sgn(float V)
{
	if (V < 0)
		return -1.0;
	return 1.0;
}

// Is somebody typing in it right now: the box takes the keys from the click
// in it until the typing is finished (see BM_EditBox).
function bool Typing()
{
	return EditBox.bAcceptsFocus;
}

// Put a text in without it counting as typed.
function PutText(string S)
{
	EditBox.Value = S;
	EditBox.bChangePending = False;
	EditBox.bAllSelected = False;
	if (EditBox.CaretOffset > Len(S))
		EditBox.CaretOffset = Len(S);
}

// Greyed out and not to be typed in, or back to normal.
function SetOff(bool bOff, color Ink)
{
	EditBox.SetEditable(!bOff);
	SetTextColor(Ink);
	SetEditTextColor(Ink);
}

// A grey word at the right end of the box (as W and H in the resolution's).
function SetHint(string S)
{
	BM_EditBox(EditBox).Hint = S;
}

defaultproperties
{
	SpinStep=1.0
}
