//=============================================================================
// BM_LookPanel - the Video Settings tab: the renderer's (MMOpenGL's or
// MMD3D11's) antialiasing, gamma and lighting of pawns, its colour grade,
// bloom and sky.
//
// Picture: the renderer's AntiAliasingMode (with NumAASamples for MSAA),
// its supersampling (SSAAFactor, with any of them) and GammaMode. Pawns:
// PawnBrightness. Screen: ScreenFlashes, Coronas. MMD3D11 has the same
// settings by the same names, but for supersampling, Max frames queued,
// the lightmap atlas, DXGI, Sprites don't stack and the sky: those are
// locked with it. With another renderer in use the tab is locked, and says
// so in a box at its top, with Change Video Renderer (see BM_Kit.LockFor).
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
//
// Sky: the renderer's sky replacement (its MM_Sky.cpp, SkyOn, SkyImage,
// Sky...): a panorama image drawn where the level shows its sky, with its
// own exposure, contrast, saturation, turn, roll-off and tint, before the
// grade and bloom. The image's path is sent with "set"; MOVIESKY says
// whether it loaded (shown under the path).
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
var bool bFlashes, bCoronas, bPauseMouse, bDetail, bVolumetric, bNoStack, bAtlas, bDxgi;
var UWindowCheckbox CbFlash, CbCorona, CbPauseMouse, CbDetail, CbVolumetric, CbNoStack, CbAtlas, CbDxgi;
var float Cache[100];            // the renderer's values by their number (see Real), read now and then (see SyncMore)
// Bloom layers: three glows stacked, each with its own settings; the rows
// under the layer buttons show the chosen one's (Layer 0-2; LastLayer keeps
// it for the next time the window is made). The chosen layer's button stays
// pressed.
var BM_TabButton BLayer[3];
var UWindowLabelControl LayerState[3];   // ON or OFF, beside each layer's button
var UWindowCheckbox CbLayer;    // the chosen layer on (Bloom1On, Bloom2On, Bloom3On)
var int Layer;
var int LastLayer;              // the layer chosen last (its class default: kept while the game runs)
// Rows of three number boxes: the colour filter (20-22), the bloom's tint
// (23-25) and the sky's tint (66-68) - see TripleId.
const NumTriples = 3;
var UWindowLabelControl TripleLabel[3], TripleRGB[9];
var BM_Edit TripleBox[9];
// The sky's image: its path, a button to read it again, and what the
// renderer says of it.
var UWindowCheckbox CbSky;
var UWindowLabelControl SkyLabel, SkyState;
var BM_Edit SkyBox;
var UWindowSmallButton BSkyReload;
var string SkyPath;             // SkyImage as the renderer has it
var string SkyReply;            // MOVIESKY's answer, after "sky: "
var bool bSkyBad;               // the image did not load
var bool bOurs;                 // the renderer is ours (MMOpenGL or MMD3D11)
var int ReadWait;               // frames until they are read again
var UWindowCheckbox CbBloom;    // the renderer's BloomOn
var UWindowCheckbox CbIn[6];    // Bloom in passes: Main, Alpha Matte, X-Ray, Echoes, Wireframe, Clean Plate (BM_PassSettings.BloomIn)
var int PassHead;               // the "Bloom in passes" heading's number in Head
var int ViewMode;               // 0 the picture, 1 the glow alone, 2 half and half (MOVIEVIEW; the renderer's, not saved: read back in ReadPicture)

var string Dev;                 // the renderer's class (MM_Core.Dev)
var bool bD3D;                  // it is MMD3D11: MMOpenGL's own settings locked
var int SkyHead;

