//=============================================================================
// BM_About - the About tab: an intro, then four sub-tabs - Quick Guide,
// The Tabs, Movie Maker and Credits.
//
// Layout is a paint cursor (PY) that each helper advances, so adding a line
// moves everything below it. Long text goes through Flow(), which wraps on
// spaces at the tab's width, so sentences are written whole and the page
// follows the window as it is resized. Every page uses Section() headings.
//
// The sub-tab shown last is remembered while the game runs (LastSub).
//
// UnrealScript limits a string literal to about 250 characters, so a long
// paragraph is several literals joined with @.
//=============================================================================
class BM_About extends UWindowDialogClientWindow;

const MARGIN = 8;      // every line starts here - no indents
const NTABS  = 4;
const TABGAP = 3;      // between two tab buttons
const MINPAD = 8;      // below this, the full labels no longer fit
const MAXPAD = 20;     // never wider than this, however much room there is
const PAGE   = "https://github.com/BerserkerBG/UTMovieMaker";
const CAMPAGE  = "https://github.com/BerserkerBG/BersCam";
const GUNSPAGE = "https://github.com/BerserkerBG/BersWeapons";

var color ColText, ColRule, ColLead;
var float PY;          // paint cursor, reset at the top of every Paint
var float Edge;        // right end of every line: the tab's width, less the scroll bar

var BM_TabButton TabBtn[4];
var string FullCap[4], ShortCap[4];
var bool   bShortCaps, bCapsSet;
var int    SubTab;     // which sub-tab is showing
var float  TabY;       // where the tab buttons sit - measured while painting
var int LastSub;                // the sub-tab open last (its class default: kept while the game runs)
var color LinkInk, LinkDown;    // a link as UWindowHTMLTextArea draws one, and while pressed
// The links on the page as it was drawn last: where they are, and where they lead.
var int NumLinks;
var float LinkX[4], LinkY[4], LinkW[4], LinkH[4];
var string LinkTo[4];

function Created()
{
	local int i;

	Super.Created();
	ColText.R = 0;   ColText.G = 0;   ColText.B = 0;
	ColRule.R = 160; ColRule.G = 160; ColRule.B = 160;
	ColLead.R = 0;   ColLead.G = 0;   ColLead.B = 100;
	LinkInk.B = 255;
	LinkDown.R = 255;
	DesiredWidth  = 300;
	DesiredHeight = 400;   // replaced by the measured height on the first paint
	Edge = FMax(200, WinWidth - 16);

	// Full labels, and the short ones used only if the full ones will not fit
	// the row - see BeforePaint, which decides by measuring.
	FullCap[0] = "Quick Guide";    ShortCap[0] = "Guide";
	FullCap[1] = "The Tabs";       ShortCap[1] = "Tabs";
	FullCap[2] = "Movie Maker";    ShortCap[2] = "Takes";
	FullCap[3] = "Credits";        ShortCap[3] = "Credits";
	for (i = 0; i < NTABS; i++)
	{
		TabBtn[i] = BM_TabButton(CreateControl(class'BM_TabButton', MARGIN, 100, 60, 16));
		TabBtn[i].SetText(FullCap[i]);
		TabBtn[i].SetFont(F_Normal);
	}
	TabY = 100;
	SetTab(Clamp(default.LastSub, 0, NTABS - 1));
}

// Show one sub-tab: its button stays pressed and bold, the others release.
function SetTab(int i)
{
	local int k;

	SubTab = i;
	for (k = 0; k < NTABS; k++)
		if (TabBtn[k] != None)
			TabBtn[k].SetStuck(k == i);
	default.LastSub = i;
}

// The width left for the labels' padding, per button, if every label is
// measured in bold - the weight the chosen tab is drawn in, so no button grows
// when it is chosen.
function float FitPad(Canvas C, bool bShort)
{
	local int i;
	local float Sum, TW, TH;

	for (i = 0; i < NTABS; i++)
	{
		if (bShort)
			TextSize(C, ShortCap[i], TW, TH);
		else
			TextSize(C, FullCap[i], TW, TH);
		Sum += TW;
	}
	return (Edge - MARGIN - Sum - (NTABS - 1) * TABGAP) / NTABS;
}

