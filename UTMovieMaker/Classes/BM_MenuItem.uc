//=============================================================================
// BM_MenuItem - the Mod menu's UTMovieMaker entry: opens the UTMovieMaker window.
//
// The game makes a new one of these every time the entry is chosen, so
// nothing is kept here. UTMovieMaker starts with UT (see Setup); opening the
// window starts it too, should that not have worked.
//=============================================================================
class BM_MenuItem extends UMenuModMenuItem;

// UT asks this of a Mod menu entry as it builds its menus - the first time a
// menu opens after UT has started, which is before anything else can be done
// - when the entry's line in the .int names no description (this one's does
// not, for that reason: the menu takes the entry's name and help from
// MenuCaption and MenuHelp below instead). It asks again each time the entry
// is chosen; the window started from there takes care of it then.
//
// So UTMovieMaker starts with UT, without the window having to be opened - each
// effect does nothing until it is switched on, by its box or by its key. It
// needs the game's window for that, the root of its menus (see BM_Keeper);
// none is handed over here, so it is looked for (FindRoot).
function Setup()
{
	if (MenuItem != None)
		return;
	if (StartKeeper())
		Log("started with UT.", 'UTMovieMaker');
	else
		Log("not started with UT - no game window found. Open it from the Mod menu.", 'UTMovieMaker');
}

// The keeper, made if there is none yet. (A toggle key asks for it too.)
static function bool StartKeeper()
{
	local UWindowRootWindow Root;
	local BM_Keeper K;

	Root = FindRoot();
	if (Root == None)
		return false;
	if (Root.FindChildWindow(class'BM_Keeper', true) != None)
		return true;
	K = BM_Keeper(Root.CreateWindow(class'BM_Keeper', 0, 0, 1, 1, None, True));
	if (K != None)
		K.SendToBack();
	return K != None;
}

// The game's window: the root of the console of this screen, which udemo finds
// for us (its own Mod menu entry starts the Demo Manager with UT the same way).
static function UWindowRootWindow FindRoot()
{
	local Player P;
	local WindowConsole C;

	P = class'udnative'.static.FindViewPort();
	if (P == None)
		return None;
	C = WindowConsole(P.Console);
	if (C == None)
		return None;
	return C.Root;
}

function Execute()
{
	local UWindowWindow W;

	if (MenuItem == None || MenuItem.Owner == None || MenuItem.Owner.Root == None)
		return;
	W = OpenWindow(MenuItem.Owner.Root);
	if (W != None)
		W.ShowWindow();
}

// The window key: the UTMovieMaker window opened the way the console key
// opens UWindow (quick-key mode) - the window alone, no menu bar and no
// pause, the world still drawn behind it - or closed again, which takes
// UWindow down too (BM_Window.Close). With the menus already up it is added
// to them.
static function ToggleWindow(UWindowRootWindow Root)
{
	local UWindowWindow W;
	local WindowConsole C;

	if (Root == None)
		return;
	C = Root.Console;
	if (C == None)
		return;
	StartKeeper();
	W = Root.FindChildWindow(class'BM_Window', true);
	if (W != None && W.bWindowVisible && (C.bUWindowActive || C.bQuickKeyEnable))
	{
		W.Close();
		if (C.bUWindowActive || C.bQuickKeyEnable)
			C.CloseUWindow();
		return;
	}
	if (!C.bShowConsole && !C.bUWindowActive && !C.bQuickKeyEnable)
	{
		C.bQuickKeyEnable = True;
		C.LaunchUWindow();
	}
	W = OpenWindow(Root);
	if (W != None)
	{
		// drawn while UWindow is in quick-key mode, which draws only these
		W.bLeaveOnscreen = True;
		W.ShowWindow();
		W.BringToFront();
	}
}

// The UTMovieMaker window: the one made before, or a new one. A window that
// is closed is hidden, and a hidden window is taken off its parent's list,
// where CreateWindow would no longer find it; the keeper, which stays,
// holds on to it. So it opens as it was left - its size, its tabs - for as
// long as the game runs.
static function BM_Window OpenWindow(UWindowRootWindow Root)
{
	local BM_Keeper K;
	local float WW, WH;

	StartKeeper();
	K = BM_Keeper(Root.FindChildWindow(class'BM_Keeper', true));
	if (K != None && K.Win != None)
	{
		K.Win.ShowWindow();
		K.Win.BringToFront();
		return K.Win;
	}
	WW = FMin(class'BM_Window'.default.FullW, Root.WinWidth - 8.0);
	WH = FMin(class'BM_Window'.default.FullH, Root.WinHeight - 24.0);
	// One window only: one that is open comes to the front.
	if (K != None)
	{
		K.Win = BM_Window(Root.CreateWindow(class'BM_Window',
			int(FMax(0.0, (Root.WinWidth - WW) / 2)), int(FMax(16.0, (Root.WinHeight - WH) / 2)), WW, WH, None, True));
		return K.Win;
	}
	return BM_Window(Root.CreateWindow(class'BM_Window',
		int(FMax(0.0, (Root.WinWidth - WW) / 2)), int(FMax(16.0, (Root.WinHeight - WH) / 2)), WW, WH, None, True));
}

defaultproperties
{
	MenuCaption="&UTMovieMaker"
	MenuHelp="Effects for demos: the Repeater, Matte, X-ray."
}
