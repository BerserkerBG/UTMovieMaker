//=============================================================================
// BM_CleanSettings - the Clean Plate tab's settings: this class's default
// values, with a section of their own in UTMovieMaker.ini. BM_Clean reads them
// every frame.
//
// A clean plate is the shot with nothing of the action in it: the map and
// its movers as the game draws them, the players, their guns, bodies,
// projectiles and effects left out.
//
// Each kind is 0 Remove or 1 Keep. Class rows: 0 off, 1 Remove, 2 Keep; a
// row decides before the kinds do.
//=============================================================================
class BM_CleanSettings extends Object
	config(UTMovieMaker);

var config bool bEnabled;       // the clean plate on the screen while a demo plays (the tab's Enable box)
var config byte RecorderMode;   // the player who recorded the demo, his echoes and what he carries
var config byte PlayerMode;     // every other player, bot and monster, and what they carry
var config byte BodyMode;       // dead bodies and the pieces they fly apart in
var config byte GunMode;        // the first-person gun
var config byte ProjMode;       // projectiles
var config byte EffectMode;     // effects: smoke, sparks, flashes, explosions
var config byte DecalMode;      // shadows and decals (scorch marks, blood)
var config byte PickupMode;     // weapons, ammo and items lying about
var config byte OtherMode;      // everything else: decorations, flags at their bases, mod actors
var config string ClassName[4]; // classes of their own (Package.Name), and the classes made from them
var config byte ClassMode[4];   // each: 0 off, 1 Remove, 2 Keep
var Class ClassLoaded[4];       // (not saved) the class each name was found as,
var string ClassFor[4];         // and the name it was found for

// Whether the frame about to be drawn is a clean plate: the take's Clean
// Plate pass, or, outside a take with passes, the Enable box.
static function bool Active(bool bDemo)
{
	if (!bDemo)
		return false;
	if (class'BM_PassSettings'.default.bInTake)
		return class'BM_PassSettings'.default.bClean;
	return default.bEnabled;
}

// Class row i's say on A: 0 Remove, 1 Keep, -1 not A's row.
static function int ClassRule(int i, Actor A)
{
	if (default.ClassMode[i] == 0 || default.ClassName[i] == "")
		return -1;
	if (default.ClassFor[i] != default.ClassName[i])
	{
		default.ClassFor[i] = default.ClassName[i];
		default.ClassLoaded[i] = Class(DynamicLoadObject(default.ClassName[i], class'Class', true));
	}
	if (default.ClassLoaded[i] == None || !ClassIsChildOf(A.Class, default.ClassLoaded[i]))
		return -1;
	return default.ClassMode[i] - 1;
}

// The first class row that takes A, or -1.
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

// What the renderer is told (MOVIECLEAN): the first-person gun and the
// decals, which are not actors it draws by their DrawType.
static function string Command(bool bOn)
{
	if (!bOn)
		return "MOVIECLEAN 0";
	return "MOVIECLEAN 1 GUN=" $ int(default.GunMode == 0) @ "DECALS=" $ int(default.DecalMode == 0);
}

// The tab's Defaults button: everything but the Enable box. Everything
// removed: only the map and its movers stay.
static function Reset()
{
	local int i;

	default.RecorderMode = 0;
	default.PlayerMode = 0;
	default.BodyMode = 0;
	default.GunMode = 0;
	default.ProjMode = 0;
	default.EffectMode = 0;
	default.DecalMode = 0;
	default.PickupMode = 0;
	default.OtherMode = 0;
	for (i = 0; i < 4; i++)
	{
		default.ClassName[i] = "";
		default.ClassMode[i] = 0;
	}
}

defaultproperties
{
}
