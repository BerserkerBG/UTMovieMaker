//=============================================================================
// BM_XRayPanel - the X-ray tab: X-ray on or off, its toggle key, the ghost
// outline, and sixteen rows that say what is drawn through walls and how
// (see BM_XRaySettings for the settings and BM_XRay for what they do).
//
// A row is: its tick box (with its number), what it is for (For), which of
// those (Which), how it looks, and in which colour. Which is shown as fits
// For: a list of players for Players, a name to fill in (with a Capture
// button that fills it in from what the camera is watching) for Mesh and
// for Class - one for each, kept apart - and a list of weapons for
// Projectiles. The others are there too, hidden.
//=============================================================================
class BM_XRayPanel extends BM_Kit;

const NR = 16;
const RowH = 20;

var UWindowCheckbox CbEnable, CbOutline, CbBlack;
var UWindowSmallButton BDefaults;
var UWindowLabelControl HKind, HName, HLook, HColour;

var BM_Check RowOn[16];
var UWindowComboControl RowKind[16];
var UWindowComboControl RowWho[16];
var BM_Edit RowMesh[16];
var BM_Edit RowClass[16];
var BM_Edit RowPlayer[16];          // a specific player's name (Which: Specific player)
var UWindowComboControl RowWeapon[16];
var UWindowSmallButton RowCapture[16];
var UWindowComboControl RowLook[16];
var UWindowComboControl RowColour[16];
var float RowsY;                // where the first row is

var string Said;                // what Capture has to say, for a little while
var int SaidFrames;

function Created()
{
	local int i;
	local float Y;

	Super.Created();

	CbEnable = AddCheck("Enable",
		"Draws the players and things listed below through walls. Demos only.");
	AddNote();
	AddKeyRow(2, "Keybind that switches X-Ray on and off while a demo plays.");
	NextY += 2;
	CbBlack = AddCheck("Black world",
		"Draws the world black and the players as normal. With Alpha Matte on, its settings are used instead.");

	AddHead("Ghost outline");
	CbOutline = AddCheck("Outline",
		"Adds an outline of one colour around everything the rows draw, except the player you're spectating.");
	AddPick(1, "Colour", class'BM_Colours'.static.Words(), "Colour of the outline.");
	AddPick(2, "Look", "Solid|Translucent", "Makes the outline solid or translucent.");
	AddRow(1, "Thickness", 0, 10, 0, 32,
		"Outline thickness in pixels.");
	NextY += 4;

	AddHead("Drawn through walls");
	HKind = Label("For", "What this row applies to. If several rows match, the first ticked one decides the look.");
	HName = Label("Which", "Which players, which mesh or class (Package.Name, typed or captured), or whose projectiles.");
	HLook = Label("Render", "How it's drawn through walls.");
	HColour = Label("Colour", "Colour used by the Colour and Translucent render modes.");
	NextY += 16;
	RowsY = NextY;

	for (i = 0; i < NR; i++)
	{
		Y = RowsY + i * RowH;
		RowOn[i] = BM_Check(CreateControl(class'BM_Check', 8, Y + 2, 32, 12));
		RowOn[i].SetFont(F_Normal);
		RowOn[i].SetText(string(i + 1));
		RowOn[i].Align = TA_Right;
		RowOn[i].SetHelpText("Turns this row on or off.");
		RowOn[i].bAcceptsFocus = False;

		RowKind[i] = Combo(Y, "Players|Mesh|Class|Projectiles",
			"Players = players and bots. Mesh/Class = anything with that mesh or class. Projectiles = weapon projectiles.");

		RowWho[i] = Combo(Y, "All players|Recorder of demo|Other players|Enemy team|Red team|Blue team|Green team|Gold team|Specific player",
			"All, only the demo's recorder, all but him, not on his team, one team, or one player by name (typed or captured).");
		RowPlayer[i] = NameBox(Y, "Player name as the scoreboard shows it. Capture takes the one the camera watches.");
		RowMesh[i] = NameBox(Y, "Mesh name as Package.Name, e.g. Botpack.Soldier.");
		RowClass[i] = NameBox(Y, "Class name as Package.Name, e.g. Botpack.CTFFlag.");
		RowWeapon[i] = Combo(Y, class'BM_Shots'.static.Words(),
			"Whose projectiles, beams, trails, explosions, impacts, sparks and smoke. All weapons also includes every other projectile.");

		RowCapture[i] = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 260, Y, 50, 16));
		RowCapture[i].SetFont(F_Normal);
		RowCapture[i].SetText("Capture");
		RowCapture[i].SetHelpText("Fills in the class name of the mesh you are currently spectating.");
		RowCapture[i].bAcceptsFocus = False;

		RowLook[i] = Combo(Y, "Default|Unlit|Colour|Translucent|Outline only",
			"Default = as the game draws it. Unlit = full brightness. Colour = one solid colour. Translucent = that colour, faint. Outline only = just the ghost outline, and walls in between still show.");
		RowColour[i] = Combo(Y, class'BM_Colours'.static.Words(),
			"For Colour and Translucent.");
	}
	NextY = RowsY + NR * RowH + 6;
	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab. Enable and the keybind stay.");
	Built();
	// The rows fit the window from this width down; narrower, it scrolls sideways.
	DesiredWidth = 360;
}

