//=============================================================================
// BM_TabButton - a small button that can be held down by its owner: one of a
// row of buttons that pick which of several things is shown (About), or one that
// shows that what it starts is going on (the footer's Play Camera). It is drawn
// pressed then, and its label bold.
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
