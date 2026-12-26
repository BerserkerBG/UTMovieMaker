//=============================================================================
// BM_Kit - what a tab of the UTMovieMaker window is built from: headings, check
// boxes, rows with a slider and a number box, lists to pick from, buttons,
// keybind fields, and Reset to Defaults with its question.
//
// A tab (BM_RepeaterPanel, BM_MattePanel, BM_XRayPanel) adds its controls one under the
// other while it is built (AddHead, AddCheck, AddRow, AddPick, AddKeyRow,
// AddButton) and says what its own ones do in SyncMore and Act, and where
// its settings are in Get, Put, GetPick, PutPick and Save. The rest is here:
// laying the controls out to the window's width, the help text in the status
// bar, keeping the two halves of a row together, and the toggle key.
//
// THE LAYOUT. Every row is its name on the left and its controls in a
// column after the longest name of the tab: a list, a number box, then the
// slider over the rest of the width. A row can have no slider (AddRow's
// bNoSlider) and further rows, lists and boxes can follow on the same line
// (SameLine before adding them): each comes after the one before it, its
// own name first. A heading has a thin line above it, as BersCam divides
// its sections.
//
// The settings themselves are not kept in the window. They are the default
// values of a settings class (BM_RepeaterSettings, BM_MatteSettings,
// BM_XRaySettings). Every
// time the window is drawn it shows what is there; a control that is
// touched writes its value there at once, and the effect, which reads the
// same values every frame, follows as the slider moves. The ini is written
// when a change is finished: when a slider is let go, a number is entered, a
// box is ticked, a pick is made.
//
// LOCKED. A setting that means nothing as the others are (a row of the
// motion blur while it is off, a whole tab without its driver) is locked:
// greyed, and deaf to the mouse and the keys (LockRow, LockPick, LockCheck,
// bAllOff, from SyncMore). Sync unlocks everything first, every frame, so a
// tab only says what is locked now. A row can also be hidden (ShowRow): the
// rest of its line closes up.
//
// A KEYBIND FIELD works like UT's own Controls page: click it and it waits
// for a key (sunk, "press a key..."), press a key and that key is bound;
// Shift+click binds one more key and keeps the others; Escape, a click on
// anything else, a right-click or a click on the field again stops waiting;
// Backspace unbinds every key it has. The tab itself takes the keyboard for
// that (it accepts focus, and the fields do not), so the key pressed arrives
// in KeyDown here; Escape is taken by the window first (BM_Window.EscClose)
// and handed here. The keys are UT's own binds (see BM_Keys).
//=============================================================================
class BM_Kit extends UWindowDialogClientWindow;

// A slider, the number box next to it, which setting they edit (see Get and
// Put), and how far a typed number may go.
const NoDefault = -99999.0;
const Room = 20;                // kept free on the right: the scroll bar (12) and a gap before it
const MaxSliderW = 280;         // a slider grows with the window up to this
const ResetGap = 20;            // more room above the reset buttons, apart from those of every day
// (a page with little room - BM_ShaderOptions - has these smaller)
var float PickMost;             // a list's width, unless it has one of its own (PickW)
var float PickLess;             // what a list leaves free behind it
var float LabelLeast;           // where the column of controls starts at the least
var float LabelNeed;            // ... and at the least for names this does not know of
var bool bBrief;                // the help does not say what a right-click on a slider does
var BM_Slider RowSlider[96];
var BM_Edit RowBox[96];
var UWindowLabelControl RowLabel[96];
var int RowId[96];
var float RowLo[96], RowHi[96];
var int RowWhole[96];           // 1: the row's number is a whole one, and shown as one; 3 or 4: it has that many decimals, not two
var byte RowHidden[96];         // 1: left out of its line (ShowRow)
var byte RowNoSlider[96];       // 1: the row is its number box alone
var float RowBoxW[96];          // its number box's width
var float RowBy[96];            // what its spinner steps by (0: worked out, see RowStep)
var int NumRows;

// A list to pick one of a few words from, and which setting it is.
var UWindowComboControl Pick[64];
var UWindowLabelControl PickLabel[64];
var float PickW[64];            // the list's width when set (0: as wide as the tab lets it, or 140 with more after it)
var int PickId[64];
var int NumPicks;

// The order the rows, lists, check boxes and headings were added in, and
// the line each is on (see SameLine): what BeforePaint lays out.
const EntRow = 1;
const EntPick = 2;
const EntCheck = 3;
const EntHead = 4;
var byte EntKind[256];
var byte EntIdx[256];
var int EntLine[256];
var int NumEnts, NumLines;
var float CheckMinW[64];        // a check box's room on its line, at least (see CheckColumn)
var bool bSameLine;             // the next control goes on the line of the one before it
var float LastY;                // where the line of the control added last is
var float LabelX;               // where the column of controls starts (after the longest name)

var UWindowLabelControl Head[64];
var int NumHeads;
var UWindowCheckbox Check[64];
var int NumChecks;
var UWindowLabelControl Note;   // a line of plain text, for what the window has to say

// The keybind rows. KeyFx, KeyLabel and KeyButton are the row being set
// (SelectKey): the one clicked last. One without a label is a field alone, which
// its tab puts in its place (AddKeyField).
const KeyFieldW = 130;
var int NumKeyRows;
var int RowKeyFx[52];           // which command each row binds (see BM_Keys.Cmd)
var UWindowLabelControl RowKeyLabel[52];
var BM_KeyField RowKeyButton[52];
var float RowKeyLeft[52];       // where each row starts
var float KeyX;                 // where the keybind fields start (BeforePaint)
var string RowKeyText[52];      // the keys bound now, as the game says
var int RowKeyWait[52];         // frames until they are asked for again (they can be changed elsewhere; 0: now)
var int CurKey;
var int KeyFx;                  // the row being set: its command; -1: no keybind on this tab
var UWindowLabelControl KeyLabel;
var BM_KeyField KeyButton;
var bool bListening;            // waiting for the key to bind
var bool bListenAdd;            // Shift+click: the key is added to those there are
var bool bIgnoreShift;          // the Shift of that Shift+click is not the key
var bool bShiftHeld;
var string AskKey;              // the key waiting for an answer to "it does something else now - take it?"
var bool bAskAdd;
var string KeyNames[256];       // key number -> name, as the game names them
var bool bKeyNames;

