//=============================================================================
// BM_WornMenu - the menu a right click on a texture in BM_WornList opens.
//=============================================================================
class BM_WornMenu extends UWindowRightClickMenu;

var UWindowPulldownMenuItem ItemCopy;
var BM_WornList List;

function Created()
{
	Super.Created();
	ItemCopy = AddMenuItem("Copy", None);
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
	Super.ExecuteItem(I);
	if (I == ItemCopy && List != None)
		List.Notify(DE_DoubleClick);
}

defaultproperties
{
}
