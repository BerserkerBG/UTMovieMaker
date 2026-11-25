//=============================================================================
// BM_XRaySettings - X-ray's settings: this class's default values, with a
// section of their own in UTMovieMaker.ini. The X-ray tab writes them; the
// X-ray itself (BM_XRay) reads them every frame.
//
// Sixteen rows, each a rule for what is drawn through walls, and how:
//   RowOn     the row's tick box: 1 ticked. (A number, as UnrealScript has
//             no lists of true-or-false; see On.)
//   Kind      what it is for: 0 players, 1 everything with the mesh named
//             in MeshName, 2 everything of the class named in ClassName
//             (and of the classes made from it), 3 what weapons fire and
//             leave about (see BM_Shots).
//   Who       for players, which: 0 all, 1 the recorder only, 2 the others
//             (every player, bot and monster but the recorder), 3 the
//             enemy team (all not on the recorder's team), 4 the red team,
//             5 blue, 6 green, 7 gold, 8 the player named in PlayerName.
//   MeshName  for a mesh, its name as Package.Name (Botpack.Soldier).
//   ClassName for a class, its name as Package.Name (Botpack.CTFFlag). Each
//             row keeps both, so switching between them loses neither.
//   Weapon    for projectiles, whose: 0 all weapons, then as BM_Shots.
//   Look      0 default (as the game draws it), 1 unlit, 2 one solid
//             colour, 3 that colour, translucent, 4 outline only (the
//             ghost outline round it, nothing else; with MMOpenGL).
//   Colour    which colour (see BM_Colours).
// Something more than one row is for is drawn by the first of them.
//
// The ghost outline, round everything the rows draw:
//   bOutline       on or off (for rows with another Look than outline only).
//   OutlineColour  its colour (see BM_Colours).
//   bOutlineSee    translucent, or solid.
//   OutlineSize    how thick, in pixels on the screen: 0 to 32, with two
//                  decimals.
//=============================================================================
class BM_XRaySettings extends Object
	config(UTMovieMaker);

const NumRowsMax = 16;

var config bool bEnabled;       // X-ray on or off (the X-ray tab's Enable box, and its toggle key)
var config byte RowOn[16];
var config byte Kind[16];
var config byte Who[16];
var config string MeshName[16];
var config string ClassName[16];
var config string PlayerName[16];   // for Who 8 (a specific player): his name, as the scoreboard shows it
var config byte Weapon[16];
var config byte Look[16];
var config byte Colour[16];
var config bool bOutline;
var config byte OutlineColour;
var config bool bOutlineSee;
var config float OutlineSize;
var config bool bWorldBlack;    // the world black while X-ray shows (Matte's way: see BM_Matte)

static function int Rows()
{
	return NumRowsMax;
}

// Whether row i is ticked.
static function bool On(int i)
{
	return default.RowOn[i] != 0;
}

static function int KindOf(int i)
{
	return Min(default.Kind[i], 3);
}

static function int WhoOf(int i)
{
	return Min(default.Who[i], 8);
}

static function int WeaponOf(int i)
{
	return Min(default.Weapon[i], class'BM_Shots'.static.Num());
}

static function int LookOf(int i)
{
	return Min(default.Look[i], 4);
}

static function int ColourOf(int i)
{
	return Min(default.Colour[i], class'BM_Colours'.static.Num() - 1);
}

// The name row i goes by: its mesh's or its class's, as its kind is.
static function string NameOf(int i)
{
	if (KindOf(i) == 1)
		return default.MeshName[i];
	if (KindOf(i) == 2)
		return default.ClassName[i];
	return "";
}

static function int OutlineColourOf()
{
	return Min(default.OutlineColour, class'BM_Colours'.static.Num() - 1);
}

static function float OutlineSizeOf()
{
	return FClamp(default.OutlineSize, 0.0, 32.0);
}

// The tab's Defaults button: every row and the outline as when first
// installed. Enable and the key stay as they are.
static function Reset()
{
	local int i;

	for (i = 0; i < NumRowsMax; i++)
	{
		default.RowOn[i] = 0;
		default.Kind[i] = 0;
		default.Who[i] = 0;
		default.MeshName[i] = "";
		default.ClassName[i] = "";
		default.PlayerName[i] = "";
		default.Weapon[i] = 0;
		default.Look[i] = 4;
		default.Colour[i] = 0;
	}
	default.RowOn[0] = 1;
	default.bOutline = false;
	default.OutlineColour = 7;
	default.bOutlineSee = false;
	default.OutlineSize = 1.0;
}

defaultproperties
{
	bEnabled=False
	bOutline=False
	OutlineColour=7
	bOutlineSee=False
	OutlineSize=1.000000
	RowOn(0)=1
	Look(0)=4
	Look(1)=4
	Look(2)=4
	Look(3)=4
	Look(4)=4
	Look(5)=4
	Look(6)=4
	Look(7)=4
	Look(8)=4
	Look(9)=4
	Look(10)=4
	Look(11)=4
	Look(12)=4
	Look(13)=4
	Look(14)=4
	Look(15)=4
}
