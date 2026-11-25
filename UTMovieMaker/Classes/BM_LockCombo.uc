//=============================================================================
// BM_LockCombo: a drop-down list that can be locked. While locked it is grey,
// and clicks on it do nothing (it neither opens nor changes).
//
// The lists of a tab (BM_Kit) are these too: their name is a label of its
// own in front of them, which greys with them (SetTextColor).
//=============================================================================
class BM_LockCombo extends UWindowComboControl;

var bool bLocked;
var UWindowLabelControl Label;

function SetTextColor(color NewColor)
{
	Super.SetTextColor(NewColor);
	if (Label != None)
		Label.SetTextColor(NewColor);
}

// Lock or unlock it; locked, it greys out.
function SetLocked(bool bNew, color Ink, color Grey)
{
	bLocked = bNew;
	if (Button != None)
		Button.bDisabled = bNew;
	if (bNew)
	{
		if (bListVisible)
			CloseUp();
		SetEditTextColor(Grey);
	}
	else
		SetEditTextColor(Ink);
}

function Notify(byte E)
{
	// locked: a click does not open the list
	if (bLocked && E == DE_LMouseDown)
		return;
	Super.Notify(E);
}

defaultproperties
{
}
