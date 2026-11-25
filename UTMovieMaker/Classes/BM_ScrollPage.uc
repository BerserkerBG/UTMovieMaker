//=============================================================================
// BM_ScrollPage - a scrolling tab that keeps where it was scrolled to:
// LastScroll, the default of each tab's own class, so a tab closed and
// opened again comes back where it was left - while the game runs; a new
// run starts at the top.
//
// The scroll bar only has its range once the tab's contents have been laid
// out, a frame or so after the tab shows, and while it is hidden (contents
// that fit) UWindow keeps its position at 0. The contents can also take a
// few frames to reach their full height. So the position is put back on
// each of the first few frames the bar is up after the tab was made or shown
// again, until it holds, and only a position the bar really has is kept.
//=============================================================================
class BM_ScrollPage extends UWindowScrollingDialogClient;

var float LastScroll;          // how far down the tab was scrolled, in GUI units (its class default)
var int  RestoreLeft;          // frames LastScroll is still put back on (see BeforePaint)

function Created()
{
	Super.Created();
	RestoreLeft = 8;
}

function WindowShown()
{
	Super.WindowShown();
	RestoreLeft = 8;
}

function BeforePaint(Canvas C, float X, float Y)
{
	Super.BeforePaint(C, X, Y);
	if (!bShowVertSB || VertSB == None || ClientArea == None)
		return;
	if (RestoreLeft > 0)
	{
		VertSB.Pos = default.LastScroll;
		VertSB.CheckRange();
		ClientArea.WinTop = -VertSB.Pos;
		RestoreLeft--;
		if (VertSB.Pos == default.LastScroll)
			RestoreLeft = 0;
		return;
	}
	default.LastScroll = VertSB.Pos;
}

defaultproperties
{
}
