//=============================================================================
// BM_MsgBox - a message box that really stays on top.
//
// UWindow reads bAlwaysOnTop only when a window is inserted into its parent's
// child list, so setting it after CreateWindow() is too late: it has to be set
// in defaultproperties, which the stock UWindowMessageBox does not do. With
// ShowModal(), the prompt stays visible and blocks the window behind it.
//=============================================================================
class BM_MsgBox extends UWindowMessageBox;

defaultproperties
{
	bAlwaysOnTop=True
	bLeaveOnscreen=True
}
