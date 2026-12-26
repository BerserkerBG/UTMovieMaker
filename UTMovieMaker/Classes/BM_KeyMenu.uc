//=============================================================================
// BM_KeyMenu - the menu a right click on a keybind's field opens, where the
// click was (BM_KeyField.RMouseUp): Clear Keybind unbinds every key the
// field's command has (BM_Kit.ClearKeys), as Backspace does while it listens.
//=============================================================================
class BM_KeyMenu extends UWindowRightClickMenu;

var UWindowPulldownMenuItem ItemClear;
var BM_KeyField Field;   // the field it was opened on

function Created()
{
	Super.Created();
	ItemClear = AddMenuItem("Clear Keybind", None);
}

// Kept on the screen: opened near the right or the bottom edge, it opens to
// the left of or above the click.
function BeforePaint(Canvas C, float X, float Y)
{
	Super.BeforePaint(C, X, Y);
	if (WinLeft + WinWidth > Root.WinWidth)
		WinLeft = FMax(0.0, WinLeft - WinWidth);
	if (WinTop + WinHeight > Root.WinHeight)
		WinTop = FMax(0.0, WinTop - WinHeight);
}

function ExecuteItem(UWindowPulldownMenuItem I)
{
	if (I == ItemClear && Field != None && BM_Kit(Field.ParentWindow) != None)
		BM_Kit(Field.ParentWindow).ClearKeys(Field);
	Super.ExecuteItem(I);
}

defaultproperties
{
}
