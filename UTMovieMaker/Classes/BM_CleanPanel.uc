//=============================================================================
// BM_CleanPanel - the Clean Plate tab: the clean plate on the screen, and what
// of the recorder, the other players, bodies, the first-person gun,
// projectiles, effects, decals, pickups and everything else is removed from
// it. See BM_CleanSettings for the settings and BM_Clean for what they do.
//=============================================================================
class BM_CleanPanel extends BM_Kit;

var UWindowCheckbox CbEnable;
var UWindowSmallButton BDefaults;
// The class rows: a name to type or capture, and what is done with it.
var BM_Edit ClassBox[4];
var UWindowSmallButton ClassCapture[4];
var UWindowComboControl ClassPick[4];
var UWindowLabelControl ClassHead;
var string Said;
var int SaidFrames;

function Created()
{
	Super.Created();

	CbEnable = AddCheck("Enable",
		"Shows the world as a clean plate (empty map without actors). Demos only.");
	AddNote();
	NextY += 2;

	AddPick(1, "The recorder", "Remove|Keep",
		"The player who recorded the demo.");
	AddPick(2, "Other players", "Remove|Keep",
		"Other players, bots and monsters, with their guns and what they carry (flags, power-up shells).");
	AddPick(3, "Dead bodies", "Remove|Keep",
		"Dead players and the pieces they break into.");
	AddPick(4, "First-person gun", "Remove|Keep",
		"The gun in front of the camera when watching through a player's eyes.");
	AddPick(5, "Projectiles", "Remove|Keep",
		"Rockets, shock balls, flak, grenades and other shots.");
	AddPick(6, "Effects", "Remove|Keep",
		"Smoke, sparks, flashes, explosions and other effects.");
	AddPick(7, "Shadows and decals", "Remove|Keep",
		"Player shadows, scorch marks, blood and other decals.");
	AddPick(8, "Pickups", "Remove|Keep",
		"Weapons, ammo, health and items lying about.");
	AddPick(9, "Everything else", "Remove|Keep",
		"Every other actor that is drawn: decorations, flags at their bases, mod actors. The map and its movers always stay.");
	NextY += 4;
	ClassHead = AddHead("Classes");
	ClassHead.SetHelpText("Removes or keeps specific classes, including classes made from them. A row decides before the lists above.");
	AddClassRows();
	NextY += 2;
	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab.");
	Built();
}

function int GetPick(int Id)
{
	switch (Id)
	{
		case 1: return Min(class'BM_CleanSettings'.default.RecorderMode, 1);
		case 2: return Min(class'BM_CleanSettings'.default.PlayerMode, 1);
		case 3: return Min(class'BM_CleanSettings'.default.BodyMode, 1);
		case 4: return Min(class'BM_CleanSettings'.default.GunMode, 1);
		case 5: return Min(class'BM_CleanSettings'.default.ProjMode, 1);
		case 6: return Min(class'BM_CleanSettings'.default.EffectMode, 1);
		case 7: return Min(class'BM_CleanSettings'.default.DecalMode, 1);
		case 8: return Min(class'BM_CleanSettings'.default.PickupMode, 1);
		case 9: return Min(class'BM_CleanSettings'.default.OtherMode, 1);
	}
	return 0;
}

function PutPick(int Id, int V)
{
	switch (Id)
	{
		case 1: class'BM_CleanSettings'.default.RecorderMode = V; break;
		case 2: class'BM_CleanSettings'.default.PlayerMode = V; break;
		case 3: class'BM_CleanSettings'.default.BodyMode = V; break;
		case 4: class'BM_CleanSettings'.default.GunMode = V; break;
		case 5: class'BM_CleanSettings'.default.ProjMode = V; break;
		case 6: class'BM_CleanSettings'.default.EffectMode = V; break;
		case 7: class'BM_CleanSettings'.default.DecalMode = V; break;
		case 8: class'BM_CleanSettings'.default.PickupMode = V; break;
		case 9: class'BM_CleanSettings'.default.OtherMode = V; break;
	}
}

function Save()
{
	class'BM_CleanSettings'.static.StaticSaveConfig();
}

function SyncMore()
{
	local BM_Core C;
	local int i;

	SyncCheck(CbEnable, class'BM_CleanSettings'.default.bEnabled);
	for (i = 0; i < 4; i++)
	{
		ClassBox[i].SetOff(false, Ink);
		if (!ClassBox[i].Typing() && ClassBox[i].GetValue() != class'BM_CleanSettings'.default.ClassName[i])
			ClassBox[i].PutText(class'BM_CleanSettings'.default.ClassName[i]);
		ClassPick[i].SetTextColor(Ink);
		if (!ClassPick[i].bListVisible && ClassPick[i].GetSelectedIndex() != Min(class'BM_CleanSettings'.default.ClassMode[i], 2))
			ClassPick[i].SetSelectedIndex(Min(class'BM_CleanSettings'.default.ClassMode[i], 2));
	}
	if (SaidFrames > 0)
		SaidFrames--;
	if (Note != None)
	{
		C = class'BM_Keeper'.static.CoreOf(Root);
		if (SaidFrames > 0)
			Note.SetText(Said);
		else if (C != None && C.Clean != None && !C.Clean.bDeleteMe)
			Note.SetText(C.Clean.Status());
		else
			Note.SetText("");
		Note.SetTextColor(Ink);
	}
	// only with a demo: without one, all of it locked
	bAllOff = NoDemo();
	if (bAllOff && Note != None)
		Note.SetText("Mattes work only with demos. No demo is currently playing.");
}