function Created()
{
	local string GLOnly;

	Super.Created();

	Dev = class'MM_Core'.static.Dev(GetPlayerOwner());
	if (Dev == "")
		Dev = "MMOpenGL.MMOpenGLRenderDevice";
	bD3D = class'MM_Core'.static.IsD3D11(GetPlayerOwner());
	if (bD3D)
		GLOnly = " (MMOpenGL only)";
	AddHead("Picture");
	AddPick(3, "Antialiasing", "Off|MSAA|CMAA2",
		"Smooths jagged edges. MSAA = sharper, CMAA2 = faster but softer.");
	AddPick(4, "MSAA samples", "2|4|8|16",
		"With MSAA: the number of samples per pixel. Higher = smoother edges, at the cost of performance.");
	PickW[NumPicks - 1] = 60;
	AddPick(5, "Supersampling" $ GLOnly, "Off|2x (4 samples)|3x (9 samples)|4x (16 samples)",
		"Renders at a higher resolution and scales down. Smoother edges and textures, at the cost of performance.");
	AddPick(6, "Gamma mode", "OpenGL|Balanced|Competitive",
		"Controls how the Brightness slider lights the picture. OpenGL = more contrast, Competitive = brighter shadows, Balanced = in between.");
	AddRow(26, "Gamma offset", -1.0, 2.0, -1.0, 2.0,
		"Adjusts the brightness set by Gamma mode. Higher = lighter midtones, lower = darker. 0 = no change.");
	AddPick(9, "High mesh detail", "Off|Pawn meshes only|All meshes",
		"Stops distant meshes from losing detail.");
	AddRow(70, "Brighter Pawns", 1.0, 3.0, 1.0, 3.0,
		"Makes players, bots and monsters brighter.");
	CbAtlas = AddCheck("Lightmap atlas" $ GLOnly,
		"Packs the level's lightmaps (its baked lighting) into a few large textures, which can improve performance.");
	AddPick(8, "Max frames queued" $ GLOnly, "0 (Driver decides)|1 (Default)|2",
		"How many frames the graphics card may have waiting. 1 prevents stutter when playing with an uncapped frame rate.");
	// MMOpenGL reads it on Windows only; shown everywhere so the settings
	// stay the same on both systems.
	if (bD3D)
		CbDxgi = AddCheck("DXGI presentation" $ GLOnly,
			"Sends the game's frames to the screen through DirectX instead of OpenGL.");
	else
		CbDxgi = AddCheck("DXGI presentation (Win)",
		"Sends the game's frames to the screen through DirectX instead of OpenGL.");
	CbDetail = AddCheck("Detail textures",
		"Adds fine texture detail to surfaces seen up close.");
	CbVolumetric = AddCheck("Volumetric lighting",
		"Shows light beams and haze in the air, in levels that have them.");
	CbNoStack = AddCheck("Sprites don't stack" $ GLOnly,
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
	AddTriple(0, "Colour filter",
		"Tints the picture with a colour filter.");
	NextY += 4;
	AddHead("Bloom");
	CbBloom = AddCheck("Bloom on",
		"Adds glow around bright pixels.");
	AddPick(2, "View", "Picture|Glow alone|Half and half",
		"Preview mode for judging bloom colour grade.");
	AddRow(17, "Highlight roll-off", 0.0, 1.0, 0.0, 1.0,
		"Controls how glow looks where it's brighter than white. 1 = keeps colour, 0 = clips to white.");
	AddLayerButtons();
	CbLayer = AddCheck("Layer on",
		"Enables this bloom layer. Active layers are added together.");
	AddPick(1, "Blending mode", "Screen|Add|Light",
		"Controls how this layer's glow is added to the picture, similar to Photoshop's blending modes.");
	AddPick(7, "Source", "Everything|World|Meshes|Sprites",
		"Control and limit what this layer's glow comes from.");
	AddRow(12, "Intensity", 0.0, 4.0, 0.0, 10.0,
		"Controls how strong this layer's glow is.");
	AddRow(13, "Threshold range", 0.0, 1.0, 0.0, 1.0,
		"Controls how bright an area must be to glow. 1 = only white, lower = more of the picture glows.");
	AddRow(14, "Softness", 0.0, 1.0, 0.0, 1.0,
		"Controls how gradually the glow fades in below the threshold. 0 = hard edge, 1 = very gradual.");
	AddRow(15, "Glow radius", 0.0, 1.0, 0.0, 1.0,
		"Controls how far the glow spreads from bright areas.");
	AddRow(16, "Anamorphic", -1.0, 1.0, -1.0, 1.0,
		"Stretches the glow sideways.");
	AddTriple(1, "Glow colour tint",
		"Controls the glow's colour.");
	PassHead = NumHeads;
	AddHead("Bloom in passes");
	// (Alpha Matte, Wireframe and the depth map never get the grade or bloom:
	// they are masks and data, not pictures)
	CbIn[0] = AddCheck("Main", "Applies bloom to the Main pass. Needs Bloom on.");
	CbIn[2] = AddCheck("X-Ray", "Applies bloom to the X-Ray pass. Needs Bloom on.");
	CbIn[3] = AddCheck("Echoes", "Applies bloom to the Echoes pass. Needs Bloom on.");
	CbIn[5] = AddCheck("Clean Plate", "Applies bloom to the Clean Plate pass. Needs Bloom on.");

	SkyHead = NumHeads;
	AddHead("Sky (Offline and demos)" $ GLOnly);
	CbSky = AddCheck("Replace the sky",
		"Replaces the level's sky with a panorama image (HDRI or any 2:1 picture). Demos and offline games only.");
	AddSkyImage();
	AddRow(61, "Exposure (stops)", -8.0, 8.0, -16.0, 16.0,
		"Brightens or darkens the sky.");
	AddRow(62, "Contrast", 0.25, 4.0, 0.25, 4.0,
		"Adjusts the sky's contrast.");
	AddRow(63, "Saturation", 0.0, 3.0, 0.0, 4.0,
		"Controls the sky's colour intensity.");
	AddRow(64, "Rotation (degrees)", -180.0, 180.0, -360.0, 360.0,
		"Turns the sky around to place its sun or skyline where you want it.");
	AddRow(65, "Highlight roll-off", 0.0, 1.0, 0.0, 1.0,
		"Controls how the sky looks where it's brighter than white, like an HDRI's sun.");
	AddTriple(2, "Sky tint",
		"Tints the sky with a colour.");
	NextY += 4;
	AddHead("Mouse");
	CbPauseMouse = AddCheck("Keep mouse when paused (Demos only)",
		"Keeps the mouse capture in the Windowed/Borderless during demo pause.");

	NextY += 6;
	BDefaults = AddButton("Reset to Defaults", "Reset to default settings on the current tab.");
	NextY += 16;
	Built();
}

// The sky image's line: its name, the path box and a button to read the
// file again; under them, what the renderer says of it.
function AddSkyImage()
{
	SkyLabel = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 60, 14));
	SkyLabel.SetFont(F_Normal);
	SkyLabel.SetText("Image");
	SkyLabel.bAcceptsFocus = False;
	SkyBox = BM_Edit(CreateControl(class'BM_Edit', 90, NextY, 200, 16));
	SkyBox.SetFont(F_Normal);
	SkyBox.SetNumber(false);
	SkyBox.SetMaxLength(240);
	SkyBox.EditBoxWidth = 200;
	SkyBox.SetHelpText("Path to the sky image: a full path, or from the System folder. Supports EXR, HDR, PNG, JPG and more.");
	SkyBox.bAcceptsFocus = False;   // until its box is clicked (see BM_EditBox)
	SkyLabel.SetHelpText(SkyBox.HelpText);
	BSkyReload = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 300, NextY, 56, 16));
	BSkyReload.SetFont(F_Normal);
	BSkyReload.SetText("Reload");
	BSkyReload.SetHelpText("Reloads the sky image after you've changed and saved it.");
	BSkyReload.bAcceptsFocus = False;
	NextY += 20;
	SkyState = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 90, NextY, 200, 14));
	SkyState.SetFont(F_Normal);
	SkyState.bAcceptsFocus = False;
	NextY += 18;
}

