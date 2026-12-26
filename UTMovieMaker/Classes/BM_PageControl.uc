//=============================================================================
// BM_PageControl - UWindow's page control, with its tabs kept on one line in
// the window's width when they can be, and a tick on those that lead to
// something that is switched on.
//
// UWindow keeps room right of the tabs for its two scroll arrows (two
// scrollbar widths and 10) whether they are needed or not, so a row of tabs
// a few pixels too wide for what is left runs under the arrows, the last
// tab is cut, and selecting it scrolls the first ones out of sight. Here,
// after UWindow's own layout:
// - the tabs fit the whole width: laid out in it, no arrows;
// - they fit once each loses some of its padding (the look's Size_TabSpacing
//   around the caption, down to 8 at the least; the caption stays centred):
//   squeezed evenly to fit, no arrows;
// - otherwise UWindow's layout, arrows and scrolling as they are.
//
// THE TICK (Mark). The fonts have none, so it is drawn, close behind the caption and
// as high as its capital letters, on the line they stand on. The caption of a marked
// tab has a few spaces at its end, which every menu skin makes the tab wider for: as
// wide as the tick and the gap before it, so name and tick stand in the middle of the
// tab together. It is laid down a screen pixel column at a time, so it is sharp at any
// GUI scale.
//=============================================================================
class BM_PageControl extends UWindowPageControl;

const TAIL = "   ";

// Tab n (0 the first) has something on behind it, or not.
function Mark(int n, bool bOn)
{
	local UWindowTabControlItem I;
	local string S;

	for (I = UWindowTabControlItem(Items.Next); I != None && n > 0; I = UWindowTabControlItem(I.Next))
		n--;
	if (I == None)
		return;
	S = Bare(I.Caption);
	if (bOn)
		S = S $ TAIL;
	if (S != I.Caption)
		I.SetCaption(S);
}

// A tab's name, without the room for the tick.
static function string Bare(string S)
{
	if (Right(S, Len(TAIL)) == TAIL)
		return Left(S, Len(S) - Len(TAIL));
	return S;
}

function BeforePaint(Canvas C, float X, float Y)
{
	local UWindowTabControlItem I;
	local float Total, Avail, Cut, MaxCut, Left;
	local int N;

	Super.BeforePaint(C, X, Y);

	if (bMultiLine)
		return;
	for (I = UWindowTabControlItem(Items.Next); I != None; I = UWindowTabControlItem(I.Next))
	{
		Total += I.TabWidth;
		N++;
	}
	if (N == 0)
		return;
	Avail = WinWidth - LookAndFeel.Size_TabXOffset - 1;
	MaxCut = FMax(LookAndFeel.Size_TabSpacing - 8, 0);
	Cut = FMax(Total - Avail, 0) / N;
	if (Cut > MaxCut)
	{
		LeftButton.ShowWindow();
		RightButton.ShowWindow();
		return;
	}
	Cut = float(int(Cut + 0.999));
	TabArea.WinWidth = WinWidth;
	TabArea.TabOffset = 0;
	TabArea.FirstShown = UWindowTabControlItem(Items.Next);
	Left = LookAndFeel.Size_TabXOffset;
	for (I = UWindowTabControlItem(Items.Next); I != None; I = UWindowTabControlItem(I.Next))
	{
		I.TabWidth = int(I.TabWidth - Cut);
		I.TabLeft = Left;
		Left += I.TabWidth;
	}
	LeftButton.HideWindow();
	RightButton.HideWindow();
}

// The ticks, over the tabs: where the look has put the caption (in the middle, in
// bold on the tab that is open, and then a unit higher; UWindow's own look puts it
// another unit lower than UT's skins do).
function AfterPaint(Canvas C, float X, float Y)
{
	local UWindowTabControlItem I;
	local float Whole, Word, H, T;

	Super.AfterPaint(C, X, Y);
	for (I = UWindowTabControlItem(Items.Next); I != None; I = UWindowTabControlItem(I.Next))
	{
		if (Bare(I.Caption) == I.Caption || I.TabLeft < 0)
			continue;
		T = 3;
		C.Font = Root.Fonts[F_Normal];
		if (I == SelectedTab)
		{
			C.Font = Root.Fonts[F_Bold];
			T = 2;
		}
		if (UWindowWin95LookAndFeel(LookAndFeel) != None)
			T += 1;
		TextSize(C, I.Caption, Whole, H);
		TextSize(C, Bare(I.Caption), Word, H);
		Word += I.TabLeft + (I.TabWidth - Whole) / 2 + 3;
		if (Word + 7 <= TabArea.WinWidth)
			DrawTick(Self, C, Word, I.TabTop + T);
	}
}

// A tick on window W, 7 wide and 7 high as those in UT's boxes are: from L on, for words
// written at T, whose capital letters end 9.3 below that.
static function DrawTick(UWindowWindow W, Canvas C, float L, float T)
{
	local float S, X, Y;
	local int i, N;

	S = FMax(W.Root.GUIScale, 1.0);
	N = int(7.0 * S + 0.5);
	// (in the screen's pixels, whole ones as the letters are set in)
	L = int(C.OrgX + L * S + 0.49) - C.OrgX;
	T = int(C.OrgY + T * S + 0.49) - C.OrgY + int(9.3 * S + 0.5) - N;
	C.DrawColor.R = 0;
	C.DrawColor.G = 0;
	C.DrawColor.B = 0;
	for (i = 0; i < N; i++)
	{
		// down to the lowest point, and up from it to the right
		X = (i + 0.5) * 7.0 / N;
		if (X < 2.5)
			Y = 1.5 + X;
		else
			Y = 6.5 - X;
		W.DrawStretchedTexture(C, (L + i) / S, (T + int(Y * S + 0.5)) / S, 1.0 / S, int(3.0 * S + 0.5) / S, Texture'UWindow.WhiteTexture');
	}
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

defaultproperties
{
}
