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
//   Clean Plate  the shot with the action taken out (Clean)
//   Custom Shaders   the picture with the custom shaders on it (Shaders), or a
//                pass for each of them, named after its file
// - each effect as its own tab sets it up - and a Depth map row, which is
// not drawn but read: the depth of the first pass, saved with it (the Depth
// tab's "Save a depth map in takes", the same setting).
//
// CUSTOM SHADERS. One that changes the picture is in the shaders' own pass or
// passes alone. One that puts something else in the place of what is in the game,
// or shakes the view, is in every pass, so that they all fit each other; and so it
// has no pass of its own either. The renderer says which is which (AskShaders).
//
// While a take with passes runs, an effect a pass wants is switched on for
// the whole take (bEnabled - so the Repeater keeps noting the recorder's
// past, which it forgets when switched off), and hidden in the frames of the
// passes that do not want it: the bHide flags, which the effects read
// (BM_Matte.Frame, BM_XRay.Paint, BM_Repeater.Frame), and bClean, which
// BM_Clean reads. MM_Core sets them and puts everything back when the take
// ends.
//=============================================================================
class BM_PassSettings extends Object
	config(UTMovieMaker);

const NumFx = 6;                    // the effect rows: 0 Main, 1 Matte, 2 X-Ray, 3 Echoes, 4 Clean, 5 Shaders

var config byte PassOn[6];          // 1: the effect row is ticked (bool arrays are not allowed)
var config bool bShadersApart;      // Custom Shaders: a pass for each, not one for all
// For the frame being drawn (not saved): the effects leave themselves out.
var bool bHideMatte, bHideXRay, bHideRep;
var bool bClean;                    // ... and the frame is a clean plate
var bool bInTake;                   // a take with passes is running
var bool bBgMatte;                  // ... and its Matte pass is drawn behind the scenes, with its first pass (MOVIEMATTEBG)
var bool bBgAlpha;                  // ... as an Alpha cutout (MOVIEMATTEBG 1 ALPHA=1): what is kept drawn as the game draws it, on transparency
// Alpha cutout: the Matte pass made with real transparency - see-through
// where nothing is kept, what is kept drawn exactly as the game draws it
// (soft sprites, glows and motion blur with their real cover). Saved with
// its alpha in PNG, QOI, TGA, MagicYUV, UTVideo, FFV1 or ProRes.
var config bool bMatteAlpha;
var int  CurSlot;                   // the slot of the pass being drawn (-1: none)
// The shaders that get a pass each (AskShaders): the numbers of their rows and the
// names of their passes.
var int    NumApart;
var int    ApartId[50];
var string ApartName[50];
// The frame tag: raised by the recorder each time it has set up the next
// frame (a pass, a step), sent to the renderer by BM_Watch as late as can be
// before the frame is drawn (MOVIEFRAMETAG). The recorder saves a frame only
// once the renderer says the frame just drawn has the tag (MOVIEREADY):
// never one drawn before its pass was all set up.
var int  FrameTag;

// Pass slots: the effect rows, and after the last of them, Custom Shaders, one more for
// each shader but the first when they get a pass each.
static function int NumSlots()
{
	return NumFx + Max(default.NumApart - 1, 0);
}

static function bool SlotOn(int s)
{
	if (s >= NumFx)
		return default.PassOn[NumFx - 1] != 0 && s < NumSlots();
	if (s < 0)
		return false;
	// The matte behind the scenes rides on the Main picture: no frame of
	// its own; and Main is drawn for it even when not saved.
	if (default.bBgMatte && s == 1)
		return false;
	if (default.bBgMatte && s == 0)
		return true;
	return default.PassOn[s] != 0;
}

// Whether a take makes passes at all: an effect row is ticked. With only
// Main Pass (or nothing) ticked, a take is one picture, with the effects as
// their tabs have them.
static function bool AnyOn()
{
	local int s;

	for (s = 1; s < NumFx; s++)
		if (default.PassOn[s] != 0)
			return true;
	return false;
}

// What slot s shows: 0 Matte, 1 X-Ray, 2 Echoes, 3 Clean, 4 Shaders.
static function bool SlotHas(int s, int e)
{
	return Min(s, NumFx - 1) == e + 1;
}

