//=============================================================================
// BM_ShadersPanel - the Custom Shaders tab: a row for each shader - its box, the
// file, its toggle key, a button for the shader's own settings (BM_ShaderWindow)
// and an X that takes the row away -, and a button for one more. Under a row is
// what is wrong with its shader, if something is. The settings are
// BM_ShaderSettings', which also tells the renderer.
//
// The controls of a row are made when it is first needed and hidden when it is
// taken away; which row they show is their place from the top.
//
// The files are the .glsl ones in the renderer's CustomShaders folder: the
// renderer is asked for them now and then while the tab is seen, so a file put
// there shows up by itself.
//=============================================================================
class BM_ShadersPanel extends BM_Kit;

const MOST = 50;                // BM_ShaderSettings'
const ROWH = 22;
const FILEX = 28;               // where the lists start, behind the boxes
const SETW = 48;                // the Settings buttons' width

var UWindowCheckbox RowOn[50];
var BM_LockCombo RowFile[50];
var UWindowSmallButton RowSet[50];
var BM_CloseBox RowX[50];
var UWindowLabelControl RowSay[50];
var int RowField[50];           // the number of its keybind field
var int Made;                   // rows there are controls for
var float Top;                  // where the first one is
var UWindowSmallButton BFolder, BMore, BDefaults;

var string Files;               // what the file lists have now ("a.glsl|b.glsl")
var string Doing;               // how each shader is doing, as the renderer says ("ok|off|...")
var bool bOurs, bCan;           // the renderer is ours; there can be custom shaders here
var int AskWait;                // frames until the renderer is asked again
var bool bShowing;              // the rows are being shown as the settings are: no change of the user's
var string Keys[51];            // the keys of each row, by its number
var int Frames, Scanned;        // for reading them all at once

function Created()
{
	Super.Created();
	class'BM_ShaderSettings'.static.Load();
	BFolder = AddButton("Open folder", "Opens the CustomShaders folder. Put your .glsl files there. The ReadMe in it tells how to write one.");
	Top = NextY + 4;
	BMore = AddButton("+ Add more shaders", "Adds a row for one more shader. Up to 50.");
	BDefaults = AddButton("Reset to Defaults", "Reset to default settings on the current tab.");
	Built();
}

function int Num()
{
	return class'BM_ShaderSettings'.default.NumRows;
}

// Row i's keybind (BM_Keys).
function int FxOf(int i)
{
	return class'BM_Keys'.static.ShaderFx(class'BM_ShaderSettings'.default.Id[i]);
}

function MakeRow(int i)
{
	RowOn[i] = UWindowCheckbox(CreateControl(class'BM_Check', 8, 0, 16, 12));
	RowOn[i].Align = TA_Right;
	RowOn[i].bAcceptsFocus = False;
	RowOn[i].SetHelpText("Switches this shader on or off. The top one lies on top of the others.");
	RowFile[i] = BM_LockCombo(CreateControl(class'BM_LockCombo', FILEX, 0, 140, 1));
	RowFile[i].SetFont(F_Normal);
	RowFile[i].SetEditable(False);
	RowFile[i].bAcceptsFocus = False;
	RowFile[i].SetHelpText("The shader to run over the picture. Located in System/MMOpenGL/CustomShaders.");
	Fill(RowFile[i]);
	RowField[i] = AddKeyField(0, "This shader on and off.");
	RowKeyButton[RowField[i]].Empty = "Toggle Keybind";
	RowSet[i] = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 190, 0, SETW, 16));
	RowSet[i].SetText("Settings");
	RowSet[i].SetFont(F_Normal);
	RowSet[i].bAcceptsFocus = False;
	RowSet[i].SetHelpText("Opens the settings of this shader in a window of their own.");
	RowX[i] = BM_CloseBox(CreateControl(class'BM_CloseBox', 300, 0, 12, 12));
	RowX[i].bAcceptsFocus = False;
	RowX[i].SetHelpText("Takes this row away, with its settings and its keybind.");
	RowSay[i] = UWindowLabelControl(CreateControl(class'UWindowLabelControl', FILEX, 0, 200, 14));
	RowSay[i].SetFont(F_Normal);
	RowSay[i].bAcceptsFocus = False;
}

