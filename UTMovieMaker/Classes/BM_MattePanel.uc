//=============================================================================
// BM_MattePanel - the Alpha Matte tab: the matte on or off, its toggle key, and
// what of the recorder, the other players, bodies, held guns, projectiles
// and sprites is kept, cut or hidden in it (held guns can also go like the
// player who holds them). See BM_MatteSettings for the settings and BM_Matte
// for what they do.
//=============================================================================
class BM_MattePanel extends BM_Kit;

var UWindowCheckbox CbEnable;
var UWindowSmallButton BDefaults;
// The class rows: a name to type or capture, and how it is drawn.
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
		"Turns the Alpha Matte on: the world black, the players white. Demos only.");
	AddNote();
	AddKeyRow(1, "Keybind that switches the Alpha Matte on and off while a demo plays.");
	NextY += 2;

	AddPick(1, "The recorder", "Hide|Keep|Cut",
		"How the player who recorded the demo, and his Echo Repeater echoes, appear. Keep = white, Cut = black but still hides what's behind, Hide = not drawn.");
	AddPick(2, "Other players", "Hide|Keep|Cut",
		"How other players, bots and monsters appear. Keep = white, Cut = black, Hide = not drawn.");
	AddPick(3, "Dead bodies", "Hide|Keep|Cut",
		"How dead players and the pieces they break into appear.");
	AddPick(4, "Held guns", "Hide|Like the player|Keep|Cut",
		"How the gun in a player's hand appears, from outside and through his eyes.");
	AddPick(6, "Projectiles", "Hide|Keep|Cut",
		"How rockets, shock balls, flak shells and grenades appear.");
	AddPick(5, "Sprites", "Hide|Cut|Keep",
		"How flat effects like smoke, sparks, flames and explosions appear. Keep = their own colours.");
	NextY += 4;
	ClassHead = AddHead("Classes");
	ClassHead.SetHelpText("Draws specific classes their own way, such as flags, pickups or mod items, including classes made from them.");
	AddClassRows();
	NextY += 2;
	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab.");
	Built();
}

// Which word of each list: the settings as they are kept (see
// BM_MatteSettings), held to the list's length.
function int GetPick(int Id)
{
	switch (Id)
	{
		case 1: return Min(class'BM_MatteSettings'.default.RecorderMode, 2);
		case 2: return Min(class'BM_MatteSettings'.default.PlayerMode, 2);
		case 3: return Min(class'BM_MatteSettings'.default.BodyMode, 2);
		case 4: return Min(class'BM_MatteSettings'.default.GunMode, 3);
		case 5: return class'BM_MatteSettings'.static.Sprites();
		case 6: return Min(class'BM_MatteSettings'.default.ProjMode, 2);
	}
	return 0;
}

function PutPick(int Id, int V)
{
	switch (Id)
	{
		case 1: class'BM_MatteSettings'.default.RecorderMode = V; break;
		case 2: class'BM_MatteSettings'.default.PlayerMode = V; break;
		case 3: class'BM_MatteSettings'.default.BodyMode = V; break;
		case 4: class'BM_MatteSettings'.default.GunMode = V; break;
		case 5: class'BM_MatteSettings'.default.SpriteMode = V; break;
		case 6: class'BM_MatteSettings'.default.ProjMode = V; break;
	}
}

function Save()
{
	class'BM_MatteSettings'.static.StaticSaveConfig();
}

function SyncMore()
{
	local BM_Core C;
	local int i;

	SyncCheck(CbEnable, class'BM_MatteSettings'.default.bEnabled);
	for (i = 0; i < 4; i++)
	{
		ClassBox[i].SetOff(false, Ink);
		if (!ClassBox[i].Typing() && ClassBox[i].GetValue() != class'BM_MatteSettings'.default.ClassName[i])
			ClassBox[i].PutText(class'BM_MatteSettings'.default.ClassName[i]);
		ClassPick[i].SetTextColor(Ink);
		if (!ClassPick[i].bListVisible && ClassPick[i].GetSelectedIndex() != Min(class'BM_MatteSettings'.default.ClassMode[i], 3))
			ClassPick[i].SetSelectedIndex(Min(class'BM_MatteSettings'.default.ClassMode[i], 3));
	}
	if (SaidFrames > 0)
		SaidFrames--;
	if (Note != None)
	{
		C = class'BM_Keeper'.static.CoreOf(Root);
		if (SaidFrames > 0)
			Note.SetText(Said);
		else if (C != None && C.Matte != None && !C.Matte.bDeleteMe)
			Note.SetText(C.Matte.Status());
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
		class'BM_MatteSettings'.static.Reset();
		// and the effect off
		class'BM_MatteSettings'.default.bEnabled = false;
		Save();
		return;
	}
	if (E == DE_Change && C == CbEnable)
	{
		class'BM_MatteSettings'.default.bEnabled = CbEnable.bChecked;
		if (CbEnable.bChecked)
			class'BM_Effects'.static.OnlyThis(1);
		Save();
		return;
	}
	for (i = 0; i < 4; i++)
	{
		if (E == DE_Change && C == ClassBox[i])
		{
			class'BM_MatteSettings'.default.ClassName[i] = class'BM_XRayPanel'.static.Trimmed(ClassBox[i].GetValue());
			Save();
			ClassBox[i].PutText(class'BM_MatteSettings'.default.ClassName[i]);
			return;
		}
		if (E == DE_Change && C == ClassPick[i])
		{
			if (ClassPick[i].GetSelectedIndex() >= 0 && ClassPick[i].GetSelectedIndex() != class'BM_MatteSettings'.default.ClassMode[i])
			{
				class'BM_MatteSettings'.default.ClassMode[i] = ClassPick[i].GetSelectedIndex();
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
// watches), and how it is drawn.
function AddClassRows()
{
	local int i, k;
	local string W;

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
		ClassPick[i].SetHelpText("Off = this row is disabled. Hide = not drawn. Keep = white. Cut = black but still hides what's behind.");
		W = "Off|Hide|Keep|Cut";
		while (W != "")
		{
			k = InStr(W, "|");
			if (k < 0)
			{
				ClassPick[i].AddItem(W);
				W = "";
			}
			else
			{
				ClassPick[i].AddItem(Left(W, k));
				W = Mid(W, k + 1);
			}
		}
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
	class'BM_MatteSettings'.default.ClassName[i] = string(A.Class);
	if (class'BM_MatteSettings'.default.ClassMode[i] == 0)
		class'BM_MatteSettings'.default.ClassMode[i] = 2;   // Keep
	ClassBox[i].PutText(string(A.Class));
	Save();
	Said = "Class row" @ (i + 1) $ ":" @ A.Class;
	SaidFrames = 240;
}

function int PickDefault(int Id)
{
	switch (Id)
	{
		case 4: return 1;
		case 5: return 0;
	}
	return 1;
}

defaultproperties
{
}
