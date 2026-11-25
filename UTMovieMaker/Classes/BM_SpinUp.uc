//=============================================================================
// BM_SpinUp - the upper half of a number box's spinner (BM_Edit): a raised
// bevel with an arrow (BM_Edit.DrawSpin). A press steps the number once;
// held, it repeats, faster after the first.
//=============================================================================
class BM_SpinUp extends UWindowSBUpButton;

var int Dir;   // what a step adds: 1 up, -1 down

function LMouseDown(float X, float Y)
{
	bMouseDown = True;
	if (bDisabled)
		return;
	BM_Edit(ParentWindow).Spin(Dir);
	NextClickTime = GetLevel().TimeSeconds + 0.4;
}

function Click(float X, float Y)
{
}

function BeforePaint(Canvas C, float X, float Y)
{
}

function Paint(Canvas C, float X, float Y)
{
	class'BM_Edit'.static.DrawSpin(Self, C, -1, bMouseDown && !bDisabled, bDisabled);
}

function Tick(float Delta)
{
	if (bMouseDown && NextClickTime > 0 && NextClickTime < GetLevel().TimeSeconds)
	{
		if (!bDisabled)
			BM_Edit(ParentWindow).Spin(Dir);
		NextClickTime = GetLevel().TimeSeconds + 0.08;
	}
	if (!bMouseDown)
		NextClickTime = 0;
}

defaultproperties
{
	Dir=1
}
