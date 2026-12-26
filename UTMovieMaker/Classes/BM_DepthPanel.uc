//=============================================================================
// BM_DepthPanel - the Depth Map tab: depth maps in takes, the depth view on the
// screen and its toggle key, and how the maps are made (see BM_DepthSettings).
// They are the MMOpenGL renderer's: with any other the tab says so
// in red.
//=============================================================================
class BM_DepthPanel extends BM_Kit;

var UWindowCheckbox CbEnable;
var UWindowSmallButton BDefaults;
var bool bOurs;                 // the renderer is ours (MMOpenGL)
var int AskWait;                // frames until the renderer is asked again

function Created()
{
	Super.Created();

	CbEnable = AddCheck("Enable",
		"Shows the world as a depth map. Demos only.");
	AddKeyRow(4, "Depth view on and off.");
	NextY += 2;

	AddHead("Range");
	AddRow(1, "Near", 0.0, 4096.0, 0.0, 65000.0,
		"Min distance where the grey starts, in units. Anything nearer is one shade.");
	RowSlider[0].Quantum = 16.0;
	RowWhole[0] = 1;
	AddRow(2, "Far", 64.0, 16384.0, 1.0, 65536.0,
		"Max distance where the grey ends. Anything further is one shade.");
	RowSlider[1].Quantum = 16.0;
	RowWhole[1] = 1;
	AddPick(1, "Curve", "Even|Logarithmic|Inverse",
		"Controls how shades are spread. Even = equal per unit, Logarithmic = more detail near, Inverse = most detail near.");
	AddPick(2, "White is", "Near|Far",
		"Near = white at Near, black at Far. Far = inverted.");
	NextY += 6;
	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab. The keybind stays.");
	Built();
}

function float Get(int Id)
{
	if (Id == 1)
		return FClamp(class'BM_DepthSettings'.default.Near, 0.0, 65000.0);
	return FClamp(class'BM_DepthSettings'.default.Far, 1.0, 65536.0);
}

function Put(int Id, float V)
{
	if (Id == 1)
		class'BM_DepthSettings'.default.Near = FClamp(float(int(V + 0.5)), 0.0, 65000.0);
	else
		class'BM_DepthSettings'.default.Far = FClamp(float(int(V + 0.5)), 1.0, 65536.0);
}

function int GetPick(int Id)
{
	switch (Id)
	{
		case 1: return Min(class'BM_DepthSettings'.default.Curve, 2);
		case 2: return int(class'BM_DepthSettings'.default.bWhiteFar);
	}
	return 0;
}

function PutPick(int Id, int V)
{
	switch (Id)
	{
		case 1: class'BM_DepthSettings'.default.Curve = V; break;
		case 2: class'BM_DepthSettings'.default.bWhiteFar = (V == 1); break;
	}
}

function Save()
{
	class'BM_DepthSettings'.static.StaticSaveConfig();
}

function SyncMore()
{
	local bool bExr;

	SyncCheck(CbEnable, class'BM_DepthSettings'.default.bEnabled);
	// with EXR the grey's settings are not used (the view still uses them)
	bExr = class'BM_DepthSettings'.default.FileType == 1 && !class'BM_DepthSettings'.default.bEnabled;
	LockRow(1, bExr);
	LockRow(2, bExr);
	LockPick(1, bExr);
	LockPick(2, bExr);
	if (AskWait <= 0)
	{
		bOurs = class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "";
		AskWait = 30;
	}
	else
		AskWait--;
	// only with a demo and MMOpenGL: without them, all of it locked
	LockDemoOnly("Depth Map", bOurs);
}

function Act(UWindowDialogControl C, byte E)
{
	if (E == DE_Click && C == BDefaults)
	{
		class'BM_DepthSettings'.static.Reset();
		// and the effect off
		class'BM_DepthSettings'.default.bEnabled = false;
		Save();
		return;
	}
	if (E != DE_Change)
		return;
	if (C == CbEnable)
	{
		class'BM_DepthSettings'.default.bEnabled = CbEnable.bChecked;
		if (CbEnable.bChecked)
			class'BM_Effects'.static.OnlyThis(2);
	}
	else
		return;
	Save();
}

function float RowDefault(int Id)
{
	if (Id == 1)
		return 32;
	return 4096;
}

function int PickDefault(int Id)
{
	return 0;
}

defaultproperties
{
}