// The buttons (AddButton), and Reset to Defaults among them: it asks first,
// and on Yes the tab's Act gets its click (DefaultsBtn). Beside it, on the tab
// that has bAllHere, Reset All Settings (AllBtn) does the same for every tab
// (BM_Window.ResetAll).
var UWindowSmallButton Buttons[64];
var int NumButtons;
var UWindowSmallButton DefaultsBtn;
var UWindowMessageBox DefaultsBox;
var UWindowSmallButton AllBtn;
var bool bAllHere;
var UWindowMessageBox AllBox;
var string TabName;             // the tab's name on its tab, for the button and the question
var bool bAllOff;
var string OffWhy;              // while bAllOff: why, in a box over the top of the tab (OffBox)
var bool bOffVideo, bOffAudio;  // the box's Change Video Renderer / Change Audio Driver (LockFor)
var BM_LockBox OffBox;
var bool bChildrenOff;          // LockChildren locked the tab's own controls last frame               // the whole tab is locked (see LockEverything)

// Change Video Renderer / Change Audio Driver: asked first, then the game
// restarts with RELAUNCH and asks which driver to use.
var UWindowMessageBox DriverBox;
var string DriverSwitch;        // what RELAUNCH is given: -changevideo or -changesound

var string Said;                // what a button had to say, in the window's status bar for a while (Tell)
var int SaidFrames;

var float NextY;                // where the next control goes while the window is built
var bool bBuilt;
var color Ink, Grey, Red, Blue;

function Created()
{
	Super.Created();
	Ink.R = 0;    Ink.G = 0;   Ink.B = 0;   Ink.A = 255;
	Grey.R = 96;  Grey.G = 96; Grey.B = 96; Grey.A = 255;
	Red.R = 184;  Red.G = 0;   Red.B = 0;   Red.A = 255;
	Blue.R = 0;   Blue.G = 0;  Blue.B = 150; Blue.A = 255;
	NextY = 8;
	KeyFx = -1;
}

//-----------------------------------------------------------------------------
// Building the tab.

// A heading, with room for the line above it.
function UWindowLabelControl AddHead(string T)
{
	local UWindowLabelControl L;

	bSameLine = false;
	if (NextY > 12)
		NextY += 8;
	L = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 200, 14));
	L.SetFont(F_Bold);
	L.SetText(T);
	L.bAcceptsFocus = False;
	NumLines++;
	if (NumHeads < ArrayCount(Head))
	{
		AddEnt(EntHead, NumHeads);
		Head[NumHeads] = L;
		NumHeads++;
	}
	NextY += 18;
	LastY = L.WinTop;
	return L;
}

// The next control goes on the same line as the one added before it.
function SameLine()
{
	bSameLine = true;
}

// Where a control H high goes: on a new line, or on the last one (SameLine).
function float PlaceY(float H)
{
	local float Y;

	if (bSameLine)
	{
		Y = LastY;
		NextY = FMax(NextY, LastY + H);
	}
	else
	{
		Y = NextY;
		LastY = Y;
		NextY += H;
		NumLines++;
	}
	return Y;
}

function AddEnt(byte Kind, int Idx)
{
	if (NumEnts >= ArrayCount(EntKind))
		return;
	EntKind[NumEnts] = Kind;
	EntIdx[NumEnts] = Idx;
	EntLine[NumEnts] = NumLines;
	NumEnts++;
}

// A row's or a list's name, in front of it.
function UWindowLabelControl MakeLabel(float Y, string T, string Help)
{
	local UWindowLabelControl L;

	L = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, Y + 2, 120, 14));
	L.SetFont(F_Normal);
	L.SetText(T);
	L.SetHelpText(Help);
	L.bAcceptsFocus = False;
	if (T == "")
		L.HideWindow();
	return L;
}

function AddNote()
{
	Note = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 200, 14));
	Note.SetFont(F_Normal);
	Note.bAcceptsFocus = False;
	NextY += 16;
}

// The tab locked for want of our renderer (bGL) or MMOpenAL (bAL): why,
// in the box, with a button for each missing one when the game can restart
// itself (UT's RELAUNCHSUPPORT).
function LockFor(string Who, bool bGL, bool bAL)
{
	local bool bButtons;

	bButtons = GetPlayerOwner() != None && GetPlayerOwner().ConsoleCommand("RELAUNCHSUPPORT") ~= "ENABLED";
	OffWhy = class'MM_Core'.static.WhyLocked(GetPlayerOwner(), Who, bGL, bAL, bButtons);
	bOffVideo = bButtons && !bGL;
	bOffAudio = bButtons && !bAL;
}

// A button in the box (BM_LockBox).
function ChangeDriver(string Switch)
{
	DriverSwitch = Switch;
	if (Switch == "-changevideo")
		DriverBox = Ask("Change the video renderer? The game restarts now and asks which one to use.");
	else
		DriverBox = Ask("Change the audio driver? The game restarts now and asks which one to use.");
}

function UWindowCheckbox AddCheck(string T, string Help)
{
	local UWindowCheckbox B;
	local float Y;

	// beside a row or a list: 2 lower, to line up with its name
	if (bSameLine && NumEnts > 0 && EntKind[NumEnts - 1] != EntCheck)
		Y = PlaceY(18) + 2;
	else
		Y = PlaceY(18);
	B = UWindowCheckbox(CreateControl(class'BM_Check', 8, Y, 200, 12));
	B.SetFont(F_Normal);
	B.SetText(T);
	B.SetHelpText(Help);
	B.Align = TA_Right;
	B.bAcceptsFocus = False;   // a click still ticks it; keys go to the tab (see StartListening)
	if (NumChecks < ArrayCount(Check))
	{
		AddEnt(EntCheck, NumChecks);
		Check[NumChecks] = B;
		NumChecks++;
	}
	bSameLine = false;
	return B;
}

// B takes at least W on its line, so what comes after it on the line lines
// up with what comes after another box given the same W. (The box itself
// stays as wide as its text: a click beside the text does not tick it.)
function CheckColumn(UWindowCheckbox B, float W)
{
	local int i;

	for (i = 0; i < NumChecks; i++)
		if (Check[i] == B)
			CheckMinW[i] = W;
}