// The rows, one under the other, and what comes after them.
function BeforePaint(Canvas C, float X, float Y)
{
	local int i, n, k;
	local float R, At, FileW, KeyW, TW, TH;
	local bool bRow;

	Frames++;
	n = Num();
	while (Made < n)
	{
		MakeRow(Made);
		Made++;
	}
	Super.BeforePaint(C, X, Y);
	// what the box, the Settings button and the X leave: the list's and the keybind's
	R = FMax(290, WinWidth - Room) - FILEX - SETW - 30;
	KeyW = FClamp(R * 0.36, 86, KeyFieldW);
	FileW = FClamp(R - KeyW, 90, 240);
	At = Top;
	C.Font = Root.Fonts[F_Normal];
	for (i = 0; i < Made; i++)
	{
		bRow = i < n;
		Show(RowOn[i], bRow);
		Show(RowFile[i], bRow);
		k = RowField[i];
		Show(RowKeyButton[k], bRow);
		Show(RowSet[i], bRow);
		Show(RowX[i], bRow);
		Show(RowSay[i], bRow && RowSay[i].Text != "");
		if (!bRow)
			continue;
		RowOn[i].WinTop = At + 2;
		RowFile[i].WinTop = At;
		RowFile[i].WinWidth = FileW;
		RowFile[i].EditBoxWidth = FileW;
		RowKeyButton[k].WinLeft = FILEX + FileW + 6;
		RowKeyButton[k].WinTop = At;
		RowKeyButton[k].WinWidth = KeyW;
		if (RowKeyFx[k] != FxOf(i))
		{
			RowKeyFx[k] = FxOf(i);
			RowKeyWait[k] = 0;
		}
		RowSet[i].WinLeft = RowKeyButton[k].WinLeft + KeyW + 6;
		RowSet[i].WinTop = At;
		RowX[i].WinLeft = RowSet[i].WinLeft + SETW + 6;
		RowX[i].WinTop = At + 3;
		At += ROWH;
		if (RowSay[i].Text != "")
		{
			RowSay[i].WinTop = At - 3;
			RowSay[i].WinWidth = WinWidth - Room - FILEX;
			At += 14;
		}
	}
	BMore.WinTop = At + 4;
	TextSize(C, BMore.Text, TW, TH);
	BMore.WinWidth = TW + 20;
	BDefaults.WinTop = BMore.WinTop + 22 + ResetGap;
	DesiredHeight = BDefaults.WinTop + 24;
}

// Every row's keys, read in one go: the game is asked for each key there is.
function string KeysOf(int i)
{
	local PlayerPawn P;
	local int k, n;
	local string KeyName;

	P = GetPlayerOwner();
	if (P != None && Scanned != Frames)
	{
		Scanned = Frames;
		for (n = 0; n < ArrayCount(Keys); n++)
			Keys[n] = "";
		for (k = 0; k < 255; k++)
		{
			KeyName = P.ConsoleCommand("KEYNAME" @ k);
			if (KeyName == "")
				continue;
			n = class'BM_Keys'.static.ShaderOf(P.ConsoleCommand("KEYBINDING" @ KeyName));
			if (n < 1 || n >= ArrayCount(Keys))
				continue;
			if (Keys[n] != "")
				Keys[n] = Keys[n] $ ", ";
			Keys[n] = Keys[n] $ KeyName;
		}
	}
	return Keys[Clamp(class'BM_Keys'.static.ShaderOf(class'BM_Keys'.static.Cmd(RowKeyFx[i])), 0, ArrayCount(Keys) - 1)];
}

// What the renderer answers, without the line break behind it.
function string Answer(string Command)
{
	local string S;

	S = GetPlayerOwner().ConsoleCommand(Command);
	while (S != "" && Asc(Right(S, 1)) <= 32)
		S = Left(S, Len(S) - 1);
	return S;
}

// Which word of List S is, from 0, or -1.
static function int Place(string List, string S)
{
	local int n;
	local string W;

	for (n = 0; n < 200; n++)
	{
		W = Word(List, n);
		if (W == "")
			return -1;
		if (W ~= S)
			return n;
	}
	return -1;
}

// A file as the lists show it.
static function string Shorn(string F)
{
	if (Right(F, 5) ~= ".glsl")
		return Left(F, Len(F) - 5);
	return F;
}

function Fill(BM_LockCombo B)
{
	local int n;
	local string W;

	B.List.Clear();
	B.AddItem("None");
	for (n = 0; n < 200; n++)
	{
		W = Word(Files, n);
		if (W == "")
			break;
		B.AddItem(Shorn(W));
	}
}