// The tabs in one row, laid out by measuring: full labels if they fit with at
// least MINPAD of padding each, otherwise the short ones. The padding is then
// shared out so the row fills the page evenly, capped at MAXPAD. The buttons
// sit under the intro, whose height is measured while painting - so they are
// placed from last frame's figure, which is the same every frame.
function BeforePaint(Canvas C, float X, float Y)
{
	local int i;
	local float Pad, TX, TW, TH;
	local bool bWantShort;

	Super.BeforePaint(C, X, Y);
	Edge = FMax(200, WinWidth - 16);
	C.Font = Root.Fonts[F_Bold];
	Pad = FitPad(C, false);
	bWantShort = (Pad < MINPAD);
	if (bWantShort)
		Pad = FitPad(C, true);
	Pad = FClamp(Pad, 2, MAXPAD);
	if (!bCapsSet || bWantShort != bShortCaps)
	{
		bCapsSet = true;
		bShortCaps = bWantShort;
		for (i = 0; i < NTABS; i++)
		{
			if (bShortCaps)
				TabBtn[i].SetText(ShortCap[i]);
			else
				TabBtn[i].SetText(FullCap[i]);
		}
	}
	TX = MARGIN;
	for (i = 0; i < NTABS; i++)
	{
		if (TabBtn[i] == None)
			continue;
		TextSize(C, TabBtn[i].Text, TW, TH);
		TabBtn[i].WinLeft  = TX;
		TabBtn[i].WinTop   = TabY;
		TabBtn[i].WinWidth = TW + Pad;
		TX += TW + Pad + TABGAP;
	}
	C.Font = Root.Fonts[F_Normal];
	if (OverLink() >= 0)
		Cursor = Root.HandCursor;
	else
		Cursor = Root.NormalCursor;
}

// The link the mouse is over, or -1.
function int OverLink()
{
	local float MX, MY;
	local int i;

	GetMouseXY(MX, MY);
	for (i = 0; i < NumLinks; i++)
		if (MX >= LinkX[i] && MX < LinkX[i] + LinkW[i] && MY >= LinkY[i] && MY < LinkY[i] + LinkH[i])
			return i;
	return -1;
}

// A link opens its page in the web browser.
function Click(float X, float Y)
{
	local int i;

	Super.Click(X, Y);
	i = OverLink();
	if (i >= 0)
		GetPlayerOwner().ConsoleCommand("start" @ LinkTo[i]);
}

// A button notifies with DE_Click, not DE_Change.
function Notify(UWindowDialogControl C, byte E)
{
	local int i;

	Super.Notify(C, E);
	if (E != DE_Click)
		return;
	for (i = 0; i < NTABS; i++)
		if (C == TabBtn[i])
			SetTab(i);
}

// ---- drawing helpers, each advancing the cursor ------------------------

// Plain text, wrapped to the page.
function Say(Canvas C, string S)
{
	Flow(C, S, 0, 0, 0);
}

// "Lead - Rest", with Lead in blue.
function Combo(Canvas C, string Lead, string Rest)
{
	Flow(C, Lead $ " - " $ Rest, 0, 0, Len(Lead));
}

// A bold, blue lead - "Recording - ...". The rest is plain black.
function BoldCombo(Canvas C, string Lead, string Rest)
{
	Flow(C, Lead $ " - " $ Rest, Len(Lead), 0, Len(Lead));
}

// A numbered step, "1. Lead - Rest": everything before the dash in bold - the
// number black, Lead blue - and the rest plain black.
function NumCombo(Canvas C, string Num, string Lead, string Rest)
{
	Flow(C, Num @ Lead $ " - " $ Rest, Len(Num) + 1 + Len(Lead), Len(Num) + 1, Len(Num) + 1 + Len(Lead));
}

