//=============================================================================
// BM_PassSettings - the passes of a take (the Movie Maker tab's Passes), and
// what is hidden in the frame being drawn now.
//
// A take with passes draws every one of its frames once per pass, at the
// same moment of the demo: the world, the camera and the recorder do not
// move between them (MM_Core holds the demo, and the world all but stands).
// Each pass is saved under its own name: <take>-Main-000000012.png,
// <take>-Matte-000000012.png ..., or one video file per pass.
//
// There is a row for each effect, made a pass of its own when ticked:
//   Main         the picture as the game draws it, no effect in it
//   Alpha Matte  the matte (Matte)
//   X-Ray        the picture with X-ray (XRay)
//   Echoes       the picture with the Echo Repeater's echoes (Echoes)
//   Wireframe    the world as lines (Wire)
//   Clean Plate  the shot with the action taken out (Clean)
// - each effect as its own tab sets it up - and a Depth map row, which is
// not drawn but read: the depth of the first pass, saved with it (the Depth
// tab's "Save a depth map in takes", the same setting).
//
// While a take with passes runs, an effect a pass wants is switched on for
// the whole take (bEnabled - so the Repeater keeps noting the recorder's
// past, which it forgets when switched off), and hidden in the frames of the
// passes that do not want it: the bHide flags, which the effects read
// (BM_Matte.Frame, BM_XRay.Paint, BM_Repeater.Frame), bWire, which
// BM_WireSettings sends on, and bClean, which BM_Clean reads. MM_Core sets them and puts everything back when
// the take ends.
//=============================================================================
class BM_PassSettings extends Object
	config(UTMovieMaker);

const NumFx = 6;                    // the effect rows: 0 Main, 1 Matte, 2 X-Ray, 3 Echoes, 4 Wire, 5 Clean

var config byte FxOn[6];            // 1: the effect row is ticked (bool arrays are not allowed)
// Bloom (MMOpenGL's, set on the Render Settings tab) in the passes: 1 in a
// pass with this: 0 Main, 1 Matte, 2 X-Ray, 3 Echoes, 4 Wire, 5 Clean.
var config byte BloomIn[6];

// For the frame being drawn (not saved): the effects leave themselves out.
var bool bHideMatte, bHideXRay, bHideRep;
var bool bWire;                     // ... and the frame is drawn as wireframe
var bool bClean;                    // ... and the frame is a clean plate
var bool bInTake;                   // a take with passes is running
var bool bBgMatte;                  // ... and its Matte pass is drawn behind the scenes, with its first pass (MOVIEMATTEBG)
var bool bBgAlpha;                  // ... as an Alpha cutout (MOVIEMATTEBG 1 ALPHA=1): what is kept drawn as the game draws it, on transparency
// Alpha cutout: the Matte pass made with real transparency - see-through
// where nothing is kept, what is kept drawn exactly as the game draws it
// (soft sprites, glows and motion blur with their real cover). Saved with
// its alpha in PNG, QOI, TGA, MagicYUV, UTVideo, FFV1 or ProRes.
var config bool bMatteAlpha;
var bool bBgWire;                   // ... and its Wire pass too (MOVIEWIREBG)
var int  CurSlot;                   // the slot of the pass being drawn (-1: none)
// The frame tag: raised by the recorder each time it has set up the next
// frame (a pass, a step), sent to the renderer by BM_Watch as late as can be
// before the frame is drawn (MOVIEFRAMETAG). The recorder saves a frame only
// once the renderer says the frame just drawn has the tag (MOVIEREADY):
// never one drawn before its pass was all set up.
var int  FrameTag;

// Pass slots: 0-5 the effect rows.
static function bool SlotOn(int s)
{
	if (s < NumFx)
	{
		// The matte behind the scenes rides on the Main picture: no frame of
		// its own; and Main is drawn for it even when not saved.
		if ((default.bBgMatte && s == 1) || (default.bBgWire && s == 4))
			return false;
		if ((default.bBgMatte || default.bBgWire) && s == 0)
			return true;
		return default.FxOn[s] != 0;
	}
	return false;
}

// Whether a take makes passes at all: an effect row is ticked. With only
// Main Pass (or nothing) ticked, a take is one picture, with the effects as
// their tabs have them.
static function bool AnyOn()
{
	local int s;

	for (s = 1; s < NumFx; s++)
		if (default.FxOn[s] != 0)
			return true;
	return false;
}