// A label for the line over the rows.
function UWindowLabelControl Label(string T, string Help)
{
	local UWindowLabelControl L;

	L = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 100, 14));
	L.SetFont(F_Normal);
	L.SetText(T);
	L.SetHelpText(Help);
	L.bAcceptsFocus = False;
	return L;
}

// A box to type a name in, for a row.
function BM_Edit NameBox(float Y, string Help)
{
	local BM_Edit E;

	E = BM_Edit(CreateControl(class'BM_Edit', 150, Y, 100, 16));
	E.SetFont(F_Normal);
	E.SetNumber(false);
	E.SetMaxLength(64);
	E.SetHelpText(Help);
	E.bAcceptsFocus = False;   // until its box is clicked (see BM_EditBox)
	return E;
}

// A list without a label, for a row.
function UWindowComboControl Combo(float Y, string Words, string Help)
{
	local UWindowComboControl C;
	local int i;

	C = UWindowComboControl(CreateControl(class'BM_LockCombo', 0, Y, 100, 1));
	C.SetFont(F_Normal);
	C.SetText("");
	C.SetHelpText(Help);
	C.SetEditable(False);
	C.EditBoxWidth = 100;
	C.bAcceptsFocus = False;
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
	return C;
}

// The rows to the window's width: the name box takes what the rest leaves.
function BeforePaint(Canvas C, float X, float Y)
{
	local float FW, R, KindX, NameX, CapX, LookX, ColX, WhichEnd, WhoW;
	local int i;

	Super.BeforePaint(C, X, Y);
	if (!bBuilt)
		return;
	FW = FMax(300.0, WinWidth - 8 - Room);
	R = 8 + FW;
	// For, Render and Colour as wide as their longest words; Which takes
	// the rest
	KindX = 42;
	NameX = KindX + 72 + 4;
	ColX = R - 58;
	LookX = ColX - 4 - 74;
	WhichEnd = LookX - 4;
	CapX = WhichEnd - 44;
	for (i = 0; i < NR; i++)
	{
		Place(RowKind[i], KindX, 72);
		PlaceBox(RowMesh[i], NameX, FMax(30.0, CapX - 3 - NameX));
		PlaceBox(RowClass[i], NameX, FMax(30.0, CapX - 3 - NameX));
		if (class'BM_XRaySettings'.static.WhoOf(i) == 8)
		{
			// Specific player: the list, the name and Capture share it
			WhoW = FMax(40.0, int((CapX - 3 - NameX) * 0.5));
			Place(RowWho[i], NameX, WhoW);
			PlaceBox(RowPlayer[i], NameX + WhoW + 3, FMax(30.0, CapX - 3 - NameX - WhoW - 3));
		}
		else
			Place(RowWho[i], NameX, FMax(60.0, WhichEnd - NameX));
		Place(RowWeapon[i], NameX, FMax(60.0, WhichEnd - NameX));
		RowCapture[i].WinLeft = CapX;
		RowCapture[i].WinWidth = 44;
		Place(RowLook[i], LookX, 74);
		Place(RowColour[i], ColX, 58);
	}
	HKind.WinLeft = KindX;
	HName.WinLeft = NameX;
	HName.WinWidth = FMax(40.0, WhichEnd - NameX);
	HLook.WinLeft = LookX;
	HColour.WinLeft = ColX;
	if (SaidFrames > 0)
		SaidFrames--;
}