// Word-wrap S across the page, each line starting at MARGIN. The first BoldEnd
// characters are bold; BlueStart..BlueEnd are blue; the rest is plain. All
// zero for plain text. Measured with TextSize, not C.StrLen: UWindow draws in
// logical units scaled by Root.GUIScale, and only TextSize measures in those.
function Flow(Canvas C, string S, int BoldEnd, int BlueStart, int BlueEnd)
{
	local string R, Line, Word, Try;
	local int p, Pos, WordStart, LineStart, TryStart;
	local float XL;

	R = S;
	Line = "";
	Pos = 0;
	LineStart = 0;
	while (R != "")
	{
		p = InStr(R, " ");
		if (p < 0)
		{
			Word = R;
			R = "";
		}
		else
		{
			Word = Left(R, p);
			R = Mid(R, p + 1);
		}
		WordStart = Pos;
		Pos += Len(Word) + 1;   // the word and the space after it
		if (Line == "")
			Try = Word;
		else
			Try = Line @ Word;
		// measured with its bold part in bold - bold is wider
		if (Line == "")
			TryStart = WordStart;
		else
			TryStart = LineStart;
		XL = LineWidth(C, Try, TryStart, BoldEnd);
		if (XL > Edge - MARGIN && Line != "")
		{
			DrawRun(C, Line, LineStart, BoldEnd, BlueStart, BlueEnd);
			PY += 16;
			Line = Word;
			LineStart = WordStart;
		}
		else
		{
			if (Line == "")
				LineStart = WordStart;
			Line = Try;
		}
	}
	if (Line != "")
	{
		DrawRun(C, Line, LineStart, BoldEnd, BlueStart, BlueEnd);
		PY += 16;
	}
}

// One line, drawn as runs of the same weight and colour. Bold and blue are
// decided per character, independently, so a run can be both. Each run is
// measured in its own font so bold text pushes the rest along. A space where
// two runs meet is moved onto the end of the earlier run, so no run starts
// with one. Byte flags, not bool: UnrealScript has no bool arrays.
function DrawRun(Canvas C, string Line, int LineStart, int BoldEnd, int BlueStart, int BlueEnd)
{
	local string Seg[8];
	local byte SegBold[8], SegBlue[8];
	local byte bB, bU;
	local int n, i, p;
	local float X, W, H;

	for (i = 0; i < Len(Line); i++)
	{
		p = LineStart + i;
		bB = 0;
		bU = 0;
		if (p < BoldEnd)
			bB = 1;
		if (p >= BlueStart && p < BlueEnd)
			bU = 1;
		if (n == 0 || (n < 8 && (bB != SegBold[n - 1] || bU != SegBlue[n - 1])))
		{
			Seg[n] = "";
			SegBold[n] = bB;
			SegBlue[n] = bU;
			n++;
		}
		Seg[n - 1] = Seg[n - 1] $ Mid(Line, i, 1);
	}
	for (i = 1; i < n; i++)
	{
		if (Left(Seg[i], 1) == " " && Seg[i - 1] != "")
		{
			Seg[i - 1] = Seg[i - 1] $ " ";
			Seg[i] = Mid(Seg[i], 1);
		}
	}
	X = MARGIN;
	for (i = 0; i < n; i++)
	{
		if (Seg[i] == "")
			continue;
		if (SegBold[i] == 1)
			C.Font = Root.Fonts[F_Bold];
		else
			C.Font = Root.Fonts[F_Normal];
		if (SegBlue[i] == 1)
			C.DrawColor = ColLead;
		else
			C.DrawColor = ColText;
		ClipText(C, X, PY, Seg[i]);
		TextSize(C, Seg[i], W, H);
		X += W;
	}
	C.Font = Root.Fonts[F_Normal];
	C.DrawColor = ColText;
}

// A line's width with its bold part measured in bold - what Flow wraps by.
function float LineWidth(Canvas C, string Line, int LineStart, int BoldEnd)
{
	local int k;
	local float W1, W2, H;

	k = Clamp(BoldEnd - LineStart, 0, Len(Line));
	if (k > 0)
	{
		C.Font = Root.Fonts[F_Bold];
		TextSize(C, Left(Line, k), W1, H);
	}
	if (k < Len(Line))
	{
		C.Font = Root.Fonts[F_Normal];
		TextSize(C, Mid(Line, k), W2, H);
	}
	C.Font = Root.Fonts[F_Normal];
	return W1 + W2;
}

function Head(Canvas C, string S)
{
	C.Font = Root.Fonts[F_Bold];
	ClipText(C, MARGIN, PY, S);
	C.Font = Root.Fonts[F_Normal];
	PY += 20;
}