// The three layer buttons, side by side.
function AddLayerButtons()
{
	local int k;

	for (k = 0; k < 3; k++)
	{
		BLayer[k] = BM_TabButton(CreateControl(class'BM_TabButton', 8 + k * 100, NextY, 96, 16));
		BLayer[k].SetFont(F_Normal);
		BLayer[k].SetText("Layer" @ (k + 1));
		BLayer[k].SetHelpText("Selects the bloom layer that the settings below control. Layers are added together.");
		BLayer[k].bAcceptsFocus = False;
		LayerState[k] = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8 + k * 100 + 80, NextY + 2, 26, 14));
		LayerState[k].SetFont(F_Normal);
		LayerState[k].SetHelpText(BLayer[k].HelpText);
		LayerState[k].bAcceptsFocus = False;
	}
	Layer = Clamp(default.LastLayer, 0, 2);
	NextY += 22;
}

// Layer L's on setting: 18 (Bloom1On), 48, 58.
static function int OnId(int L)
{
	if (L == 0)
		return 18;
	return 38 + L * 10;
}

// A setting's number for the chosen layer: layer 1 is the rows' own
// numbers (12-16, the tint 23-25, on 18; blend 11, source 19); layers 2
// and 3 have theirs at 40 and 50 up (intensity, threshold, softness, radius,
// anamorphic, tint R, G, B, on) and 80 and 90 up (blend, source).
function int Real(int Id)
{
	local int k;

	if (Layer == 0)
		return Id;
	k = -1;
	if (Id >= 12 && Id <= 16)
		k = Id - 12;
	else if (Id >= 23 && Id <= 25)
		k = Id - 23 + 5;
	else if (Id == 18)
		k = 8;
	else if (Id == 11)
		return 70 + Layer * 10;
	else if (Id == 19)
		return 71 + Layer * 10;
	if (k < 0)
		return Id;
	return 30 + Layer * 10 + k;
}

