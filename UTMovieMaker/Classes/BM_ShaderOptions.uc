//=============================================================================
// BM_ShaderOptions - what is in a custom shader's settings window
// (BM_ShaderWindow): what its time goes by, a test shot, and the settings its
// file has, which can be any: a slider, a number, a box to tick, a list, a
// colour, a button, a picture, the name of a mesh, a texture or a player of the
// game's, a line of text. The file says which (lines that start with //@,
// see the ReadMe in the renderer's CustomShaders folder), the renderer reads
// them (MOVIESHADER SETTINGS), and this makes a control of each.
//
// The values are kept by BM_ShaderSettings, for the row and the file, and only
// those that are not the file's own. When the file is saved with other settings in
// it, or another file is picked, the window makes a new one of these (Rebuild). All
// of it can be set while the shader is off.
//
// THE LAYOUT is this page's own from top to bottom (Arrange), every time it is drawn:
// a setting can be there only while another one is so (IsThere: "when" in the file),
// and a text takes as many lines as it needs. From left to right the rows go by
// BM_Kit. A control is made when it is first needed.
//
// SECTIONS THAT REPEAT (//@textures, //@meshes) are all in the renderer's list, and a
// setting says how many of them there are: the button for one more adds to it, and the
// X on one takes it away, with those below it moving up.
//
// NAMES. The name of a mesh or a player that is to be shown as another is typed, or
// captured: what is in the middle of the picture is taken (MOVIESHADER MIDDLE). Textures
// are listed (BM_WornList): those of whoever is watched, to be copied and pasted.
//=============================================================================
class BM_ShaderOptions extends BM_Kit;

const MAXOPT = 240;
const R_OPT = 100;          // the rows' numbers: this, plus four for each setting (a colour has three)
const P_OPT = 1100;         // the lists'
const P_CLOCK = 1;
const P_TEST = 2;
const PAGEW = 264;          // the width it is made for
const FIREW = 30;
const CAPTUREW = 52;
const SLOTS = 8;            // a mesh's texture slots
const WORNH = 131;          // the height of the list of textures

var int ShaderNo;               // the number of its row (BM_ShaderSettings)
var string File;
var int Serial;                 // what the renderer's count of its settings was when this was made (-1: it has none)
var string Tests;               // the shots it can be tested with
var int TestPick;
var int FileClock;              // what the file has its time go by: 0 the game's, 1 real time

var int NumOpts;
var string OptKind[240], OptName[240], OptLabel[240], OptHelp[240], OptItems[240], OptDef[240];
var float  OptMin[240], OptMax[240], OptDefV[240], OptStep[240];
// When it is there: up to two settings (their places here, or -1), how each is compared
// (0 it is on, 1 it is so, 2 it is more than that) and with what.
var int OptIf[240], OptIfHow[240], OptIfV[240], OptIf2[240], OptIf2How[240], OptIf2V[240];
var string OptNow[240];                  // its value (Value), as it was at change number ...
var int OptNowAt[240];
var byte OptMade[240], OptSeen[240];     // its controls have been made; they are shown
var int OptRow[240];                     // the first of its rows, or its list
var string OptInk[240], OptInkFor[240];  // a colour as it has to be drawn to look as in the picture, and which one
var int InkWait;                         // frames until that is asked again (the brightness may have been changed)
var UWindowCheckbox OptCheck[240];
var UWindowSmallButton OptButton[240];   // a button, or a name's Capture
var UWindowLabelControl OptLine[240];    // a heading, or a field's label
var BM_CloseBox OptX[240];               // a heading's X
var BM_Edit OptText[240];                // a text or a name
var BM_Words OptWords[240];              // a text of the file's
var string OptWas[240];                  // of a mesh's texture slot: what is in it by itself
var byte OptUsed[240];                   // ... the mesh has it
var UWindowSmallButton BTest, BReset;
var BM_WornList Worn;
var UWindowLabelControl WornLine;
var BM_Words NoteWords;                  // the line at the top (Note is not used here)
var bool bLooks;                         // it wants to know what is in the middle of the picture
var bool bShowing;                       // they are being shown as the settings are: no change of the user's
var int Fitted;                          // for so many rows the number boxes have been made as wide as they need to be

var string Pictures;            // the pictures in the folder
var string Say;                 // what the renderer has to say of it
var bool bCan;                  // there can be custom shaders here
var int AskWait, WornWait;

