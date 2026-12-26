//=============================================================================
// BM_Window - the UTMovieMaker window's frame: title, resizing, and the status
// bar at the bottom, which shows the help text of whatever the mouse is on.
//=============================================================================
class BM_Window extends UWindowFramedWindow;

// The size it is made for; on a smaller screen it is made smaller and grown
// back as the screen allows (see FitToScreen).
var float FullW, FullH;
var float WantW, WantH;             // the size it is meant to be: FullW x FullH until the user sizes it
var bool  bFitting;                 // FitToScreen is sizing it (not the user)

var float DriverCheckIn;            // seconds until the demo driver check - see Tick
var int   ClockMs;                  // BM_Clock's
var bool  bDriverChecked;           // read as default.bDriverChecked: once per run of the game
var UWindowMessageBox DriverBox;    // the stock-driver question, while it is open
var bool  bFormatChecked;           // read as default.bFormatChecked: once per run of the game
var BM_Kit Listener;                // the tab whose keybind field waits for a key (see EscClose)
var BM_Kit Kits[16];                // the tabs with a Reset button, for Reset All Settings
var int NumKits;

// A tab with a Reset button, once (BM_Kit.Built).
function AddKit(BM_Kit K)
{
	local int i;

	for (i = 0; i < NumKits; i++)
		if (Kits[i] == K)
			return;
	if (NumKits < ArrayCount(Kits))
		Kits[NumKits++] = K;
}

// Reset All Settings: every tab's own reset, as its Reset button does (the
// effects switched off with it), and every keybind cleared - but not a tab
// locked as a whole (Video Settings with another renderer: its
// settings belong to MMOpenGL).
function ResetAll()
{
	local int i;

	for (i = 0; i < NumKits; i++)
	{
		if (Kits[i] == None || Kits[i].DefaultsBtn == None)
			continue;
		// (a tab not looked at yet has not read its driver: it does now)
		Kits[i].SyncMore();
		if (!Kits[i].bAllOff)
			Kits[i].Act(Kits[i].DefaultsBtn, DE_Click);
	}
	// every effect off, its tab made yet or not
	class'BM_Effects'.static.OnlyThis(-1);
	class'BM_ShaderSettings'.static.Reset();
	class'BM_ShaderSettings'.static.Save();
	// the Extras tab's, its tab made yet or not
	class'MM_Core'.default.bKeepPauseOnMenu = true;
	class'MM_Core'.default.bHideSeekMessages = true;
	class'MM_Core'.default.bWorldFloat = true;
	class'MM_Core'.default.bFixGameClock = true;
	class'MM_Core'.default.bSilenceNPLoader = true;
	class'MM_Core'.default.bHoldPoses = true;
	class'MM_Core'.default.bSkipButtons = true;
	class'MM_Core'.default.bToolButtons = true;
	class'MM_Core'.default.bToolAside = true;
	class'MM_Core'.static.StaticSaveConfig();
	if (GetPlayerOwner() != None && class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "")
		GetPlayerOwner().ConsoleCommand("set" @ class'MM_Core'.static.Dev(GetPlayerOwner()) @ "DemoPauseMouse True");
	// and every UTMovieMaker keybind cleared
	class'BM_Keys'.static.UnbindOurs(GetPlayerOwner());
	for (i = 0; i < NumKits; i++)
		if (Kits[i] != None)
			Kits[i].KeysChanged();
}

function Created()
{
	Super.Created();
	bSizable = True;
	bStatusBar = True;
	MinWinWidth = 340;
	MinWinHeight = 244;
	// made at the size the screen allows (see FitToScreen)
	WantW = FullW;
	WantH = FullH;
}

// Sized by the user: that is its size from now on, for as long as the game
// runs (the window is made once and kept: see BM_MenuItem).
function Resized()
{
	Super.Resized();
	if (!bFitting)
	{
		WantW = WinWidth;
		WantH = WinHeight;
	}
}

// No bigger than the screen and on it, as UT's Preferences window is: the
// larger UT's GUI scale, the fewer GUI units the screen is (Root.WinWidth and
// WinHeight are its size divided by the scale), and a window made for the
// usual scale would hang over the edges, its title bar or buttons out of
// reach. Checked again when the resolution or the scale changes, and each
// time it is shown (it is made once and kept). The tabs scroll what no longer
// fit. A window the user sized keeps that size wherever the screen has room.
function FitToScreen()
{
	local float W, H, MaxW, MaxH, TopMin;

	MaxW = FMax(Root.WinWidth - 8, 60);
	MaxH = FMax(Root.WinHeight - 24, 60);
	W = FMin(WantW, MaxW);
	H = FMin(WantH, MaxH);
	// (a change of size: centred again)
	if (W != WinWidth || H != WinHeight)
	{
		bFitting = true;
		SetSize(W, H);
		bFitting = false;
		WinLeft = int((Root.WinWidth - WinWidth) / 2);
		WinTop = int((Root.WinHeight - WinHeight) / 2);
	}
	// never with its title under the UT menu bar, where there is room
	TopMin = FMin(16, FMax(Root.WinHeight - WinHeight, 0));
	WinLeft = int(FClamp(WinLeft, 0, FMax(Root.WinWidth - WinWidth, 0)));
	WinTop = int(FClamp(WinTop, TopMin, FMax(Root.WinHeight - WinHeight, TopMin)));
}

// Opened by the window key, UWindow is in quick-key mode, which has no menu
// bar to close it by: closing the window takes UWindow down too, or the
// mouse cursor would stay over the demo.
function Close(optional bool bByParent)
{
	local WindowConsole WC;

	WC = Root.Console;
	Super.Close(bByParent);
	// (a shader's settings window can stay: it takes UWindow down then)
	if (!bByParent && WC != None && WC.bQuickKeyEnable && class'BM_ShaderWindow'.static.Find(Root, -1) == None)
		WC.CloseUWindow();
}

