//=============================================================================
// BM_RepeaterPanel - the Echo Repeater tab: echoes of the recorder on or off, its
// toggle key, how many echoes, how far apart, how they are drawn and whether
// they hold his gun (see BM_RepeaterSettings for the settings and
// BM_Repeater for what they do).
//=============================================================================
class BM_RepeaterPanel extends BM_Kit;

var UWindowCheckbox CbEnable, CbGhost, CbGun, CbUnlit, CbBlack, CbIsolate;
var UWindowSmallButton BDefaults, BCapture;
var BM_Edit NameBox;
var UWindowLabelControl NameLabel;

function Created()
{
	Super.Created();

	CbEnable = AddCheck("Enable",
		"Shows echoes of the demo's recorder. Demos only.");
	AddNote();
	AddKeyRow(0, "Keybind that switches the Echo Repeater on and off while a demo plays.");
	NextY += 2;

	AddHead("Whose echoes");
	AddPick(1, "Echoes of", "The recorder|A player by name",
		"The recorder = player who recorded the demo. A player by name = type the name or Capture the one you are spectating.");
	NameLabel = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 60, 14));
	NameLabel.SetFont(F_Normal);
	NameLabel.SetText("Name");
	NameLabel.bAcceptsFocus = False;
	NameBox = BM_Edit(CreateControl(class'BM_Edit', 70, NextY, 140, 16));
	NameBox.SetFont(F_Normal);
	NameBox.SetNumber(false);
	NameBox.SetMaxLength(40);
	NameBox.EditBoxWidth = 140;
	NameBox.SetHelpText("Player name as the scoreboard shows it.");
	NameBox.bAcceptsFocus = False;
	BCapture = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 216, NextY, 60, 16));
	BCapture.SetText("Capture");
	BCapture.SetFont(F_Normal);
	BCapture.SetHelpText("Fills in the name of the player you are spectating.");
	BCapture.bAcceptsFocus = False;
	NextY += 22;
	CbBlack = AddCheck("Black world",
		"Draws the world black and the players as normal. With Alpha Matte on, its settings are used instead.");
	CbIsolate = AddCheck("Hide everyone else",
		"With Black world: draws only the echoed player and his echoes, not other players, bodies or sprites.");
	NextY += 4;

	AddHead("Echoes");
	AddRow(1, "Echoes", 1.0, 256.0, 1.0, 256.0,
		"Number of echoes (1-256).");
	RowSlider[0].Quantum = 1.0;
	RowWhole[0] = 1;
	AddRow(2, "Time between", 0.001, 1.0, 0.001, 2.0,
		"Seconds of demo time between echoes. The first is this far behind the player.");
	RowSlider[1].Quantum = 0.001;
	RowWhole[1] = 4;
	NextY += 4;

	AddHead("Meshes");
	CbGhost = AddCheck("Translucent",
		"Draws the echoes translucent. Off = drawn the way the player is.");
	CbUnlit = AddCheck("Unlit",
		"Draws the echoes at full brightness, not lit by the map.");
	AddRow(4, "Brightness", 0.0, 1.0, 0.0, 4.0,
		"Brightness of all the echoes. 1 = same as the player. Fade applies on top of it.");
	RowSlider[2].Quantum = 0.01;
	AddRow(3, "Fade", 0.0, 1.0, 0.0, 1.0,
		"How much brightness each echo passes on to the next. 1 = all alike.");
	RowSlider[3].Quantum = 0.01;
	AddRow(5, "Even out", 0.0, 1.0, 0.0, 2.0,
		"Turns down overlapping echoes so they don't add up. 0 = off.");
	RowSlider[4].Quantum = 0.01;
	AddRow(6, "Fatness", 0.0, 255.0, 0.0, 255.0,
		"How fat the echoes are. 128 = same as the player, less = thinner, more = fatter.");
	RowSlider[5].Quantum = 1.0;
	RowWhole[5] = 1;
	CbGun = AddCheck("Gun in hand",
		"Each echo holds the gun of the player.");
	NextY += 2;
	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab. Enable and the keybind stay.");
	Built();
}

function float Get(int Id)
{
	return class'BM_RepeaterSettings'.static.Num(Id);
}

function Put(int Id, float V)
{
	class'BM_RepeaterSettings'.static.SetNum(Id, V);
}

function int GetPick(int Id)
{
	return Min(class'BM_RepeaterSettings'.default.Target, 1);
}

function PutPick(int Id, int V)
{
	class'BM_RepeaterSettings'.default.Target = Clamp(V, 0, 1);
}

function Save()
{
	class'BM_RepeaterSettings'.static.StaticSaveConfig();
}