function Created()
{
	local string All, L, S;
	local int i;
	local bool bTimed;

	Super.Created();
	PickLess = FIREW + 4;
	LabelLeast = 60;
	bBrief = true;
	ShaderNo = BM_ShaderWindow(GetParent(class'BM_ShaderWindow')).Id;
	File = BM_ShaderWindow(GetParent(class'BM_ShaderWindow')).File();
	NoteWords = BM_Words(CreateControl(class'BM_Words', 8, NextY, PAGEW - 8 - Room, 14));
	NoteWords.SetFont(F_Normal);
	NoteWords.bAcceptsFocus = False;
	NextY += 18;
	Serial = -1;
	if (File != "" && Can())
	{
		// (the file may have been picked in this very frame)
		class'BM_ShaderSettings'.static.Sync(GetPlayerOwner(), true);
		All = GetPlayerOwner().ConsoleCommand("MOVIESHADER" @ ShaderNo @ "SETTINGS");
	}
	// the first line is of the file, then one for each setting
	L = Cut(All, 10);
	S = Cut(L, 9);
	BM_ShaderWindow(GetParent(class'BM_ShaderWindow')).Named(S);
	Tests = Cut(L, 9);
	FileClock = int(Cut(L, 9));
	if (L != "")
		Serial = int(Cut(L, 9));
	bTimed = int(L) != 0;
	if (bTimed)
		AddPick(P_CLOCK, "Time", "Game time|Real time",
			"Game time stops in a pause and slows down in slow motion. Real time always runs.");
	if (Tests != "")
	{
		AddPick(P_TEST, "Test shot", Tests, "The shot that Fire sends.");
		BTest = AddButton("Fire", "Sends a made-up shot out of the view. Works in a pause too. Only this shader knows of it.");
	}
	while (All != "" && i < MAXOPT)
	{
		L = Cut(All, 10);
		if (L == "" || Asc(L) <= 32)
			continue;
		NumOpts = i + 1;
		ReadOpt(i, L);
		i++;
	}
	for (i = 0; i < NumOpts; i++)
		ReadWhen(i);
	BReset = AddButton("Reset", "Puts every setting of this shader back to what its file says.");
	Built();
	DesiredWidth = PAGEW;
	DesiredHeight = Guess();
}

// About how high it will be, for the window before any of it has been drawn (Arrange).
function float Guess()
{
	local int i;
	local float H;

	H = 60 + NumPicks * 20;
	for (i = 0; i < NumOpts; i++)
	{
		if (!IsThere(i))
			continue;
		switch (OptKind[i])
		{
			case "section": H += 26; break;
			case "text":    H += 28; break;
			case "color":   H += 60; break;
			case "check":   H += 18; break;
			case "worn":    H += WORNH + 24; break;
			case "more":    H += 28; break;
			case "button":  H += 22; break;
			default:        H += 20; break;
		}
	}
	return H;
}