// A triple's box I's setting: 20-25 (the filter, the glow's tint), 66-68
// (the sky's tint).
static function int TripleId(int I)
{
	if (I < 6)
		return 20 + I;
	return 60 + I;
}

// A row of three number boxes (R, G, B), for the settings TripleId(3t) to TripleId(3t + 2).
function AddTriple(int Tr, string T, string Help)
{
	local int k;
	local string L[3];

	L[0] = "R";
	L[1] = "G";
	L[2] = "B";
	TripleLabel[Tr] = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 120, 14));
	TripleLabel[Tr].SetFont(F_Normal);
	TripleLabel[Tr].SetText(T);
	TripleLabel[Tr].SetHelpText(Help);
	TripleLabel[Tr].bAcceptsFocus = False;
	for (k = 0; k < 3; k++)
	{
		TripleRGB[Tr * 3 + k] = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 130 + k * 60, NextY + 2, 12, 14));
		TripleRGB[Tr * 3 + k].SetFont(F_Normal);
		TripleRGB[Tr * 3 + k].SetText(L[k]);
		TripleRGB[Tr * 3 + k].bAcceptsFocus = False;
		TripleBox[Tr * 3 + k] = BM_Edit(CreateControl(class'BM_Edit', 142 + k * 60, NextY, 46, 16));
		TripleBox[Tr * 3 + k].SetFont(F_Normal);
		TripleBox[Tr * 3 + k].SetNumber(true);
		TripleBox[Tr * 3 + k].SetMaxLength(3);
		TripleBox[Tr * 3 + k].EditBoxWidth = 46;
		TripleBox[Tr * 3 + k].SetHelpText(Help);
		TripleBox[Tr * 3 + k].bAcceptsFocus = False;
	}
	NextY += 20;
}