// The file lists filled anew. A file that is set but gone stays in them.
function FillFiles(string List)
{
	local int i;
	local string W;

	for (i = 0; i < Num(); i++)
	{
		W = class'BM_ShaderSettings'.default.File[i];
		if (W != "" && Place(List, W) < 0)
		{
			if (List != "")
				List = List $ "|";
			List = List $ W;
		}
	}
	if (List == Files)
		return;
	for (i = 0; i < Made; i++)
		if (RowFile[i].bListVisible)
			return;   // later: one is open
	Files = List;
	for (i = 0; i < Made; i++)
		Fill(RowFile[i]);
}

function SyncMore()
{
	local int i;
	local string S, W;
	local bool bOn;

	if (AskWait <= 0)
	{
		AskWait = 30;
		bOurs = class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "";
		bCan = bOurs && Answer("MOVIESHADER ALLOWED") ~= "yes";
		if (bCan)
		{
			FillFiles(Answer("MOVIESHADER LIST"));
			Doing = Answer("MOVIESHADER STATE");
		}
		else
			FillFiles(Files);
	}
	else
		AskWait--;
	bAllOff = !bCan;
	if (!bOurs)
		LockFor("Custom Shaders", false, true);
	else
	{
		OffWhy = "";
		if (!bCan)
			OffWhy = "Custom shaders work in demos and in games of your own, not online.";
		bOffVideo = false;
		bOffAudio = false;
	}
	bShowing = true;
	for (i = 0; i < Num() && i < Made; i++)
	{
		bOn = class'BM_ShaderSettings'.default.On[i] != 0;
		W = class'BM_ShaderSettings'.default.File[i];
		SyncCheck(RowOn[i], bOn);
		RowFile[i].SetLocked(false, Ink, Grey);
		S = Shorn(W);
		if (W == "")
			S = "None";
		if (!RowFile[i].bListVisible && RowFile[i].GetValue() != S)
			RowFile[i].SetValue(S);
		RowSet[i].bDisabled = W == "";
		RowX[i].bDisabled = false;
		S = "";
		if (bCan && bOn)
		{
			if (W == "")
				S = "Pick a shader.";
			else
			{
				S = Word(Doing, class'BM_ShaderSettings'.default.Id[i] - 1);
				if (S == "ok" || S == "off")
					S = "";
			}
		}
		if (RowSay[i].Text != S)
			RowSay[i].SetText(S);
		RowSay[i].SetTextColor(Red);
	}
	bShowing = false;
	LockButton(BMore, Num() >= MOST);
}

function Save()
{
	class'BM_ShaderSettings'.static.Save();
	AskWait = Min(AskWait, 3);
}

function Act(UWindowDialogControl C, byte E)
{
	local int i, k;

	if (E == DE_Click && C == BDefaults)
	{
		for (i = 0; i < Num(); i++)
			Unkey(i);
		class'BM_ShaderSettings'.static.Reset();
		Save();
		KeysChanged();
		return;
	}
	if (E == DE_Click && C == BFolder)
	{
		GetPlayerOwner().ConsoleCommand("MOVIESHADER FOLDER");
		return;
	}
	if (E == DE_Click && C == BMore)
	{
		class'BM_ShaderSettings'.static.Add();
		Save();
		return;
	}
	if (bShowing)
		return;
	for (i = 0; i < Num() && i < Made; i++)
	{
		if (E == DE_Click && C == RowSet[i])
		{
			class'BM_ShaderWindow'.static.Open(Self, class'BM_ShaderSettings'.default.Id[i]);
			return;
		}
		if (E == DE_Click && C == RowX[i])
		{
			if (bListening)
				StopListening();
			Unkey(i);
			class'BM_ShaderSettings'.static.Remove(i);
			Save();
			KeysChanged();
			return;
		}
		if (E == DE_Change && C == RowOn[i])
		{
			class'BM_ShaderSettings'.static.SetOn(i, RowOn[i].bChecked);
			Save();
			return;
		}
		if (E == DE_Change && C == RowFile[i])
		{
			k = RowFile[i].GetSelectedIndex();
			if (k == 0)
				class'BM_ShaderSettings'.static.SetFile(i, "");
			else if (k > 0)
				class'BM_ShaderSettings'.static.SetFile(i, Word(Files, k - 1));
			Save();
			return;
		}
	}
}

// Row i's keys cleared.
function Unkey(int i)
{
	class'BM_Keys'.static.UnbindAll(GetPlayerOwner(), class'BM_Keys'.static.Cmd(FxOf(i)));
}

defaultproperties
{
	Scanned=-1
}
