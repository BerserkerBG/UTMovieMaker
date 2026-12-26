//=============================================================================
// BM_LookPanel - the Video Settings tab: MMOpenGL's antialiasing, gamma and
// lighting of pawns, and its colour grade.
//
// Picture: the renderer's AntiAliasingMode (with NumAASamples for MSAA),
// its supersampling (SSAAFactor, with any of them) and GammaMode. Pawns:
// PawnBrightness. Screen: ScreenFlashes, Coronas. With another renderer in
// use the tab is locked, and says so in a box at its top, with Change Video
// Renderer (see BM_Kit.LockFor).
//
// The grade is the renderer's (its MM_Grade.cpp): exposure, white balance,
// contrast, saturation and vibrance worked in light terms (with HDR,
// GradeHDR, on light kept above white) - on the finished picture, so on the screen and in every saved
// frame alike, in play and in demos. Its settings are the renderer's, in
// UnrealTournament.ini ([MMOpenGL.MMOpenGLRenderDevice],
// Grade...), read and written here through the game's "get" and "set"; the
// picture follows as a slider moves. Every setting at its default leaves the
// picture as it was. With any other renderer the tab is locked, and says
// why at its foot.
//=============================================================================
class BM_LookPanel extends BM_Kit
	config(UTMovieMaker);

var UWindowSmallButton BDefaults;
// The renderer's settings outside the grade, read now and then: AntiAliasingMode
// as the list has it (0 off, 1 MSAA, 2 CMAA2), its MSAA samples (2-16), the
// supersampling (SSAAFactor, 1 off or 2-4), GammaMode (0 OpenGL,
// 1 Balanced, 2 Competitive), MeshDetail, PawnBrightness, ScreenFlashes.
var int AAMode, AASamples, SSAAFactor, GammaPick, MeshDetail, QueuePick;
var float PawnBright;
var bool bFlashes, bCoronas, bDetail, bMips, bVolumetric, bNoStack, bAtlas, bDxgi;
var UWindowCheckbox CbFlash, CbCorona, CbDetail, CbMips, CbVolumetric, CbNoStack, CbAtlas, CbDxgi;
var float Cache[32];             // the renderer's values by their number (PropOf), read now and then (see SyncMore)
// The colour filter: three number boxes (20-22).
var UWindowLabelControl TripleLabel, TripleRGB[3];
var BM_Edit TripleBox[3];
var bool bOurs;                 // the renderer is ours (MMOpenGL)
var int ReadWait;               // frames until they are read again
var string Dev;                 // the renderer's class (MM_Core.Dev)