// Lead and an address as a link, drawn and underlined as the game's HTML text
// draws one.
function PageLink(Canvas C, string Lead, string To)
{
	local float W, H;
	local int i;

	C.Font = Root.Fonts[F_Normal];
	C.DrawColor = ColText;
	if (Lead != "")
	{
		ClipText(C, MARGIN, PY, Lead $ " ");
		TextSize(C, Lead $ " ", W, H);
	}
	if (NumLinks < ArrayCount(LinkX))
	{
		i = NumLinks++;
		LinkX[i] = MARGIN + W;
		LinkY[i] = PY;
		LinkTo[i] = To;
		TextSize(C, To, LinkW[i], LinkH[i]);
		if (OverLink() == i && bMouseDown)
			C.DrawColor = LinkDown;
		else
			C.DrawColor = LinkInk;
		ClipText(C, LinkX[i], PY, To);
		DrawStretchedTexture(C, LinkX[i], PY + LinkH[i] - 1, LinkW[i], 1, Texture'UWindow.WhiteTexture');
	}
	C.DrawColor = ColText;
	PY += 16;
}

// A bold heading with a divider under it.
function Section(Canvas C, string S)
{
	C.Font = Root.Fonts[F_Bold];
	ClipText(C, MARGIN, PY, S);
	C.Font = Root.Fonts[F_Normal];
	PY += 15;
	Divider(C);
	PY += 5;
}

function Divider(Canvas C)
{
	C.DrawColor = ColRule;
	DrawStretchedTexture(C, MARGIN, PY, Edge - MARGIN, 1, Texture'UWindow.WhiteTexture');
	C.DrawColor = ColText;
}

function Gap()
{
	PY += 10;
}

// ---- the page ----------------------------------------------------------

function Paint(Canvas C, float X, float Y)
{
	Super.Paint(C, X, Y);
	C.Font = Root.Fonts[F_Normal];
	C.DrawColor = ColText;
	PY = 8;
	NumLinks = 0;

	Head(C, class'BM_Window'.default.WindowTitle);
	PageLink(C, "GitHub Page", PAGE);
	Gap();
	Say(C, "UTMovieMaker is made for filming high-quality footage from demos with the purpose of movie making. It renders every single frame without drops, so the game may run slower than real time while"
		@ "filming. In return, no frame is ever dropped and the footage is perfectly smooth. The full toolset works only with demo play (using Demo Manager/udemo). Live games can be recorded as well."
		@ "UTMovieMaker comes with its own renderer (MMOpenGL) and audio driver (MMOpenAL). This mod requires you to have both of them running in order for it to work."
		@ "It works together with BersCam for camera paths and BersWeapons for the weapons in first person.");
	Gap();

	// the tabs go here; remember where, for BeforePaint
	TabY = PY;
	if (SubTab < 0 || SubTab >= NTABS)
		SubTab = 0;
	PY += 18;
	Divider(C);
	PY += 12;

	switch (SubTab)
	{
		case 0: PaintGuide(C);     break;
		case 1: PaintEffects(C);   break;
		case 2: PaintRecording(C); break;
		case 3: PaintCredits(C);   break;
	}

	// The page is as tall as it turned out to be. The scrolling client reads
	// DesiredHeight every frame, so adding a line above needs no arithmetic.
	DesiredHeight = PY + 12;
}

