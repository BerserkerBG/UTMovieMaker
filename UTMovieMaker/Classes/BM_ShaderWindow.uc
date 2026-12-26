//=============================================================================
// BM_ShaderWindow - the settings window of one custom shader, opened by its
// Settings button on the Custom Shaders tab. What is in it is BM_ShaderOptions.
//
// It lies on top of the UTMovieMaker window, whichever of the two is used (Above),
// and stays open when that is closed, so a shader can be set with the whole picture
// in view: UWindow goes with whichever of these windows is closed last (see
// BM_Window.Close).
//
// It is as large as what is in it, but no higher than the UTMovieMaker window is made:
// what no longer fits scrolls. That goes until it is sized by hand. It is narrow, so a
// help text that is longer than its status bar slides along it (BM_HelpLine).
//=============================================================================
class BM_ShaderWindow extends UWindowFramedWindow;

const FullW = 272;
const FullH = 360;
const LESS = 130;           // no lower than this

var int  Id;                // the number of the shader's row (BM_ShaderSettings; set in the defaults before one is made)
var bool bRebuild;          // its contents are to be made anew (BM_ShaderOptions.AskRenderer)
var float FitW, FitH;       // the size it has been given: one it has by hand is another
var int  Fits;              // how often it has been fitted
var BM_HelpLine Help;       // what the status bar says

function Created()
{
	bSizable = True;
	bStatusBar = True;
	bLeaveOnscreen = True;   // drawn while UWindow is in quick-key mode, which draws only these
	Super.Created();
	Help = BM_HelpLine(CreateWindow(class'BM_HelpLine', 6, WinHeight - 15, WinWidth - 26, 13));
	MinWinWidth = 150;
	MinWinHeight = LESS;
	FitW = WinWidth;
	FitH = WinHeight;
}

// The row it is of, from the top, or -1: there is none any more.
function int Row()
{
	return class'BM_ShaderSettings'.static.Find(Id);
}

function string File()
{
	if (Row() < 0)
		return "";
	return class'BM_ShaderSettings'.default.File[Row()];
}

// The file's name for itself, or its own.
function Named(string T)
{
	if (T == "")
		T = class'BM_ShadersPanel'.static.Shorn(File());
	if (T == "")
		T = "Settings";
	WindowTitle = "Custom Shader" @ (Row() + 1) $ " -" @ T;
}

function Tick(float Delta)
{
	local BM_ShaderOptionsPage P;
	local float V, H;

	Super.Tick(Delta);
	// (its row has been taken away)
	if (Row() < 0)
	{
		Close();
		return;
	}
	if (bRebuild)
	{
		// made anew, and scrolled to where it was
		bRebuild = false;
		P = BM_ShaderOptionsPage(ClientArea);
		if (P != None)
		{
			V = P.VertSB.Pos;
			H = P.HorizSB.Pos;
			P.Close(true);
		}
		ClientArea = CreateWindow(ClientClass, 4, 16, WinWidth - 8, WinHeight - 32, OwnerWindow);
		P = BM_ShaderOptionsPage(ClientArea);
		P.Back = V;
		P.BackH = H;
		P.BackLeft = 8;
	}
	Fit();
}

// As large as what is in it, as far as the screen has room below it and the UTMovieMaker
// window is high.
function Fit()
{
	local UWindowDialogClientWindow In;
	local float W, H, Most;

	if (WinWidth != FitW || WinHeight != FitH || BM_ShaderOptionsPage(ClientArea) == None)
		return;
	In = BM_ShaderOptionsPage(ClientArea).ClientArea;
	W = FMin(In.DesiredWidth + 8, Root.WinWidth);
	H = In.DesiredHeight + 32;
	Most = FMax(FMin(class'BM_Window'.default.FullH, Root.WinHeight - 24), LESS);
	if (Fits > 1)
		Most = FMin(Most, FMax(Root.WinHeight - WinTop, FMax(FitH, LESS)));
	H = FClamp(H, LESS, Most);
	if (W != WinWidth || H != WinHeight)
	{
		if (WinLeft + W > Root.WinWidth)
			WinLeft = FMax(Root.WinWidth - W, 0);
		SetSize(W, H);
	}
	// (just opened: all of it on the screen)
	if (Fits < 2)
		WinTop = FClamp(WinTop, 16, FMax(Root.WinHeight - WinHeight, 16));
	Fits++;
	FitW = WinWidth;
	FitH = WinHeight;
}

