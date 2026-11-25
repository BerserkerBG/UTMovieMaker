//=============================================================================
// BM_WireSettings - the Wireframe tab's settings, and keeping the renderer's
// wireframe as they say.
//
// Wireframe is MMOpenGL's (its MOVIEWIRE command): the world drawn
// as the edges of its polygons. It is on while a demo plays and the tab's
// Enable box (or its key) has it on - or, in a take with passes, in the
// passes that show it, whatever the box says. With any other renderer
// nothing happens.
//
// What the map, the players (with what they hold) and the other meshes
// become is set apart: Lines, Solid (as the game draws it) or Hidden. Lines
// behind surfaces are always hidden, sprites are never drawn, nor the sky.
// Each kind of surface by its blending - normal, masked, translucent,
// modulated - is Filled (hides what is behind it) and outlined, Outlined
// only (see-through), or Hidden; no texture is ever drawn. The map's lines
// are its faces' outlines as built (worked out by the renderer, not the
// pieces the game cuts it into); bSurfaceBorders keeps the borders between
// surfaces. Lines are white, one pixel wide or wider, on black; mesh
// triangles can be paired into quads where they make one face. Decals
// (shadows, blood) are never drawn.
//
// Players are told apart from other meshes by a mark put on them for the
// wireframe frames (Tag/Untag): the skins of one group are swapped for the
// texture WireTag, which the renderer knows by name - the players', or, when
// the players are Solid, the other meshes' (a Solid group keeps its own
// skins). Lines and hidden meshes show no texture, so nothing is seen of it.
// Nothing is marked when both groups are set alike.
//=============================================================================
class BM_WireSettings extends Object
	config(UTMovieMaker);

#exec TEXTURE IMPORT NAME=WireTag FILE=Textures\WireTag.pcx MIPS=OFF

var config bool bEnabled;       // wireframe on or off while a demo plays (the tab's Enable box, its key)
var config byte WorldMode;      // the map: 0 lines, 1 solid, 2 hidden
var config byte MeshMode;       // other meshes: pickups, projectiles, bodies, decals...
var config byte PlayerMode;     // players and bots, with the guns they hold (and yours, in first person)
var config byte NormalSurf;     // surfaces by blending: 0 filled and outlined, 1 outlined only, 2 hidden
var config byte MaskedSurf;
var config byte TransSurf;
var config byte ModSurf;
var config bool bSurfaceBorders; // keep the lines between different surfaces of one flat face
var config int  LineWidth;      // 1-5 pixels
var config bool bQuads;         // meshes: two triangles that make a flat four-sided face drawn as one quad

var string Sent;                // what the renderer was told last (not saved)
// The players (and the guns they hold) marked for the renderer (see the
// top), and their own skins to put back.
var Actor   Tagged[256];
var Texture TaggedSkin[256];
var Texture TaggedMulti[2048];  // 8 for each
var int     TaggedGroup;        // who is marked now: 1 the players, 2 the other meshes (see TagGroup)
var int     NumTagged;

// The colour's red, green, blue (0-255), as BM_Colours' textures have them.
static function string RGB(int c)
{
	switch (c)
	{
		case 0: return "255,255,255";
		case 1: return "0,0,0";
		case 2: return "255,230,40";
		case 3: return "255,40,40";
		case 4: return "255,140,20";
		case 5: return "255,60,255";
		case 6: return "40,255,60";
		case 7: return "40,235,255";
		case 8: return "50,90,255";
	}
	return "255,255,255";
}

// The renderer's command for wireframe on (bOn) or off.
static function string Command(bool bOn)
{
	local string S;

	if (!bOn)
		return "MOVIEWIRE 0";
	S = "MOVIEWIRE 1 WORLD=" $ Min(default.WorldMode, 2) @ "MESH=" $ Min(default.MeshMode, 2)
		@ "PLAYER=" $ Min(default.PlayerMode, 2) @ "TAG=" $ TagGroup() @ "SPRITE=2 HIDE=1 WIDTH=" $ Clamp(default.LineWidth, 1, 5)
		@ "MERGE=0 SURFS=" $ int(!default.bSurfaceBorders)
		@ "NORMAL=" $ Min(default.NormalSurf, 2) @ "MASKED=" $ Min(default.MaskedSurf, 2)
		@ "TRANS=" $ Min(default.TransSurf, 2) @ "MOD=" $ Min(default.ModSurf, 2)
		@ "QUADS=" $ int(default.bQuads) @ "DECALS=0";
	// white lines on black, always
	return S @ "LINE=255,255,255 BACK=0,0,0";
}

// Whether wireframe is wanted now: in a take with passes, as its pass says;
// otherwise as the Enable box says - and only while a demo plays (bDemo).
static function bool Wanted(bool bDemo)
{
	if (!bDemo)
		return false;
	if (class'BM_PassSettings'.default.bInTake)
		return class'BM_PassSettings'.default.bWire;
	return default.bEnabled;
}