// S up to the next character number Ch, taken off it.
static function string Cut(out string S, int Ch)
{
	local int i;
	local string W;

	i = InStr(S, Chr(Ch));
	if (i < 0)
	{
		W = S;
		S = "";
		return W;
	}
	W = Left(S, i);
	S = Mid(S, i + 1);
	return W;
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

//-----------------------------------------------------------------------------
// The settings.

// One of them, from the renderer's line about it: its kind, name, label, help,
// value, the file's own, the least, the most, the step, a list's words, when it is
// there (and what is wrong with it, which the tab says).
function ReadOpt(int i, string L)
{
	OptKind[i] = Cut(L, 9);
	OptName[i] = Cut(L, 9);
	OptLabel[i] = Cut(L, 9);
	OptHelp[i] = Cut(L, 9);
	Cut(L, 9);
	OptDef[i] = Cut(L, 9);
	OptDefV[i] = float(OptDef[i]);
	OptMin[i] = float(Cut(L, 9));
	OptMax[i] = float(Cut(L, 9));
	OptStep[i] = float(Cut(L, 9));
	OptItems[i] = Cut(L, 9);
	// (kept there until all of them are known)
	OptNow[i] = Cut(L, 9);
	OptNowAt[i] = -1;
	if (OptHelp[i] == "")
		OptHelp[i] = OptLabel[i] $ ".";
	if (OptKind[i] == "meshname")
		bLooks = true;
	if (OptKind[i] == "texture" || OptKind[i] == "replace")
		Pictures = Answer("MOVIESHADER PICTURES");
}

function ReadWhen(int i)
{
	local string S;

	S = OptNow[i];
	OptNow[i] = "";
	ReadIf(Cut(S, 38), OptIf[i], OptIfHow[i], OptIfV[i]);
	ReadIf(S, OptIf2[i], OptIf2How[i], OptIf2V[i]);
}

// "Name", "Name=2", "Name>2" or "Name<2".
function ReadIf(string S, out int Which, out int How, out int V)
{
	local string Name;
	local int k;

	Which = -1;
	How = 0;
	if (S == "")
		return;
	Name = S;
	if (InStr(S, "=") > 0)
	{
		Name = Cut(S, 61);
		How = 1;
	}
	else if (InStr(S, ">") > 0)
	{
		Name = Cut(S, 62);
		How = 2;
	}
	else if (InStr(S, "<") > 0)
	{
		Name = Cut(S, 60);
		How = 3;
	}
	V = int(S);
	for (k = 0; k < NumOpts; k++)
		if (OptName[k] != "" && OptName[k] == Name)
			Which = k;
}

function bool Holds(int Which, int How, int V)
{
	local int N;

	if (Which < 0)
		return true;
	N = int(float(Value(Which)) + 0.5);
	if (How == 1)
		return N == V;
	if (How == 2)
		return N > V;
	if (How == 3)
		return N < V;
	return N != 0;
}

// Is setting i to be seen as things are?
function bool IsThere(int i)
{
	if (!Holds(OptIf[i], OptIfHow[i], OptIfV[i]) || !Holds(OptIf2[i], OptIf2How[i], OptIf2V[i]))
		return false;
	// a texture slot the mesh does not have; the first one says so while there is no telling
	if (OptKind[i] == "slot")
		return OptUsed[i] != 0 || (SlotOf(i) == 0 && NoSlots(i));
	return true;
}

// Which of its mesh's texture slots setting i is. (They come one after the other, behind
// the box that shows them: the list, the name, the other name, the box.)
function int SlotOf(int i)
{
	local int n;

	while (n < SLOTS && i - n > 0 && OptKind[i - n - 1] == "slot")
		n++;
	return n;
}

function bool NoSlots(int First)
{
	local int k;

	for (k = 0; k < SLOTS && First + k < NumOpts && OptKind[First + k] == "slot"; k++)
		if (OptUsed[First + k] != 0)
			return false;
	return true;
}

// What a mesh's texture slots are and what is in them, asked of the renderer: Box is the
// setting that shows them.
function AskSlots(int Box)
{
	local string S, One;
	local int k, n;

	S = Answer("MOVIESHADER SLOTS" @ int(float(Value(Box - 3)) + 0.5) @ Value(Box - 2) $ "|" $ Value(Box - 1));
	for (k = 1; k <= SLOTS; k++)
	{
		OptUsed[Box + k] = 0;
		OptWas[Box + k] = "";
	}
	while (S != "")
	{
		One = Cut(S, 124);
		n = int(Cut(One, 61));
		if (n < 0 || n >= SLOTS)
			continue;
		OptUsed[Box + 1 + n] = 1;
		OptWas[Box + 1 + n] = One;
	}
}

// A setting's value as it is now: the user's, or the file's own.
function string Value(int i)
{
	local string S;
	local int n;

	if (OptNowAt[i] == class'BM_ShaderSettings'.default.Changes)
		return OptNow[i];
	OptNowAt[i] = class'BM_ShaderSettings'.default.Changes;
	OptNow[i] = OptDef[i];
	if (OptName[i] == "")
		return OptNow[i];
	S = ";" $ class'BM_ShaderSettings'.static.GetSet(ShaderNo, File) $ ";";
	n = InStr(S, ";" $ OptName[i] $ "=");
	if (n >= 0)
	{
		S = Mid(S, n + Len(OptName[i]) + 2);
		OptNow[i] = Left(S, InStr(S, ";"));
	}
	return OptNow[i];
}

function SetValue(int i, string V)
{
	class'BM_ShaderSettings'.static.SetOwn(ShaderNo, File, OptName[i], V, V ~= OptDef[i]);
}

//-----------------------------------------------------------------------------
// The controls.

function UWindowLabelControl MakeLine(string T, int Font)
{
	local UWindowLabelControl L;

	L = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 200, 14));
	L.SetFont(Font);
	L.SetText(T);
	L.bAcceptsFocus = False;
	return L;
}

function UWindowSmallButton MakeButton(string T, string Help)
{
	local UWindowSmallButton B;

	B = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 8, NextY, CAPTUREW, 16));
	B.SetText(T);
	B.SetFont(F_Normal);
	B.SetHelpText(Help);
	B.bAcceptsFocus = False;
	return B;
}