// The name a slot's files get: Main, Matte, ...
static function string RowName(int s)
{
	switch (s)
	{
		case 1: return "Matte";
		case 2: return "XRay";
		case 3: return "Echoes";
		case 4: return "Clean";
	}
	if (s < NumFx - 1)
		return "Main";
	if (default.NumApart > 0)
		return default.ApartName[Min(s - (NumFx - 1), default.NumApart - 1)];
	return "Shaders";
}

// Which of the shaders have a pass of their own now, from the top row down: those that are
// on and change the picture. None of them, and there is the one pass for all.
static function AskShaders(PlayerPawn P)
{
	local int i;
	local string S;

	default.NumApart = 0;
	if (!default.bShadersApart || default.PassOn[NumFx - 1] == 0 || P == None)
		return;
	S = " " $ P.ConsoleCommand("MOVIESHADER PAINTS") $ " ";
	class'BM_ShaderSettings'.static.Load();
	for (i = 0; i < class'BM_ShaderSettings'.default.NumRows; i++)
		if (InStr(S, " " $ class'BM_ShaderSettings'.default.Id[i] $ " ") >= 0)
		{
			default.ApartName[default.NumApart] = NameOf(class'BM_ShaderSettings'.default.File[i]);
			default.ApartId[default.NumApart] = class'BM_ShaderSettings'.default.Id[i];
			default.NumApart++;
		}
}

// The name of a shader's pass: its file's, letters and digits only, with a number when
// another pass has it.
static function string NameOf(string F)
{
	local int i;
	local string S, C, N;

	i = InStr(Caps(F), ".GLSL");
	if (i >= 0)
		F = Left(F, i);
	for (i = 0; i < Len(F) && Len(S) < 40; i++)
	{
		C = Mid(F, i, 1);
		if ((C >= "0" && C <= "9") || (Caps(C) >= "A" && Caps(C) <= "Z"))
			S = S $ C;
	}
	if (S == "")
		S = "Shader";
	N = S;
	for (i = 2; IsTaken(N); i++)
		N = S $ i;
	return N;
}

static function bool IsTaken(string N)
{
	local int i;

	for (i = 0; i < NumFx - 1; i++)
		if (N ~= RowName(i))
			return true;
	for (i = 0; i < default.NumApart; i++)
		if (N ~= default.ApartName[i])
			return true;
	return N ~= "Depth";
}

// How many passes a take makes now: the ticked rows, or one with passes off
// or no row ticked.
static function int Count()
{
	local int s, n;

	if (!AnyOn())
		return 1;
	for (s = 0; s < NumSlots(); s++)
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
	for (s = 0; s < NumSlots(); s++)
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
	default.bClean = SlotHas(s, 3);
}

// Which custom shaders change the picture in the pass being drawn, as the renderer is told
// (MOVIESHADER PASS): "0" none; in their own pass "1", all that are on, or "1 <row>", that
// one alone; "-1" not in a take with passes, where they are as their tab has them.
static function string ShadersNow()
{
	if (!default.bInTake || default.CurSlot < 0)
		return "-1";
	if (!SlotHas(default.CurSlot, 4))
		return "0";
	if (default.NumApart > 0)
		return "1" @ default.ApartId[Min(default.CurSlot - (NumFx - 1), default.NumApart - 1)];
	return "1";
}

static function HideNone()
{
	default.CurSlot = -1;
	default.bHideMatte = false;
	default.bHideXRay = false;
	default.bHideRep = false;
	default.bClean = false;
}

// Whether the first pass's own picture is to be saved: not when Main is
// drawn only for the matte behind the scenes.
static function bool SaveSlot(int s)
{
	if (s == 0 && default.bBgMatte)
		return default.PassOn[0] != 0;
	return true;
}

static function ResetPasses()
{
	local int i;

	for (i = 0; i < NumFx; i++)
		default.PassOn[i] = 0;
	default.bMatteAlpha = false;
	default.bShadersApart = false;
	// nothing ticked, the depth map neither: a take is the picture, with the
	// effects as their tabs have them; the user ticks the passes he wants
	StaticSaveConfig();
	class'BM_DepthSettings'.default.bSaveInTakes = false;
	class'BM_DepthSettings'.static.StaticSaveConfig();
}

defaultproperties
{
	CurSlot=-1
}