// Who is marked, so the renderer can tell players and other meshes apart:
// 0 nobody (they are set to look the same), 1 the players, or 2 the other
// meshes when the players are Solid (a marked mesh loses its own texture, so
// the Solid group is never the marked one).
static function int TagGroup()
{
	local int P, M;

	P = Min(default.PlayerMode, 2);
	M = Min(default.MeshMode, 2);
	if (P == M)
		return 0;
	if (P == 1)
		return 2;
	return 1;
}

// Whether A goes with the players: a pawn (not a spectator), or what one holds.
static function bool IsPlayers(Actor A)
{
	if (Pawn(A) != None)
		return !A.IsA('Spectator');
	return Pawn(A.Owner) != None && Pawn(A.Owner).Weapon == A;
}

// The marking done (bOn) or undone. Once a frame, from BM_Core.
static function TagPlayers(Actor Any, bool bOn)
{
	local Actor A;
	local int i, k, G;

	G = TagGroup();
	if (!bOn || G == 0 || G != default.TaggedGroup)
		Untag();
	if (!bOn || G == 0 || Any == None)
		return;
	default.TaggedGroup = G;
	// those gone are forgotten
	for (i = default.NumTagged - 1; i >= 0; i--)
		if (default.Tagged[i] == None || default.Tagged[i].bDeleteMe)
		{
			default.NumTagged--;
			default.Tagged[i] = default.Tagged[default.NumTagged];
			default.TaggedSkin[i] = default.TaggedSkin[default.NumTagged];
			for (k = 0; k < 8; k++)
				default.TaggedMulti[i * 8 + k] = default.TaggedMulti[default.NumTagged * 8 + k];
			default.Tagged[default.NumTagged] = None;
		}
	foreach Any.AllActors(class'Actor', A)
	{
		if (A.bDeleteMe || A.DrawType != DT_Mesh || A.Mesh == None)
			continue;
		if (IsPlayers(A) == (G == 1))
			Tag(A);
	}
}

static function Tag(Actor A)
{
	local int i, k;
	local Texture T;

	T = Texture'WireTag';
	for (i = 0; i < default.NumTagged; i++)
		if (default.Tagged[i] == A)
			break;
	if (i == default.NumTagged)
	{
		if (default.NumTagged >= 256)
			return;
		default.Tagged[i] = A;
		default.TaggedSkin[i] = A.Skin;
		for (k = 0; k < 8; k++)
			default.TaggedMulti[i * 8 + k] = A.MultiSkins[k];
		default.NumTagged++;
	}
	else
	{
		// a skin the game gave it since is kept to put back
		if (A.Skin != T)
			default.TaggedSkin[i] = A.Skin;
		for (k = 0; k < 8; k++)
			if (A.MultiSkins[k] != T)
				default.TaggedMulti[i * 8 + k] = A.MultiSkins[k];
	}
	A.Skin = T;
	for (k = 0; k < 8; k++)
		A.MultiSkins[k] = T;
}

// A's skin k (-1: Skin, 0-7: MultiSkins) as it really is: what it was
// before it was marked, if it is marked now.
static function Texture RealSkin(Actor A, int k)
{
	local int i;

	for (i = 0; i < default.NumTagged; i++)
		if (default.Tagged[i] == A)
		{
			if (k < 0)
				return default.TaggedSkin[i];
			return default.TaggedMulti[i * 8 + k];
		}
	if (k < 0)
		return A.Skin;
	return A.MultiSkins[k];
}

// Everyone as he was; nothing of the level kept.
static function Untag()
{
	local int i, k;
	local Actor A;

	for (i = 0; i < default.NumTagged; i++)
	{
		A = default.Tagged[i];
		if (A != None && !A.bDeleteMe)
		{
			A.Skin = default.TaggedSkin[i];
			for (k = 0; k < 8; k++)
				A.MultiSkins[k] = default.TaggedMulti[i * 8 + k];
		}
		default.Tagged[i] = None;
		default.TaggedSkin[i] = None;
		for (k = 0; k < 8; k++)
			default.TaggedMulti[i * 8 + k] = None;
	}
	default.NumTagged = 0;
	default.TaggedGroup = 0;
}

// The renderer told, if what it should do has changed.
static function Sync(PlayerPawn P, bool bOn)
{
	local string C;

	if (P == None)
		return;
	C = Command(bOn);
	if (C == default.Sent)
		return;
	default.Sent = C;
	P.ConsoleCommand(C);
}

// The tab's Defaults button: everything but the Enable box.
static function Reset()
{
	default.WorldMode = 0;
	default.MeshMode = 0;
	default.bSurfaceBorders = true;
	default.PlayerMode = 0;
	default.NormalSurf = 0;
	default.MaskedSurf = 1;
	default.TransSurf = 2;
	default.ModSurf = 2;
	default.LineWidth = 1;
	default.bQuads = false;
}

defaultproperties
{
	bEnabled=False
	bSurfaceBorders=True
	MaskedSurf=1
	TransSurf=2
	ModSurf=2
	LineWidth=1
}
