//=============================================================================
// BM_ExtrasPanel - the Extras tab: what UTMovieMaker does to a demo's
// playback itself, beside the takes and the effects:
// - World float (MM_Core.bWorldFloat, BM_Core.FloatFrame); it stands down
//   while BersCam's own World float is ticked
// - Keep demo paused when closing menus (MM_Core.bKeepPauseOnMenu, done by
//   BM_Core.MenuPauseFrame)
// - Hide seek messages (MM_Core.bHideSeekMessages, BM_Core.SeekFrame)
// - Fix game clock after seeks (MM_Core.bFixGameClock, BM_Core.ClockFrame)
// - Silence NPLoader in demos (MM_Core.bSilenceNPLoader, BM_NPLGuard)
// - Fix IG+ animations (MM_Core.bHoldPoses, BM_AnimHold)
// - Show -10s and +10s buttons (MM_Core.bSkipButtons, BM_Footer)
// - with BersCam installed: its buttons there too (MM_Core.bToolButtons), and
//   what it draws kept out of recordings (MM_Core.bToolAside)
// - Keep mouse when paused: the renderer's (MMOpenGL's DemoPauseMouse), so
//   locked with any other renderer
//=============================================================================
class BM_ExtrasPanel extends BM_Kit;

var UWindowCheckbox CbFloat, CbKeepPause, CbHideSeek, CbClock, CbNPL, CbPoses, CbPauseMouse, CbJumps, CbTool, CbAside;
var UWindowSmallButton BDefaults;
var string Dev;                 // the renderer's class (MM_Core.Dev)
var bool bOurs;                 // the renderer is ours
var bool bPauseMouse;           // its DemoPauseMouse, as last read
var int AskWait;                // frames until the renderer is asked again

function Created()
{
	Super.Created();
	Dev = class'MM_Core'.static.Dev(GetPlayerOwner());
	if (Dev == "")
		Dev = "MMOpenGL.MMOpenGLRenderDevice";

	AddHead("Demo playback");
	CbFloat = AddCheck("World float (freeze demo end)",
		"Keeps a demo from ending. Just before its end the demo stands still and the world keeps going. Seek back to play on. Demos only.");
	CbKeepPause = AddCheck("Keep demo paused when closing menus",
		"Closing UT's menu leaves a demo you paused paused. Without it, closing the menu plays the demo again. Demos only.");
	CbHideSeek = AddCheck("Hide seek messages",
		"Keeps udemo's lines on where a seek landed, the match info a seek can bring back, and World float's end message off the screen. The lines stay in the console. Demos only.");
	CbClock = AddCheck("Fix game clock after seeks",
		"After a seek the match timer and the scoreboard's times show where the demo is, instead of counting on from the demo's start. A seek back while paused keeps a mod's HUD timer (IG+) on the screen. Demos only.");
	CbNPL = AddCheck("Silence NPLoader in demos",
		"Keeps a demo recorded on a server with NPLoader from minimising the game to offer installing packages. Playing the demo needs none of them. Demos only.");
	CbPoses = AddCheck("Fix IG+ animations",
		"IG+ draws the players with animations of its own. They jump when a demo is paused, and get stuck in a recording. This puts both right. Demos only.");
	CbPauseMouse = AddCheck("Keep mouse when paused",
		"Keeps the mouse in the game in Windowed or Borderless while a demo is paused, so you can still look around. Demos only.");
	CbJumps = AddCheck("Show -10s and +10s buttons",
		"Two buttons beside Pause at the bottom, 10 seconds back and 10 seconds forward.");
	AddHead("BersCam");
	CbTool = AddCheck("Show BersCam buttons",
		"Adds BersCam's Play Camera and Seek Point 1 beside Pause at the bottom. Needs BersCam.");
	CbAside = AddCheck("Keep BersCam out of recordings",
		"BersCam's path, points and messages stay on your screen, but not in the recording. Needs BersCam.");
	NextY += 6;
	BDefaults = AddButton("Reset to Defaults", "Reset to default settings on the current tab.");
	Built();
}

