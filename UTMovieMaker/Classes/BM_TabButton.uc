//=============================================================================
// BM_TabButton - a small button that can be held down by its owner: one of a
// row of buttons that pick which of several things the rows under them show
// (the Render Settings tab's bloom layers). The chosen one is drawn pressed, and its
// label bold, as BersCam's About tab draws its sub-tabs.
//=============================================================================
class BM_TabButton extends UWindowSmallButton;

var bool bStuck;        // drawn held down - set by the owner

// UWindowSmallButton draws itself pressed while bMouseDown is set: set for
// the draw and put straight back, so clicking still behaves as it does.
function Paint(Canvas C, float X, float Y)
{
	local bool bSaveDown;

	bSaveDown = bMouseDown;
	if (bStuck)
		bMouseDown = true;
	Super.Paint(C, X, Y);
	bMouseDown = bSaveDown;
}

// Held down or let go, with the label's weight to match.
function SetStuck(bool B)
{
	if (bStuck == B)
		return;
	bStuck = B;
	if (B)
		SetFont(F_Bold);
	else
		SetFont(F_Normal);
}

defaultproperties
{
}