// The first read: from installing to the first take.
function PaintGuide(Canvas C)
{
	Section(C, "Your first take");
	Say(C, "Before you start, make sure MMOpenGL is your renderer and MMOpenAL your audio driver (Preferences, then restart the game).");
	Gap();
	NumCombo(C, "1.", "Play a demo", "Play a demo using the Demo Manager (udemo).");
	NumCombo(C, "2.", "Open this window", "From the Mod menu, or with the Open UTMM key set on the Movie Maker tab.");
	NumCombo(C, "3.", "Choose your settings", "On the Movie Maker tab, set the frame rate, output format and resolution. Turn on motion blur or any other effects you want.");
	NumCombo(C, "4.", "Decide from where you want to start recording", "A recording begins at the point where the demo is. Use the timeline at the bottom of this window to go there.");
	NumCombo(C, "5.", "Start Recording", "Press Start Recording button or use your Record keybind. The window automatically closes. Press the button/keybind again to stop.");
	NumCombo(C, "6.", "Where to find your recordings", "The default path for saving your recordings is in UnrealTournament/MovieMakerRecordings, unless you specified a different path.");
	Gap();
	Section(C, "Good to know");
	Say(C, "Hover over any setting to read what it does in the help bar at the bottom of the window.");
	Gap();
	Say(C, "UTMovieMaker's settings are saved in System\\UTMovieMaker.ini, and the renderer's and audio driver's settings in System\\UnrealTournament.ini.");
	Gap();
	Section(C, "The timeline");
	Say(C, "While a demo plays, the bottom of the window shows its timeline. Click or drag to seek, pause, or jump back and forward 10 seconds. With BersCam installed there are also Play Camera and Seek Point 1, and its camera path"
		@ "appears on the timeline as an orange line.");
	Gap();
	Section(C, "Works with");
	BoldCombo(C, "BersCam", "Camera paths for demos. A recording can stop where the path ends, and BersCam's markers, HUD and messages stay on your screen but out of your footage.");
	PageLink(C, "", CAMPAGE);
	Gap();
	BoldCombo(C, "BersWeapons", "Your own weapon models, positions and weapon sway in first person, in games and in demos. A recording shows the weapons just as you see them.");
	PageLink(C, "", GUNSPAGE);
}

// One line per tab of the window.
function PaintEffects(Canvas C)
{
	Section(C, "The tabs");
	BoldCombo(C, "Movie Maker", "The recorder: frame rate, output format, resolution, motion blur, demo smoothing, record passes and the on-screen recording text.");
	Gap();
	Section(C, "Render Settings");
	Say(C, "Change how the game looks and sounds, on screen and in every recording.");
	BoldCombo(C, "Video Settings", "Antialiasing, gamma, lighting and colour grading. The colours change the game's picture and leave UT's menus and windows alone.");
	Gap();
	BoldCombo(C, "Audio Settings", "Headphone or speaker mixing, volumes, music and reverb.");
	Gap();
	Section(C, "Compositing: udemo Matte");
	Say(C, "Tools for compositing in your video editor. A check mark on a tab shows that something in it is switched on.");
	BoldCombo(C, "Alpha Matte", "A black and white mask of the players, or the players on a transparent background (Alpha cutout).");
	Gap();
	BoldCombo(C, "Depth Map", "How far away everything is, for fog, depth of field or cutting out by distance. Can also be viewed on screen.");
	Gap();
	BoldCombo(C, "Clean Plate", "Shows the world as a clean plate (empty map without actors).");
	Gap();
	Section(C, "Compositing: udemo Effects");
	Say(C, "These change the picture itself.");
	BoldCombo(C, "X-Ray", "Shows players and anything else you choose through walls, as they are, in a colour, or as a ghost outline.");
	Gap();
	BoldCombo(C, "Echo Repeater", "Trails the demo's recorder with echoes, each showing where he was a little earlier.");
	Gap();
	Section(C, "Compositing: Custom Shaders");
	Say(C, "Shaders that change the picture, or what is in it. Every row is one of them, and the top row lies on top of the others. Settings opens a window with everything a shader lets you change. These come with UTMovieMaker.");
	BoldCombo(C, "Bloom", "Glow around bright parts of the picture, in up to three layers.");
	Gap();
	BoldCombo(C, "Cinematic", "The colours of a film, with dark corners, grain and black bars.");
	Gap();
	BoldCombo(C, "Mesh Replacer", "Shows a mesh or a player as another mesh, with textures of yours if you like.");
	Gap();
	BoldCombo(C, "Screen Shake", "The camera shakes when something blows up, as hard as you like for each weapon.");
	Gap();
	BoldCombo(C, "Shockwaves", "Explosions and combos send a wave through the air that bends what is behind it.");
	Gap();
	BoldCombo(C, "Skybox Replacer", "Shows a 360 degree picture of yours as the sky, or changes the look of the level's own.");
	Gap();
	BoldCombo(C, "Texture Replacer", "Shows a texture as a picture of yours or as another texture.");
	Gap();
	BoldCombo(C, "Wireframe", "Draws the world as lines and plain surfaces, with colours for floors, walls, ceilings, players and items.");
	Gap();
	Say(C, "Put your own into System/MMOpenGL/CustomShaders. The ReadMe in that folder tells how to write one. Shaders work in demos and in a game of your own, never online.");
	Gap();
	Section(C, "Extras");
	Say(C, "How demos play. World float keeps a demo from ending, a pause stays when the menu closes, seek messages stay off the screen, the match clock is right after a seek,"
		@ "NPLoader stays quiet, IG+ players keep their animations in pauses and recordings, and the mouse stays in the game while paused. Which buttons are under the timeline and whether BersCam is recorded are here too.");
	Gap();
	Section(C, "Enable vs Record passes");
	Say(C, "Each matte and effect has an Enable box: enabled, it shows on screen and in the recording. To save one as a separate file instead, tick it under Record passes on the Movie Maker tab. Every pass is"
		@ "drawn at the same moment, so they line up frame for frame, but each one adds recording time. Custom shaders have a pass as well, or one each. Record passes, mattes and effects work in demos only.");
	Gap();
	Say(C, "The Toggle keybind on a tab switches its matte or effect on and off, and every row under Custom Shaders has a key of its own.");
}