function SyncMore()
{
	local BM_Core C;

	SyncCheck(CbEnable, class'BM_RepeaterSettings'.default.bEnabled);
	SyncCheck(CbGhost, class'BM_RepeaterSettings'.default.bGhost);
	SyncCheck(CbUnlit, class'BM_RepeaterSettings'.default.bUnlit);
	SyncCheck(CbGun, class'BM_RepeaterSettings'.default.bGun);
	SyncCheck(CbBlack, class'BM_RepeaterSettings'.default.bWorldBlack);
	SyncCheck(CbIsolate, class'BM_RepeaterSettings'.default.bIsolate);
	if (!NameBox.Typing() && NameBox.GetValue() != class'BM_RepeaterSettings'.default.TargetName)
		NameBox.PutText(class'BM_RepeaterSettings'.default.TargetName);
	if (class'BM_RepeaterSettings'.default.Target == 1)
		NameLabel.SetTextColor(Ink);
	else
		NameLabel.SetTextColor(Grey);
	LockBox(NameBox, class'BM_RepeaterSettings'.default.Target != 1);
	LockCheck(CbIsolate, !class'BM_RepeaterSettings'.default.bWorldBlack);
	if (Note != None)
	{
		C = class'BM_Keeper'.static.CoreOf(Root);
		if (C != None && C.Repeater != None && !C.Repeater.bDeleteMe)
			Note.SetText(C.Repeater.Status());
		else
			Note.SetText("");
		Note.SetTextColor(Ink);
	}
	// only with a demo: without one, all of it locked
	bAllOff = NoDemo();
	if (bAllOff && Note != None)
		Note.SetText("Effects work only with demos. No demo is currently playing.");
}

function Act(UWindowDialogControl C, byte E)
{
	if (E == DE_Click && C == BDefaults)
	{
		class'BM_RepeaterSettings'.static.Reset();
		// and the effect off
		class'BM_RepeaterSettings'.default.bEnabled = false;
		Save();
		return;
	}
	if (E == DE_Click && C == BCapture)
	{
		CaptureName();
		return;
	}
	if (E == DE_Change && C == NameBox)
	{
		class'BM_RepeaterSettings'.default.TargetName = class'BM_XRayPanel'.static.Trimmed(NameBox.GetValue());
		class'BM_RepeaterSettings'.default.Target = 1;
		Save();
		return;
	}
	if (E != DE_Change)
		return;
	if (C == CbBlack)
		class'BM_RepeaterSettings'.default.bWorldBlack = CbBlack.bChecked;
	else if (C == CbIsolate)
		class'BM_RepeaterSettings'.default.bIsolate = CbIsolate.bChecked;
	else if (C == CbEnable)
	{
		class'BM_RepeaterSettings'.default.bEnabled = CbEnable.bChecked;
		if (CbEnable.bChecked)
			class'BM_Effects'.static.OnlyThis(4);
	}
	else if (C == CbGhost)
		class'BM_RepeaterSettings'.default.bGhost = CbGhost.bChecked;
	else if (C == CbUnlit)
		class'BM_RepeaterSettings'.default.bUnlit = CbUnlit.bChecked;
	else if (C == CbGun)
		class'BM_RepeaterSettings'.default.bGun = CbGun.bChecked;
	else
		return;
	Save();
}

// The name of the player the camera watches (as X-ray's Capture finds it).
function CaptureName()
{
	local BM_Core Core;
	local Actor A;
	local Pawn P;

	Core = class'BM_Keeper'.static.CoreOf(Root);
	if (Core == None || Core.Spec == None)
	{
		Note.SetText("Capture works while a demo plays.");
		return;
	}
	A = Watched(Core.Spec);
	P = Pawn(A);
	if (P == None || P.PlayerReplicationInfo == None)
	{
		Note.SetText("No player to capture: watch one, or put him in the middle of the screen.");
		return;
	}
	class'BM_RepeaterSettings'.default.TargetName = P.PlayerReplicationInfo.PlayerName;
	class'BM_RepeaterSettings'.default.Target = 1;
	NameBox.PutText(P.PlayerReplicationInfo.PlayerName);
	Save();
}

// What the camera watches: the player it looks through or follows, or the
// player nearest the middle of the screen.
function Actor Watched(PlayerPawn S)
{
	local Pawn P, Best;
	local float D, BestD;
	local vector Dir;

	if (Pawn(S.ViewTarget) != None && S.ViewTarget != S && !S.ViewTarget.bDeleteMe)
		return S.ViewTarget;
	Dir = vector(S.ViewRotation);
	BestD = 0.97;
	foreach S.AllActors(class'Pawn', P)
	{
		if (P == S || P.bDeleteMe || P.bHidden || P.IsA('Spectator') || VSize(P.Location - S.Location) < 1)
			continue;
		D = Normal(P.Location - S.Location) dot Dir;
		if (D > BestD)
		{
			BestD = D;
			Best = P;
		}
	}
	return Best;
}

function float RowDefault(int Id)
{
	switch (Id)
	{
		case 1: return 4;
		case 2: return 0.15;
		case 3: return 0.75;
		case 4: return 1;
		case 5: return 1;
		case 6: return 128;
	}
	return NoDefault;
}

function int PickDefault(int Id)
{
	return 0;
}

defaultproperties
{
}