function string GetDev(string Prop)
{
	if (GetPlayerOwner() == None)
		return "";
	return GetPlayerOwner().ConsoleCommand("get" @ Dev @ Prop);
}

function SetDev(string Prop, string V)
{
	if (bOurs && GetPlayerOwner() != None)
		GetPlayerOwner().ConsoleCommand("set" @ Dev @ Prop @ V);
}

function Save()
{
	class'MM_Core'.static.StaticSaveConfig();
}

function SyncMore()
{
	if (AskWait <= 0)
	{
		AskWait = 30;
		bOurs = class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "";
		if (bOurs)
			bPauseMouse = GetDev("DemoPauseMouse") ~= "True";
	}
	else
		AskWait--;
	SyncCheck(CbFloat, class'MM_Core'.default.bWorldFloat);
	SyncCheck(CbKeepPause, class'MM_Core'.default.bKeepPauseOnMenu);
	SyncCheck(CbHideSeek, class'MM_Core'.default.bHideSeekMessages);
	SyncCheck(CbClock, class'MM_Core'.default.bFixGameClock);
	SyncCheck(CbNPL, class'MM_Core'.default.bSilenceNPLoader);
	SyncCheck(CbPoses, class'MM_Core'.default.bHoldPoses);
	SyncCheck(CbJumps, class'MM_Core'.default.bSkipButtons);
	SyncCheck(CbTool, class'MM_Core'.default.bToolButtons);
	SyncCheck(CbAside, class'MM_Core'.default.bToolAside);
	LockCheck(CbTool, !class'BM_Footer'.static.HasTool());
	LockCheck(CbAside, !bOurs || !class'BM_Footer'.static.HasTool());
	SyncCheck(CbPauseMouse, bOurs && bPauseMouse);
	LockCheck(CbPauseMouse, !bOurs);
}

function Act(UWindowDialogControl C, byte E)
{
	if (E == DE_Click && C == BDefaults)
	{
		class'MM_Core'.default.bWorldFloat = true;
		class'MM_Core'.default.bKeepPauseOnMenu = true;
		class'MM_Core'.default.bHideSeekMessages = true;
		class'MM_Core'.default.bFixGameClock = true;
		class'MM_Core'.default.bSilenceNPLoader = true;
		class'MM_Core'.default.bHoldPoses = true;
		class'MM_Core'.default.bSkipButtons = true;
		class'MM_Core'.default.bToolButtons = true;
		class'MM_Core'.default.bToolAside = true;
		Save();
		bPauseMouse = true;
		SetDev("DemoPauseMouse", "True");
		return;
	}
	if (E != DE_Change)
		return;
	if (C == CbFloat)
		class'MM_Core'.default.bWorldFloat = CbFloat.bChecked;
	else if (C == CbKeepPause)
		class'MM_Core'.default.bKeepPauseOnMenu = CbKeepPause.bChecked;
	else if (C == CbHideSeek)
		class'MM_Core'.default.bHideSeekMessages = CbHideSeek.bChecked;
	else if (C == CbClock)
		class'MM_Core'.default.bFixGameClock = CbClock.bChecked;
	else if (C == CbNPL)
		class'MM_Core'.default.bSilenceNPLoader = CbNPL.bChecked;
	else if (C == CbPoses)
		class'MM_Core'.default.bHoldPoses = CbPoses.bChecked;
	else if (C == CbJumps)
		class'MM_Core'.default.bSkipButtons = CbJumps.bChecked;
	else if (C == CbTool)
		class'MM_Core'.default.bToolButtons = CbTool.bChecked;
	else if (C == CbAside)
		class'MM_Core'.default.bToolAside = CbAside.bChecked;
	else if (C == CbPauseMouse)
	{
		if (bOurs)
		{
			bPauseMouse = CbPauseMouse.bChecked;
			SetDev("DemoPauseMouse", string(bPauseMouse));
		}
		return;
	}
	else
		return;
	Save();
}

defaultproperties
{
}