function ResolutionChanged(float W, float H)
{
	Super.ResolutionChanged(W, H);
	FitToScreen();
}

// The first time the window shows in a run of the game, it also arms the
// demo driver check - see Tick.
function WindowShown()
{
	Super.WindowShown();
	FitToScreen();
	if (!default.bDriverChecked || !default.bFormatChecked)
		DriverCheckIn = 0.5;
}

// Counts down to the checks WindowShown arms: half a second after the window
// first shows, the demo driver, then the Output Format - each once per run of
// the game, only while the window is on screen, and never on top of another
// prompt.
function Tick(float Delta)
{
	Super.Tick(Delta);
	// (a click brings this one to the front)
	class'BM_ShaderWindow'.static.Above(Self);
	if (DriverCheckIn <= 0.0 || !bWindowVisible)
		return;
	if (GetPlayerOwner() != None)
		Delta = class'BM_Clock'.static.Since(GetPlayerOwner().Level, ClockMs);
	DriverCheckIn -= Delta;
	if (DriverCheckIn > 0.0)
		return;
	if (Root.ModalWindow != None || DriverBox != None)
	{
		DriverCheckIn = 0.5;   // a prompt is up: ask once it has gone
		return;
	}
	if (!default.bDriverChecked)
	{
		default.bDriverChecked = true;
		CheckDemoDriver();
		DriverCheckIn = 0.5;   // then the format, once the driver prompt has gone
		return;
	}
	default.bFormatChecked = true;
	DriverCheckIn = 0;
	CheckFormat();
}

// The Output Format saved may not record here: another computer's card, a
// driver that went, a format made by Windows on Linux. Asked of MMOpenGL
// once per run, before any take, and put right at once - a take never
// changes its format on the way - with a word on what was done.
function CheckFormat()
{
	local int F, G;
	local string Why;

	class'MM_Core'.static.SettleFormat(GetPlayerOwner());
	F = class'MM_Core'.default.CaptureFormat;
	Why = class'MM_Core'.static.FormatProblem(GetPlayerOwner(), F);
	if (Why == "")
		return;
	G = class'MM_Core'.static.WorkingFormat(GetPlayerOwner());
	class'MM_Core'.default.CaptureFormat = G;
	class'MM_Core'.static.StaticSaveConfig();
	FormatNotice(class'MM_Core'.static.FormatTitle(F) @ "cannot record on this computer:" @ Why $ "."
		@ "The Output Format is now" @ class'MM_Core'.static.FormatTitle(G) $ "." $ WorkingNote(G));
}

// A word after a fall back to images: no video at all can be made here.
function string WorkingNote(int G)
{
	if (G == 0)
		return " No video format can be made here: the video libraries (System\\MMOpenGL) may be missing.";
	return "";
}

// An OK box on top of the window, about the Output Format.
function FormatNotice(string Msg)
{
	local UWindowMessageBox M;

	M = UWindowMessageBox(Root.CreateWindow(class'BM_MsgBox', 100, 100, 100, 100, Self));
	if (M == None)
		return;
	M.SetupMessageBox("Output Format", Msg, MB_OK, MR_OK, MR_OK, 0);
	ShowModal(M);
}

// UTMovieMaker is built on udemo. The engine's own demo driver,
// Engine.DemoRecDriver, plays demos without udemo's spectator and driver,
// which every tab and the timeline work through - so nothing would work.
// Only that exact driver is questioned: anything else is someone's chosen
// build of udemo, theirs to run.
function CheckDemoDriver()
{
	if (!(class'udnative'.static.SetDemoDriverClass("") ~= "Engine.DemoRecDriver"))
		return;
	DriverBox = UWindowMessageBox(Root.CreateWindow(class'BM_WarnBox', 100, 100, 100, 100, Self));
	if (DriverBox == None)
		return;
	DriverBox.SetupMessageBox("UTMovieMaker", "It appears you are using the outdated stock demo driver (Engine.DemoRecDriver). UTMovieMaker is built on udemo and does not work with the stock driver. Switch the Demo Driver to udemo now?", MB_YesNo, MR_No, MR_Yes, 0);
	ShowModal(DriverBox);
}

// Yes does what the Demo Driver setting in udemo's Demo Manager does: writes
// udemo as the driver, then says it takes a restart, in udemo's own words.
function MessageBoxDone(UWindowMessageBox W, MessageBoxResult Result)
{
	local UWindowMessageBox M;

	if (W != DriverBox)
		return;
	DriverBox = None;
	if (Result != MR_Yes)
		return;
	class'udnative'.static.SetDemoDriverClass("udemo.uDemoDriver");
	M = UWindowMessageBox(Root.CreateWindow(class'BM_MsgBox', 100, 100, 100, 100, Self));
	if (M == None)
		return;
	M.SetupMessageBox("Demo Driver Changed", "Your updated demo driver setting will take effect after restarting the game.", MB_OK, MR_OK, MR_OK, 0);
	ShowModal(M);
}

// Escape: a keybind field waiting for a key stops waiting (BM_Kit); else
// the window closes, as UT's windows do.
function EscClose()
{
	local BM_Kit K;

	K = Listener;
	Listener = None;
	if (K != None && K.EscapeKey())
		return;
	Super.EscClose();
}

defaultproperties
{
	ClockMs=-1
	FullW=400
	FullH=520
	ClientClass=Class'BM_Client'
	WindowTitle="UTMovieMaker v103"
}