function Created()
{
	Super.Created();

	Dev = class'MM_Core'.static.Dev(GetPlayerOwner());
	if (Dev == "")
		Dev = "MMOpenGL.MMOpenGLRenderDevice";
	AddHead("Picture");
	AddPick(3, "Antialiasing", "Off|MSAA|CMAA2",
		"Smooths jagged edges. MSAA = sharper, CMAA2 = faster but softer.");
	AddPick(4, "MSAA samples", "2|4|8|16",
		"With MSAA: the number of samples per pixel. Higher = smoother edges, at the cost of performance.");
	PickW[NumPicks - 1] = 60;
	AddPick(5, "Supersampling", "Off|2x (4 samples)|3x (9 samples)|4x (16 samples)",
		"Renders at a higher resolution and scales down. Smoother edges and textures, at the cost of performance.");
	AddPick(6, "Gamma mode", "OpenGL|Balanced|Competitive",
		"Controls how the Brightness slider lights the picture. OpenGL = more contrast, Competitive = brighter shadows, Balanced = in between.");
	AddRow(26, "Gamma offset", -1.0, 2.0, -1.0, 2.0,
		"Adjusts the brightness set by Gamma mode. Higher = lighter midtones, lower = darker. 0 = no change.");
	AddPick(9, "High mesh detail", "Off|Pawn meshes only|All meshes",
		"Stops distant meshes from losing detail.");
	AddRow(70, "Brighter Pawns", 1.0, 3.0, 1.0, 3.0,
		"Makes players, bots and monsters brighter.");
	CbAtlas = AddCheck("Lightmap atlas",
		"Packs the level's lightmaps (its baked lighting) into a few large textures, which can improve performance.");
	AddPick(8, "Max frames queued", "0 (Driver decides)|1 (Default)|2",
		"How many frames the graphics card may have waiting. 1 prevents stutter when playing with an uncapped frame rate.");
	// MMOpenGL reads it on Windows only; shown everywhere so the settings
	// stay the same on both systems.
	CbDxgi = AddCheck("DXGI presentation (Win)",
		"Sends the game's frames to the screen through DirectX instead of OpenGL.");
	CbDetail = AddCheck("Detail textures",
		"Adds fine texture detail to surfaces seen up close.");
	CbMips = AddCheck("Generate mipmaps",
		"Stops textures made without mipmaps from shimmering in the distance.");
	CbVolumetric = AddCheck("Volumetric lighting",
		"Shows light beams and haze in the air, in levels that have them.");
	CbNoStack = AddCheck("Sprites don't stack",
		"Stops overlapping smoke and explosions from adding up to white.");
	CbFlash = AddCheck("Screen flashes",
		"Colour flashes over the screen from hits, pickups and firing, and underwater tint.");
	CbCorona = AddCheck("Coronas",
		"Shows the coronas (light glow) that mappers place around lights.");

	AddHead("Light");
	AddRow(1, "Exposure (stops)", -4.0, 4.0, -4.0, 4.0,
		"Brightens or darkens the picture.");
	AddRow(2, "Contrast", 0.25, 4.0, 0.25, 4.0,
		"Adjusts the difference between dark and bright areas.");
	NextY += 4;
	AddHead("Colour");
	AddRow(3, "Saturation", 0.0, 3.0, 0.0, 3.0,
		"Colour intensity.");
	AddRow(4, "Vibrance", -1.0, 1.0, -1.0, 1.0,
		"Boosts dull colours more than strong ones.");
	AddRow(5, "Temperature (blue-orange)", -1.0, 1.0, -1.0, 1.0,
		"Makes the picture cooler (blue) or warmer (orange).");
	AddRow(6, "Tint (green-magenta)", -1.0, 1.0, -1.0, 1.0,
		"Shifts the picture's colour towards green or magenta.");
	AddTriple("Colour filter",
		"Tints the picture with a colour filter.");

	NextY += 6;
	BDefaults = AddButton("Reset to Defaults", "Reset to default settings on the current tab.");
	NextY += 16;
	Built();
}

// A row of three number boxes (R, G, B), for the settings 20 to 22.
function AddTriple(string T, string Help)
{
	local int k;
	local string L[3];

	L[0] = "R";
	L[1] = "G";
	L[2] = "B";
	TripleLabel = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 120, 14));
	TripleLabel.SetFont(F_Normal);
	TripleLabel.SetText(T);
	TripleLabel.SetHelpText(Help);
	TripleLabel.bAcceptsFocus = False;
	for (k = 0; k < 3; k++)
	{
		TripleRGB[k] = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 130 + k * 60, NextY + 2, 12, 14));
		TripleRGB[k].SetFont(F_Normal);
		TripleRGB[k].SetText(L[k]);
		TripleRGB[k].bAcceptsFocus = False;
		TripleBox[k] = BM_Edit(CreateControl(class'BM_Edit', 142 + k * 60, NextY, 46, 16));
		TripleBox[k].SetFont(F_Normal);
		TripleBox[k].SetNumber(true);
		TripleBox[k].SetMaxLength(3);
		TripleBox[k].EditBoxWidth = 46;
		TripleBox[k].SetHelpText(Help);
		TripleBox[k].bAcceptsFocus = False;
	}
	NextY += 20;
}