static function string PropOf(int Id)
{
	local string N[9];
	local int L;

	if (Id >= 40 && Id < 60 && Id % 10 <= 8)
	{
		N[0] = "Intensity"; N[1] = "Threshold"; N[2] = "Softness"; N[3] = "Radius"; N[4] = "Anamorphic";
		N[5] = "TintR"; N[6] = "TintG"; N[7] = "TintB"; N[8] = "On";
		L = Id / 10 - 2;   // 40s: layer 2, 50s: layer 3
		return "Bloom" $ L $ N[Id % 10];
	}
	if (Id >= 80 && Id <= 91 && Id % 10 <= 1)
	{
		N[0] = "Blend"; N[1] = "Source";
		return "Bloom" $ (Id / 10 - 6) $ N[Id % 10];
	}
	switch (Id)
	{
		case 10: return "BloomOn";
		case 18: return "Bloom1On";
		case 19: return "BloomSource";
		case 11: return "BloomBlend";
		case 12: return "BloomIntensity";
		case 13: return "BloomThreshold";
		case 14: return "BloomSoftness";
		case 15: return "BloomRadius";
		case 16: return "BloomAnamorphic";
		case 17: return "BloomRolloff";
		case 20: return "GradeFilterR";
		case 21: return "GradeFilterG";
		case 22: return "GradeFilterB";
		case 23: return "BloomTintR";
		case 24: return "BloomTintG";
		case 25: return "BloomTintB";
		case 26: return "GammaOffset";
		case 1: return "GradeExposure";
		case 2: return "GradeContrast";
		case 3: return "GradeSaturation";
		case 4: return "GradeVibrance";
		case 5: return "GradeTemperature";
		case 6: return "GradeTint";
		case 60: return "SkyOn";
		case 61: return "SkyExposure";
		case 62: return "SkyContrast";
		case 63: return "SkySaturation";
		case 64: return "SkyRotation";
		case 65: return "SkyRolloff";
		case 66: return "SkyTintR";
		case 67: return "SkyTintG";
		case 68: return "SkyTintB";
	}
	return "";
}

static function float DefaultOf(int Id)
{
	switch (Id)
	{
		case 40: return 0.6;
		case 41: return 0.85;
		case 42: return 0.15;
		case 43: return 0.4;
		case 50: return 0.8;
		case 51: return 0.95;
		case 52: return 0.25;
		case 53: return 0.35;
		case 81: return 2.0;   // layer 2 from meshes
		case 91: return 3.0;   // layer 3 from sprites
		case 45: case 46: case 47: case 55: case 56: case 57: return 255.0;
		case 2: case 3: case 12: case 18: return 1.0;
		case 26: return 0.25;
		case 13: return 0.9;
		case 14: return 0.20;
		case 15: return 0.4;
		case 62: case 63: return 1.0;
		case 65: return 0.5;
		case 66: case 67: case 68: return 255.0;
	}
	if (Id >= 20 && Id <= 25)
		return 255.0;
	return 0.0;
}

static function bool IsId(int Id)
{
	return (Id >= 1 && Id <= 6) || (Id >= 10 && Id <= 19) || (Id >= 20 && Id <= 26) || (Id >= 40 && Id <= 48) || (Id >= 50 && Id <= 58) || (Id >= 60 && Id <= 68)
		|| (Id >= 80 && Id <= 81) || (Id >= 90 && Id <= 91);
}

