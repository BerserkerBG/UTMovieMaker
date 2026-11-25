//=============================================================================
// BM_MatteSettings - Matte's settings: this class's default values, with a
// section of their own in UTMovieMaker.ini. BM_Matte reads them every frame.
//
// Each is which word of its list on the Alpha Matte tab is picked. A matte
// only says what is kept and what is cut:
//   Keep  white in the matte (with Alpha cutout: drawn as the game draws
//         it, on transparency)
//   Cut   black (with Alpha cutout: see-through) - and it still hides what
//         is behind it, as a wall does
//   Hide  not drawn at all: what is behind it shows
//   the recorder, other players, dead bodies, projectiles: 0 Hide, 1 Keep,
//       2 Cut
//   held guns: 0 Hide, 1 like the player who holds it, 2 Keep, 3 Cut
//   sprites: 0 Hide, 1 Cut, 2 Keep
//   class rows: 0 off, 1 Hide, 2 Keep, 3 Cut
//=============================================================================
class BM_MatteSettings extends Object
	config(UTMovieMaker);

const NotDrawn = 99;            // what Recorder, Players, Bodies and Guns say for "not drawn"
const AsGame = -2;              // what they say for "default"

var config bool bEnabled;       // Matte on or off (the Alpha Matte tab's Enable box, and its toggle key)
var config byte RecorderMode;   // the player who recorded the demo, and his echoes
var config byte PlayerMode;     // every other player, bot and monster
var config byte BodyMode;       // dead bodies, and the pieces they fly apart in
var config byte GunMode;        // guns held (and whatever stands on a player)
var config byte SpriteMode;     // sprites
var config byte ProjMode;       // projectiles with a mesh (rockets, shock balls...): as the colour lists
var config string ClassName[4]; // classes of their own (Package.Name: Botpack.CTFFlag), and the classes made from them
var config byte ClassMode[4];   // each: 0 off (the row does nothing), 1 not drawn, 2 default, 3 on: a colour (White ...)
var Class ClassLoaded[4];       // (not saved) the class each name was found as,
var string ClassFor[4];         // and the name it was found for

// Lent to the Echo Repeater and X-ray (not saved): when one of them wants the
// world black and Matte itself is not on, Matte works with these instead -
// the echoed player (Subject, or the recorder) and his echoes as the game
// draws them, everyone else as the game draws them or left out (OvOthers),
// sprites as they are or black. Set by BM_Matte every frame.
var bool bOverride;
var int  OvOthers;              // AsGame or NotDrawn
var int  OvSprites;             // 1 black, 2 default
var Pawn Subject;               // the echoed player (None: the recorder)

// What a kept one is to the renderer: white in a matte; as the game draws
// it in an Alpha cutout (a take's Matte pass with it ticked).
static function int KeepCode()
{
	if (class'BM_PassSettings'.default.bBgAlpha)
		return AsGame;
	return 0;   // White (BM_Colours)
}

// A pick of a Hide / Keep / Cut list as BM_Matte uses it: NotDrawn, the
// kept code, or Black.
static function int ColourPick(int V)
{
	if (V <= 0)
		return NotDrawn;
	if (V == 1)
		return KeepCode();
	return 1;   // Black (BM_Colours)
}

static function int Recorder()
{
	if (default.bOverride)
		return AsGame;
	return ColourPick(default.RecorderMode);
}

static function int Players()
{
	if (default.bOverride)
		return default.OvOthers;
	return ColourPick(default.PlayerMode);
}

static function int Bodies()
{
	if (default.bOverride)
		return default.OvOthers;
	return ColourPick(default.BodyMode);
}

// -1: like the player; otherwise a colour, NotDrawn or AsGame.
static function int Guns()
{
	if (default.bOverride)
		return -1;
	if (default.GunMode == 1)
		return -1;
	if (default.GunMode == 0)
		return NotDrawn;
	return ColourPick(default.GunMode - 1);
}

// Whether anything is to be drawn as the game draws it, skins and all.
static function bool AnyAsGame()
{
	return Recorder() == AsGame || Players() == AsGame || Bodies() == AsGame || Guns() == AsGame || Projectiles() == AsGame;
}

static function int Projectiles()
{
	if (default.bOverride)
		return default.OvOthers;
	return ColourPick(default.ProjMode);
}

// Class row i's rule for A: a colour, NotDrawn or AsGame; -1: the row does
// not take A (off, no such class, or A is not of it).
static function int ClassRule(int i, Actor A)
{
	if (default.ClassMode[i] == 0 || default.ClassName[i] == "" || default.bOverride)
		return -1;
	if (default.ClassFor[i] != default.ClassName[i])
	{
		default.ClassFor[i] = default.ClassName[i];
		default.ClassLoaded[i] = Class(DynamicLoadObject(default.ClassName[i], class'Class', true));
	}
	if (default.ClassLoaded[i] == None || !ClassIsChildOf(A.Class, default.ClassLoaded[i]))
		return -1;
	return ColourPick(default.ClassMode[i] - 1);
}

// The first class row that takes A: its rule, or -1.
static function int ClassesRule(Actor A)
{
	local int i, R;

	for (i = 0; i < 4; i++)
	{
		R = ClassRule(i, A);
		if (R != -1)
			return R;
	}
	return -1;
}

// 0 not drawn, 1 black, 2 default.
static function int Sprites()
{
	if (default.bOverride)
		return default.OvSprites;
	return Min(default.SpriteMode, 2);
}

// The tab's Defaults button: everything but the Enable box.
static function Reset()
{
	local int i;

	default.RecorderMode = 1;
	default.PlayerMode = 1;
	default.BodyMode = 1;
	default.GunMode = 1;
	default.SpriteMode = 0;
	default.ProjMode = 1;
	for (i = 0; i < 4; i++)
	{
		default.ClassName[i] = "";
		default.ClassMode[i] = 0;
	}
}

defaultproperties
{
	bEnabled=False
	RecorderMode=1
	PlayerMode=1
	BodyMode=1
	GunMode=1
	SpriteMode=0
	ProjMode=1
}
