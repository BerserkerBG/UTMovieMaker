//=============================================================================
// BM_WirePanel - the Wireframe tab: wireframe on or off, its toggle key, and
// how it looks (see BM_WireSettings for the settings and what is done with
// them). It is the MMOpenGL renderer's: with any other the tab says
// so in red.
//=============================================================================
class BM_WirePanel extends BM_Kit;

var UWindowCheckbox CbEnable, CbBorders;
var UWindowSmallButton BDefaults;
var bool bOurs;                 // the renderer is ours (MMOpenGL or MMD3D11)
var int AskWait;                // frames until the renderer is asked again

function Created()
{
	Super.Created();

	CbEnable = AddCheck("Enable",
		"Draws the world as the edges of its polygons. Demos only.");
	AddNote();
	AddKeyRow(4, "Keybind that switches wireframe on and off while a demo plays.");
	NextY += 2;

	AddHead("Drawn as");
	AddPick(1, "The map", "Lines|Solid|Hidden",
		"How the level appears. Lines = outlines of its faces, Solid = as the game draws it, Hidden = not drawn.");
	AddPick(2, "Players", "Lines|Solid|Hidden",
		"How players appear with their guns, including yours in first person.");
	AddPick(3, "Other meshes", "Lines|Solid|Hidden",
		"How pickups, projectiles, bodies, decals and other meshes appear.");
	NextY += 4;

	AddHead("Surfaces");
	AddPick(4, "Normal", "Filled|Outline only|Hidden",
		"Surfaces with no blending. Filled = hides what's behind it, Outline only = hollow.");
	AddPick(7, "Masked", "Filled|Outline only|Hidden",
		"Surfaces with holes in their texture: filled, outline only, or left out.");
	AddPick(8, "Translucent", "Filled|Outline only|Hidden",
		"Translucent surfaces such as glass.");
	AddPick(9, "Modulated", "Filled|Outline only|Hidden",
		"Modulated surfaces. Shadows and decals are never drawn.");
	CbBorders = AddCheck("Keep surface borders",
		"Keeps the line between surfaces of one flat face. Off = one outline per face.");
	NextY += 4;

	AddHead("Lines");
	AddRow(1, "Line width", 1.0, 5.0, 1.0, 5.0,
		"Width of the lines in pixels.");
	AddPick(5, "Mesh lines", "Triangles|Quads where flat",
		"Triangles = every edge of a mesh. Quads = removes the line between two triangles if they make a flat face.");
	RowSlider[0].Quantum = 1.0;
	RowWhole[0] = 1;
	NextY += 6;
	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab. Enable and the keybind stay.");
	Built();
}

function int GetPick(int Id)
{
	switch (Id)
	{
		case 1: return Min(class'BM_WireSettings'.default.WorldMode, 2);
		case 2: return Min(class'BM_WireSettings'.default.PlayerMode, 2);
		case 3: return Min(class'BM_WireSettings'.default.MeshMode, 2);
		case 4: return Min(class'BM_WireSettings'.default.NormalSurf, 2);
		case 7: return Min(class'BM_WireSettings'.default.MaskedSurf, 2);
		case 8: return Min(class'BM_WireSettings'.default.TransSurf, 2);
		case 9: return Min(class'BM_WireSettings'.default.ModSurf, 2);
		case 5: return int(class'BM_WireSettings'.default.bQuads);
	}
	return 0;
}

function PutPick(int Id, int V)
{
	switch (Id)
	{
		case 1: class'BM_WireSettings'.default.WorldMode = V; break;
		case 2: class'BM_WireSettings'.default.PlayerMode = V; break;
		case 3: class'BM_WireSettings'.default.MeshMode = V; break;
		case 4: class'BM_WireSettings'.default.NormalSurf = V; break;
		case 7: class'BM_WireSettings'.default.MaskedSurf = V; break;
		case 8: class'BM_WireSettings'.default.TransSurf = V; break;
		case 9: class'BM_WireSettings'.default.ModSurf = V; break;
		case 5: class'BM_WireSettings'.default.bQuads = V == 1; break;
	}
}

function float Get(int Id)
{
	return Clamp(class'BM_WireSettings'.default.LineWidth, 1, 5);
}

function Put(int Id, float V)
{
	class'BM_WireSettings'.default.LineWidth = Clamp(int(V + 0.5), 1, 5);
}

function Save()
{
	class'BM_WireSettings'.static.StaticSaveConfig();
}

function SyncMore()
{
	local BM_Core C;
	local string S;

	SyncCheck(CbEnable, class'BM_WireSettings'.default.bEnabled);
	SyncCheck(CbBorders, class'BM_WireSettings'.default.bSurfaceBorders);
	if (AskWait <= 0)
	{
		bOurs = class'MM_Core'.static.RendererNext(GetPlayerOwner()) != "";
		AskWait = 30;
	}
	else
		AskWait--;
	// only with a demo and MMOpenGL: without them, all of it locked
	bAllOff = !bOurs || NoDemo();
	if (Note == None)
		return;
	C = class'BM_Keeper'.static.CoreOf(Root);
	if (!bOurs)
		S = "Wireframe needs the" @ class'MM_Core'.static.RendererNames(GetPlayerOwner()) @ "renderer.";
	else if (C == None || C.Spec == None)
		S = "Effects work only with demos. No demo is currently playing.";
	else if (class'BM_PassSettings'.default.bInTake)
		S = "A take with passes: its Wireframe passes decide.";
	else if (class'BM_WireSettings'.default.bEnabled)
		S = "A demo is playing. Wireframe is on.";
	else
		S = "A demo is playing. Wireframe is off.";
	Note.SetText(S);
	if (bOurs)
		Note.SetTextColor(Ink);
	else
		Note.SetTextColor(Red);
}

function Act(UWindowDialogControl C, byte E)
{
	if (E == DE_Click && C == BDefaults)
	{
		class'BM_WireSettings'.static.Reset();
		// and the effect off
		class'BM_WireSettings'.default.bEnabled = false;
		Save();
		return;
	}
	if (E != DE_Change)
		return;
	if (C == CbEnable)
	{
		class'BM_WireSettings'.default.bEnabled = CbEnable.bChecked;
		if (CbEnable.bChecked)
			class'BM_Effects'.static.OnlyThis(3);
	}
	else if (C == CbBorders)
		class'BM_WireSettings'.default.bSurfaceBorders = CbBorders.bChecked;
	else
		return;
	Save();
}

function float RowDefault(int Id)
{
	return 1;
}

function int PickDefault(int Id)
{
	switch (Id)
	{
		case 7: return 1;
		case 8: return 2;
		case 9: return 2;
	}
	return 0;
}

defaultproperties
{
}