static function string PropOf(int Id)
{
	switch (Id)
	{
		case 20: return "GradeFilterR";
		case 21: return "GradeFilterG";
		case 22: return "GradeFilterB";
		case 26: return "GammaOffset";
		case 1: return "GradeExposure";
		case 2: return "GradeContrast";
		case 3: return "GradeSaturation";
		case 4: return "GradeVibrance";
		case 5: return "GradeTemperature";
		case 6: return "GradeTint";
	}
	return "";
}

static function float DefaultOf(int Id)
{
	switch (Id)
	{
		case 2: case 3: return 1.0;
		case 26: return 0.25;
		case 20: case 21: case 22: return 255.0;
	}
	return 0.0;
}

static function bool IsId(int Id)
{
	return (Id >= 1 && Id <= 6) || (Id >= 20 && Id <= 22) || Id == 26;
}

function float Get(int Id)
{
	if (Id == 70)
		return PawnBright;
	if (!IsId(Id))
		return 0.0;
	return Cache[Id];
}

function Put(int Id, float V)
{
	if (Id == 70)
	{
		PawnBright = FClamp(V, 1.0, 3.0);
		SetDev("PawnBrightness", string(PawnBright));
		return;
	}
	if (!IsId(Id) || !bOurs || GetPlayerOwner() == None)
		return;
	Cache[Id] = V;
	SetDev(PropOf(Id), string(V));
}

function SetDev(string Prop, string V)
{
	if (bOurs && GetPlayerOwner() != None)
		GetPlayerOwner().ConsoleCommand("set" @ Dev @ Prop @ V);
}

// The level's lightmaps are made again at once, packed or not (FLUSH): no
// reload needed.
function SetAtlas(bool bOn)
{
	bAtlas = bOn;
	SetDev("UseLightmapAtlas", string(bAtlas));
	if (bOurs && GetPlayerOwner() != None)
		GetPlayerOwner().ConsoleCommand("FLUSH");
}

function string GetDev(string Prop)
{
	if (GetPlayerOwner() == None)
		return "";
	return GetPlayerOwner().ConsoleCommand("get" @ Dev @ Prop);
}

// The renderer's settings outside the grade.
function ReadPicture()
{
	local string M;

	M = GetDev("AntiAliasingMode");
	if (M ~= "MSAA")
		AAMode = 1;
	else if (M ~= "CMAA2" || M ~= "CMAA_Intel")
		AAMode = 2;
	else
		AAMode = 0;
	AASamples = Clamp(int(GetDev("NumAASamples")), 2, 16);
	SSAAFactor = Clamp(int(GetDev("SSAAFactor")), 1, 4);
	M = GetDev("GammaMode");
	if (M ~= "OpenGL")
		GammaPick = 0;
	else if (M ~= "Balanced")
		GammaPick = 1;
	else
		GammaPick = 2;
	MeshDetail = Clamp(int(GetDev("MeshDetail")), 0, 2);
	QueuePick = Clamp(int(GetDev("MaxFramesQueued")), 0, 2);
	if (!RowSliderBusy(70))
		PawnBright = FClamp(float(GetDev("PawnBrightness")), 1.0, 3.0);
	bFlashes = GetDev("ScreenFlashes") ~= "True";
	bCoronas = GetDev("Coronas") ~= "True";
	bDetail = GetDev("DetailTextures") ~= "True";
	bMips = GetDev("GenerateMipmaps") ~= "True";
	bAtlas = GetDev("UseLightmapAtlas") ~= "True";
	bVolumetric = GetDev("VolumetricLighting") ~= "True";
	bNoStack = GetDev("SpriteNoStack") ~= "True";
	bDxgi = GetDev("DXGIPresent") ~= "True";
}

// Samples as the list has them: 2, 4, 8, 16.
static function int SamplesPick(int N)
{
	if (N >= 16)
		return 3;
	if (N >= 8)
		return 2;
	if (N >= 4)
		return 1;
	return 0;
}