// A number box that takes Lo to Hi and a slider from SliderLo to SliderHi
// after it (none with bNoSlider). Its help ends with the default
// (RowDefault), and a right-click on the slider puts that back.
function AddRow(int Id, string T, float SliderLo, float SliderHi, float Lo, float Hi, string Help, optional bool bNoSlider)
{
	local BM_Slider S;
	local BM_Edit E;
	local float Y;

	if (NumRows >= ArrayCount(RowSlider))
		return;
	if (RowDefault(Id) != NoDefault)
	{
		if (bNoSlider || bBrief)
			Help = Help @ "Default:" @ NumText(RowDefault(Id)) $ ".";
		else
			Help = Help @ "Default:" @ NumText(RowDefault(Id)) $ ". Right-click the slider for it.";
	}
	Y = PlaceY(20);
	RowLabel[NumRows] = MakeLabel(Y, T, Help);
	S = BM_Slider(CreateControl(class'BM_Slider', 8, Y + 2, 200, 1));
	S.SetFont(F_Normal);
	S.Align = TA_Left;
	S.SetRange(SliderLo, SliderHi, 0);
	S.SetText("");
	S.SetHelpText(Help);
	S.Label = RowLabel[NumRows];
	S.bAcceptsFocus = False;   // until it is clicked (see BM_Slider)
	if (bNoSlider)
		S.HideWindow();
	E = BM_Edit(CreateControl(class'BM_Edit', 212, Y, 52, 16));
	E.SetFont(F_Normal);
	E.SetNumber(true);
	E.SetMaxLength(8);
	E.EditBoxWidth = 52;
	E.SetHelpText(Help);
	E.bAcceptsFocus = False;   // until its box is clicked (see BM_EditBox)
	RowSlider[NumRows] = S;
	RowBox[NumRows] = E;
	RowNoSlider[NumRows] = byte(bNoSlider);
	RowBoxW[NumRows] = 62;
	RowId[NumRows] = Id;
	RowLo[NumRows] = Lo;
	RowHi[NumRows] = Hi;
	AddEnt(EntRow, NumRows);
	NumRows++;
	bSameLine = false;
}

// Row Id's number box W wide (52 by default).
function SetBoxWidth(int Id, float W)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			RowBoxW[i] = W;
}

// Row Id goes by steps of V, on its slider and its spinner.
function SetStep(int Id, float V)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
		{
			RowBy[i] = V;
			RowSlider[i].Quantum = V;
		}
}

// Row Id's number: whole (1), or with 3 or 4 decimals.
function SetWhole(int Id, int N)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			RowWhole[i] = N;
}

// A list of words to pick one from; Words is them all, split by "|".
function AddPick(int Id, string T, string Words, string Help)
{
	local UWindowComboControl C;
	local int i;
	local float Y;

	if (NumPicks >= ArrayCount(Pick))
		return;
	if (PickDefault(Id) >= 0 && Word(Words, PickDefault(Id)) != "")
		Help = Help @ "Default:" @ Word(Words, PickDefault(Id)) $ ".";
	Y = PlaceY(20);
	PickLabel[NumPicks] = MakeLabel(Y, T, Help);
	C = UWindowComboControl(CreateControl(class'BM_LockCombo', 8, Y, 200, 1));
	BM_LockCombo(C).Label = PickLabel[NumPicks];
	C.SetFont(F_Normal);
	C.SetText("");
	C.SetHelpText(Help);
	C.SetEditable(False);
	C.EditBoxWidth = 120;
	C.bAcceptsFocus = False;   // picked with the mouse
	while (Words != "")
	{
		i = InStr(Words, "|");
		if (i < 0)
		{
			C.AddItem(Words);
			Words = "";
		}
		else
		{
			C.AddItem(Left(Words, i));
			Words = Mid(Words, i + 1);
		}
	}
	Pick[NumPicks] = C;
	PickId[NumPicks] = Id;
	AddEnt(EntPick, NumPicks);
	NumPicks++;
	bSameLine = false;
}

// A keybind row: its name and the field with the keys bound to command Fx
// (see BM_Keys.Cmd). Caption: its name ("Toggle Keybind" by default).
// Left: where the row starts, when something stands before it on its line
// (it then takes that line, and the next row goes under it).
function AddKeyRow(int Fx, string Help, optional string Caption, optional float Left)
{
	local int i;

	if (NumKeyRows >= ArrayCount(RowKeyFx))
		return;
	if (Caption == "")
		Caption = "Toggle Keybind";
	if (Left <= 0)
		Left = 8;
	i = NumKeyRows++;
	RowKeyFx[i] = Fx;
	RowKeyLeft[i] = Left;
	RowKeyLabel[i] = UWindowLabelControl(CreateControl(class'UWindowLabelControl', Left, NextY + 2, 90, 14));
	RowKeyLabel[i].SetFont(F_Normal);
	RowKeyLabel[i].SetText(Caption);
	RowKeyLabel[i].SetHelpText(Help);
	RowKeyLabel[i].bAcceptsFocus = False;
	MakeKeyField(i, Left + 92, Help);
	NextY += 22;
}

// A keybind field alone, for the tab to put in its place. Its number, or -1.
function int AddKeyField(int Fx, string Help)
{
	local int i;

	if (NumKeyRows >= ArrayCount(RowKeyFx))
		return -1;
	i = NumKeyRows++;
	RowKeyFx[i] = Fx;
	MakeKeyField(i, 0, Help);
	return i;
}

function MakeKeyField(int i, float Left, string Help)
{
	RowKeyButton[i] = BM_KeyField(CreateControl(class'BM_KeyField', Left, NextY, KeyFieldW, 16));
	RowKeyButton[i].SetText(RowKeyButton[i].Empty);
	if (Right(Help, 1) == ".")
		Help = Left(Help, Len(Help) - 1);
	RowKeyButton[i].SetHelpText(Help $ " Escape = cancel, Backspace = unbind, Shift+click = add a key.");
	// The tab takes the key pressed, not the field (see the top of this file).
	RowKeyButton[i].bAcceptsFocus = False;
	SelectKey(i);
	SetAcceptsFocus();
	SetAcceptsHotKeys(True);   // for Shift - see bShiftHeld
}

// The keys row i has, as the game says.
function string KeysOf(int i)
{
	return class'BM_Keys'.static.KeysFor(GetPlayerOwner(), class'BM_Keys'.static.Cmd(RowKeyFx[i]));
}

// Row i becomes the one KeyFx, KeyButton... stand for.
function SelectKey(int i)
{
	CurKey = i;
	KeyFx = RowKeyFx[i];
	KeyLabel = RowKeyLabel[i];
	KeyButton = RowKeyButton[i];
}

// Clear Keybind on a field's menu (BM_KeyMenu): every key its command has
// unbound, as Backspace does while the field listens.
function ClearKeys(BM_KeyField F)
{
	local int i;

	if (GetPlayerOwner() == None)
		return;
	for (i = 0; i < NumKeyRows; i++)
		if (RowKeyButton[i] == F)
		{
			if (bListening)
				StopListening();
			class'BM_Keys'.static.UnbindAll(GetPlayerOwner(), class'BM_Keys'.static.Cmd(RowKeyFx[i]));
			KeysChanged();
			return;
		}
}

// The keys are asked of the game again, on every row.
function KeysChanged()
{
	local int i;

	for (i = 0; i < NumKeyRows; i++)
		RowKeyWait[i] = 0;
}

