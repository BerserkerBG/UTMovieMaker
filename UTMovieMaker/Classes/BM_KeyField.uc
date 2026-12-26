//=============================================================================
// BM_KeyField - a keybind's field, drawn as UT's Controls page draws its
// keys: a raised bevel with the keys bound in the middle, sunk while it
// waits for a key (bListen). With no key bound it says so (Empty), in grey. The tab
// (BM_Kit) does the listening; locked (bDisabled), the field is grey and a click on
// it does nothing. A right click opens BM_KeyMenu (Clear Keybind) where the click
// was.
//=============================================================================
class BM_KeyField extends UWindowButton;

var bool bListen;   // waiting for the key to bind
var bool bNone;     // no key is bound
var string Empty;   // what it says then
var BM_KeyMenu Menu;

function Created()
{
	Super.Created();
	Font = F_Normal;
	TextColor.R = 0;
	TextColor.G = 0;
	TextColor.B = 0;
	TextColor.A = 255;
}

function RMouseUp(float X, float Y)
{
	local float MX, MY;

	Super.RMouseUp(X, Y);
	if (bDisabled)
		return;
	if (Menu == None)
	{
		Menu = BM_KeyMenu(Root.CreateWindow(class'BM_KeyMenu', 0, 0, 100, 100, Self));
		// (drawn and clicked in quick-key mode too: that mode has only
		// windows left on screen)
		Menu.bLeaveOnscreen = True;
	}
	Menu.Field = self;
	WindowToGlobal(X, Y, MX, MY);
	Menu.WinLeft = MX;
	Menu.WinTop = MY;
	Menu.ShowWindow();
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
	if (bDisabled)
	{
		TextColor.R = 120;
		TextColor.G = 120;
		TextColor.B = 120;
	}
	else if (bNone && !bListen)
	{
		TextColor.R = 50;
		TextColor.G = 50;
		TextColor.B = 60;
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
	Empty="-"
}
