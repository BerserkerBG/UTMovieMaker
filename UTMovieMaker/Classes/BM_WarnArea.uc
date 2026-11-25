//=============================================================================
// BM_WarnArea - a message box text area that leads with "WARNING!" in red on
// its own line, with the message in black beneath it.
//
// UWindowMessageBoxArea paints its whole message in one colour, and
// UWindowMessageBoxCW creates it by a fixed class name - so colouring one word
// takes this class, a client that swaps it in (BM_WarnCW), and a box that uses
// that client (BM_WarnBox).
//=============================================================================
class BM_WarnArea extends UWindowMessageBoxArea;

// One extra line, for the WARNING! heading - the box sizes itself from this.
function float GetHeight(Canvas C)
{
	local float TW, TH;

	C.Font = Root.Fonts[F_Normal];
	TextSize(C, "A", TW, TH);
	return Super.GetHeight(C) + TH;
}

function Paint(Canvas C, float X, float Y)
{
	local float TW, TH;

	C.Font = Root.Fonts[F_Normal];
	TextSize(C, "A", TW, TH);
	C.DrawColor.R = 200;
	C.DrawColor.G = 0;
	C.DrawColor.B = 0;
	ClipText(C, 0, 0, "WARNING!");
	C.DrawColor.R = 0;
	C.DrawColor.G = 0;
	C.DrawColor.B = 0;
	WrapClipText(C, 0, TH, Message);
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

defaultproperties
{
}
