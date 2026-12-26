//=============================================================================
// BM_HelpLine - the words on a narrow window's status bar. Those that are too long for it
// slide along: after a moment to the left until their end is seen, and after another from
// the start again. The mouse goes through it to the window's edge.
//=============================================================================
class BM_HelpLine extends UWindowWindow;

const RESTS = 1.4;       // seconds at either end
const PACE = 45.0;       // units a second

var string Says, Was;
var float  Since;        // seconds it has been saying this
var int    ClockMs;      // BM_Clock's

function Paint(Canvas C, float X, float Y)
{
	local float TW, TH, Over, T;

	Since += class'BM_Clock'.static.Since(GetPlayerOwner().Level, ClockMs);
	if (Says != Was)
	{
		Was = Says;
		Since = 0;
	}
	if (Says == "")
		return;
	C.Font = Root.Fonts[F_Normal];
	TextSize(C, Says, TW, TH);
	Over = TW + 2 - WinWidth;
	if (Over > 0)
	{
		T = Over / PACE + 2 * RESTS;
		T = Since - T * int(Since / T);
		Over = FClamp((T - RESTS) * PACE, 0, Over);
	}
	else
		Over = 0;
	C.DrawColor.R = 0;
	C.DrawColor.G = 0;
	C.DrawColor.B = 0;
	ClipText(C, -Over, 0, Says);
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

function bool CheckMousePassThrough(float X, float Y)
{
	return True;
}

defaultproperties
{
	bTransient=True
	ClockMs=-1
}