// What slot s shows: 0 Matte, 1 X-Ray, 2 Echoes, 3 Wire, 4 Clean.
static function bool SlotHas(int s, int e)
{
	return s == e + 1;
}

static function string BaseName(int s)
{
	local string N;

	if (SlotHas(s, 0))
		N = "Matte";
	if (SlotHas(s, 1))
	{
		if (N != "")
			N = N $ "_";
		N = N $ "XRay";
	}
	if (SlotHas(s, 2))
	{
		if (N != "")
			N = N $ "_";
		N = N $ "Echoes";
	}
	if (SlotHas(s, 3))
	{
		if (N != "")
			N = N $ "_";
		N = N $ "Wire";
	}
	if (SlotHas(s, 4))
	{
		if (N != "")
			N = N $ "_";
		N = N $ "Clean";
	}
	if (N == "")
		N = "Main";
	return N;
}

// The name a slot's files get: Main, Matte, ...
static function string RowName(int s)
{
	return BaseName(s);
}

// How many passes a take makes now: the ticked rows, or one with passes off
// or no row ticked.
static function int Count()
{
	local int s, n;

	if (!AnyOn())
		return 1;
	for (s = 0; s < NumFx; s++)
		if (SlotOn(s))
			n++;
	return Max(n, 1);
}

// The slot of the k-th pass made (0 first), or -1: passes off, or none
// ticked (then the take is one picture, as the tabs have it).
static function int RowOf(int k)
{
	local int s;

	if (!AnyOn())
		return -1;
	for (s = 0; s < NumFx; s++)
		if (SlotOn(s))
		{
			if (k == 0)
				return s;
			k--;
		}
	return -1;
}

// Whether any pass made shows effect e (0 Matte, 1 X-Ray, 2 Echoes).
static function bool AnyWants(int e)
{
	local int k, s;

	for (k = 0; k < Count(); k++)
	{
		s = RowOf(k);
		if (s >= 0 && SlotHas(s, e))
			return true;
	}
	return false;
}

// The hide flags for the k-th pass.
static function ShowPass(int k)
{
	local int s;

	s = RowOf(k);
	default.CurSlot = s;
	if (s < 0)
	{
		HideNone();
		return;
	}
	default.bHideMatte = !SlotHas(s, 0);
	default.bHideXRay = !SlotHas(s, 1);
	default.bHideRep = !SlotHas(s, 2);
	default.bWire = SlotHas(s, 3);
	default.bClean = SlotHas(s, 4);
}

// Whether the pass being drawn has bloom (see BloomIn): -1 not in a take with passes.
static function int BloomNow()
{
	local int s, e;
	local bool bAny;

	if (!default.bInTake || default.CurSlot < 0)
		return -1;
	s = default.CurSlot;
	for (e = 0; e < 5; e++)
		if (SlotHas(s, e))
		{
			bAny = true;
			if (default.BloomIn[e + 1] == 0)
				return 0;
		}
	if (!bAny && default.BloomIn[0] == 0)
		return 0;
	return 1;
}

static function HideNone()
{
	default.CurSlot = -1;
	default.bHideMatte = false;
	default.bHideXRay = false;
	default.bHideRep = false;
	default.bWire = false;
	default.bClean = false;
}

// Whether the first pass's own picture is to be saved: not when Main is
// drawn only for the matte behind the scenes.
static function bool SaveSlot(int s)
{
	if (s == 0 && (default.bBgMatte || default.bBgWire))
		return default.FxOn[0] != 0;
	return true;
}

static function ResetPasses()
{
	local int i;

	for (i = 0; i < NumFx; i++)
		default.FxOn[i] = 0;
	default.bMatteAlpha = false;
	// nothing ticked, the depth map neither: a take is the picture, with the
	// effects as their tabs have them; the user ticks the passes he wants
	StaticSaveConfig();
	class'BM_DepthSettings'.default.bSaveInTakes = false;
	class'BM_DepthSettings'.static.StaticSaveConfig();
}

defaultproperties
{
	BloomIn(0)=1
	BloomIn(1)=0
	BloomIn(2)=1
	BloomIn(3)=1
	BloomIn(4)=1
	BloomIn(5)=1
	CurSlot=-1
}
