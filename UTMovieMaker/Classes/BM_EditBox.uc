//=============================================================================
// BM_EditBox - the typing part of BM_Edit: a box for a number, or a name
// (X-ray's mesh and class names).
//
// What is typed counts when it is finished - Enter, or a click anywhere
// else - not at every key: half a number (or name) is not what was meant.
// The game's edit box can wait like
// that (bDelayedNotify) for everything but the Delete key, which is made to
// wait here as well.
//
// The box takes the keyboard only from the click in it until Enter or the
// next click elsewhere. The game would otherwise hand the keys to the first
// box of a window as soon as the window is shown.
//
// A number box takes digits, one decimal point and a minus sign in front,
// from the keys and from the clipboard. A comma counts as the point.
//=============================================================================
class BM_EditBox extends UWindowEditBox;

var bool bNumber;
var string Hint;    // a grey word at the box's right end, saying what it is (BM_Edit.SetHint)
var bool bAteDot;   // the point key has put a point in; the character it also sends is not wanted

function Created()
{
	Super.Created();
	CancelAcceptsFocus();
}

// (Locked - not editable - it is not clicked into at all.)
function LMouseDown(float X, float Y)
{
	if (!bCanEdit)
		return;
	SetAcceptsFocus();
	Super.LMouseDown(X, Y);
}

// Focus going elsewhere is what finishes the typing (the game's own part of
// this function sends the change that was waiting).
function FocusOtherWindow(UWindowWindow W)
{
	Super.FocusOtherWindow(W);
	bAllSelected = False;
	CancelAcceptsFocus();
}

function KeyDown(int Key, float X, float Y)
{
	local PlayerPawn P;
	local UWindowWindow W;

	P = GetPlayerOwner();
	if (Key == P.EInputKey.IK_Enter)
	{
		Super.KeyDown(Key, X, Y);
		// Hand the focus to the window itself: that finishes the typing.
		W = GetParent(class'UWindowDialogClientWindow');
		if (W != None)
			W.FocusWindow();
		return;
	}
	// The point on the number pad is a comma on some keyboards. Either point
	// key puts in a point, and the character that follows it is dropped.
	if (bNumber && (Key == P.EInputKey.IK_Period || Key == P.EInputKey.IK_NumPadPeriod))
	{
		if (bCanEdit)
		{
			bAteDot = true;
			if (NumCharOK(46))
			{
				if (bAllSelected)
				{
					Clear();
					bAllSelected = False;
				}
				Insert(46);
			}
		}
		return;
	}
	Super.KeyDown(Key, X, Y);
}

function KeyType(int Key, float MouseX, float MouseY)
{
	if (bNumber)
	{
		if (bAteDot)
		{
			bAteDot = false;
			if (Key == 46 || Key == 44)
				return;
		}
		if (Key == 44)
			Key = 46;
		if (!NumCharOK(Key))
			return;
	}
	Super.KeyType(Key, MouseX, MouseY);
}

// May this character go into a number where the caret is.
function bool NumCharOK(int C)
{
	if (C >= 48 && C <= 57)
		return true;
	if (C == 46)
		return bAllSelected || InStr(Value, ".") < 0;
	if (C == 45)
		return bAllSelected || (CaretOffset == 0 && InStr(Value, "-") < 0);
	return false;
}

// The game's own sends the change at once; this one lets it wait like the
// other keys do.
function bool Delete()
{
	if (CaretOffset == Len(Value))
		return False;
	Value = Left(Value, CaretOffset) $ Mid(Value, CaretOffset + 1);
	if (bDelayedNotify)
		bChangePending = True;
	else
		Notify(DE_Change);
	return True;
}

function EditPaste()
{
	local string S, Add, Ch;
	local int i, C;

	if (!bNumber)
	{
		Super.EditPaste();
		return;
	}
	if (!bCanEdit)
		return;
	if (bAllSelected)
		Clear();
	S = GetPlayerOwner().PasteFromClipboard();
	for (i = 0; i < Len(S); i++)
	{
		Ch = Mid(S, i, 1);
		C = Asc(Ch);
		if (C >= 48 && C <= 57)
			Add = Add $ Ch;
		else if ((C == 46 || C == 44) && InStr(Value $ Add, ".") < 0)
			Add = Add $ ".";
		else if (C == 45 && CaretOffset == 0 && Add == "" && InStr(Value, "-") < 0)
			Add = Add $ Ch;
	}
	InsertText(Add);
}

// The hint in half grey at the right end, then the game's own text over it
// (a number that reaches the end covers the hint, not the other way round).
function Paint(Canvas C, float X, float Y)
{
	local float W, H;

	if (Hint != "")
	{
		C.Font = Root.Fonts[Font];
		TextSize(C, Hint, W, H);
		C.DrawColor.R = 128;
		C.DrawColor.G = 128;
		C.DrawColor.B = 128;
		ClipText(C, WinWidth - W - 3, (WinHeight - H) / 2, Hint);
		C.DrawColor.R = 255;
		C.DrawColor.G = 255;
		C.DrawColor.B = 255;
	}
	Super.Paint(C, X, Y);
}

defaultproperties
{
}
