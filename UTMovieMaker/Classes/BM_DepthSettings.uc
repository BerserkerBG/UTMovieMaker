//=============================================================================
// BM_DepthSettings - the Depth Map tab's settings: how depth maps are made, the
// depth view, and keeping the renderer as they say.
//
// A depth map is a picture of distance: each pixel says how far away what it
// shows is - for fog, depth of field, cutting things out by distance in a
// video editor. MMOpenGL makes them (its MOVIEDEPTHSET, MOVIEDEPTH
// and MOVIEDEPTHVIEW commands):
//   - in a take, one with every frame while bSaveInTakes is on (the Depth
//     map row of the Movie Maker tab's passes is the same setting):
//     <take>-Depth-000000012.png, 16 bits of grey, or .exr, the distance
//     itself in units as 32-bit floats;
//   - on the screen, while a demo plays and the Enable box (or the key) has
//     the depth view on: the world as its depth map, to set it up by eye.
// From Near to Far (in units: a player is about 78 high) the grey goes
// white to black (or the other way) on a curve: Even, Logarithmic (more
// shades near) or Inverse (most shades near, as a depth buffer keeps them).
// The distance is straight ahead (Z: what most editors' depth tools want).
// The weapon in your
// hands is left out unless asked for.
//=============================================================================
class BM_DepthSettings extends Object
	config(UTMovieMaker);

var config bool  bEnabled;      // the depth view on the screen while a demo plays
var config bool  bSaveInTakes;  // a depth map with every frame of a take
var config float Near;          // units: the grey starts here
var config float Far;           // ... and ends here
var config byte  Curve;         // 0 even, 1 logarithmic, 2 inverse
var config bool  bWhiteFar;     // white far, black near (otherwise white near)
var config byte  FileType;      // 0 16-bit PNG, 1 32-bit float EXR, 2 as the take's frames (8-bit grey in its format, video too)

var string SentSet, SentView;   // what the renderer was told last (not saved)

static function string SetCommand()
{
	local float N, F;
	local string S;

	N = FClamp(default.Near, 0.0, 65000.0);
	F = FClamp(default.Far, N + 1.0, 65536.0);
	S = "MOVIEDEPTHSET NEAR=" $ int(N) @ "FAR=" $ int(F) @ "CURVE=" $ Min(default.Curve, 2);
	if (default.bWhiteFar)
		S = S @ "WHITE=FAR";
	else
		S = S @ "WHITE=NEAR";
	if (default.FileType == 1)
		S = S @ "FILE=EXR";
	else if (default.FileType == 2)
		S = S @ "FILE=SAME";
	else
		S = S @ "FILE=PNG";
	// the first-person weapon always in it (the nearest thing: white with White is Near)
	return S @ "WEAPON=1";
}

// The depth view wanted now: never in a take with passes (each pass is what
// its row says), otherwise as the Enable box says, while a demo plays.
static function bool ViewWanted(bool bDemo)
{
	return bDemo && default.bEnabled && !class'BM_PassSettings'.default.bInTake;
}

// The renderer told, if anything has changed.
static function Sync(PlayerPawn P, bool bView)
{
	local string C;

	if (P == None)
		return;
	C = SetCommand();
	if (C != default.SentSet)
	{
		default.SentSet = C;
		P.ConsoleCommand(C);
	}
	if (bView)
		C = "MOVIEDEPTHVIEW 1";
	else
		C = "MOVIEDEPTHVIEW 0";
	if (C != default.SentView)
	{
		default.SentView = C;
		P.ConsoleCommand(C);
	}
}

// The tab's Defaults button: everything but the Enable box and Save in takes.
static function Reset()
{
	default.Near = 32.0;
	default.Far = 4096.0;
	default.Curve = 0;
	default.bWhiteFar = true;
	default.FileType = 2;
}

// True if takes save a depth map: the Depth map row is ticked.
static function bool InTakes()
{
	return default.bSaveInTakes;
}

defaultproperties
{
	Near=32.000000
	Far=4096.000000
	FileType=2
	bWhiteFar=True
}