// The Movie Maker tab, section by section.
function PaintRecording(Canvas C)
{
	Section(C, "Recording");
	BoldCombo(C, "Frames per second", "How many frames each second of footage has. Higher = smoother footage, but slower to record.");
	BoldCombo(C, "Recording speed", "Fast as possible renders as quickly as your PC can. Real time never runs faster than the footage itself, which can keep your PC cooler and quieter.");
	BoldCombo(C, "Use all hardware resources", "Records as fast as your computer's hardware resources can handle. Your computer may feel slower until the recording ends.");
	BoldCombo(C, "Stop recording", "Choose when recording ends on its own: when the demo ends, when the BersCam camera path ends, after a set length, or only when you stop it. \"Hold\" adds extra seconds at the end.");
	Gap();
	Section(C, "Output");
	BoldCombo(C, "Output Format", "Video or images. Lossless and near lossless formats keep full quality for editing (MagicYUV, UT Video, FFV1, PNG, ProRes, DNxHR). Small formats (H.264, H.265, MPEG-4) make small files for sharing.");
	BoldCombo(C, "Quality", "For formats that compress, like JPG and .mp4. Higher = better and bigger. Around 90 is hard to tell from lossless.");
	BoldCombo(C, "Resolution", "Record at the game's resolution, or at any size and aspect ratio you choose, for example 4K on a 1440p screen. Works in demos and in live recordings while playing or spectating.");
	BoldCombo(C, "HUD Lock", "Lock the scaling of all HUD elements when using higher custom resolutions than your game resolution.");
	BoldCombo(C, "Record sound", "Saves the game's sound with your footage, inside the video or as a separate .wav file. It stays in sync even when recording is slower than real time. Needs MMOpenAL.");
	BoldCombo(C, "Demo music timing", "Controls which section to play when filming demos.");
	BoldCombo(C, "Hear sound while recording demo takes", "Plays the sound on your speakers as you record. It may stutter, since recording isn't real time, but the saved sound is perfect.");
	BoldCombo(C, "Output Name", "Names each recording and its folder. Codes: L = demo name, Y = year, M = month, D = day, H = hour, O = minute, S = second. Left empty: Capture1, Capture2...");
	BoldCombo(C, "Output Folder", "Where recordings are saved. Default: UnrealTournament\\MovieMakerRecordings. Open opens it in File Manager/Explorer.");
	Gap();
	Section(C, "Motion Blur (Demos only)");
	Say(C, "Blurs movement the way a film camera does. Each frame is rendered several times at slightly different moments, and the pictures are blended.");
	BoldCombo(C, "Pictures a frame", "How many pictures are blended into each frame. More = smoother blur, but slower. 10 to 20 is enough with Motion-vector fill.");
	BoldCombo(C, "Motion-vector fill", "Smooths the blur between pictures, so fast movement is one streak instead of separate copies. Lets you use fewer Pictures.");
	BoldCombo(C, "Shutter", "How long the shutter stays open. 180 is the standard film look, 360 is the longest blur, lower is sharper. The default is 200.");
	BoldCombo(C, "Shutter shape", "How the pictures are weighted across the shutter: Even, Soft ends, Bell (strongest in the middle), Fading trail (newest strongest) or Wide gaussian.");
	BoldCombo(C, "Frame blending", "How the pictures are combined. Picture: a plain average. Light: bright things smear brighter, like a camera sensor. Gamma: you set the amount.");
	BoldCombo(C, "Gamma", "Used when Frame blending is set to Gamma. Higher = brighter things dominate the blur more.");
	Gap();
	Section(C, "Demo Smoothing");
	Say(C, "Demos store movement in small steps, so it can look jerky, most of all in slow motion. Smoothing fixes this, on screen and in recordings alike.");
	BoldCombo(C, "Smooth the recorder", "Only for the player who recorded the demo. The next six belong to it.");
	BoldCombo(C, "Frames behind", "How far behind the newest data the view is shown (1 to 4). More = smoother, less = closer to the original.");
	BoldCombo(C, "Movement", "Smooths movement between demo steps, and keeps the player on lifts.");
	BoldCombo(C, "Smooth steps", "Removes the jerkiness when walking on stairs. Needs Movement.");
	BoldCombo(C, "Steady eye height", "Keeps the camera height still when he fires, dodges or lands. Needs Movement.");
	BoldCombo(C, "Rotation", "Smooths aim and body turning.");
	BoldCombo(C, "Remove view roll", "Keeps the view level when he fires or gets hit.");
	BoldCombo(C, "Smooth everyone else", "Everyone but the recorder moves and turns evenly. In a demo recorded by a server that is every player. Strength sets how much uneven movement is smoothed out.");
	BoldCombo(C, "Smooth animations", "The animations of players and weapons go from pose to pose in curves instead of straight lines. You see it best in slow motion.");
	BoldCombo(C, "Smooth effects", "Explosions, smoke, shock balls and other animated sprites fade from one picture to the next instead of jumping.");
	Gap();
	Section(C, "NPLoader in demos");
	Say(C, "Demos recorded on servers with NPLoader can minimise the game to offer installing packages. With Silence NPLoader in demos ticked (Extras tab, on by default), UTMovieMaker silences this while a demo plays," @ "so your recording isn't interrupted. Seeking back is safe.");
	Gap();
	Section(C, "Disk space");
	Say(C, "Recording stops when 1 GB is left on the disk (by default).");
}

