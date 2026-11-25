//=============================================================================
// BM_RepeaterSettings - the Repeater's settings: this class's default values,
// with a section of their own in UTMovieMaker.ini. BM_Repeater reads them every
// frame.
//=============================================================================
class BM_RepeaterSettings extends Object
	config(UTMovieMaker);

var config bool bEnabled;       // echoes on or off (the Echo Repeater tab's Enable box, and its toggle key)
var config float Count;         // how many echoes (a whole number, kept as the sliders keep numbers)
var config float Interval;      // seconds of the demo from one echo to the next
var config bool bGhost;         // echoes are drawn translucent
var config float Fade;          // each echo is this much of the one before it in brightness
var config bool bGun;           // echoes hold the gun he held
var config float Brightness;    // the whole row of echoes, times this
var config float Fatness;       // the echoes' meshes: 128 as he is, less thinner, more fatter (a whole number)
var config float EvenOut;       // how far echoes that lie over one another are turned down for it: 0 not, 1 all the way
var config bool bUnlit;         // echoes are drawn at full brightness, whatever the light
var config byte Target;         // whose echoes: 0 the recorder, 1 the player named in TargetName
var config string TargetName;   // a player's name, as the scoreboard shows it (typed, or captured from the view)
var config bool bWorldBlack;    // the world black while the echoes show (Matte's way: see BM_Matte)
var config bool bIsolate;       // ... and everyone else left out: only the echoed player and his echoes

// The numbers by number, so that the window's rows can edit them.
static function float Num(int Id)
{
	switch (Id)
	{
		case 1: return default.Count;
		case 2: return default.Interval;
		case 3: return default.Fade;
		case 4: return default.Brightness;
		case 5: return default.EvenOut;
		case 6: return default.Fatness;
	}
	return 0.0;
}

static function SetNum(int Id, float V)
{
	if (Id == 1)
		default.Count = int(V + 0.5);
	else if (Id == 2)
		default.Interval = V;
	else if (Id == 3)
		default.Fade = V;
	else if (Id == 4)
		default.Brightness = V;
	else if (Id == 5)
		default.EvenOut = V;
	else if (Id == 6)
		default.Fatness = int(V + 0.5);
}

// What BM_Repeater goes by: the settings held to what the window lets be typed,
// whatever the ini says.
static function int Echoes()
{
	return Clamp(int(default.Count + 0.5), 1, 256);
}

static function float Gap()
{
	return FClamp(default.Interval, 0.001, 2.0);
}

static function float Bright()
{
	return FClamp(default.Brightness, 0.0, 4.0);
}

// A mesh's fatness with the setting worked in: Was is the recorder's own,
// or his gun's.
static function byte Fat(byte Was)
{
	return Clamp(Was + int(default.Fatness + 0.5) - 128, 0, 255);
}

static function float Evening()
{
	return FClamp(default.EvenOut, 0.0, 2.0);
}

static function float Dim()
{
	return FClamp(default.Fade, 0.0, 1.0);
}

// The window's Defaults button: everything but the Enable box.
static function Reset()
{
	default.Count = 4.0;
	default.Interval = 0.15;
	default.bGhost = true;
	default.Fade = 0.75;
	default.bGun = false;
	default.bUnlit = false;
	default.Brightness = 1.0;
	default.EvenOut = 1.0;
	default.Fatness = 128.0;
	default.Target = 0;
	default.TargetName = "";
	default.bWorldBlack = false;
	default.bIsolate = false;
}

defaultproperties
{
	bEnabled=False
	Count=4.000000
	Interval=0.150000
	bGhost=True
	Fade=0.750000
	Brightness=1.000000
	EvenOut=1.000000
	Fatness=128.000000
}