// (the rows' Get and Put: for the chosen layer)
function float Get(int Id)
{
	if (Id == 70)
		return PawnBright;
	Id = Real(Id);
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

	PutReal(Real(Id), V);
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
	// the view is the renderer's for the session, not a setting: asked
	// for, so a window made again shows what the screen does
	if (GetPlayerOwner() != None)
	{
		M = GetPlayerOwner().ConsoleCommand("MOVIEVIEW");
		if (InStr(M, "glow alone") >= 0)
			ViewMode = 1;
		else if (InStr(M, "split") >= 0)
			ViewMode = 2;
		else
			ViewMode = 0;
	}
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
	bAtlas = GetDev("UseLightmapAtlas") ~= "True";
	bVolumetric = GetDev("VolumetricLighting") ~= "True";
	bNoStack = GetDev("SpriteNoStack") ~= "True";
	bDxgi = GetDev("DXGIPresent") ~= "True";
	bPauseMouse = GetDev("DemoPauseMouse") ~= "True";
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

function PutReal(int Id, float V)
{
	if (!IsId(Id) || !bOurs || GetPlayerOwner() == None)
		return;
	Cache[Id] = V;
	if (Id == 10 || Id == 11 || Id == 19 || Id == 48 || Id == 58 || Id == 60 || Id == 80 || Id == 81 || Id == 90 || Id == 91)
		GetPlayerOwner().ConsoleCommand("set" @ Dev @ PropOf(Id) @ int(V));
	else
		GetPlayerOwner().ConsoleCommand("set" @ Dev @ PropOf(Id) @ V);
}

function int GetPick(int Id)
{
	if (Id == 1)
		return Clamp(int(Cache[Real(11)] + 0.5), 0, 2);
	if (Id == 7)
		return Clamp(int(Cache[Real(19)] + 0.5), 0, 3);
	if (Id == 2)
		return ViewMode;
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
	if (Id == 1)
		Put(11, V);
	else if (Id == 7)
		Put(19, V);
	else if (Id == 2)
	{
		ViewMode = V;
		if (GetPlayerOwner() != None)
			GetPlayerOwner().ConsoleCommand("MOVIEVIEW" @ V);
	}
	else if (Id == 3)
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
	class'BM_PassSettings'.static.StaticSaveConfig();
}

function SyncMore()
{
	local int i;
	local bool bGlow, bLayerOn;

	if (ReadWait <= 0)
	{
		ReadWait = 30;
		bOurs = class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "";
		if (bOurs)
		{
			for (i = 1; i < 100; i++)
				if (IsId(i) && !RowSliderBusy(i))
					Cache[i] = float(GetPlayerOwner().ConsoleCommand("get" @ Dev @ PropOf(i)));
			if (!bD3D)
				ReadSky();
			ReadPicture();
		}
	}
	else
		ReadWait--;
	SyncCheck(CbBloom, Cache[10] > 0.5);
	SyncCheck(CbFlash, bFlashes);
	SyncCheck(CbCorona, bCoronas);
	SyncCheck(CbDetail, bDetail);
	SyncCheck(CbAtlas, bAtlas);
	SyncCheck(CbVolumetric, bVolumetric);
	SyncCheck(CbNoStack, bNoStack);
	SyncCheck(CbDxgi, bDxgi);
	SyncCheck(CbPauseMouse, bPauseMouse);
	SyncCheck(CbSky, Cache[60] > 0.5);
	if (!SkyBox.Typing() && SkyBox.GetValue() != SkyPath)
		SkyBox.PutText(SkyPath);
	SkyState.SetText(SkyReply);
	if (bSkyBad)
		SkyState.SetTextColor(Red);
	else
		SkyState.SetTextColor(Ink);
	LockPick(4, AAMode != 1);
	// the chosen layer's on box, and each layer's ON or OFF beside its button
	CbLayer.SetText("Layer" @ (Layer + 1) @ "on");
	SyncCheck(CbLayer, Cache[Real(18)] > 0.5);
	for (i = 0; i < 3; i++)
	{
		BLayer[i].SetStuck(i == Layer);
		if (Cache[OnId(i)] > 0.5)
			LayerState[i].SetText("ON");
		else
			LayerState[i].SetText("OFF");
		LayerState[i].SetTextColor(Pen(bOurs && Cache[10] > 0.5 && Cache[OnId(i)] > 0.5));
	}
	for (i = 0; i < 6; i++)
		SyncCheck(CbIn[i], class'BM_PassSettings'.default.BloomIn[i] != 0);
	for (i = 0; i < NumTriples * 3; i++)
		if (!TripleBox[i].Typing() && TripleBox[i].GetValue() != string(int(Get(TripleId(i)) + 0.5)))
			TripleBox[i].PutText(string(int(Get(TripleId(i)) + 0.5)));
	// bloom off: all its settings locked; a layer that is off: its own rows
	bGlow = Cache[10] > 0.5;
	bLayerOn = bGlow && Cache[Real(18)] > 0.5;
	LockPick(2, !bGlow);
	LockPick(1, !bLayerOn);
	LockPick(7, !bLayerOn);
	LockRow(17, !bGlow);
	LockCheck(CbLayer, !bGlow);
	for (i = 12; i <= 16; i++)
		LockRow(i, !bLayerOn);
	for (i = 0; i < 6; i++)
		LockCheck(CbIn[i], !bGlow);
	if (!bGlow)
		Head[PassHead].SetTextColor(Grey);
	// without MMOpenGL: all of it locked, and why
	bAllOff = !bOurs;
	if (bAllOff)
		LockFor("Video Settings", false, true);
	for (i = 0; i < 3; i++)
		BLayer[i].bDisabled = !bOurs || !bGlow;
	for (i = 0; i < NumTriples * 3; i++)
		LockBox(TripleBox[i], !bOurs || (i / 3 == 1 && !bLayerOn));
	LockBox(SkyBox, !bOurs);
	LockButton(BSkyReload, !bOurs);
	for (i = 0; i < NumTriples; i++)
		TripleLabel[i].SetTextColor(Pen(bOurs && (i != 1 || bLayerOn)));
	for (i = 0; i < NumTriples * 3; i++)
		TripleRGB[i].SetTextColor(Pen(bOurs && (i / 3 != 1 || bLayerOn)));
	SkyLabel.SetTextColor(Pen(bOurs));
	// MMOpenGL's own: not in MMD3D11
	if (bD3D)
	{
		LockPick(5, true);
		LockPick(8, true);
		LockCheck(CbAtlas, true);
		LockCheck(CbDxgi, true);
		LockCheck(CbNoStack, true);
		LockCheck(CbSky, true);
		LockBox(SkyBox, true);
		LockButton(BSkyReload, true);
		for (i = 61; i <= 65; i++)
			LockRow(i, true);
		for (i = 6; i < 9; i++)
		{
			LockBox(TripleBox[i], true);
			TripleRGB[i].SetTextColor(Grey);
		}
		TripleLabel[2].SetTextColor(Grey);
		SkyLabel.SetTextColor(Grey);
		Head[SkyHead].SetTextColor(Grey);
	}
}

// Ink when on, grey when off.
function color Pen(bool bOn)
{
	if (bOn)
		return Ink;
	return Grey;
}

// The sky image's path, and what the renderer says of it (MOVIESKY reads
// the image when the path is new: once).
function ReadSky()
{
	local string R;
	local int k;

	SkyPath = GetPlayerOwner().ConsoleCommand("get" @ Dev @ "SkyImage");
	if (SkyPath == "")
	{
		SkyReply = "No image.";
		bSkyBad = false;
		return;
	}
	R = GetPlayerOwner().ConsoleCommand("MOVIESKY");
	k = InStr(R, "sky: ");
	if (k >= 0)
		R = Mid(R, k + 5);
	bSkyBad = Left(R, 10) == "not loaded" || Left(R, 5) == "needs";
	if (Right(R, 6) == " (off)")
		R = Left(R, Len(R) - 6);
	SkyReply = R;
}

// A path as typed: no spaces round it, nor the quotes Windows puts round a
// copied path.
static function string CleanPath(string S)
{
	while (Left(S, 1) == " ")
		S = Mid(S, 1);
	while (Right(S, 1) == " ")
		S = Left(S, Len(S) - 1);
	if (Len(S) >= 2 && Left(S, 1) == "\"" && Right(S, 1) == "\"")
		S = Mid(S, 1, Len(S) - 2);
	return S;
}

// Whether a row's slider is being dragged (its value is the user's then).
// Id a setting's own number (see Real).
function bool RowSliderBusy(int Id)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (Real(RowId[i]) == Id)
			return RowSlider[i].bSliding;
	return false;
}

