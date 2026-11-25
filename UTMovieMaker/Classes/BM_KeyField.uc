//=============================================================================
// BM_KeyField - a keybind's field, drawn as UT's Controls page draws its
// keys: a raised bevel with the keys bound in the middle, sunk while it
// waits for a key (bListen). The tab (BM_Kit) does the listening; locked
// (bDisabled), the field is grey and a click on it does nothing.
//=============================================================================
class BM_KeyField extends UWindowButton;

var bool bListen;   // waiting for the key to bind

function Created()
{
	Super.Created();
	Font = F_Normal;
	TextColor.R = 0;
	TextColor.G = 0;
	TextColor.B = 0;
	TextColor.A = 255;
}

function BeforePaint(Canvas C, float X, float Y)
{
	local float W, H;

	Super.BeforePaint(C, X, Y);
	C.Font = Root.Fonts[Font];
	TextSize(C, Text, W, H);
	TextX = FMax(4.0, (WinWidth - W) / 2);
	TextY = (WinHeight - H) / 2;
}

function Paint(Canvas C, float X, float Y)
{
	if (bListen || (bMouseDown && !bDisabled))
		DrawMiscBevel(C, 0, 0, WinWidth, WinHeight, LookAndFeel.Misc, 1);
	else
		DrawMiscBevel(C, 0, 0, WinWidth, WinHeight, LookAndFeel.Misc, 0);
	// "-", no key bound: grey, as a field with nothing in it
	if (bDisabled || (!bListen && Text == "-"))
	{
		TextColor.R = 120;
		TextColor.G = 120;
		TextColor.B = 120;
	}
	else if (bListen)
	{
		TextColor.R = 0;
		TextColor.G = 0;
		TextColor.B = 150;
	}
	else
	{
		TextColor.R = 0;
		TextColor.G = 0;
		TextColor.B = 0;
	}
	Super.Paint(C, X, Y);
}

defaultproperties
{
}