function PlaceBox(BM_Edit E, float L, float W)
{
	E.WinLeft = L;
	E.WinWidth = W;
	E.EditBoxWidth = W;
}

// Shown, or hidden, as it is to be.
function Show(UWindowWindow W, bool bShow)
{
	if (bShow && !W.bWindowVisible)
		W.ShowWindow();
	else if (!bShow && W.bWindowVisible)
		W.HideWindow();
}

function Place(UWindowComboControl B, float L, float W)
{
	B.WinLeft = L;
	B.WinWidth = W;
	B.EditBoxWidth = W;
}

//-----------------------------------------------------------------------------

// The outline's thickness (the one row with a slider).
function float Get(int Id)
{
	return class'BM_XRaySettings'.static.OutlineSizeOf();
}

function Put(int Id, float V)
{
	class'BM_XRaySettings'.default.OutlineSize = FClamp(V, 0.0, 32.0);
}

// The outline's colour (1) and look (2).
function int GetPick(int Id)
{
	if (Id == 1)
		return class'BM_XRaySettings'.static.OutlineColourOf();
	if (class'BM_XRaySettings'.default.bOutlineSee)
		return 1;
	return 0;
}

function PutPick(int Id, int V)
{
	if (Id == 1)
		class'BM_XRaySettings'.default.OutlineColour = V;
	else
		class'BM_XRaySettings'.default.bOutlineSee = (V == 1);
}

function Save()
{
	class'BM_XRaySettings'.static.StaticSaveConfig();
}

// Every row as its settings are: the Which controls that fit its For
// shown, the others hidden; Colour grey when the look has none.
function SyncMore()
{
	local BM_Core Core;
	local int i;
	local bool bColour;
	local int K;

	SyncCheck(CbEnable, class'BM_XRaySettings'.default.bEnabled);
	SyncCheck(CbBlack, class'BM_XRaySettings'.default.bWorldBlack);
	SyncCheck(CbOutline, class'BM_XRaySettings'.default.bOutline);
	for (i = 0; i < NR; i++)
	{
		SyncCheck(RowOn[i], class'BM_XRaySettings'.static.On(i));
		K = class'BM_XRaySettings'.static.KindOf(i);
		SyncPick(RowKind[i], K, Ink);
		Show(RowWho[i], K == 0);
		Show(RowPlayer[i], K == 0 && class'BM_XRaySettings'.static.WhoOf(i) == 8);
		Show(RowMesh[i], K == 1);
		Show(RowClass[i], K == 2);
		Show(RowCapture[i], K == 1 || K == 2 || (K == 0 && class'BM_XRaySettings'.static.WhoOf(i) == 8));
		Show(RowWeapon[i], K == 3);
		SyncPick(RowWho[i], class'BM_XRaySettings'.static.WhoOf(i), Ink);
		SyncPick(RowWeapon[i], class'BM_XRaySettings'.static.WeaponOf(i), Ink);
		SyncName(RowMesh[i], class'BM_XRaySettings'.default.MeshName[i]);
		SyncName(RowClass[i], class'BM_XRaySettings'.default.ClassName[i]);
		SyncName(RowPlayer[i], class'BM_XRaySettings'.default.PlayerName[i]);
		bColour = class'BM_XRaySettings'.static.LookOf(i) == 2 || class'BM_XRaySettings'.static.LookOf(i) == 3;
		SyncPick(RowLook[i], class'BM_XRaySettings'.static.LookOf(i), Ink);
		// the colour only for the looks that have one
		Show(RowColour[i], bColour);
		if (bColour)
			SyncPick(RowColour[i], class'BM_XRaySettings'.static.ColourOf(i), Ink);
	}
	HKind.SetTextColor(Ink);
	HName.SetTextColor(Ink);
	HLook.SetTextColor(Ink);
	HColour.SetTextColor(Ink);
	if (Note != None)
	{
		if (SaidFrames > 0)
			Note.SetText(Said);
		else
		{
			Core = class'BM_Keeper'.static.CoreOf(Root);
			if (Core != None)
				Note.SetText(Core.XRayStatus());
		}
		Note.SetTextColor(Ink);
	}
	// only with a demo: without one, all of it locked
	bAllOff = NoDemo();
	if (bAllOff && Note != None)
		Note.SetText("Effects work only with demos. No demo is currently playing.");
}

