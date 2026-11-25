//=============================================================================
// BM_WarnCW - a message box client that uses BM_WarnArea for its text.
// The stock client's Created makes a plain UWindowMessageBoxArea by fixed
// class name; this lets it do so, then puts a BM_WarnArea in the same place.
//=============================================================================
class BM_WarnCW extends UWindowMessageBoxCW;

function Created()
{
	Super.Created();
	if (MessageArea != None)
		MessageArea.Close();
	MessageArea = UWindowMessageBoxArea(CreateWindow(class'BM_WarnArea', 10, 10, WinWidth - 20, WinHeight - 44));
}

defaultproperties
{
}