function int GetPick(int Id)
{
	if (Id == 3)
		return AAMode;
	if (Id == 4)
		return SamplesPick(AASamples);
	if (Id == 5)
		return SSAAFactor - 1;
	if (Id == 6)
		return GammaPick;
	if (Id == 9)
		return MeshDetail;
	if (Id == 8)
		return QueuePick;
	return 0;
}

function PutPick(int Id, int V)
{
	if (Id == 3)
	{
		AAMode = Clamp(V, 0, 2);
		switch (AAMode)
		{
			case 0: SetDev("AntiAliasingMode", "Disabled"); break;
			case 1: SetDev("AntiAliasingMode", "MSAA"); break;
			case 2: SetDev("AntiAliasingMode", "CMAA2"); break;
		}
	}
	else if (Id == 4)
	{
		AASamples = 2 << Clamp(V, 0, 3);
		SetDev("NumAASamples", string(AASamples));
	}
	else if (Id == 5)
	{
		SSAAFactor = Clamp(V, 0, 3) + 1;
		SetDev("SSAAFactor", string(SSAAFactor));
	}
	else if (Id == 9)
	{
		MeshDetail = Clamp(V, 0, 2);
		SetDev("MeshDetail", string(MeshDetail));
	}
	else if (Id == 8)
	{
		QueuePick = Clamp(V, 0, 2);
		SetDev("MaxFramesQueued", string(QueuePick));
	}
	else if (Id == 6)
	{
		GammaPick = Clamp(V, 0, 2);
		switch (GammaPick)
		{
			case 0: SetDev("GammaMode", "OpenGL"); break;
			case 1: SetDev("GammaMode", "Balanced"); break;
			case 2: SetDev("GammaMode", "Competitive"); break;
		}
	}
}

// The renderer's ini is written by "set" itself for a config setting; this
// makes sure of it.
function Save()
{
	if (bOurs && GetPlayerOwner() != None)
		GetPlayerOwner().ConsoleCommand("saveconfig" @ Dev);
}

function SyncMore()
{
	local int i;

	if (ReadWait <= 0)
	{
		ReadWait = 30;
		bOurs = class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "";
		if (bOurs)
		{
			for (i = 1; i < ArrayCount(Cache); i++)
				if (IsId(i) && !RowSliderBusy(i))
					Cache[i] = float(GetPlayerOwner().ConsoleCommand("get" @ Dev @ PropOf(i)));
			ReadPicture();
		}
	}
	else
		ReadWait--;
	SyncCheck(CbFlash, bFlashes);
	SyncCheck(CbCorona, bCoronas);
	SyncCheck(CbDetail, bDetail);
	SyncCheck(CbMips, bMips);
	SyncCheck(CbAtlas, bAtlas);
	SyncCheck(CbVolumetric, bVolumetric);
	SyncCheck(CbNoStack, bNoStack);
	SyncCheck(CbDxgi, bDxgi);
	LockPick(4, AAMode != 1);
	for (i = 0; i < 3; i++)
		if (!TripleBox[i].Typing() && TripleBox[i].GetValue() != string(int(Get(20 + i) + 0.5)))
			TripleBox[i].PutText(string(int(Get(20 + i) + 0.5)));
	// without MMOpenGL: all of it locked, and why
	bAllOff = !bOurs;
	if (bAllOff)
		LockFor("Video Settings", false, true);
	TripleLabel.SetTextColor(Pen(bOurs));
	for (i = 0; i < 3; i++)
	{
		LockBox(TripleBox[i], !bOurs);
		TripleRGB[i].SetTextColor(Pen(bOurs));
	}
}

// Ink when on, grey when off.
function color Pen(bool bOn)
{
	if (bOn)
		return Ink;
	return Grey;
}

// Whether a row's slider is being dragged (its value is the user's then).
function bool RowSliderBusy(int Id)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			return RowSlider[i].bSliding;
	return false;
}