function SyncName(BM_Edit E, string S)
{
	E.SetOff(false, Ink);
	if (!E.Typing() && E.GetValue() != S)
		E.PutText(S);
}

function SyncPick(UWindowComboControl B, int V, color Col)
{
	B.SetTextColor(Col);
	B.SetEditTextColor(Col);
	if (!B.bListVisible && B.GetSelectedIndex() != V)
		B.SetSelectedIndex(V);
}

function Act(UWindowDialogControl C, byte E)
{
	local int i;

	if (E == DE_Click && C == BDefaults)
	{
		class'BM_XRaySettings'.static.Reset();
		// and the effect off
		class'BM_XRaySettings'.default.bEnabled = false;
		Save();
		return;
	}
	if (E == DE_Change && C == CbBlack)
	{
		class'BM_XRaySettings'.default.bWorldBlack = CbBlack.bChecked;
		Save();
		return;
	}
	if (E == DE_Change && C == CbEnable)
	{
		class'BM_XRaySettings'.default.bEnabled = CbEnable.bChecked;
		if (CbEnable.bChecked)
			class'BM_Effects'.static.OnlyThis(0);
		Save();
		return;
	}
	if (E == DE_Change && C == CbOutline)
	{
		class'BM_XRaySettings'.default.bOutline = CbOutline.bChecked;
		Save();
		return;
	}
	for (i = 0; i < NR; i++)
	{
		if (E == DE_Change && C == RowOn[i])
		{
			class'BM_XRaySettings'.default.RowOn[i] = byte(RowOn[i].bChecked);
			Save();
			return;
		}
		if (E == DE_Change && C == RowKind[i])
		{
			if (Picked(RowKind[i], class'BM_XRaySettings'.static.KindOf(i)))
			{
				class'BM_XRaySettings'.default.Kind[i] = RowKind[i].GetSelectedIndex();
				Save();
			}
			return;
		}
		if (E == DE_Change && C == RowWho[i])
		{
			if (Picked(RowWho[i], class'BM_XRaySettings'.static.WhoOf(i)))
			{
				class'BM_XRaySettings'.default.Who[i] = RowWho[i].GetSelectedIndex();
				Save();
			}
			return;
		}
		if (E == DE_Change && C == RowWeapon[i])
		{
			if (Picked(RowWeapon[i], class'BM_XRaySettings'.static.WeaponOf(i)))
			{
				class'BM_XRaySettings'.default.Weapon[i] = RowWeapon[i].GetSelectedIndex();
				Save();
			}
			return;
		}
		if (E == DE_Change && C == RowLook[i])
		{
			if (Picked(RowLook[i], class'BM_XRaySettings'.static.LookOf(i)))
			{
				class'BM_XRaySettings'.default.Look[i] = RowLook[i].GetSelectedIndex();
				Save();
			}
			return;
		}
		if (E == DE_Change && C == RowColour[i])
		{
			if (Picked(RowColour[i], class'BM_XRaySettings'.static.ColourOf(i)))
			{
				class'BM_XRaySettings'.default.Colour[i] = RowColour[i].GetSelectedIndex();
				Save();
			}
			return;
		}
		if (E == DE_Change && C == RowMesh[i])
		{
			class'BM_XRaySettings'.default.MeshName[i] = Trimmed(RowMesh[i].GetValue());
			Save();
			RowMesh[i].PutText(class'BM_XRaySettings'.default.MeshName[i]);
			return;
		}
		if (E == DE_Change && C == RowPlayer[i])
		{
			class'BM_XRaySettings'.default.PlayerName[i] = Trimmed(RowPlayer[i].GetValue());
			Save();
			RowPlayer[i].PutText(class'BM_XRaySettings'.default.PlayerName[i]);
			return;
		}
		if (E == DE_Change && C == RowClass[i])
		{
			class'BM_XRaySettings'.default.ClassName[i] = Trimmed(RowClass[i].GetValue());
			Save();
			RowClass[i].PutText(class'BM_XRaySettings'.default.ClassName[i]);
			return;
		}
		if (E == DE_Click && C == RowCapture[i])
		{
			if (RowCapture[i].bWindowVisible)
				Capture(i);
			return;
		}
	}
}