function Act(UWindowDialogControl C, byte E)
{
	local int i;

	if (E == DE_Click && C == BDefaults)
	{
		class'BM_CleanSettings'.static.Reset();
		// and the effect off
		class'BM_CleanSettings'.default.bEnabled = false;
		Save();
		return;
	}
	if (E == DE_Change && C == CbEnable)
	{
		class'BM_CleanSettings'.default.bEnabled = CbEnable.bChecked;
		if (CbEnable.bChecked)
			class'BM_Effects'.static.OnlyThis(5);
		Save();
		return;
	}
	for (i = 0; i < 4; i++)
	{
		if (E == DE_Change && C == ClassBox[i])
		{
			class'BM_CleanSettings'.default.ClassName[i] = class'BM_XRayPanel'.static.Trimmed(ClassBox[i].GetValue());
			Save();
			ClassBox[i].PutText(class'BM_CleanSettings'.default.ClassName[i]);
			return;
		}
		if (E == DE_Change && C == ClassPick[i])
		{
			if (ClassPick[i].GetSelectedIndex() >= 0 && ClassPick[i].GetSelectedIndex() != class'BM_CleanSettings'.default.ClassMode[i])
			{
				class'BM_CleanSettings'.default.ClassMode[i] = ClassPick[i].GetSelectedIndex();
				Save();
			}
			return;
		}
		if (E == DE_Click && C == ClassCapture[i])
		{
			Capture(i);
			return;
		}
	}
}

// Four rows: a class name (typed, or captured from what the camera
// watches), and what is done with it.
function AddClassRows()
{
	local int i;

	for (i = 0; i < 4; i++)
	{
		ClassBox[i] = BM_Edit(CreateControl(class'BM_Edit', 8, NextY, 150, 16));
		ClassBox[i].SetFont(F_Normal);
		ClassBox[i].SetNumber(false);
		ClassBox[i].SetMaxLength(64);
		ClassBox[i].EditBoxWidth = 150;
		ClassBox[i].SetHelpText("A class name as Package.Name, e.g. Botpack.CTFFlag");
		ClassBox[i].bAcceptsFocus = False;
		ClassCapture[i] = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 162, NextY, 50, 16));
		ClassCapture[i].SetFont(F_Normal);
		ClassCapture[i].SetText("Capture");
		ClassCapture[i].SetHelpText("Fills in the class of the actor you are currently spectating.");
		ClassCapture[i].bAcceptsFocus = False;
		ClassPick[i] = UWindowComboControl(CreateControl(class'BM_LockCombo', 216, NextY, 100, 1));
		ClassPick[i].SetFont(F_Normal);
		ClassPick[i].SetText("");
		ClassPick[i].SetEditable(False);
		ClassPick[i].EditBoxWidth = 100;
		ClassPick[i].bAcceptsFocus = False;
		ClassPick[i].SetHelpText("Off = this row is disabled. Remove = not drawn in the clean plate. Keep = drawn as the game draws it.");
		ClassPick[i].AddItem("Off");
		ClassPick[i].AddItem("Remove");
		ClassPick[i].AddItem("Keep");
		NextY += 20;
	}
}

function BeforePaint(Canvas C, float X, float Y)
{
	local float FW;
	local int i;

	Super.BeforePaint(C, X, Y);
	if (!bBuilt)
		return;
	FW = FMax(300.0, WinWidth - 8 - Room);
	for (i = 0; i < 4; i++)
	{
		ClassPick[i].WinLeft = 8 + FW - 110;
		ClassPick[i].WinWidth = 110;
		ClassPick[i].EditBoxWidth = 110;
		ClassCapture[i].WinLeft = ClassPick[i].WinLeft - 4 - 50;
		ClassBox[i].WinWidth = FMax(60.0, ClassCapture[i].WinLeft - 4 - 8);
		ClassBox[i].EditBoxWidth = ClassBox[i].WinWidth;
	}
}

function Capture(int i)
{
	local BM_Core Core;
	local Actor A;

	Core = class'BM_Keeper'.static.CoreOf(Root);
	if (Core == None || Core.Spec == None)
	{
		Said = "Capture works while a demo plays.";
		SaidFrames = 240;
		return;
	}
	A = class'BM_XRayPanel'.static.WatchedBy(Core.Spec);
	if (A == None)
	{
		Said = "Nothing to capture: watch something, or put it in the middle of the screen.";
		SaidFrames = 240;
		return;
	}
	class'BM_CleanSettings'.default.ClassName[i] = string(A.Class);
	if (class'BM_CleanSettings'.default.ClassMode[i] == 0)
		class'BM_CleanSettings'.default.ClassMode[i] = 2;   // Keep
	ClassBox[i].PutText(string(A.Class));
	Save();
	Said = "Class row" @ (i + 1) $ ":" @ A.Class;
	SaidFrames = 240;
}

function int PickDefault(int Id)
{
	return 0;
}

defaultproperties
{
}
