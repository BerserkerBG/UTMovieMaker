//=============================================================================
// BM_Words - a text over as many lines as it takes for the width it has (Fit).
//=============================================================================
class BM_Words extends UWindowDialogControl;

const MOST = 6;                 // lines
var float LineH;

// The words of S that go into the width W, taken off it. One too long for that goes
// alone.
static function string Line(UWindowWindow In, Canvas C, out string S, float W)
{
	local string L, Word, T;
	local float TW, TH;
	local int i;

	while (S != "")
	{
		i = InStr(S, " ");
		Word = S;
		if (i >= 0)
			Word = Left(S, i);
		T = Word;
		if (L != "")
			T = L @ Word;
		In.TextSize(C, T, TW, TH);
		if (TW > W && L != "")
			return L;
		L = T;
		if (i < 0)
			S = "";
		else
			S = Mid(S, i + 1);
	}
	return L;
}

// Made W wide. How high it is then.
function float Fit(Canvas C, float W)
{
	local string S;
	local float TW;
	local int n;

	C.Font = Root.Fonts[Font];
	TextSize(C, "A", TW, LineH);
	S = Text;
	while (S != "" && n < MOST)
	{
		Line(Self, C, S, W);
		n++;
	}
	WinWidth = W;
	WinHeight = Max(n, 1) * LineH;
	return WinHeight;
}

function Paint(Canvas C, float X, float Y)
{
	local string S;
	local int n;

	C.Font = Root.Fonts[Font];
	C.DrawColor = TextColor;
	S = Text;
	while (S != "" && n < MOST)
	{
		ClipText(C, 0, n * LineH, Line(Self, C, S, WinWidth));
		n++;
	}
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

defaultproperties
{
	LineH=13
}