// Who made what this is built on.
function PaintCredits(Canvas C)
{
	Section(C, "UTMovieMaker");
	BoldCombo(C, "Berserker", "the mod, and the movie-making modifications in MMOpenGL and MMOpenAL.");
	BoldCombo(C, "Xclusive", "UdemoMR, a proof of concept that recorded demos frame by frame and ultimately became the inspiration for UTMovieMaker.");
	Gap();
	Section(C, "MMOpenGL");
	Say(C, "Built on OldUnreal's OpenGL renderer for UT 469.");
	BoldCombo(C, "Fernando \"Higor\" Velazquez (CacoFFF)", "the 469 OpenGL renderer.");
	BoldCombo(C, "Chris Dohnal", "UTGLR, the renderer it grew from.");
	BoldCombo(C, "Daniel Vogel", "the original UT OpenGL renderer.");
	Combo(C, "Further work", "Smirftsch / OldUnreal, Stijn Volckaert, NitroGL, Leonhard Gruenschloss.");
	Gap();
	Section(C, "MMOpenAL");
	Say(C, "Built on OldUnreal's ALAudio.");
	Combo(C, "By", "Jochen \"Smirftsch\" Gornitz, Sebastian \"Hanfling\" Kaufel, Fernando \"Higor\" Velazquez, Joseph I. Valenzuela.");
	Gap();
	Section(C, "Unreal Tournament");
	Combo(C, "Unreal Tournament", "Epic Games.");
	Combo(C, "The 469 patch and SDK", "OldUnreal.");
	Gap();
	Section(C, "Third-party");
	Combo(C, "FFmpeg", "video files (LGPL 2.1 or later).");
	Combo(C, "OpenAL Soft", "sound, as shipped with UT 469.");
	Combo(C, "Ogg / Vorbis", "Xiph.org.");
	Combo(C, "fpng, QOI, stb_image, tinyexr", "image saving, the sky and the pictures of custom shaders.");
	Combo(C, "GLM, nv-codec-headers, AMF headers, libva", "maths, NVIDIA, AMD and VA-API video encoding.");
}

defaultproperties
{
}