function MakeOpt(int i)
{
	local string Label, Help, S;
	local int c, R;
	local float Step;

	OptMade[i] = 1;
	OptSeen[i] = 1;
	Label = OptLabel[i];
	Help = OptHelp[i];
	Step = OptStep[i];
	R = R_OPT + i * 4;
	OptRow[i] = NumRows;
	switch (OptKind[i])
	{
		case "section":
			OptLine[i] = AddHead(Label);
			if (OptItems[i] != "")
			{
				OptX[i] = BM_CloseBox(CreateControl(class'BM_CloseBox', 200, NextY, 12, 12));
				OptX[i].bAcceptsFocus = False;
				OptX[i].SetHelpText("Takes this section away.");
			}
			break;
		case "text":
			OptWords[i] = BM_Words(CreateControl(class'BM_Words', 8, NextY, 200, 14));
			OptWords[i].SetFont(F_Normal);
			OptWords[i].SetText(Label);
			OptWords[i].bAcceptsFocus = False;
			break;
		case "slider":
		case "number":
			AddRow(R, Label, OptMin[i], OptMax[i], OptMin[i], OptMax[i], Help, OptKind[i] == "number");
			if (Step <= 0 && OptKind[i] == "number")
				Step = 1;
			if (Step > 0)
				SetStep(R, Step);
			if (Whole(Step) && Whole(OptDefV[i]) && Step >= 1)
				SetWhole(R, 1);
			else if (Step > 0 && Step < 0.0095 && OptMin[i] >= 0)
				SetWhole(R, 3);
			break;
		case "check":
			OptCheck[i] = AddCheck(Label, Help);
			break;
		case "list":
			OptRow[i] = NumPicks;
			AddPick(P_OPT + i, Label, OptItems[i], Help);
			break;
		case "string":
		case "skinname":
		case "path":
		case "slot":
		case "meshname":
		case "mesh":
			OptLine[i] = MakeLabel(NextY, Label, Help);
			OptText[i] = BM_Edit(CreateControl(class'BM_Edit', 90, NextY, 200, 16));
			OptText[i].SetFont(F_Normal);
			OptText[i].SetMaxLength(255);
			OptText[i].bAcceptsFocus = False;
			OptText[i].SetHelpText(Help);
			// (what is shown instead is not there to be captured)
			if (OptKind[i] == "meshname" && OptItems[i] != "instead")
				OptButton[i] = MakeButton("Capture", "Takes the name of what is in the middle of the picture.");
			break;
		case "texture":
		case "replace":
			S = "None";
			if (OptKind[i] == "replace")
				S = "The game's own";
			if (Pictures != "")
				S = S $ "|" $ Pictures;
			// (one that is set but is not there stays in the list)
			if (Value(i) != "" && Place(S, Value(i)) < 0)
				S = S $ "|" $ Value(i);
			if (OptDef[i] != "" && Place(S, OptDef[i]) < 0)
				S = S $ "|" $ OptDef[i];
			OptItems[i] = S;
			OptRow[i] = NumPicks;
			AddPick(P_OPT + i, Label, S, Help);
			break;
		case "color":
			AddRow(R, Label, 0, 255, 0, 255, Help @ "Red.");
			AddRow(R + 1, "", 0, 255, 0, 255, Help @ "Green.");
			AddRow(R + 2, "", 0, 255, 0, 255, Help @ "Blue.");
			for (c = 0; c < 3; c++)
			{
				SetStep(R + c, 1);
				SetWhole(R + c, 1);
			}
			break;
		case "button":
		case "more":
			OptButton[i] = MakeButton(Label, Help);
			break;
		case "worn":
			WornLine = MakeLine("", F_Bold);
			Worn = BM_WornList(CreateControl(class'BM_WornList', 8, NextY, 200, WORNH));
			Worn.SetHelpText(Help);
			break;
	}
}

// All of setting i's controls, shown or hidden.
function SeeOpt(int i, bool bSee)
{
	local int c;

	OptSeen[i] = byte(bSee);
	switch (OptKind[i])
	{
		case "slider":
		case "number":
			RowHidden[OptRow[i]] = byte(!bSee);
			break;
		case "color":
			for (c = 0; c < 3; c++)
				RowHidden[OptRow[i] + c] = byte(!bSee);
			break;
		case "list":
		case "texture":
		case "replace":
			Show(Pick[OptRow[i]], bSee);
			Show(PickLabel[OptRow[i]], bSee && PickLabel[OptRow[i]].Text != "");
			break;
		case "worn":
			Show(WornLine, bSee);
			Show(Worn, bSee);
			break;
	}
	Show(OptCheck[i], bSee);
	Show(OptButton[i], bSee);
	Show(OptLine[i], bSee && OptLine[i] != None && OptLine[i].Text != "");
	Show(OptX[i], bSee);
	Show(OptText[i], bSee);
	Show(OptWords[i], bSee);
}

// The field's label, its field over the width there is, and its button behind it.
function PutField(int i, float Y)
{
	local float R;

	OptLine[i].WinTop = Y + 2;
	OptText[i].WinTop = Y;
	R = WinWidth - Room;
	if (OptButton[i] != None)
	{
		OptButton[i].WinWidth = CAPTUREW;
		if (OptLine[i].Text == "" && i > 0 && OptKind[i - 1] == "list")
		{
			// beside the list it goes with
			PickW[OptRow[i - 1]] = 64;
			OptButton[i].WinLeft = Pick[OptRow[i - 1]].WinLeft + 68;
			OptButton[i].WinTop = Pick[OptRow[i - 1]].WinTop;
		}
		else
		{
			R -= CAPTUREW + 4;
			OptButton[i].WinLeft = R + 4;
			OptButton[i].WinTop = Y;
		}
	}
	OptText[i].WinLeft = LabelX;
	OptText[i].WinWidth = FMax(R - LabelX, 40);
	OptText[i].EditBoxWidth = OptText[i].WinWidth;
}