function BeforePaint(Canvas C, float X, float Y)
{
	local float FW, Step;
	local int t, k;

	Super.BeforePaint(C, X, Y);
	if (!bBuilt)
		return;
	FW = FMax(160.0, WinWidth - 8 - Room);
	// the triples and the image's line in the column of the rows' boxes
	for (t = 0; t < NumTriples; t++)
	{
		TripleLabel[t].WinWidth = LabelX - 8;
		for (k = 0; k < 3; k++)
		{
			TripleRGB[t * 3 + k].WinLeft = LabelX + k * 60;
			TripleBox[t * 3 + k].WinLeft = LabelX + 12 + k * 60;
		}
	}
	SkyLabel.WinWidth = LabelX - 8;
	SkyBox.WinLeft = LabelX;
	SkyBox.WinWidth = FClamp(8 + FW - LabelX - 56 - 6, 60.0, 420.0);
	SkyBox.EditBoxWidth = SkyBox.WinWidth;
	BSkyReload.WinLeft = SkyBox.WinLeft + SkyBox.WinWidth + 6;
	SkyState.WinLeft = LabelX;
	SkyState.WinWidth = FMax(60.0, 8 + FW - LabelX);
	// the layer buttons share the width, each with its ON or OFF after it
	Step = FMin(FW / 3, 140.0);
	for (k = 0; k < 3; k++)
	{
		BLayer[k].WinLeft = 8 + k * Step;
		BLayer[k].WinWidth = Step - 32;
		LayerState[k].WinLeft = BLayer[k].WinLeft + BLayer[k].WinWidth + 4;
		LayerState[k].WinWidth = 26;
	}
}