function UWindowSmallButton AddButton(string T, string Help)
{
	local UWindowSmallButton B;

	if (T == "Reset to Defaults")
		NextY += ResetGap;
	B = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 8, NextY, 96, 16));
	B.SetText(T);
	B.SetFont(F_Normal);
	B.SetHelpText(Help);
	B.bAcceptsFocus = False;
	if (T == "Reset to Defaults")
	{
		// named for its tab once the tab is known (see NameReset)
		B.SetText("Reset");
		DefaultsBtn = B;
		// (not one of Buttons: it stays usable on a locked tab)
		if (bAllHere)
		{
			AllBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 128, NextY, 112, 16));
			AllBtn.SetText("Reset All Settings");
			AllBtn.SetFont(F_Normal);
			AllBtn.SetHelpText("Reset to default settings on every single tab.");
			AllBtn.bAcceptsFocus = False;
		}
	}
	if (NumButtons < ArrayCount(Buttons))
		Buttons[NumButtons++] = B;
	NextY += 22;
	return B;
}

// The reset buttons, named for the tab and sized to their words: the tab's
// name is known only once its page is on its tab, after the controls are made.
function NameReset(Canvas C)
{
	local UWindowPageWindow P;
	local float W, H;

	if (DefaultsBtn == None || TabName != "")
		return;
	P = UWindowPageWindow(GetParent(class'UWindowPageWindow'));
	if (P == None || P.OwnerTab == None)
		return;
	TabName = class'BM_PageControl'.static.Bare(P.OwnerTab.Caption);
	DefaultsBtn.SetText("Reset" @ TabName);
	C.Font = Root.Fonts[F_Normal];
	TextSize(C, DefaultsBtn.Text, W, H);
	DefaultsBtn.WinWidth = FMax(96, W + 20);
	if (AllBtn == None)
		return;
	TextSize(C, AllBtn.Text, W, H);
	AllBtn.WinWidth = FMax(96, W + 20);
	AllBtn.WinLeft = DefaultsBtn.WinLeft + DefaultsBtn.WinWidth + 8;
	AllBtn.WinTop = DefaultsBtn.WinTop;
}

// Something a button has to say, in the status bar for a while, in place of the help.
function Tell(string S)
{
	Said = S;
	SaidFrames = 240;
	ToolTip(S);
}

// The tab locked while no demo plays.
function LockNoDemo(string Who)
{
	bAllOff = NoDemo();
	OffWhy = "";
	if (bAllOff)
		OffWhy = Who @ "works only while a demo plays.";
	bOffVideo = false;
	bOffAudio = false;
}

// The same for one that needs our renderer as well (bOurs).
function LockDemoOnly(string Who, bool bOurs)
{
	if (bOurs)
	{
		LockNoDemo(Who);
		return;
	}
	bAllOff = true;
	LockFor(Who, false, true);
}

// The tab is complete: its height is what the scroll bar goes by.
function Built()
{
	DesiredWidth = 300;
	DesiredHeight = NextY + 6;
	bBuilt = true;
	if (DefaultsBtn != None && BM_Window(GetParent(class'BM_Window')) != None)
		BM_Window(GetParent(class'BM_Window')).AddKit(Self);
}

//-----------------------------------------------------------------------------
// What a tab says.

// A row's setting, by its number.
function float Get(int Id)
{
	return 0.0;
}

function Put(int Id, float V)
{
}

// The list or the row with this number (None: there is none).
function UWindowComboControl PickById(int Id)
{
	local int i;

	for (i = 0; i < NumPicks; i++)
		if (PickId[i] == Id)
			return Pick[i];
	return None;
}

function BM_Slider RowById(int Id)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			return RowSlider[i];
	return None;
}

// A row's default, for its help and a right-click (NoDefault: none said).
function float RowDefault(int Id)
{
	return NoDefault;
}

// A list's default word (-1: none said).
function int PickDefault(int Id)
{
	return -1;
}

// Word n of a list ("A|B|C").
static function string Word(string Words, int n)
{
	local int i;

	while (n > 0)
	{
		i = InStr(Words, "|");
		if (i < 0)
			return "";
		Words = Mid(Words, i + 1);
		n--;
	}
	i = InStr(Words, "|");
	if (i >= 0)
		Words = Left(Words, i);
	return Words;
}

// A number as the help shows it: whole, or with as many decimals as it has (up to 3).
static function string NumText(float V)
{
	local string S;

	if (Abs(V - float(int(V))) < 0.0005)
		return string(int(V));
	S = string(V);
	if (InStr(S, ".") >= 0)
		while (Right(S, 1) == "0")
			S = Left(S, Len(S) - 1);
	return S;
}

// A list's setting, by its number: which word of it.
function int GetPick(int Id)
{
	return 0;
}

function PutPick(int Id, int V)
{
}

// Show the tab's own controls as the settings are.
function SyncMore()
{
}

// One of the tab's own controls was used.
function Act(UWindowDialogControl C, byte E)
{
}

function Save()
{
}

//-----------------------------------------------------------------------------
// Drawing.

// The tab is as wide as its page, with the scroll bar's width and a gap
// before it kept free on the right whether the bar shows or not (Room). A row is its slider, with the
// slider's label in front, and the number box at the right edge; a list has
// its words at the right edge too.
function BeforePaint(Canvas C, float X, float Y)
{
	local float FW, TW, TH;
	local int i;

	Super.BeforePaint(C, X, Y);
	if (!bBuilt)
		return;
	NameReset(C);
	FW = FMax(160.0, WinWidth - 8 - Room);
	C.Font = Root.Fonts[F_Normal];
	// A check box is as wide as its text, so a click beside the text does
	// not tick it.
	for (i = 0; i < NumChecks; i++)
	{
		TextSize(C, Check[i].Text, TW, TH);
		Check[i].WinWidth = TW + 20;
	}
	LayOut(C, FW);
	for (i = 0; i < NumHeads; i++)
		Head[i].WinWidth = FW;
	if (Note != None)
		Note.WinWidth = FW;
	// the keybind fields in one column, after the longest name, and in the
	// lists' and boxes' column where that has room for it
	KeyX = LabelX;
	for (i = 0; i < NumKeyRows; i++)
	{
		if (RowKeyLabel[i] == None)
			continue;
		TextSize(C, RowKeyLabel[i].Text, TW, TH);
		RowKeyLabel[i].WinWidth = TW + 4;
		KeyX = FMax(KeyX, RowKeyLeft[i] + TW + 10);
	}
	for (i = 0; i < NumKeyRows; i++)
	{
		if (RowKeyLabel[i] == None)
			continue;
		RowKeyButton[i].WinLeft = KeyX;
		RowKeyButton[i].WinWidth = KeyFieldW;
	}
	Sync();
	ShowKey(C);
}