// All of it, one under the other, from Y on. Where the next would go.
function float Arrange(Canvas C, float Y)
{
	local int i, k;
	local float TW, TH, W;

	W = WinWidth - Room - 8;
	for (i = 0; i < NumOpts; i++)
	{
		if (OptSeen[i] == 0)
			continue;
		k = OptRow[i];
		switch (OptKind[i])
		{
			case "section":
				if (Y > 12)
					Y += 8;
				OptLine[i].WinTop = Y;
				if (OptX[i] != None)
				{
					OptLine[i].WinWidth = W - 18;
					OptX[i].WinLeft = 8 + W - OptX[i].WinWidth;
					OptX[i].WinTop = Y + 1;
				}
				Y += 18;
				break;
			case "text":
				OptWords[i].WinTop = Y;
				Y += OptWords[i].Fit(C, W) + 2;
				if (i + 1 < NumOpts && OptKind[i + 1] != "text")
					Y += 4;
				break;
			case "slider":
			case "number":
				PutRow(k, Y);
				Y += 20;
				break;
			case "color":
				PutRow(k, Y);
				PutRow(k + 1, Y + 20);
				PutRow(k + 2, Y + 40);
				Y += 60;
				break;
			case "check":
				OptCheck[i].WinTop = Y;
				Y += 18;
				break;
			case "list":
			case "texture":
			case "replace":
				Pick[k].WinTop = Y;
				PickLabel[k].WinTop = Y + 2;
				Y += 20;
				break;
			case "button":
			case "more":
				TextSize(C, OptButton[i].Text, TW, TH);
				OptButton[i].WinWidth = TW + 20;
				if (OptKind[i] == "more")
					Y += 6;
				OptButton[i].WinTop = Y;
				Y += 22;
				break;
			case "worn":
				WornLine.WinTop = Y;
				WornLine.WinWidth = W;
				Worn.WinLeft = 8;
				Worn.WinTop = Y + 16;
				if (Worn.WinWidth != W)
					Worn.SetSize(W, WORNH);
				Y += WORNH + 24;
				break;
			default:
				PutField(i, Y);
				Y += 20;
				break;
		}
	}
	return Y;
}

function PutRow(int k, float Y)
{
	RowLabel[k].WinTop = Y + 2;
	RowBox[k].WinTop = Y;
	RowSlider[k].WinTop = Y + 2;
}

// The number boxes as wide as the longest number they can have.
function FitBoxes(Canvas C)
{
	local int k;
	local float W, TW, TH;

	if (Fitted == NumRows)
		return;
	Fitted = NumRows;
	for (k = 0; k < NumRows; k++)
	{
		TextSize(C, Shown(k, RowLo[k]), TW, TH);
		W = FMax(W, TW);
		TextSize(C, Shown(k, RowHi[k]), TW, TH);
		W = FMax(W, TW);
	}
	W = FClamp(W + 20, 40, 62);
	for (k = 0; k < NumRows; k++)
		RowBoxW[k] = W;
}

function BeforePaint(Canvas C, float X, float Y)
{
	local int i;
	local bool bThere;
	local float TW, TH, At;
	local UWindowComboControl Shot;

	C.Font = Root.Fonts[F_Normal];
	for (i = 0; i < NumOpts; i++)
	{
		bThere = IsThere(i);
		if (OptMade[i] == 0)
		{
			if (!bThere)
				continue;
			MakeOpt(i);
		}
		else if (bThere != (OptSeen[i] != 0))
			SeeOpt(i, bThere);
		if (bThere && OptText[i] != None)
		{
			TextSize(C, OptLine[i].Text, TW, TH);
			LabelNeed = FMax(LabelNeed, 8 + TW + 12);
		}
	}
	FitBoxes(C);
	Super.BeforePaint(C, X, Y);
	C.Font = Root.Fonts[F_Normal];
	At = 8 + NoteWords.Fit(C, WinWidth - 8 - Room) + 5;
	for (i = 0; i < NumPicks; i++)
		if (PickId[i] < P_OPT)
		{
			Pick[i].WinTop = At;
			PickLabel[i].WinTop = At + 2;
			At += 20;
		}
	// Fire beside its list
	Shot = PickById(P_TEST);
	if (BTest != None && Shot != None)
	{
		BTest.WinLeft = Shot.WinLeft + Shot.WinWidth + 4;
		BTest.WinTop = Shot.WinTop;
		BTest.WinWidth = FIREW;
	}
	At = Arrange(C, At);
	BReset.WinTop = At + 10;
	DesiredHeight = At + 34;
	// a long name takes its room from nobody
	DesiredWidth = FMax(PAGEW, LabelX + 130 + Room);
}