function BeforePaint(Canvas C, float X, float Y)
{
	local int k;

	Super.BeforePaint(C, X, Y);
	if (!bBuilt)
		return;
	// the colour filter in the column of the rows' boxes
	TripleLabel.WinWidth = LabelX - 8;
	for (k = 0; k < 3; k++)
	{
		TripleRGB[k].WinLeft = LabelX + k * 60;
		TripleBox[k].WinLeft = LabelX + 12 + k * 60;
	}
}

function Act(UWindowDialogControl C, byte E)
{
	local int i;

	if (E == DE_Click && C == BDefaults)
	{
		for (i = 1; i < ArrayCount(Cache); i++)
			if (IsId(i))
				Put(i, DefaultOf(i));
		PutPick(3, 0);
		PutPick(4, 1);
		PutPick(5, 0);
		PutPick(6, 1);
		PutPick(9, 0);
		PutPick(8, 1);
		Put(70, 1.0);
		bMips = false;
		SetDev("GenerateMipmaps", "False");
		bNoStack = false;
		SetDev("SpriteNoStack", "False");
		bDxgi = true;
		SetDev("DXGIPresent", "True");
		bFlashes = false;
		SetDev("ScreenFlashes", "False");
		bCoronas = true;
		SetDev("Coronas", "True");
		bDetail = true;
		SetDev("DetailTextures", "True");
		if (!bAtlas)
			SetAtlas(true);
		bVolumetric = true;
		SetDev("VolumetricLighting", "True");
		Save();
		ReadWait = 0;
		return;
	}
	if (E == DE_Change && C == CbAtlas)
	{
		if (CbAtlas.bChecked != bAtlas)
			SetAtlas(CbAtlas.bChecked);
		Save();
		return;
	}
	if (E == DE_Change && C == CbDxgi)
	{
		bDxgi = CbDxgi.bChecked;
		SetDev("DXGIPresent", string(bDxgi));
		Save();
		return;
	}
	if (E == DE_Change && C == CbMips)
	{
		bMips = CbMips.bChecked;
		SetDev("GenerateMipmaps", string(bMips));
		Save();
		return;
	}
	if (E == DE_Change && C == CbNoStack)
	{
		bNoStack = CbNoStack.bChecked;
		SetDev("SpriteNoStack", string(bNoStack));
		Save();
		return;
	}
	if (E == DE_Change && C == CbFlash)
	{
		bFlashes = CbFlash.bChecked;
		SetDev("ScreenFlashes", string(bFlashes));
		Save();
		return;
	}
	if (E == DE_Change && (C == CbDetail || C == CbVolumetric))
	{
		bDetail = CbDetail.bChecked;
		bVolumetric = CbVolumetric.bChecked;
		SetDev("DetailTextures", string(bDetail));
		SetDev("VolumetricLighting", string(bVolumetric));
		Save();
		return;
	}
	if (E == DE_Change && C == CbCorona)
	{
		bCoronas = CbCorona.bChecked;
		SetDev("Coronas", string(bCoronas));
		Save();
		return;
	}
	if (E == DE_Change)
		for (i = 0; i < 3; i++)
			if (C == TripleBox[i])
			{
				if (IsNumber(TripleBox[i].GetValue()))
				{
					Put(20 + i, FClamp(float(int(TripleBox[i].GetValue())), 0.0, 255.0));
					Save();
				}
				TripleBox[i].PutText(string(int(Get(20 + i) + 0.5)));
				return;
			}
}

function float RowDefault(int Id)
{
	if (Id == 70)
		return 1.0;
	if (IsId(Id))
		return DefaultOf(Id);
	return NoDefault;
}

function int PickDefault(int Id)
{
	// (Max frames queued names its default in the list itself)
	if (Id == 8)
		return -1;
	if (Id == 4)
		return 1;
	if (Id == 6)
		return 2;
	return 0;
}

defaultproperties
{
}