// The rows, lists and check boxes, line by line (see the top).
function LayOut(Canvas C, float FW)
{
	local int e, Line, i;
	local float TW, TH, R, Px, Cx, W;
	local bool bFirst, bMore;
	local UWindowLabelControl L;

	R = 8 + FW;
	// the column: after the longest name that starts a line
	LabelX = FMax(LabelLeast, LabelNeed);
	Line = -1;
	for (e = 0; e < NumEnts; e++)
	{
		if (EntLine[e] == Line)
			continue;
		Line = EntLine[e];
		L = None;
		if (EntKind[e] == EntRow)
			L = RowLabel[EntIdx[e]];
		else if (EntKind[e] == EntPick)
			L = PickLabel[EntIdx[e]];
		if (L != None && L.Text != "")
		{
			TextSize(C, L.Text, TW, TH);
			LabelX = FMax(LabelX, 8 + TW + 12);
		}
	}
	LabelX = FMin(LabelX, 220);
	Line = -1;
	Px = 8;
	for (e = 0; e < NumEnts; e++)
	{
		bFirst = EntLine[e] != Line;
		Line = EntLine[e];
		if (bFirst)
			Px = 8;
		bMore = e + 1 < NumEnts && EntLine[e + 1] == Line && !(EntKind[e + 1] == EntRow && RowHidden[EntIdx[e + 1]] != 0);
		i = EntIdx[e];
		if (EntKind[e] == EntRow)
		{
			Show(RowLabel[i], RowHidden[i] == 0 && RowLabel[i].Text != "");
			Show(RowBox[i], RowHidden[i] == 0);
			Show(RowSlider[i], RowHidden[i] == 0 && RowNoSlider[i] == 0);
			if (RowHidden[i] != 0)
				continue;
		}
		if (EntKind[e] == EntHead)
		{
			Head[i].WinLeft = 8;
			Head[i].WinWidth = FW;
			continue;
		}
		if (EntKind[e] == EntCheck)
		{
			if (!bFirst)
				Check[i].WinLeft = Px + 12;
			Px = Check[i].WinLeft + FMax(Check[i].WinWidth, CheckMinW[i]);
			continue;
		}
		// a row or a list: its name, then its control
		if (EntKind[e] == EntRow)
			L = RowLabel[i];
		else
			L = PickLabel[i];
		if (bFirst)
		{
			L.WinLeft = 8;
			Cx = LabelX;
		}
		else if (L.Text != "")
		{
			TextSize(C, L.Text, TW, TH);
			L.WinLeft = Px + 12;
			Cx = L.WinLeft + TW + 6;
		}
		else
			Cx = FMax(LabelX, Px + 8);
		if (L.Text != "")
		{
			TextSize(C, L.Text, TW, TH);
			L.WinWidth = TW + 4;
		}
		if (EntKind[e] == EntRow)
		{
			RowBox[i].WinLeft = Cx;
			RowBox[i].WinWidth = RowBoxW[i];
			RowBox[i].EditBoxWidth = RowBoxW[i];
			RowBox[i].SpinStep = RowStep(i);
			Px = Cx + RowBoxW[i];
			if (RowSlider[i].bWindowVisible)
			{
				RowSlider[i].WinLeft = Px + 8;
				RowSlider[i].WinWidth = FClamp(R - Px - 8, 30.0, MaxSliderW);
				RowSlider[i].SliderWidth = RowSlider[i].WinWidth;
				Px = RowSlider[i].WinLeft + RowSlider[i].WinWidth;
			}
		}
		else
		{
			// every list as wide (PickW: one of its own)
			W = PickW[i];
			if (W <= 0)
				W = FMin(PickMost, R - Cx - PickLess);
			Pick[i].WinLeft = Cx;
			Pick[i].WinWidth = W;
			Pick[i].EditBoxWidth = W;
			Px = Cx + W;
		}
	}
}

// The line above each heading.
function Paint(Canvas C, float X, float Y)
{
	local int i;

	Super.Paint(C, X, Y);
	if (!bBuilt)
		return;
	C.DrawColor.R = 160;
	C.DrawColor.G = 160;
	C.DrawColor.B = 160;
	for (i = 0; i < NumHeads; i++)
		if (Head[i].WinTop > 12 && Head[i].bWindowVisible)
			DrawStretchedTexture(C, 4, Head[i].WinTop - 5, WinWidth - 4 - Room, 1, Texture'UWindow.WhiteTexture');
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

// While the whole tab is locked: why, in a box at the top of what is seen,
// over the tab's controls (OffBox, always on top).
function AfterPaint(Canvas C, float X, float Y)
{
	Super.AfterPaint(C, X, Y);
	if (!bBuilt || !bAllOff || OffWhy == "")
	{
		if (OffBox != None && OffBox.bWindowVisible)
			OffBox.HideWindow();
		return;
	}
	if (OffBox == None)
	{
		OffBox = BM_LockBox(CreateWindow(class'BM_LockBox', 8, 8, 100, 40));
		OffBox.bAlwaysOnTop = true;
		OffBox.bTransient = true;
	}
	OffBox.WinLeft = 8;
	OffBox.WinTop = FMax(8, 8 - WinTop);
	OffBox.WinWidth = WinWidth - 16 - Room;
	OffBox.Text = OffWhy;
	OffBox.bVideo = bOffVideo;
	OffBox.bAudio = bOffAudio;
	if (!OffBox.bWindowVisible)
		OffBox.ShowWindow();
}

// Show every row and list as its setting is, unlocked (SyncMore locks what
// is to be locked). A slider that is being dragged, a box that is being
// typed in and a list that is open are left alone.
function Sync()
{
	local int i;
	local float V;
	local string S;

	for (i = 0; i < NumRows; i++)
	{
		V = Get(RowId[i]);
		RowSlider[i].bOff = false;
		RowSlider[i].SetTextColor(Ink);
		if (!RowSlider[i].bSliding && RowSlider[i].Value != FClamp(V, RowSlider[i].MinValue, RowSlider[i].MaxValue))
			RowSlider[i].PutValue(V);
		RowBox[i].SetOff(false, Ink);
		S = Shown(i, V);
		if (!RowBox[i].Typing() && RowBox[i].GetValue() != S)
			RowBox[i].PutText(S);
	}
	for (i = 0; i < NumPicks; i++)
	{
		BM_LockCombo(Pick[i]).SetLocked(false, Ink, Grey);
		Pick[i].SetTextColor(Ink);
		if (Pick[i].bListVisible)
			continue;
		if (Pick[i].GetSelectedIndex() != GetPick(PickId[i]))
			Pick[i].SetSelectedIndex(GetPick(PickId[i]));
	}
	for (i = 0; i < NumHeads; i++)
		Head[i].SetTextColor(Ink);
	for (i = 0; i < NumButtons; i++)
		Buttons[i].bDisabled = false;
	for (i = 0; i < NumKeyRows; i++)
		RowKeyButton[i].bDisabled = false;
	// the tab's own controls, unlocked again once (SyncMore then locks what
	// it locks itself)
	if (bChildrenOff)
	{
		LockChildren(false);
		bChildrenOff = false;
	}
	if (SaidFrames > 0 && --SaidFrames == 0)
		ToolTip("");
	SyncMore();
	if (bAllOff)
		LockEverything();
}

// Shown, or hidden, as it is to be. (Shown only when it is not: showing a
// window makes it its parent's active one, which takes the keyboard from a
// box being typed in.)
function Show(UWindowWindow W, bool bShow)
{
	if (W == None)
		return;
	if (bShow && !W.bWindowVisible)
		W.ShowWindow();
	else if (!bShow && W.bWindowVisible)
		W.HideWindow();
}

// Row Id shown, or left out of its line.
function ShowRow(int Id, bool bShow)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			RowHidden[i] = byte(!bShow);
}

