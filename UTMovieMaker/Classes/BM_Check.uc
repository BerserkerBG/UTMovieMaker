//=============================================================================
// BM_Check - a check box with its box on the left and its text right after.
//
// The game's check box works out where its text goes before it sets its own
// font, so it measures the text in whatever font the control drawn before it
// happened to leave - and after a bold heading that is too wide a measure,
// which pushes the text over the box. This one sets its font first.
//=============================================================================
class BM_Check extends UWindowCheckbox;

function BeforePaint(Canvas C, float X, float Y)
{
	C.Font = Root.Fonts[Font];
	Super.BeforePaint(C, X, Y);
}

defaultproperties
{
}