function Resized()
{
	Super.Resized();
	if (Help == None)
		return;
	Help.WinTop = WinHeight - 15;
	Help.SetSize(FMax(WinWidth - 26, 10), 13);
}

// (the look writes the text at its beginning: Help does that instead)
function Paint(Canvas C, float X, float Y)
{
	local string S;

	S = StatusBarText;
	StatusBarText = "";
	Super.Paint(C, X, Y);
	StatusBarText = S;
	Help.Says = S;
}

// The settings windows there are, straight above Main in the order they are drawn in,
// as they lie among themselves. (To bring one to the front as UWindow does would take
// the keyboard from Main.)
static function Above(UWindowWindow Main)
{
	local UWindowWindow W, Next, At, Parent;

	Parent = Main.ParentWindow;
	At = Main;
	for (W = Parent.FirstChildWindow; W != None && W != Main; W = Next)
	{
		Next = W.NextSiblingWindow;
		if (BM_ShaderWindow(W) == None)
			continue;
		// out of the row ...
		if (W.PrevSiblingWindow != None)
			W.PrevSiblingWindow.NextSiblingWindow = Next;
		else
			Parent.FirstChildWindow = Next;
		Next.PrevSiblingWindow = W.PrevSiblingWindow;
		// ... and in again
		W.PrevSiblingWindow = At;
		W.NextSiblingWindow = At.NextSiblingWindow;
		if (At.NextSiblingWindow != None)
			At.NextSiblingWindow.PrevSiblingWindow = W;
		else
			Parent.LastChildWindow = W;
		At.NextSiblingWindow = W;
		At = W;
	}
}

// The settings window of the shader in the row numbered k, opened, or brought to
// the front.
static function Open(UWindowWindow From, int k)
{
	local BM_ShaderWindow W;
	local UWindowRootWindow Root;
	local UWindowWindow Main;
	local float L, T;
	local int i;

	Root = From.Root;
	W = Find(Root, k);
	if (W != None)
	{
		W.bRebuild = true;
		W.ShowWindow();
		W.BringToFront();
		return;
	}
	// (each a little lower than the last)
	i = class'BM_ShaderSettings'.static.Find(k) % 8;
	Main = From.GetParent(class'BM_Window');
	L = (Root.WinWidth - FullW) / 2;
	T = 40 + i * 20;
	if (Main != None)
	{
		// beside the UTMovieMaker window, on the side with more room
		L = Main.WinLeft + Main.WinWidth + 4;
		if (Root.WinWidth - L < Main.WinLeft)
			L = Main.WinLeft - FullW - 4;
		T = Main.WinTop + i * 20;
	}
	L = FClamp(L, 0, FMax(Root.WinWidth - FullW, 0));
	T = FClamp(T, 16, FMax(Root.WinHeight - FullH, 16));
	class'BM_ShaderWindow'.default.Id = k;
	Root.CreateWindow(class'BM_ShaderWindow', L, T, FMin(FullW, Root.WinWidth), FMin(FullH, Root.WinHeight - 16));
}

// The window of the row numbered k (any that is open for -1), or None.
static function BM_ShaderWindow Find(UWindowRootWindow Root, int k)
{
	local UWindowWindow W;

	for (W = Root.FirstChildWindow; W != None; W = W.NextSiblingWindow)
		if (BM_ShaderWindow(W) != None && ((k < 0 && W.bWindowVisible) || BM_ShaderWindow(W).Id == k))
			return BM_ShaderWindow(W);
	return None;
}

// The last of them to close takes UWindow down, when it was opened by a key.
function Close(optional bool bByParent)
{
	local WindowConsole WC;
	local UWindowWindow Main;

	WC = Root.Console;
	Super.Close(bByParent);
	if (bByParent || WC == None || !WC.bQuickKeyEnable)
		return;
	Main = Root.FindChildWindow(class'BM_Window', true);
	if ((Main == None || !Main.bWindowVisible) && Find(Root, -1) == None)
		WC.CloseUWindow();
}

defaultproperties
{
	ClientClass=Class'BM_ShaderOptionsPage'
	WindowTitle="Settings"
}