//-----------------------------------------------------------------------------
// Locking (see the top).

function LockRow(int Id, bool bLock)
{
	local int i;

	if (!bLock)
		return;
	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			LockRowAt(i);
}

function LockRowAt(int i)
{
	RowSlider[i].bOff = true;
	RowSlider[i].SetTextColor(Grey);
	RowBox[i].SetOff(true, Grey);
}

function LockPick(int Id, bool bLock)
{
	local int i;

	if (!bLock)
		return;
	for (i = 0; i < NumPicks; i++)
		if (PickId[i] == Id)
			LockPickAt(i);
}

function LockPickAt(int i)
{
	BM_LockCombo(Pick[i]).SetLocked(true, Ink, Grey);
	Pick[i].SetTextColor(Grey);
}

function LockCheck(UWindowCheckbox B, bool bLock)
{
	if (B == None || !bLock)
		return;
	B.bDisabled = true;
	B.SetTextColor(Grey);
}

function LockButton(UWindowButton B, bool bLock)
{
	if (B != None && bLock)
		B.bDisabled = true;
}

// A box of the tab's own (not a row's), as its rows are.
function LockBox(BM_Edit E, bool bLock)
{
	if (E == None)
		return;
	if (bLock)
		E.SetOff(true, Grey);
	else
		E.SetOff(false, Ink);
}

// The whole tab, while bAllOff: every row, list, box, button and keybind
// (the tab's own controls are the tab's to lock, in SyncMore).
function LockEverything()
{
	local int i;

	for (i = 0; i < NumRows; i++)
		LockRowAt(i);
	for (i = 0; i < NumPicks; i++)
		LockPickAt(i);
	for (i = 0; i < NumChecks; i++)
		LockCheck(Check[i], true);
	for (i = 0; i < NumHeads; i++)
		Head[i].SetTextColor(Grey);
	for (i = 0; i < NumButtons; i++)
		Buttons[i].bDisabled = true;
	for (i = 0; i < NumKeyRows; i++)
	{
		RowKeyButton[i].bDisabled = true;
		if (RowKeyLabel[i] != None)
			RowKeyLabel[i].SetTextColor(Grey);
	}
	if (bListening)
		StopListening();
	LockChildren(true);
	bChildrenOff = true;
}

// What row i's spinner steps by: 1 for a whole number, else a tenth or a
// hundredth, about a thirtieth of the slider's range.
function float RowStep(int i)
{
	local float R;

	if (RowBy[i] > 0)
		return RowBy[i];
	if (RowWhole[i] == 1)
		return 1.0;
	R = RowSlider[i].MaxValue - RowSlider[i].MinValue;
	if (R > 30.0)
		return 1.0;
	if (R > 3.0)
		return 0.1;
	if (R >= 0.5)
		return 0.05;
	return 0.01;
}

// No demo is playing (the Matte and Effects tabs lock without one).
function bool NoDemo()
{
	local BM_Core C;

	C = class'BM_Keeper'.static.CoreOf(Root);
	return C == None || C.Spec == None;
}

// Every control of the tab, its own included (lists, boxes, buttons and
// labels it made itself), locked or unlocked - all but the line saying why
// (Note).
function LockChildren(bool bLock)
{
	local UWindowWindow W;
	local color Col;

	Col = Ink;
	if (bLock)
		Col = Grey;
	for (W = FirstChildWindow; W != None; W = W.NextSiblingWindow)
	{
		if (W == Note || W == OffBox)
			continue;
		if (UWindowCheckbox(W) != None)
		{
			UWindowCheckbox(W).bDisabled = bLock;
			UWindowCheckbox(W).SetTextColor(Col);
		}
		else if (BM_LockCombo(W) != None)
		{
			BM_LockCombo(W).SetLocked(bLock, Ink, Grey);
			BM_LockCombo(W).SetTextColor(Col);
		}
		else if (BM_Edit(W) != None)
			BM_Edit(W).SetOff(bLock, Col);
		else if (UWindowButton(W) != None)
			UWindowButton(W).bDisabled = bLock;
		else if (BM_Slider(W) != None)
		{
			BM_Slider(W).bOff = bLock;
			BM_Slider(W).SetTextColor(Col);
		}
		else if (UWindowLabelControl(W) != None)
			UWindowLabelControl(W).SetTextColor(Col);
	}
}

// A check box as its setting is.
function SyncCheck(UWindowCheckbox B, bool bValue)
{
	if (B == None)
		return;
	B.bChecked = bValue;
	B.bDisabled = false;
	B.SetTextColor(Ink);
}

//-----------------------------------------------------------------------------
// The controls.