// A list was set to something else than the setting is, by a pick (and not
// by Sync setting it to the setting).
function bool Picked(UWindowComboControl B, int Now)
{
	return B.GetSelectedIndex() >= 0 && B.GetSelectedIndex() != Now;
}

// A name as typed, without the blanks around it.
static function string Trimmed(string S)
{
	while (Left(S, 1) == " ")
		S = Mid(S, 1);
	while (Right(S, 1) == " ")
		S = Left(S, Len(S) - 1);
	return S;
}

// Row i's name, from what the camera watches: the mesh's or the class's
// name. Only while a demo plays.
function Capture(int i)
{
	local BM_Core Core;
	local Actor A;
	local string S;

	Core = class'BM_Keeper'.static.CoreOf(Root);
	if (Core == None || Core.Spec == None)
	{
		Say("Capture works while a demo plays.");
		return;
	}
	A = Watched(Core.Spec);
	if (A == None)
	{
		Say("Nothing to capture: watch a player, or put what you want in the middle of the screen.");
		return;
	}
	if (class'BM_XRaySettings'.static.KindOf(i) == 0)
	{
		if (Pawn(A) == None || Pawn(A).PlayerReplicationInfo == None)
		{
			Say("That is not a player:" @ A.Class.Name $ ".");
			return;
		}
		S = Pawn(A).PlayerReplicationInfo.PlayerName;
		class'BM_XRaySettings'.default.PlayerName[i] = S;
		RowPlayer[i].PutText(S);
	}
	else if (class'BM_XRaySettings'.static.KindOf(i) == 1)
	{
		if (A.Mesh == None)
		{
			Say("That has no mesh:" @ A.Class.Name $ ". Try Class.");
			return;
		}
		S = string(A.Mesh);
		class'BM_XRaySettings'.default.MeshName[i] = S;
		RowMesh[i].PutText(S);
	}
	else
	{
		S = string(A.Class);
		class'BM_XRaySettings'.default.ClassName[i] = S;
		RowClass[i].PutText(S);
	}
	Save();
	Say("Row" @ (i + 1) $ ":" @ S);
}

// What the camera watches: the player it looks through or follows, or,
// flying free, what is nearest the middle of the screen, within a few
// degrees of it, walls or not - a player before anything else (a shell
// case flying past is not what was meant).
function Actor Watched(PlayerPawn S)
{
	return WatchedBy(S);
}

static function Actor WatchedBy(PlayerPawn S)
{
	local Actor A, Best, BestPawn;
	local float D, BestD, BestPawnD;
	local vector Dir;

	if (S.ViewTarget != None && S.ViewTarget != S && !S.ViewTarget.bDeleteMe)
		return S.ViewTarget;
	Dir = vector(S.ViewRotation);
	BestD = 0.985;
	BestPawnD = 0.985;
	foreach S.AllActors(class'Actor', A)
	{
		if (A == S || A.bDeleteMe || A.bHidden || A.IsA('Spectator'))
			continue;
		if (A.DrawType != DT_Mesh && A.DrawType != DT_Sprite && A.DrawType != DT_SpriteAnimOnce)
			continue;
		if (VSize(A.Location - S.Location) < 1)
			continue;
		D = Normal(A.Location - S.Location) dot Dir;
		if (Pawn(A) != None && D > BestPawnD)
		{
			BestPawnD = D;
			BestPawn = A;
		}
		else if (D > BestD)
		{
			BestD = D;
			Best = A;
		}
	}
	if (BestPawn != None)
		return BestPawn;
	return Best;
}

function Say(string S)
{
	Said = S;
	SaidFrames = 240;
}

function float RowDefault(int Id)
{
	return 1;
}

function int PickDefault(int Id)
{
	if (Id == 1)
		return 7;
	return 0;
}

defaultproperties
{
}