function Act(UWindowDialogControl C, byte E)
{
	local int i;

	for (i = 0; i < 3; i++)
		if (E == DE_Click && C == BLayer[i])
		{
			Layer = i;
			default.LastLayer = i;
			return;
		}
	if (E == DE_Change && C == CbLayer)
	{
		Put(18, float(CbLayer.bChecked));
		Save();
		return;
	}
	if (E == DE_Click && C == BDefaults)
	{
		for (i = 1; i < 100; i++)
			if (IsId(i))
				PutReal(i, DefaultOf(i));
		PutPick(2, 0);
		PutPick(3, 0);
		PutPick(4, 1);
		PutPick(5, 0);
		PutPick(6, 1);
		PutPick(9, 0);
		PutPick(8, 1);
		Put(70, 1.0);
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
		bPauseMouse = true;
		SetDev("DemoPauseMouse", "True");
		// no sky image chosen
		SkyPath = "";
		SetDev("SkyImage", "");
		SkyBox.PutText("");
		for (i = 0; i < 6; i++)
			class'BM_PassSettings'.default.BloomIn[i] = byte(i != 1);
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
	if (E == DE_Change && C == CbPauseMouse)
	{
		bPauseMouse = CbPauseMouse.bChecked;
		SetDev("DemoPauseMouse", string(bPauseMouse));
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
	if (E == DE_Change && C == CbSky)
	{
		Put(60, float(CbSky.bChecked));
		Save();
		ReadWait = 0;
		return;
	}
	if (E == DE_Change && C == SkyBox)
	{
		SkyPath = CleanPath(SkyBox.GetValue());
		if (bOurs && GetPlayerOwner() != None)
		{
			GetPlayerOwner().ConsoleCommand("set" @ Dev @ "SkyImage" @ SkyPath);
			Save();
		}
		SkyBox.PutText(SkyPath);
		ReadWait = 0;
		return;
	}
	if (E == DE_Click && C == BSkyReload)
	{
		if (bOurs && GetPlayerOwner() != None)
			GetPlayerOwner().ConsoleCommand("MOVIESKY RELOAD");
		ReadWait = 0;
		return;
	}
	if (E == DE_Change && C == CbBloom)
	{
		Put(10, float(CbBloom.bChecked));
		Save();
		return;
	}
	if (E == DE_Change)
		for (i = 0; i < 6; i++)
			if (C == CbIn[i])
			{
				class'BM_PassSettings'.default.BloomIn[i] = byte(CbIn[i].bChecked);
				Save();
				return;
			}
	if (E == DE_Change)
		for (i = 0; i < NumTriples * 3; i++)
			if (C == TripleBox[i])
			{
				if (IsNumber(TripleBox[i].GetValue()))
				{
					Put(TripleId(i), FClamp(float(int(TripleBox[i].GetValue())), 0.0, 255.0));
					Save();
				}
				TripleBox[i].PutText(string(int(Get(TripleId(i)) + 0.5)));
				return;
			}
}

function float RowDefault(int Id)
{
	if (Id == 70)
		return 1.0;
	Id = Real(Id);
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