function Notify(UWindowDialogControl C, byte E)
{
	local int i;

	Super.Notify(C, E);
	// The help text of whatever the mouse is on, in the window's status bar.
	if (E == DE_MouseMove || E == DE_MouseEnter)
	{
		if (SaidFrames <= 0)
			ToolTip(C.HelpText);
		return;
	}
	if (E == DE_MouseLeave)
	{
		if (SaidFrames <= 0)
			ToolTip("");
		return;
	}
	if (!bBuilt)
		return;
	// a locked button does nothing (the game's sends its click all the same)
	if (UWindowButton(C) != None && UWindowCheckbox(C) == None && UWindowButton(C).bDisabled && (E == DE_Click || E == DE_RClick))
		return;
	// Using anything else on the tab - or a right-click on a field - stops
	// the field waiting, as in UT.
	if (bListening && (E == DE_Click || E == DE_Change || E == DE_RClick) && (C != KeyButton || E == DE_RClick))
	{
		StopListening();
		if (E == DE_RClick)
			return;
	}
	if (E == DE_Click)
		for (i = 0; i < NumKeyRows; i++)
			if (C == RowKeyButton[i])
				SelectKey(i);
	if (E == DE_Click && KeyButton != None && C == KeyButton)
	{
		if (bListening)
			StopListening();
		else
			StartListening(bShiftHeld);
		return;
	}
	if (E == DE_Click && C != None && C == DefaultsBtn)
	{
		AskDefaults();
		return;
	}
	if (E == DE_Click && C != None && C == AllBtn)
	{
		AllBox = Ask("Reset every setting on every tab to its default?");
		return;
	}
	if (E == DE_RClick)
		for (i = 0; i < NumRows; i++)
			if (C == RowSlider[i] && RowDefault(RowId[i]) != NoDefault)
			{
				LetGoOfBox(i);
				Put(RowId[i], RowDefault(RowId[i]));
				Save();
				return;
			}
	if (E == DE_Change)
	{
		for (i = 0; i < NumRows; i++)
		{
			if (C == RowSlider[i])
			{
				// Every step of a drag shows at once; the ini is written
				// once, by the change the slider sends when it is let go.
				LetGoOfBox(i);
				Put(RowId[i], RowSlider[i].Value);
				if (!RowSlider[i].bSliding)
					Save();
				return;
			}
			if (C == RowBox[i])
			{
				Typed(i);
				return;
			}
		}
		for (i = 0; i < NumPicks; i++)
		{
			if (C == Pick[i])
			{
				if (Pick[i].GetSelectedIndex() >= 0 && Pick[i].GetSelectedIndex() != GetPick(PickId[i]))
				{
					PutPick(PickId[i], Pick[i].GetSelectedIndex());
					Save();
				}
				return;
			}
		}
	}
	Act(C, E);
}

// Row i's slider was used while its box was being typed in: the typing is
// dropped and the box lets go of the keyboard, so it shows the slider's
// value (Sync leaves a box being typed in alone).
function LetGoOfBox(int i)
{
	if (!RowBox[i].Typing())
		return;
	RowBox[i].EditBox.bChangePending = False;
	RowBox[i].EditBox.bAllSelected = False;
	RowBox[i].EditBox.CancelAcceptsFocus();
}

// A number was entered in row i. It is taken if it is one, held to the
// row's range and to two decimals; the box then shows what was made of it,
// or the old value again.
function Typed(int i)
{
	local string S;
	local float V;

	S = RowBox[i].GetValue();
	if (IsNumber(S))
	{
		V = FClamp(float(S), RowLo[i], RowHi[i]);
		if (RowWhole[i] == 1)
			V = int(V + 0.5);
		else if (RowWhole[i] == 3)
			V = int(V * 1000.0 + 0.5) / 1000.0;
		else if (RowWhole[i] == 4)
			V = int(V * 10000.0 + 0.5) / 10000.0;
		else if (V < 0.0)
			V = int(V * 100.0 - 0.5) / 100.0;
		else
			V = int(V * 100.0 + 0.5) / 100.0;
		Put(RowId[i], V);
		Save();
	}
	RowBox[i].PutText(Shown(i, Get(RowId[i])));
}

// Row i's number as its box shows it.
function string Shown(int i, float V)
{
	local int N;
	local string S;

	if (RowWhole[i] == 1 && V < 0.0)
		return string(int(V - 0.5));
	if (RowWhole[i] == 1)
		return string(int(V + 0.5));
	if (RowWhole[i] == 3 && V >= 0.0)
	{
		N = int(V * 1000.0 + 0.5);
		S = string(N - (N / 1000) * 1000);
		while (Len(S) < 3)
			S = "0" $ S;
		return (N / 1000) $ "." $ S;
	}
	if (RowWhole[i] == 4 && V >= 0.0)
	{
		N = int(V * 10000.0 + 0.5);
		S = string(N - (N / 10000) * 10000);
		while (Len(S) < 4)
			S = "0" $ S;
		return (N / 10000) $ "." $ S;
	}
	return Fmt(V);
}

// Has the text a digit in it.
static function bool IsNumber(string S)
{
	local int i, C;

	for (i = 0; i < Len(S); i++)
	{
		C = Asc(Mid(S, i, 1));
		if (C >= 48 && C <= 57)
			return true;
	}
	return false;
}

// A number with two decimals, a half rounded away from nothing. The game's
// own conversion is not relied on for either: 469 writes six decimals.
static function string Fmt(float F)
{
	local int N, Frac;
	local string S;

	if (F < 0.0)
		N = int(F * 100.0 - 0.5);
	else
		N = int(F * 100.0 + 0.5);
	if (N < 0)
	{
		S = "-";
		N = -N;
	}
	Frac = N - (N / 100) * 100;
	S = S $ (N / 100) $ ".";
	if (Frac < 10)
		S = S $ "0";
	return S $ Frac;
}

//-----------------------------------------------------------------------------
// The toggle key.

// The key's field: the keys it has, or that it is waiting for one. The keys are
// asked of the game when the tab is first drawn, after every change made
// here, and every few seconds while it is shown (they can be changed on
// UT's Controls page, or by BersCam taking one).
function ShowKey(Canvas C)
{
	local string S;
	local int i;

	for (i = 0; i < NumKeyRows; i++)
	{
		RowKeyWait[i]--;
		if (!RowKeyButton[i].bWindowVisible)
			continue;
		if (RowKeyWait[i] <= 0)
		{
			RowKeyText[i] = KeysOf(i);
			RowKeyWait[i] = 300;
		}
		if (bListening && i == CurKey)
		{
			if (bListenAdd)
				S = "press one more key...";
			else
				S = "press a key...";
		}
		else if (RowKeyText[i] != "")
			S = RowKeyText[i];
		else
			S = RowKeyButton[i].Empty;
		S = FitText(C, S, RowKeyButton[i].WinWidth - 10);
		if (RowKeyButton[i].Text != S)
			RowKeyButton[i].SetText(S);
		RowKeyButton[i].bListen = bListening && i == CurKey;
		RowKeyButton[i].bNone = RowKeyText[i] == "";
		if (RowKeyLabel[i] == None)
			continue;
		if (bListening && i == CurKey)
			RowKeyLabel[i].SetTextColor(Blue);
		else if (!bAllOff)
			RowKeyLabel[i].SetTextColor(Ink);
	}
}

// S, cut short with "..." if it is wider than W.
function string FitText(Canvas C, string S, float W)
{
	local float XL, YL;

	C.Font = Root.Fonts[F_Normal];
	TextSize(C, S, XL, YL);
	if (XL <= W)
		return S;
	while (Len(S) > 1)
	{
		S = Left(S, Len(S) - 1);
		TextSize(C, S $ "...", XL, YL);
		if (XL <= W)
			return S $ "...";
	}
	return "...";
}