// Each colour, as it is, under its name.
function Paint(Canvas C, float X, float Y)
{
	local int i;
	local float Top;
	local string V;

	Super.Paint(C, X, Y);
	if (!bBuilt)
		return;
	InkWait--;
	for (i = 0; i < NumOpts; i++)
		if (OptKind[i] == "color" && OptSeen[i] != 0)
		{
			Top = RowBox[OptRow[i] + 1].WinTop;
			V = Value(i);
			if (InkWait <= 0 || OptInkFor[i] != V)
			{
				OptInkFor[i] = V;
				OptInk[i] = GetPlayerOwner().ConsoleCommand("MOVIESHADER INK" @ V);
			}
			V = OptInk[i];
			C.DrawColor.R = 60;
			C.DrawColor.G = 60;
			C.DrawColor.B = 60;
			DrawStretchedTexture(C, 8, Top - 1, 42, 34, Texture'UWindow.WhiteTexture');
			C.DrawColor.R = int(Part(V, 0));
			C.DrawColor.G = int(Part(V, 1));
			C.DrawColor.B = int(Part(V, 2));
			DrawStretchedTexture(C, 9, Top, 40, 32, Texture'UWindow.WhiteTexture');
		}
	if (InkWait <= 0)
		InkWait = 60;
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

//-----------------------------------------------------------------------------
// What the rows and the lists ask for (BM_Kit).

function bool IsPicture(int i)
{
	return i >= 0 && (OptKind[i] == "texture" || OptKind[i] == "replace");
}

static function bool Whole(float V)
{
	return Abs(V - float(int(V))) < 0.0001;
}

// Which word of List S is, from 0, or -1.
static function int Place(string List, string S)
{
	local int n;
	local string W;

	for (n = 0; n < 300; n++)
	{
		W = Word(List, n);
		if (W == "")
			return -1;
		if (W ~= S)
			return n;
	}
	return -1;
}

// Part n of what the renderer says of the middle of the picture. (Word stops at an
// empty one.)
static function string Part2(string S, int n)
{
	while (n-- > 0)
		Cut(S, 124);
	return Cut(S, 124);
}

// The other setting that setting i goes with ("ShakeWho=2") is as said there.
function bool Goes(int i)
{
	local string S;
	local int k;

	S = OptItems[i];
	Cut(S, 61);
	for (k = 0; k < NumOpts; k++)
		if (OptName[k] != "" && Left(OptItems[i], Len(OptName[k]) + 1) == (OptName[k] $ "="))
			return int(float(Value(k)) + 0.5) == int(S);
	return false;
}

// A text that is only for that.
function bool Idle(int i)
{
	return OptKind[i] == "string" && OptItems[i] != "" && !Goes(i);
}

// A text without what keeps the settings apart, quotes (Windows copies a path with
// them), or a space at either end.
static function string Plain(string S)
{
	local string Out, Ch;
	local int i;

	for (i = 0; i < Len(S); i++)
	{
		Ch = Mid(S, i, 1);
		if (Ch == ";")
			Ch = ",";
		if (Asc(Ch) >= 32 && Asc(Ch) != 34)
			Out = Out $ Ch;
	}
	while (Left(Out, 1) == " ")
		Out = Mid(Out, 1);
	while (Right(Out, 1) == " ")
		Out = Left(Out, Len(Out) - 1);
	return Out;
}

// Number n of three in S ("255 128 0").
static function float Part(string S, int n)
{
	local int i;

	while (n > 0)
	{
		i = InStr(S, " ");
		if (i < 0)
			return 0;
		S = Mid(S, i + 1);
		n--;
	}
	return float(S);
}

function float Get(int Id)
{
	local int i;

	i = (Id - R_OPT) / 4;
	if (OptKind[i] == "color")
		return Part(Value(i), (Id - R_OPT) - i * 4);
	return float(Value(i));
}

function Put(int Id, float V)
{
	local int i, c, k;
	local string S;

	i = (Id - R_OPT) / 4;
	if (OptKind[i] == "color")
	{
		c = (Id - R_OPT) - i * 4;
		for (k = 0; k < 3; k++)
		{
			if (k > 0)
				S = S $ " ";
			if (k == c)
				S = S $ int(FClamp(V, 0, 255) + 0.5);
			else
				S = S $ int(Part(Value(i), k) + 0.5);
		}
		SetValue(i, S);
		return;
	}
	V = FClamp(V, OptMin[i], OptMax[i]);
	class'BM_ShaderSettings'.static.SetOwn(ShaderNo, File, OptName[i], string(V), Abs(V - OptDefV[i]) < 0.000001);
}

function float RowDefault(int Id)
{
	local int i;

	i = (Id - R_OPT) / 4;
	if (OptKind[i] == "color")
		return Part(OptDef[i], (Id - R_OPT) - i * 4);
	return OptDefV[i];
}

function int GetPick(int Id)
{
	if (Id == P_CLOCK)
	{
		if (class'BM_ShaderSettings'.static.GetClock(ShaderNo, File) > 0)
			return class'BM_ShaderSettings'.static.GetClock(ShaderNo, File) - 1;
		return FileClock;
	}
	if (Id == P_TEST)
		return TestPick;
	if (IsPicture(Id - P_OPT))
		return Max(Place(OptItems[Id - P_OPT], Value(Id - P_OPT)), 0);
	return int(float(Value(Id - P_OPT)) + 0.5);
}

function PutPick(int Id, int V)
{
	local string S;

	if (Id == P_CLOCK)
	{
		// (as the file has it: nothing of it is kept)
		if (V == FileClock)
			V = -1;
		class'BM_ShaderSettings'.static.SetClock(ShaderNo, File, V + 1);
	}
	else if (Id == P_TEST)
		TestPick = V;
	else if (IsPicture(Id - P_OPT))
	{
		if (V > 0)
			S = Word(OptItems[Id - P_OPT], V);
		SetValue(Id - P_OPT, S);
	}
	else
	{
		class'BM_ShaderSettings'.static.SetOwn(ShaderNo, File, OptName[Id - P_OPT], string(V), V == int(OptDefV[Id - P_OPT] + 0.5));
		AskWait = 0;
	}
}

function int PickDefault(int Id)
{
	if (Id >= P_OPT && OptKind[Id - P_OPT] == "list")
		return int(OptDefV[Id - P_OPT] + 0.5);
	return -1;
}

function Save()
{
	class'BM_ShaderSettings'.static.Save();
}

//-----------------------------------------------------------------------------
// As the settings are, and what is done with them.

// Can there be custom shaders here?
function bool Can()
{
	return Answer("MOVIESHADER ALLOWED") ~= "yes";
}

function bool IsOn()
{
	local int i;

	i = class'BM_ShaderSettings'.static.Find(ShaderNo);
	return File != "" && i >= 0 && class'BM_ShaderSettings'.default.On[i] != 0;
}

// Asked of the renderer now and then. False: this page is over, another one is made.
function bool AskRenderer()
{
	local BM_ShaderWindow W;
	local string S;
	local int i;

	W = BM_ShaderWindow(GetParent(class'BM_ShaderWindow'));
	AskWait = 20;
	Say = "";
	bCan = Can();
	// another file, or its file saved with other settings in it
	if (File != W.File())
	{
		W.bRebuild = true;
		return false;
	}
	if (!bCan)
		return true;
	S = Word(Answer("MOVIESHADER SERIAL"), ShaderNo - 1);
	if (S != "" && int(S) != Serial)
	{
		W.bRebuild = true;
		return false;
	}
	S = Word(Answer("MOVIESHADER STATE"), ShaderNo - 1);
	if (S != "ok" && S != "off")
		Say = S;
	// (so that it looks)
	if (bLooks)
		Answer("MOVIESHADER MIDDLE");
	for (i = 1; i < NumOpts; i++)
		if (OptKind[i] == "slot" && OptKind[i - 1] == "check" && Holds(OptIf[i], OptIfHow[i], OptIfV[i]) && Holds(OptIf2[i], OptIf2How[i], OptIf2V[i]))
			AskSlots(i - 1);
	return true;
}

// Whoever is watched, and what he has on.
function AskWorn()
{
	local string S, Who;

	if (--WornWait > 0)
		return;
	WornWait = 10;
	if (bCan)
		S = Answer("MOVIESHADER WORN");
	if (S != "")
	{
		Worn.Told(S);
		Who = "Watching" @ Worn.Watched;
	}
	else if (Worn.Watched != "")
		Who = "Last watched" @ Worn.Watched;
	else
		Who = "Watch a player or a rocket";
	if (WornLine.Text != Who)
		WornLine.SetText(Who);
}

function SyncMore()
{
	local int i;
	local string S;
	local bool bOn;

	bOn = IsOn();
	if (--AskWait <= 0 && !AskRenderer())
		return;
	bAllOff = !bCan;
	// what would only be seen
	LockButton(BTest, !bOn);
	if (Worn != None)
		AskWorn();
	bShowing = true;
	for (i = 0; i < NumOpts; i++)
	{
		if (OptSeen[i] == 0)
			continue;
		if (OptButton[i] != None)
			OptButton[i].bDisabled = (OptKind[i] == "button" && !bOn) || (OptKind[i] == "more" && float(Value(i)) >= OptMax[i]);
		if (OptX[i] != None)
			OptX[i].bDisabled = false;
		if (OptCheck[i] != None)
			SyncCheck(OptCheck[i], float(Value(i)) != 0);
		if (OptText[i] != None)
			SyncText(i);
	}
	bShowing = false;
	NoteWords.SetTextColor(Ink);
	if (!bCan)
		S = "Custom shaders work in demos and in games of your own, not online.";
	else if (Say != "")
	{
		S = Say;
		NoteWords.SetTextColor(Red);
	}
	else if (NumOpts == 0)
		S = "This shader has no settings of its own.";
	else if (!bOn)
		S = "This shader is off.";
	else
		S = File;
	NoteWords.SetText(S);
}

// A field as its setting is. A texture slot nothing has been set for shows what is in it
// by itself, in grey.
function SyncText(int i)
{
	local string S;
	local bool bGrey, bNone;

	S = Value(i);
	bGrey = Idle(i);
	if (OptKind[i] == "slot")
	{
		bNone = OptUsed[i] == 0;
		if (bNone)
			S = "Fill in Replace first";
		else if (S == "")
		{
			S = OptWas[i];
			bGrey = true;
		}
		OptText[i].EditBox.SetEditable(!bNone);
	}
	else
		LockBox(OptText[i], bGrey);
	OptLine[i].SetTextColor(Ink);
	if (Idle(i))
		OptLine[i].SetTextColor(Grey);
	OptText[i].SetEditTextColor(Ink);
	if (bGrey || bNone)
		OptText[i].SetEditTextColor(Grey);
	if (OptText[i].Typing())
	{
		OptText[i].SetEditTextColor(Ink);
		return;
	}
	if (OptText[i].GetValue() != S)
		OptText[i].PutText(S);
}

// One more section of those setting i counts.
function More(int i)
{
	class'BM_ShaderSettings'.static.SetOwn(ShaderNo, File, OptName[i], string(int(float(Value(i)) + 1.5)), false);
	if (int(float(Value(i)) + 0.5) == int(OptDefV[i] + 0.5))
		SetValue(i, OptDef[i]);
	Save();
	AskWait = 0;
	BM_ShaderOptionsPage(ParentWindow).ToEnd = 3;
}

// The section with heading i taken away: what is in those below it moves up.
function Less(int i)
{
	local int k, n, Size, Count, At, Last;

	for (k = 0; k < NumOpts; k++)
		if (OptKind[k] == "more" && OptName[k] == OptItems[i])
			Count = k;
	if (OptKind[Count] != "more")
		return;
	for (Size = 1; OptKind[i + Size] != "section" && OptKind[i + Size] != "more"; Size++)
		if (i + Size >= NumOpts)
			return;
	// which one it is, and how many there are
	for (k = 0; k < i; k++)
		if (OptKind[k] == "section" && OptItems[k] == OptItems[i])
			At++;
	Last = int(float(Value(Count)) + 0.5) - 1;
	for (n = At; n < Last; n++)
	{
		for (k = 1; k < Size; k++)
			SetValue(i + k, Value(i + k + Size));
		i += Size;
	}
	for (k = 1; k < Size; k++)
		SetValue(i + k, OptDef[i + k]);
	class'BM_ShaderSettings'.static.SetOwn(ShaderNo, File, OptName[Count], string(Last), Last == int(OptDefV[Count] + 0.5));
	Save();
	AskWait = 0;
}

function Act(UWindowDialogControl C, byte E)
{
	local int i;

	if (bShowing)
		return;
	// (its menu, and a double click)
	if (Worn != None && C == Worn && E == DE_DoubleClick)
	{
		if (Worn.Picked() == "")
			return;
		GetPlayerOwner().CopyToClipboard(Worn.Picked());
		Tell("Copied" @ Worn.Picked() $ ".");
		return;
	}
	if (E == DE_Click)
	{
		if (C == BReset)
		{
			class'BM_ShaderSettings'.static.ClearOwn(ShaderNo, File);
			Save();
			return;
		}
		if (C == BTest)
		{
			GetPlayerOwner().ConsoleCommand("MOVIESHADER" @ ShaderNo @ "TEST" @ Word(Tests, TestPick));
			return;
		}
		for (i = 0; i < NumOpts; i++)
		{
			if (OptX[i] != None && C == OptX[i])
			{
				Less(i);
				return;
			}
			if (OptButton[i] == None || C != OptButton[i])
				continue;
			if (OptKind[i] == "more")
				More(i);
			else if (OptText[i] == None)
				GetPlayerOwner().ConsoleCommand("MOVIESHADER" @ ShaderNo @ "PRESS" @ OptName[i]);
			else
				Capture(i);
			return;
		}
		return;
	}
	if (E != DE_Change)
		return;
	for (i = 0; i < NumOpts; i++)
	{
		if (OptText[i] != None && C == OptText[i])
		{
			Typed2(i, Plain(OptText[i].GetValue()));
			return;
		}
		if (OptCheck[i] != None && C == OptCheck[i])
		{
			class'BM_ShaderSettings'.static.SetOwn(ShaderNo, File, OptName[i], string(int(OptCheck[i].bChecked)), OptCheck[i].bChecked == (OptDefV[i] != 0));
			Save();
			AskWait = 0;
			return;
		}
	}
}

// A text has been typed. In a texture slot what was there by itself is nothing new.
function Typed2(int i, string S)
{
	if (OptKind[i] == "slot" && S ~= OptWas[i])
		S = "";
	SetValue(i, S);
	Save();
	AskWait = 0;
}

// What is in the middle of the picture into name i: a player, or a mesh.
function Capture(int i)
{
	local string S, Middle;

	Middle = Answer("MOVIESHADER MIDDLE");
	if (Goes(i))
		S = Part2(Middle, 1);
	else
		S = Part2(Middle, 0);
	if (S == "")
	{
		Tell("There is none in the middle of the picture.");
		return;
	}
	OptText[i].PutText(S);
	SetValue(i, S);
	Save();
	AskWait = 0;
}

defaultproperties
{
}
