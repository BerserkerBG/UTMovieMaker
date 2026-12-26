//=============================================================================
// BM_Keeper - keeps UTMovieMaker going from one level to the next.
//
// BM_Core is an actor and ends with its level. This is a window, and the
// game's windows last until UT is closed. The Mod menu entry makes one as UT
// starts (BM_MenuItem.Setup), and the UTMovieMaker window when it is opened, so
// UTMovieMaker runs from then on with the window open or closed.
//
// A new level gets its BM_Core from EnsureCore. The game tells its windows
// when a level has changed, but only when the new level's name differs from
// the last one - restarting a map, or playing a second demo on the same map,
// goes unannounced. So the asking is done by BM_Watch, an actor in the entry
// level, which is the one level that is always there: it calls EnsureCore
// every frame. What the window itself is still needed for is the notice
// before a level goes away, which lets BM_Core take its echoes away and give
// the textures their colour back first.
//
// It also tells MMOpenGL where in a picture the game's windows begin, as the colour
// grade is not for them (BeforePaint): it is the first of them to be drawn (BM_Watch
// sees to that).
//
// It is one pixel in the corner and lets the mouse through. A window that is
// hidden is taken off its parent's list and would hear nothing, so it stays
// shown, and closing it closes the menus instead of hiding it.
//=============================================================================
class BM_Keeper extends UWindowWindow;

var BM_Core Core;
var BM_Window Win;            // the UTMovieMaker window, made once and kept while hidden (see BM_MenuItem.OpenWindow)
var BM_Watch Watch;
var config bool bToggleWindow;   // the window key: "set BM_Keeper bToggleWindow True" (BM_Keys), acted on by BM_Watch. Config, as online SET changes config properties only; the game writes it to the ini, so it is cleared there too (ClearToggle)

var config int ShaderKey;        // a custom shader's toggle key: "set BM_Keeper ShaderKey 3", its row's number (BM_ShaderSettings.Id). The same way

function Created()
{
	Super.Created();
	// left set by a game that ended before it was acted on
	if (bToggleWindow || ShaderKey != 0)
		ClearToggle();
	FindWatch();
}

// The one BM_Watch there is, or a new one, and tell it to work with this
// window from now on.
function FindWatch()
{
	local LevelInfo Entry;
	local BM_Watch W;

	Watch = None;
	if (GetPlayerOwner() == None)
		return;
	Entry = GetEntryLevel();
	if (Entry == None)
		return;
	foreach Entry.AllActors(class'BM_Watch', W)
		if (!W.bDeleteMe)
			Watch = W;
	if (Watch == None)
		Watch = Entry.Spawn(class'BM_Watch');
	if (Watch != None)
		Watch.Keeper = self;
}

// What the keys have set, back as it was, in the ini as well.
function ClearToggle()
{
	bToggleWindow = false;
	ShaderKey = 0;
	SaveConfig();
}

// The level's BM_Core: the one there is, or a new one. None in the entry
// level - the empty one the game keeps behind everything - and in any level
// that is not a demo being played.
function BM_Core EnsureCore()
{
	local PlayerPawn P;
	local BM_Core C;

	P = GetPlayerOwner();
	if (P == None)
	{
		Core = None;
		return None;
	}
	if (Watch == None || Watch.bDeleteMe)
		FindWatch();
	if (Core != None && (Core.bDeleteMe || Core.Level != P.Level))
		Core = None;
	if (Core != None)
		return Core;
	// Only where a demo is being played: nothing of this mod is ever put into
	// a game, on this machine or on a server.
	if (P.Level == GetEntryLevel() || class'udnative'.static.DemoActive(P.XLevel) != 2)
		return None;
	foreach P.AllActors(class'BM_Core', C)
		if (!C.bDeleteMe)
			Core = C;
	if (Core == None)
		Core = P.Spawn(class'BM_Core');
	return Core;
}

// The level's BM_Core, for the window's tabs: through the keeper there is
// (BM_Client makes it).
static function BM_Core CoreOf(UWindowRootWindow Root)
{
	local BM_Keeper K;

	if (Root == None)
		return None;
	K = BM_Keeper(Root.FindChildWindow(class'BM_Keeper', true));
	if (K == None)
		return None;
	return K.EnsureCore();
}

function BeforePaint(Canvas C, float X, float Y)
{
	Super.BeforePaint(C, X, Y);
	if (Root.Console.bNoDrawWorld)
		GetPlayerOwner().ConsoleCommand("MOVIEWINDOWS ALL");
	else if (Root.bUWindowActive || Root.bQuickKeyEnable)
		GetPlayerOwner().ConsoleCommand("MOVIEWINDOWS");
}

function Close(optional bool bByParent)
{
	Root.Console.CloseUWindow();
}

function bool CheckMousePassThrough(float X, float Y)
{
	return True;
}

// The old level is about to go: no echo left in it, every texture its
// colour again, and nothing here pointing into it any longer.
function NotifyBeforeLevelChange()
{
	Super.NotifyBeforeLevelChange();
	if (Core != None && !Core.bDeleteMe)
		Core.Shutdown();
	Core = None;
}

function NotifyAfterLevelChange()
{
	Super.NotifyAfterLevelChange();
	EnsureCore();
}

defaultproperties
{
	bTransient=True
}