// The game hands a key pressed down to the topmost control of the tab that
// takes keys, and to the tab itself only if none does: so none does while
// listening - a box typed in a moment ago, a slider still holding the keys
// for its arrows - and the key comes here.
function StartListening(bool bAdd)
{
	local UWindowWindow Child;

	local BM_Window W;

	bListening = true;
	bListenAdd = bAdd;
	bIgnoreShift = bAdd;           // until that Shift is let go
	for (Child = LastChildWindow; Child != None; Child = Child.PrevSiblingWindow)
		Child.CancelAcceptsFocus();
	SetAcceptsFocus();
	FocusWindow();
	// Escape reaches the window, not the tab: the window hands it here
	W = BM_Window(GetParent(class'BM_Window'));
	if (W != None)
		W.Listener = Self;
}

function StopListening()
{
	bListening = false;
	bListenAdd = false;
	bIgnoreShift = false;
}

// Escape while waiting for a key: the field stops waiting (and the window
// stays open). True if it was waiting.
function bool EscapeKey()
{
	if (!bListening)
		return false;
	StopListening();
	return true;
}

// Shift can come as any of three keys: either one, or the one that stands
// for both.
function bool IsShiftKey(int Key)
{
	local PlayerPawn P;

	P = GetPlayerOwner();
	if (P == None)
		return false;
	return Key == P.EInputKey.IK_Shift || Key == P.EInputKey.IK_LShift || Key == P.EInputKey.IK_RShift;
}

// Shift is followed as a hot key, so it is seen whatever has the keyboard.
function bool HotKeyDown(int Key, float X, float Y)
{
	if (IsShiftKey(Key))
		bShiftHeld = true;
	return false;
}

function bool HotKeyUp(int Key, float X, float Y)
{
	if (IsShiftKey(Key))
	{
		bShiftHeld = false;
		bIgnoreShift = false;   // let go: a new press of Shift can be bound
	}
	return false;
}

function WindowShown()
{
	Super.WindowShown();
	bShiftHeld = false;
	KeysChanged();
}

function WindowHidden()
{
	Super.WindowHidden();
	StopListening();
	bShiftHeld = false;
}

// A click on the tab itself, or the keyboard going to another window (a
// number box clicked into, another window): not waiting any longer.
function RMouseDown(float X, float Y)
{
	Super.RMouseDown(X, Y);
	if (bListening)
		StopListening();
}

function LMouseDown(float X, float Y)
{
	Super.LMouseDown(X, Y);
	if (bListening)
		StopListening();
}

function FocusOtherWindow(UWindowWindow W)
{
	Super.FocusOtherWindow(W);
	if (bListening && W != Self)
		StopListening();
}

// The key to bind, while listening.
function KeyDown(int Key, float X, float Y)
{
	local string KeyName, Old, Cmd;
	local int i;
	local PlayerPawn P;

	if (!bListening)
	{
		Super.KeyDown(Key, X, Y);
		return;
	}
	// Shift held after a Shift+click repeats, and each repeat comes as a
	// new press: it is not the key wanted. (Let go of it first, if Shift
	// itself is the key to add.)
	if (bIgnoreShift && IsShiftKey(Key))
		return;
	P = GetPlayerOwner();
	if (P == None || Key < 0 || Key > 255)
	{
		StopListening();
		return;
	}
	if (!bKeyNames)
	{
		for (i = 0; i < 256; i++)
			KeyNames[i] = P.ConsoleCommand("KEYNAME" @ i);
		bKeyNames = true;
	}
	KeyName = KeyNames[Key];
	if (KeyName == "" || KeyName ~= "Escape")
	{
		StopListening();
		return;
	}
	// Backspace: every key it has unbound
	if (Key == P.EInputKey.IK_Backspace)
	{
		StopListening();
		class'BM_Keys'.static.UnbindAll(P, class'BM_Keys'.static.Cmd(KeyFx));
		KeysChanged();
		return;
	}
	Cmd = class'BM_Keys'.static.Cmd(KeyFx);
	Old = class'BM_Keys'.static.WhatIsBound(P, KeyName);
	AskKey = KeyName;
	bAskAdd = bListenAdd;
	StopListening();
	// The key does something else now: asked before it is taken.
	if (Old != "" && !(Old ~= Cmd))
	{
		MessageBox("UTMovieMaker", KeyName @ "is bound to:" @ Old $ "\\n\\nBind it to this instead?", MB_YesNo, MR_No, MR_None);
		return;
	}
	TakeKey();
}

function MessageBoxDone(UWindowMessageBox W, MessageBoxResult Result)
{
	if (W != None && W == DriverBox)
	{
		DriverBox = None;
		if (Result == MR_Yes)
		{
			if (GetParent(class'UWindowFramedWindow') != None)
				GetParent(class'UWindowFramedWindow').Close();
			Root.Console.CloseUWindow();
			GetPlayerOwner().ConsoleCommand("RELAUNCH" @ DriverSwitch);
		}
		return;
	}
	if (W != None && W == AllBox)
	{
		AllBox = None;
		if (Result == MR_Yes && BM_Window(GetParent(class'BM_Window')) != None)
			BM_Window(GetParent(class'BM_Window')).ResetAll();
		return;
	}
	if (W != None && W == DefaultsBox)
	{
		DefaultsBox = None;
		if (Result == MR_Yes)
			Act(DefaultsBtn, DE_Click);
		return;
	}
	if (Result == MR_Yes)
		TakeKey();
	AskKey = "";
}

// Reset to Defaults asks first, on top of the window.
function AskDefaults()
{
	if (TabName != "")
		DefaultsBox = Ask("Reset every setting on the" @ TabName @ "tab to its default?");
	else
		DefaultsBox = Ask("Reset every setting on this tab to its default?");
}

// A Yes/No question on top of the window (BM_MsgBox); the answer comes to
// MessageBoxDone.
function UWindowMessageBox Ask(string Q)
{
	local UWindowMessageBox B;
	local UWindowFramedWindow F;

	B = UWindowMessageBox(Root.CreateWindow(class'BM_MsgBox', 100, 100, 100, 100, Self));
	if (B == None)
		return None;
	B.SetupMessageBox("UTMovieMaker", Q, MB_YesNo, MR_No, MR_Yes, 0);
	F = UWindowFramedWindow(GetParent(class'UWindowFramedWindow'));
	if (F != None)
		F.ShowModal(B);
	else
		Root.ShowModal(B);
	return B;
}

function TakeKey()
{
	if (AskKey == "")
		return;
	class'BM_Keys'.static.Bind(GetPlayerOwner(), AskKey, class'BM_Keys'.static.Cmd(KeyFx), bAskAdd);
	AskKey = "";
	KeysChanged();
}

defaultproperties
{
	PickMost=140
	LabelLeast=90
}
