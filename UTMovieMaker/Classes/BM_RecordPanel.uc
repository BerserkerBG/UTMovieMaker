//=============================================================================
// BM_RecordPanel - the Movie Maker tab: takes of the demo, frame by frame (see
// MM_Core for how a take is made).
//
// Takes are made with the MMOpenGL renderer only (its take clock,
// texture clock and frame saving are what make them exact): with any other
// renderer the tab says so in red where the next take's name would be, and
// what a take needs is locked. Then the key that opens the window, and the
// button and key that start and stop a take; Recording: the frame rate, the
// take's speed and when it stops; Output: what the frames are saved as and
// where. The settings are MM_Core's, in UTMovieMaker.ini. (Rows are laid
// out by BM_Kit: name, list, number box, slider; SameLine puts more on one.)
//
// And the recorder's smoothing (BM_RecSmooth's settings): on or off, how many of
// the demo's frames behind he is shown, and its five parts. It works whenever a
// demo plays, in a take or not, with any renderer. And the other players', the
// animations' and the effects' (BM_Core.PlayersFrame), which MMOpenGL does.
//
// Outside a demo the same button and key make a live recording: the
// renderer records the game as it is played, into one video file with its
// sound (MOVIELIVE), with the folder, name, video format, frame rate and
// quality set here.
//
// Starting a take from here closes the window and the menu: nothing is
// captured while the menu is up, so the take would otherwise sit still
// until it was closed by hand.
//=============================================================================
class BM_RecordPanel extends BM_Kit;

const ResBoxW = 44;         // the resolution's boxes (no spinner)
const MaxPathW = 420;       // the name and folder boxes grow with the window up to this

var string LibsSay;              // what the renderer says of its video libraries (MOVIECAPTURE LIBS)
var bool bHasAudio;             // the game's audio device is MMOpenAL (asked with the renderer)
var bool bLive;                 // the renderer makes a live recording (MOVIELIVE)
var string LiveSent;            // the live options last given to the renderer
var float NoteScale, NoteTop;   // the renderer's NoteScale and NoteTop (read with LIBS)
var bool bNoteOn;               // and its NoteOn
var UWindowCheckbox CbNote;
var UWindowSmallButton BStart, BDefaults, BOpen;
var string OpenSaid;            // what Open found, shown in place of the next take's folder for a while
var int OpenSaidFrames;
var UWindowCheckbox CbBlur, CbFill, CbHear, CbUnpause, CbHudLock, CbAll;
var UWindowCheckbox CbSmooth, CbMove, CbRot, CbSteps, CbSteady, CbNoRoll, CbPlayers, CbAnims, CbFx;
// Passes (BM_PassSettings): a row for each effect, and the Depth map row.
var UWindowCheckbox FxBox[7], CbCutout;
var UWindowLabelControl CutoutNote;   // beside Alpha cutout, when the format picked keeps no alpha (its help names those that do)
var BM_LockCombo DepthFile, ApartBox;
var UWindowLabelControl ApartNote;    // beside Separate: the passes it makes
var UWindowLabelControl PassInfo;
var UWindowLabelControl PathLabel, Next, NextIn, NameLabel, NameCodes;
var BM_Edit PathBox, NameBox;
var BM_Edit ResWBox, ResHBox;
var UWindowLabelControl ResX, Ratio;
var UWindowLabelControl RecNow;   // Start Recording's label
var string Renderer;        // what the renderer said of the next take; "" if it is not ours
var int AskWait;            // frames until the renderer is asked again
var string NextInText;      // the folder the next take goes into, in full

function Created()
{
	Super.Created();
	class'MM_Core'.static.SettleFormat(GetPlayerOwner());

	AddKeyRow(5, "Opens this window.", "Open UTMM window");
	AddKeyRow(3, "Starts/stops recording.", "Record Keybind");
	// Start Recording, under the keybinds and as wide (see BeforePaint), its
	// label in their column
	NextY -= 2;
	RecNow = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 90, 14));
	RecNow.SetFont(F_Normal);
	RecNow.SetText("Record now");
	RecNow.bAcceptsFocus = False;
	RecNow.SetHelpText("Start/Stop recording");
	BStart = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 100, NextY, 130, 16));
	BStart.SetText("Start Recording");
	BStart.SetFont(F_Normal);
	BStart.SetHelpText("Start/Stop recording");
	BStart.bAcceptsFocus = False;
	NextY += 22;

	AddHead("Recording");
	AddRow(1, "Frames per second", 1.0, 240.0, 1.0, 1000.0,
		"Specify the framerate of the output.", true);
	SetWhole(1, 1);
	AddPick(2, "Recording speed", "Fast as possible|Real time",
		"(Demos) It limits how fast the game runs while recording. Real time: the recording process attempts to run the game in real time. Fast as possible: no limit, as fast as your PC can handle.");
	CbAll = AddCheck("Use all hardware resources",
		"Records as fast as your computer's hardware resources can handle. Your computer may feel slower until the recording ends.");
	AddPick(7, "Stop recording", "When demo ends|When BersCam path ends|After a set length|Only when I stop it",
		"(Demos) Set a condition to automatically stop recording. It can also work with BersCam mod.");
	SameLine();
	AddRow(10, "Hold (s)", 0.0, 60.0, 0.0, 3600.0,
		"Extra time added to your stop recording condition in seconds.", true);
	SetWhole(10, 1);
	SetBoxWidth(10, 36);
	SameLine();
	AddRow(11, "Length (s)", 1.0, 600.0, 1.0, 36000.0,
		"Stops recording after this many seconds.", true);
	SetWhole(11, 1);
	SetBoxWidth(11, 44);
	CbUnpause = AddCheck("Unpause when recording starts",
		"A paused demo, or a paused single-player game, plays as soon as recording starts. Off: recording starts while it stays paused.");

	AddHead("Output");
	AddPick(1, "Output Format", "MPEG-4 video (.mp4)"
		$ "|H.264 video, NVIDIA (.mp4)|H.265 video, NVIDIA (.mp4)|AV1 video, NVIDIA RTX 40+ (.mp4)"
		$ "|H.264 video, AMD/Intel (.mp4)|H.265 video, AMD/Intel (.mp4)|AV1 video, AMD 7000+/Intel Arc (.mp4)"
		$ "|MagicYUV video (.avi)|UT Video video (.avi)|FFV1 video (.mkv)|ProRes 4444 video (.mov)|DNxHR 444 video (.mov)|H.264 video (.mp4)|H.265 video (.mp4)"
		$ "|PNG images|JPG images",
		"Specify the Video codec or Image format as the final output.");
	PickW[NumPicks - 1] = 220;   // the one wide list: its names are long
	AddRow(2, "Quality", 1.0, 100.0, 1.0, 100.0,
		"Control the quality of the output, if the format supports it. Higher quality = bigger file size.");
	RowById(2).Quantum = 1.0;
	SetWhole(2, 1);
	AddPick(10, "Resolution", "Use game resolution|Custom",
		"You can record at any custom resolution and ratio, in demos and while playing or spectating. While recording, the window shows the picture fitted in.");
	PickW[NumPicks - 1] = 120;   // narrower: the size boxes follow it
	ResWBox = NumBox(LastY, "W");
	ResX = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 260, LastY + 2, 10, 14));
	ResX.SetFont(F_Normal);
	ResX.SetText("x");
	ResX.bAcceptsFocus = False;
	ResHBox = NumBox(LastY, "H");
	Ratio = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 260, LastY + 2, 60, 14));
	Ratio.SetFont(F_Normal);
	Ratio.SetHelpText("Resolution ratio: width to height.");
	Ratio.bAcceptsFocus = False;
	// HUD Lock, with its scaling beside it, in the lists' column
	CbHudLock = AddCheck("HUD Lock",
		"Lock the scaling of all HUD elements when using higher custom resolutions than your game resolution.");
	SameLine();
	AddPick(12, "", "Smooth|Crisp|Nearest neighbour",
		"Lock the scaling of all HUD elements when using higher custom resolutions than your game resolution.");
	PickW[NumPicks - 1] = 120;
	AddPick(11, "Record sound", "Off|Inside video|Separate .wav file",
		"Record game sounds along with your video/image output. Needs MMOpenAL.");
	PickW[NumPicks - 1] = 120;
	AddPick(13, "Demo music timing", "Off|Demo clock|Match time|Start over",
		"Controls which section to play when filming demos.");
	PickW[NumPicks - 1] = 120;
	CbHear = AddCheck("Hear sound while recording demo takes",
		"Hear limited sound feedback while filming demos. Live preview might sound strange, but output will be perfect.");
	// Output Name: the take's name, as a pattern with codes (see MM_Core.CapturePattern)
	NameLabel = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 60, 14));
	NameLabel.SetFont(F_Normal);
	NameLabel.SetText("Output Name");
	NameLabel.bAcceptsFocus = False;
	NameBox = BM_Edit(CreateControl(class'BM_Edit', 70, NextY, 200, 16));
	NameBox.SetFont(F_Normal);
	NameBox.SetNumber(false);
	NameBox.SetMaxLength(60);
	NameBox.EditBoxWidth = 200;
	NameBox.SetHelpText("Specify the output file name format for recordings.");
	NameBox.bAcceptsFocus = False;   // until its box is clicked (see BM_EditBox)
	NameLabel.SetHelpText(NameBox.HelpText);
	NextY += 18;
	NameCodes = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 70, NextY, 400, 14));
	NameCodes.SetFont(F_Normal);
	NameCodes.SetText("L level   Y year   M month   D day   H hour   O min   S sec");
	NameCodes.SetHelpText(NameBox.HelpText);
	NameCodes.bAcceptsFocus = False;
	NextY += 18;
	PathLabel = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY + 2, 60, 14));
	PathLabel.SetFont(F_Normal);
	PathLabel.SetText("Output Folder");
	PathLabel.bAcceptsFocus = False;
	PathBox = BM_Edit(CreateControl(class'BM_Edit', 70, NextY, 200, 16));
	PathBox.SetFont(F_Normal);
	PathBox.SetNumber(false);
	PathBox.SetMaxLength(240);
	PathBox.EditBoxWidth = 200;
	PathBox.SetHelpText("Specify the output path location for saving recordings.");
	PathBox.bAcceptsFocus = False;   // until its box is clicked (see BM_EditBox)
	PathLabel.SetHelpText(PathBox.HelpText);
	// Open: the folder in Explorer (the renderer opens it: MOVIECAPTURE OPEN)
	BOpen = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 274, NextY, 50, 16));
	BOpen.SetText("Open");
	BOpen.SetFont(F_Normal);
	BOpen.SetHelpText("Opens the output folder in File Manager/Explorer");
	BOpen.bAcceptsFocus = False;
	NextY += 20;
	Next = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 200, 14));
	Next.SetFont(F_Normal);
	Next.bAcceptsFocus = False;
	NextY += 14;
	NextIn = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 200, 14));
	NextIn.SetFont(F_Normal);
	NextIn.bAcceptsFocus = False;
	NextY += 16;

	AddHead("Motion Blur (Demos only)");
	CbBlur = AddCheck("Motion blur",
		"Enable motion blur when filming demos.");
	CbFill = AddCheck("Motion-vector fill",
		"Fills the gaps between Pictures by smearing each one along its motion. You can use fewer Pictures for smoother motion.");
	AddRow(5, "Pictures a frame", 2.0, 64.0, 2.0, 64.0,
		"Number of pictures blended into each frame. More = smoother blur, but slower recording.");
	RowById(5).Quantum = 1.0;
	SetWhole(5, 1);
	AddRow(6, "Shutter (degrees)", 1.0, 360.0, 1.0, 360.0,
		"Controls the length of the motion blur. Higher = longer blur. Lower = shorter blur.");
	RowById(6).Quantum = 1.0;
	SetWhole(6, 1);
	AddPick(5, "Shutter shape", "Soft ends|Bell|Even|Fading trail|Wide gaussian",
		"Controls the shape of the motion blur trail.");
	AddPick(8, "Frame blending", "Picture|Light|Gamma",
		"Controls how frames are blended into the motion blur.");
	AddRow(12, "Gamma", 1.0, 10.0, 1.0, 10.0,
		"Gamma used when Frame blending is set to Gamma. Higher = brighter pixels dominate the blur.");

	AddHead("Demo Smoothing");
	CbSmooth = AddCheck("Smooth the recorder",
		"Enable demo smoothing, only for the player that recorded the demo.");
	SameLine();
	AddRow(3, "Frames behind", 1.0, 4.0, 1.0, 4.0,
		"Specify the frame delay for smoothing to work. 1-4 frames max allowed, default is 3. More frame delay makes the gameplay smoother, less frame delay is closer to the original, but may result in choppy"
		@ "playback.", true);
	// grouped: what goes with Movement on its line, with Rotation on the next
	CbMove = AddCheck("Movement", "Player moves smoothly between demo frames and stays on lifts.");
	CheckColumn(CbMove, 110);
	SameLine();
	CbSteps = AddCheck("Smooth steps", "Smooth first person movement while walking on stairs. Needs Movement.");
	CheckColumn(CbSteps, 120);
	SameLine();
	CbSteady = AddCheck("Steady eye height", "No dip in the POV when firing weapons, dodges or landing. Needs Movement.");
	CbRot = AddCheck("Rotation", "Aim and body turn smoothly.");
	CheckColumn(CbRot, 110);
	SameLine();
	CbNoRoll = AddCheck("Remove view roll", "The POV stays still when he fires or gets hit.");
	CbPlayers = AddCheck("Smooth everyone else",
		"All other players (in server demos, everyone) move and turn evenly. Requires MMOpenGL.");
	SameLine();
	AddRow(15, "Strength", 0.0, 100.0, 0.0, 100.0,
		"How much uneven movement is smoothed out. Higher values can round off quick moves.");
	RowById(15).Quantum = 1.0;
	SetWhole(15, 1);
	CbAnims = AddCheck("Smooth animations",
		"Players and weapons flow from pose to pose, best seen in slow motion. Requires MMOpenGL.");
	CheckColumn(CbAnims, 110);
	SameLine();
	CbFx = AddCheck("Smooth effects",
		"Explosions, smoke and shock balls fade from one picture to the next. Requires MMOpenGL.");

	AddPasses();

	// MMOpenGL's notes (MOVIENOTE): its NoteOn, NoteScale and NoteTop
	AddHead("On-screen recording text");
	CbNote = AddCheck("Enable on-screen recording text",
		"Recording status displayed while recording. This status text will not be captured in the final output.");
	AddRow(13, "Text size", 0.5, 2.0, 0.5, 2.0,
		"Control the text size of the recording status display.");
	AddRow(14, "Text from top (%)", 0.0, 90.0, 0.0, 90.0,
		"Offset the text display location vertically (up/down).");
	SetWhole(14, 1);
	NextY += 4;

	BDefaults = AddButton("Reset to Defaults",
		"Reset to default settings on the current tab.");
	Built();
}

// The Output Folder in Explorer: the renderer opens it (and makes it first
// if it is not there), as its takes would find it.
function OpenFolder()
{
	local string P, S;

	if (GetPlayerOwner() == None || BOpen.bDisabled)
		return;
	P = class'MM_Core'.default.CapturePath;
	if (P == "")
		P = "..\\MovieMakerRecordings";
	S = GetPlayerOwner().ConsoleCommand("MOVIECAPTURE OPEN PATH=\"" $ P $ "\"");
	if (InStr(class'MM_Core'.static.Said(S), "no folder") == 0)
	{
		OpenSaid = "No output folder yet: your first recording makes it.";
		OpenSaidFrames = 300;
	}
	else if (InStr(class'MM_Core'.static.Said(S), "opened") != 0)
		Log("UTMOVIEMAKER: open folder:" @ S);
}

// A box for a whole number, on the line at Y (placed in BeforePaint), with
// a grey letter at its right end saying which it is.
function BM_Edit NumBox(float Y, string Hint)
{
	local BM_Edit E;

	E = BM_Edit(CreateControl(class'BM_Edit', 200, Y, ResBoxW, 16));
	E.SetFont(F_Normal);
	E.SetNumber(true);
	E.SetMaxLength(5);
	E.EditBoxWidth = ResBoxW;
	E.SetHint(Hint);
	E.SpinStep = 0;   // typed only: the whole box is for the number
	E.SetHelpText("Output resolution (width x height).");
	E.bAcceptsFocus = False;
	return E;
}

// The Passes section: a box for each pass (FxBox by BM_PassSettings' order,
// the depth map 6), shown in the order PassOrder gives.
function AddPasses()
{
	local int k, r;
	local string Words[7], Helps[7];

	AddHead("Record passes (Demos only)");
	Words[0] = "Main Pass";
	Words[1] = "Alpha Matte";
	Words[2] = "X-Ray";
	Words[3] = "Echoes";
	Words[4] = "Clean Plate";
	Words[5] = "Custom Shaders";
	Words[6] = "Depth Map";
	Helps[0] = "The normal game picture. Each ticked pass is saved separately and adds recording time.";
	Helps[1] = "Black and white matte of the players, using the Alpha Matte tab settings.";
	Helps[2] = "The picture with X-Ray, using the X-Ray tab settings.";
	Helps[3] = "The picture with Echo Repeater echoes, using the Echo Repeater tab settings.";
	Helps[4] = "The picture without the action: players, guns, bodies, projectiles and effects removed, using the Clean Plate tab settings.";
	Helps[5] = "The picture with the custom shaders that are on in the Custom Shaders tab.";
	Helps[6] = "A depth map saved with every frame, using the Depth Map tab settings.";
	for (k = 0; k < 7; k++)
	{
		r = PassOrder(k);
		FxBox[r] = UWindowCheckbox(CreateControl(class'BM_Check', 8, NextY, 112, 12));
		FxBox[r].SetFont(F_Normal);
		FxBox[r].SetText(Words[r]);
		FxBox[r].SetHelpText(Helps[r]);
		FxBox[r].Align = TA_Right;
		FxBox[r].bAcceptsFocus = False;
		if (r == 1)
		{
			// Alpha cutout, beside the Matte row
			CbCutout = UWindowCheckbox(CreateControl(class'BM_Check', 230, NextY, 112, 12));
			CbCutout.SetFont(F_Normal);
			CbCutout.SetText("Alpha cutout");
			CbCutout.SetHelpText("Renders Alpha Matte as the real picture on a transparent background, instead of white on black. Needs a format with alpha.");
			CbCutout.Align = TA_Right;
			CbCutout.bAcceptsFocus = False;
			CutoutNote = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 330, NextY, 300, 14));
			CutoutNote.SetFont(F_Normal);
			CutoutNote.SetTextColor(Grey);
			CutoutNote.SetHelpText(CbCutout.HelpText);
			CutoutNote.bAcceptsFocus = False;
		}
		if (r == 5)
		{
			// one pass for all of them or one each, beside their row
			ApartBox = BM_LockCombo(CreateControl(class'BM_LockCombo', 230, NextY - 2, 150, 1));
			ApartBox.SetFont(F_Normal);
			ApartBox.SetText("");
			ApartBox.SetEditable(False);
			ApartBox.EditBoxWidth = 150;
			ApartBox.bAcceptsFocus = False;
			ApartBox.AddItem("Combined");
			ApartBox.AddItem("Separate");
			ApartBox.SetHelpText("One pass with all the shaders on it, or a pass for each.");
			ApartNote = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 390, NextY, 300, 14));
			ApartNote.SetFont(F_Normal);
			ApartNote.SetTextColor(Grey);
			ApartNote.SetHelpText(ApartBox.HelpText);
			ApartNote.bAcceptsFocus = False;
			NextY += 4;
		}
		if (r == 6)
		{
			// the depth map's file type, beside its row
			DepthFile = BM_LockCombo(CreateControl(class'BM_LockCombo', 230, NextY - 2, 150, 1));
			DepthFile.SetFont(F_Normal);
			DepthFile.SetText("");
			DepthFile.SetEditable(False);
			DepthFile.EditBoxWidth = 150;
			DepthFile.bAcceptsFocus = False;
			DepthFile.AddItem("16-bit PNG");
			DepthFile.AddItem("32-bit EXR (units)");
			DepthFile.AddItem("Use current Output Format");
			DepthFile.SetHelpText("Controls the file format of the depth map.");
			NextY += 4;
		}
		NextY += 16;
	}
	PassInfo = UWindowLabelControl(CreateControl(class'UWindowLabelControl', 8, NextY, 400, 14));
	PassInfo.SetFont(F_Normal);
	PassInfo.bAcceptsFocus = False;
	NextY += 20;
}

static function string PassWord(int N)
{
	if (N == 1)
		return "pass";
	return "passes";
}

// The pass shown k-th: Main, Alpha Matte, Clean Plate, Depth Map, X-Ray,
// Echoes, Custom Shaders.
static function int PassOrder(int k)
{
	switch (k)
	{
		case 0: return 0;
		case 1: return 1;
		case 2: return 4;
		case 3: return 6;
		case 4: return 2;
		case 5: return 3;
		case 6: return 5;
	}
	return 0;
}

// The Passes section as its settings are.
function SyncPasses()
{
	local int r;
	local bool bOn, bRow, bDepth;
	local color Col;
	local string S;
	local int N;

	bOn = true;
	Col = Ink;
	for (r = 0; r < 6; r++)
	{
		bRow = class'BM_PassSettings'.default.PassOn[r] != 0;
		SyncCheck(FxBox[r], bRow);
		FxBox[r].SetTextColor(Col);
		FxBox[r].bDisabled = !bOn;
	}
	// with Alpha Matte; saved with alpha only in a format that keeps it
	// (the note beside it says so in any other)
	SyncCheck(CbCutout, class'BM_PassSettings'.default.bMatteAlpha);
	LockCheck(CbCutout, class'BM_PassSettings'.default.PassOn[1] == 0);
	CutoutNote.SetText("");
	if (class'BM_PassSettings'.default.PassOn[1] != 0 && !class'MM_Core'.static.AlphaFormat(class'MM_Core'.default.CaptureFormat))
		CutoutNote.SetText("needs a format with alpha");
	// one pass for all custom shaders or one each, and which those are
	ApartBox.SetLocked(class'BM_PassSettings'.default.PassOn[5] == 0, Ink, Grey);
	if (!ApartBox.bListVisible && ApartBox.GetSelectedIndex() != int(class'BM_PassSettings'.default.bShadersApart))
		ApartBox.SetSelectedIndex(int(class'BM_PassSettings'.default.bShadersApart));
	S = "";
	for (r = 0; r < class'BM_PassSettings'.default.NumApart; r++)
	{
		if (r > 0)
			S = S $ ", ";
		S = S $ class'BM_PassSettings'.default.ApartName[r];
	}
	ApartNote.SetText(S);
	// the depth map, read with the first pass
	SyncCheck(FxBox[6], class'BM_DepthSettings'.default.bSaveInTakes);
	FxBox[6].SetTextColor(Col);
	FxBox[6].bDisabled = !bOn;
	DepthFile.SetLocked(!class'BM_DepthSettings'.default.bSaveInTakes, Ink, Grey);
	if (!DepthFile.bListVisible && DepthFile.GetSelectedIndex() != Min(class'BM_DepthSettings'.default.FileType, 2))
		DepthFile.SetSelectedIndex(Min(class'BM_DepthSettings'.default.FileType, 2));
	// what is drawn, and the depth map, which is read while the first is
	// drawn: one more file, no more drawing
	N = class'BM_PassSettings'.static.Count();
	bDepth = class'BM_DepthSettings'.default.bSaveInTakes;
	if (!class'BM_PassSettings'.static.AnyOn())
	{
		S = "One picture a frame, with the effects as their tabs have them";
		if (bDepth)
			S = S $ ", and its depth map";
		S = S $ ".";
	}
	else if (bDepth)
		S = N + 1 @ "outputs a frame:" @ N @ PassWord(N) @ "drawn, and the depth map, read with the first.";
	else
		S = N @ PassWord(N) @ "a frame.";
	PassInfo.SetText(S);
	PassInfo.SetTextColor(Ink);
}

function float Get(int Id)
{
	if (Id == 1)
		return class'MM_Core'.default.CaptureFrameRate;
	if (Id == 2)
		return class'MM_Core'.default.CaptureQuality;
	if (Id == 3)
		return FClamp(class'BM_RecSmooth'.default.RecLowFrames, 1.0, 4.0);
	if (Id == 5)
		return Clamp(class'MM_Core'.default.BlurSamples, 2, 64);
	if (Id == 6)
		return FClamp(class'MM_Core'.default.BlurShutter, 1.0, 360.0);
	if (Id == 10)
		return FClamp(class'MM_Core'.default.EndHold, 0.0, 3600.0);
	if (Id == 11)
		return FClamp(class'MM_Core'.default.EndLength, 1.0, 36000.0);
	if (Id == 12)
		return FClamp(class'MM_Core'.default.BlurGamma, 1.0, 10.0);
	if (Id == 13)
		return FClamp(NoteScale, 0.5, 2.0);
	if (Id == 14)
		return FClamp(NoteTop, 0.0, 90.0);
	if (Id == 15)
		return Clamp(class'BM_RecSmooth'.default.PlayerSmoothing, 0, 100);
	return 0.0;
}

function Put(int Id, float V)
{
	if (Id == 1)
		class'MM_Core'.default.CaptureFrameRate = FClamp(float(int(V + 0.5)), 1.0, 1000.0);
	else if (Id == 2)
		class'MM_Core'.default.CaptureQuality = Clamp(int(V + 0.5), 1, 100);
	else if (Id == 3)
	{
		class'BM_RecSmooth'.default.RecLowFrames = FClamp(V, 1.0, 4.0);
		class'BM_RecSmooth'.static.StaticSaveConfig();
	}
	else if (Id == 15)
	{
		class'BM_RecSmooth'.default.PlayerSmoothing = Clamp(int(V + 0.5), 0, 100);
		class'BM_RecSmooth'.static.StaticSaveConfig();
	}
	else if (Id == 5)
		class'MM_Core'.default.BlurSamples = Clamp(int(V + 0.5), 2, 64);
	else if (Id == 6)
		class'MM_Core'.default.BlurShutter = FClamp(float(int(V + 0.5)), 1.0, 360.0);
	else if (Id == 10)
		class'MM_Core'.default.EndHold = FClamp(float(int(V + 0.5)), 0.0, 3600.0);
	else if (Id == 11)
		class'MM_Core'.default.EndLength = FClamp(float(int(V + 0.5)), 1.0, 36000.0);
	else if (Id == 12)
		class'MM_Core'.default.BlurGamma = FClamp(V, 1.0, 10.0);
	else if (Id == 13)
	{
		NoteScale = FClamp(V, 0.5, 2.0);
		SetNote("NoteScale", NoteScale);
	}
	else if (Id == 14)
	{
		NoteTop = FClamp(float(int(V + 0.5)), 0.0, 90.0);
		SetNote("NoteTop", NoteTop);
	}
	AskWait = 0;
}

function int GetPick(int Id)
{
	if (Id == 2)
		return Min(class'MM_Core'.default.TakeSpeed, 1);
	if (Id == 5)
		return Min(class'MM_Core'.default.BlurCurve, 4);
	if (Id == 8)
		return Min(class'MM_Core'.default.BlurFrameBlending, 2);
	if (Id == 10)
		return int(class'MM_Core'.default.bCustomRes);
	if (Id == 7)
		return Min(class'MM_Core'.default.EndWhen, 3);
	if (Id == 11)
		return class'MM_Core'.static.SoundMode();
	if (Id == 12)
		return Min(class'MM_Core'.default.HudFilter, 2);
	if (Id == 13)
		return Min(class'MM_Core'.default.MusicTiming, 3);
	return PickOfFormat(class'MM_Core'.default.CaptureFormat);
}

// The Output Format list (video first) and the renderer's format numbers.
static function int FormatOfPick(int i)
{
	switch (i)
	{
		case 0: return 13;   // MPEG-4
		case 1: return 10;   // NVIDIA
		case 2: return 11;
		case 3: return 12;
		case 4: return 16;   // AMD/Intel: AMD's encoder on Windows, VA-API on
		case 5: return 17;   // Linux (the renderer picks; 19-21 are the same)
		case 6: return 18;
		case 7: return 5;    // MagicYUV
		case 8: return 6;    // UT Video
		case 9: return 7;    // FFV1
		case 10: return 8;   // ProRes
		case 11: return 9;   // DNxHR
		case 12: return 14;  // H.264, Windows
		case 13: return 15;  // H.265, Windows
		case 14: return 0;   // images: PNG
		case 15: return 2;   // JPG
	}
	return 0;
}

static function int PickOfFormat(int F)
{
	local int i;

	if (F >= 19 && F <= 21)
		F -= 3;
	for (i = 0; i < 16; i++)
		if (FormatOfPick(i) == F)
			return i;
	return 14;
}

function PutPick(int Id, int V)
{
	if (Id == 2)
		class'MM_Core'.default.TakeSpeed = Clamp(V, 0, 1);
	else if (Id == 5)
		class'MM_Core'.default.BlurCurve = Clamp(V, 0, 4);
	else if (Id == 8)
		class'MM_Core'.default.BlurFrameBlending = Clamp(V, 0, 2);
	else if (Id == 10)
		class'MM_Core'.default.bCustomRes = V == 1;
	else if (Id == 7)
		class'MM_Core'.default.EndWhen = Clamp(V, 0, 3);
	else if (Id == 11)
		class'MM_Core'.default.RecordSound = Clamp(V, 0, 2);
	else if (Id == 12)
		class'MM_Core'.default.HudFilter = Clamp(V, 0, 2);
	else if (Id == 13)
		class'MM_Core'.default.MusicTiming = Clamp(V, 0, 3);
	else
		PickFormat(FormatOfPick(Clamp(V, 0, 15)));
	AskWait = 0;
}

// A format picked from the list is asked of MMOpenGL first (as a take would
// at its start): one this computer cannot record leaves the one there was
// in place, and the window says why.
function PickFormat(int F)
{
	local int Was;
	local string Why;
	local BM_Window W;

	Was = class'MM_Core'.default.CaptureFormat;
	if (F == Was)
		return;
	Why = class'MM_Core'.static.FormatProblem(GetPlayerOwner(), F);
	if (Why == "")
	{
		class'MM_Core'.default.CaptureFormat = F;
		return;
	}
	W = BM_Window(GetParent(class'BM_Window'));
	if (W != None)
		W.FormatNotice(class'MM_Core'.static.FormatTitle(F) @ "cannot record on this computer:" @ Why $ "."
			@ "The Output Format stays" @ class'MM_Core'.static.FormatTitle(Was) $ ".");
}

function Save()
{
	class'MM_Core'.static.StaticSaveConfig();
}

// The recorder in the level, if it has been made.
function MM_Core Recorder()
{
	local MM_Core R;

	if (GetPlayerOwner() == None)
		return None;
	foreach GetPlayerOwner().AllActors(class'MM_Core', R)
		return R;
	return None;
}

function BeforePaint(Canvas C, float X, float Y)
{
	local float FW, TW, TH;
	local UWindowComboControl P;
	local int r;

	Super.BeforePaint(C, X, Y);
	if (!bBuilt)
		return;
	FW = FMax(160.0, WinWidth - 8 - Room);
	Next.WinWidth = FW;
	NextIn.WinWidth = FW;
	// The folder's full path is long: its end, which says the most, is shown.
	C.Font = Root.Fonts[F_Normal];
	if (OpenSaidFrames > 0)
	{
		OpenSaidFrames--;
		NextIn.SetText(OpenSaid);
	}
	else
		NextIn.SetText(PathEnd(C, NextInText, FW));
	NameLabel.WinWidth = LabelX - 8;
	NameBox.WinLeft = LabelX;
	NameBox.WinWidth = FClamp(8 + FW - LabelX, 60.0, MaxPathW);
	NameBox.EditBoxWidth = NameBox.WinWidth;
	NameCodes.WinLeft = LabelX;
	NameCodes.WinWidth = FMax(60.0, 8 + FW - LabelX);
	PathLabel.WinWidth = LabelX - 8;
	PathBox.WinLeft = LabelX;
	PathBox.WinWidth = FClamp(8 + FW - LabelX - 54, 60.0, MaxPathW - 54);
	PathBox.EditBoxWidth = PathBox.WinWidth;
	BOpen.WinLeft = PathBox.WinLeft + PathBox.WinWidth + 4;
	// Resolution: the size boxes after the list with Custom, then the shape
	P = PickById(10);
	X = P.WinLeft + P.WinWidth + 10;
	Show(ResWBox, class'MM_Core'.default.bCustomRes);
	Show(ResX, class'MM_Core'.default.bCustomRes);
	Show(ResHBox, class'MM_Core'.default.bCustomRes);
	if (class'MM_Core'.default.bCustomRes)
	{
		ResWBox.WinLeft = X;
		ResX.WinLeft = X + ResBoxW + 4;
		ResHBox.WinLeft = X + ResBoxW + 14;
		X = ResHBox.WinLeft + ResBoxW + 10;
	}
	Ratio.WinLeft = X;
	Ratio.WinWidth = 140;
	// the pass rows: each box as wide as its name, the row's own extra in
	// the column
	for (r = 0; r < ArrayCount(FxBox); r++)
	{
		TextSize(C, FxBox[r].Text, TW, TH);
		FxBox[r].WinLeft = 8;
		FxBox[r].WinWidth = TW + 20;
	}
	TextSize(C, CbCutout.Text, TW, TH);
	CbCutout.WinLeft = LabelX;
	CbCutout.WinWidth = TW + 20;
	CutoutNote.WinLeft = CbCutout.WinLeft + CbCutout.WinWidth + 8;
	CutoutNote.WinTop = CbCutout.WinTop;
	TextSize(C, CutoutNote.Text, TW, TH);
	CutoutNote.WinWidth = TW + 4;
	DepthFile.WinLeft = LabelX;
	ApartBox.WinLeft = LabelX;
	ApartNote.WinLeft = LabelX + ApartBox.WinWidth + 8;
	TextSize(C, ApartNote.Text, TW, TH);
	ApartNote.WinWidth = TW + 4;
	BStart.WinLeft = KeyX;
	BStart.WinWidth = KeyFieldW;
}

function SyncMore()
{
	local MM_Core R;
	local bool bOurs, bRec, bDemo;
	local string S;

	// The renderer is asked twice a second at most (it looks for the next
	// free folder each time).
	if (AskWait <= 0)
	{
		Renderer = class'MM_Core'.static.RendererNext(GetPlayerOwner());
		bHasAudio = class'MM_Core'.static.HasAudio(GetPlayerOwner());
		LibsSay = "";
		bLive = false;
		if (GetPlayerOwner() != None)
		{
			LibsSay = GetPlayerOwner().ConsoleCommand("MOVIECAPTURE LIBS");
			bLive = LiveOn(GetPlayerOwner().ConsoleCommand("MOVIELIVE"));
			if (!RowSliderBusy(13))
				NoteScale = float(GetPlayerOwner().ConsoleCommand("get" @ class'MM_Core'.static.Dev(GetPlayerOwner()) @ "NoteScale"));
			if (!RowSliderBusy(14))
				NoteTop = float(GetPlayerOwner().ConsoleCommand("get" @ class'MM_Core'.static.Dev(GetPlayerOwner()) @ "NoteTop"));
			bNoteOn = GetPlayerOwner().ConsoleCommand("get" @ class'MM_Core'.static.Dev(GetPlayerOwner()) @ "NoteOn") ~= "True";
		}
		// (while a take runs its passes stay as they are)
		if (!class'BM_PassSettings'.default.bInTake)
			class'BM_PassSettings'.static.AskShaders(GetPlayerOwner());
		AskWait = 30;
	}
	else
		AskWait--;
	bOurs = (Renderer != "");
	// the record key's options and its command in a demo, kept by the renderer
	S = class'MM_Core'.static.LiveOptions();
	if (bOurs && S != LiveSent && GetPlayerOwner() != None)
	{
		GetPlayerOwner().ConsoleCommand("MOVIELIVE SET" @ S);
		GetPlayerOwner().ConsoleCommand("MOVIELIVE DEMOCMD summon UTMovieMaker.BM_ToggleRecord");
		LiveSent = S;
	}
	// No resolution yet (the mod opened the first time): the game window's
	// own, saved; from then on whatever the user types.
	if ((class'MM_Core'.default.ResW <= 0 || class'MM_Core'.default.ResH <= 0) && Root.RealWidth >= 64 && Root.RealHeight >= 64)
	{
		class'MM_Core'.default.ResW = Root.RealWidth;
		class'MM_Core'.default.ResH = Root.RealHeight;
		class'MM_Core'.static.StaticSaveConfig();
	}
	if (!ResWBox.Typing() && ResWBox.GetValue() != string(class'MM_Core'.default.ResW))
		ResWBox.PutText(string(class'MM_Core'.default.ResW));
	if (!ResHBox.Typing() && ResHBox.GetValue() != string(class'MM_Core'.default.ResH))
		ResHBox.PutText(string(class'MM_Core'.default.ResH));
	LockBox(ResWBox, !bOurs);
	LockBox(ResHBox, !bOurs);
	if (class'MM_Core'.default.bCustomRes)
		Ratio.SetText(RatioText(class'MM_Core'.default.ResW, class'MM_Core'.default.ResH));
	else
		Ratio.SetText(int(Root.RealWidth) $ "x" $ int(Root.RealHeight) $ "   " $ RatioText(Root.RealWidth, Root.RealHeight));

	SyncCheck(CbUnpause, class'MM_Core'.default.bUnpauseOnRecord);
	LockCheck(CbUnpause, !bOurs);
	SyncCheck(CbAll, class'MM_Core'.default.bAllHardware);
	LockCheck(CbAll, !bOurs);
	SyncCheck(CbHear, class'MM_Core'.default.bHearTake);
	LockCheck(CbHear, !bOurs || class'MM_Core'.static.SoundMode() == 0);
	SyncCheck(CbBlur, class'MM_Core'.default.bMotionBlur);
	SyncCheck(CbFill, class'MM_Core'.default.bBlurFill);
	SyncBlur();
	// Hold: after the demo or the camera path; Length: for a set length
	ShowRow(10, class'MM_Core'.default.EndWhen <= 1);
	ShowRow(11, class'MM_Core'.default.EndWhen == 2);
	SyncSmooth();
	SyncPasses();
	R = Recorder();
	bRec = (R != None && R.bRecording);
	bDemo = GetPlayerOwner() != None && DemoPlaybackSpec(GetPlayerOwner()) != None;
	BStart.bDisabled = !bRec && !bLive && !bOurs;
	// what a take needs, locked without MMOpenGL
	LockPick(1, !bOurs);
	LockPick(2, !bOurs);
	LockPick(3, !bOurs);
	LockPick(10, !bOurs);
	LockPick(11, !bOurs);
	LockPick(13, !bOurs || class'MM_Core'.static.SoundMode() == 0);
	// HUD Lock: only with a custom resolution
	SyncCheck(CbHudLock, class'MM_Core'.default.bHudLock);
	LockCheck(CbHudLock, !bOurs || !class'MM_Core'.default.bCustomRes);
	LockPick(12, !bOurs || !class'MM_Core'.default.bCustomRes || !class'MM_Core'.default.bHudLock);
	LockRow(2, !bOurs || !class'MM_Core'.static.UsesQuality(class'MM_Core'.default.CaptureFormat));
	SyncCheck(CbNote, bNoteOn);
	LockCheck(CbNote, !bOurs);
	LockRow(13, !bOurs || !bNoteOn);
	LockRow(14, !bOurs || !bNoteOn);
	LockBox(PathBox, !bOurs);
	LockBox(NameBox, !bOurs);
	PathLabel.SetTextColor(Pen(bOurs));
	NameLabel.SetTextColor(Pen(bOurs));
	NameCodes.SetTextColor(Pen(bOurs));
	BOpen.bDisabled = !bOurs;
	if (!PathBox.Typing() && PathBox.GetValue() != class'MM_Core'.default.CapturePath)
		PathBox.PutText(class'MM_Core'.default.CapturePath);
	if (!NameBox.Typing() && NameBox.GetValue() != class'MM_Core'.default.CapturePattern)
		NameBox.PutText(class'MM_Core'.default.CapturePattern);

	if (bRec || bLive)
		BStart.SetText("Stop Recording");
	else
		BStart.SetText("Start Recording");
	if (bOurs)
	{
		// "next Capture3 in C:\...\MovieMakerRecordings"
		S = Mid(Renderer, Len("next "));
		if (InStr(S, " in ") > 0)
		{
			Next.SetText("Next take:" @ Left(S, InStr(S, " in ")));
			NextInText = "in" @ Mid(S, InStr(S, " in ") + 4);
		}
		else
		{
			Next.SetText("Next take:" @ S);
			NextInText = "";
		}
		Next.SetTextColor(Ink);
	}
	else
	{
		Next.SetText("Takes need the MMOpenGL renderer.");
		Next.SetTextColor(Red);
		NextInText = "";
	}
	NextIn.SetTextColor(Ink);
	// without MMOpenGL or MMOpenAL: the whole tab, and why (not while a take
	// runs: its Stop button stays)
	// and without MMOpenGL's video libraries (its System\MMOpenGL folder)
	bAllOff = !bRec && !bLive && (!bOurs || !bHasAudio || InStr(class'MM_Core'.static.Said(LibsSay), "no video libraries") == 0);
	OffWhy = "";
	bOffVideo = false;
	bOffAudio = false;
	if (bAllOff && bOurs && bHasAudio)
		OffWhy = "Movie Maker needs the video libraries, the MMOpenGL folder in System:" @ Mid(LibsSay, InStr(LibsSay, " - ") + 3) $ ". Put the folder from the package back.";
	else if (bAllOff)
		LockFor("Movie Maker", bOurs, bHasAudio);
}

// Whether row Id's slider is being dragged (its value then is the panel's).
function bool RowSliderBusy(int Id)
{
	local int i;

	for (i = 0; i < NumRows; i++)
		if (RowId[i] == Id)
			return RowSlider[i].bSliding;
	return false;
}

// One of the renderer's text settings (saved by the renderer), and its
// text shown for a few seconds where it would be, to judge by.
function SetNote(string Prop, float V)
{
	if (GetPlayerOwner() == None || Renderer == "")
		return;
	if (Prop == "NoteOn")
		GetPlayerOwner().ConsoleCommand("set" @ class'MM_Core'.static.Dev(GetPlayerOwner()) @ "NoteOn" @ string(V > 0.5));
	else
		GetPlayerOwner().ConsoleCommand("set" @ class'MM_Core'.static.Dev(GetPlayerOwner()) @ Prop @ V);
	if (bNoteOn && !bLive && (Recorder() == None || !Recorder().bRecording))
		GetPlayerOwner().ConsoleCommand("MOVIENOTE REC FOR=3 | Recording | The recording's text, as it will be");
}

// MOVIELIVE's answer: whether a live recording runs.
function bool LiveOn(string S)
{
	S = class'MM_Core'.static.Said(S);
	return InStr(S, "live recording ") == 0 && S != "live recording off" && InStr(S, " done - ") < 0;
}

function Act(UWindowDialogControl C, byte E)
{
	local MM_Core R;
	local bool bStarting;

	if (E == DE_Click && C == BStart)
	{
		if (BStart.bDisabled || GetPlayerOwner() == None)
			return;
		// outside a demo (or stopping one): the renderer's live recording
		if (bLive || DemoPlaybackSpec(GetPlayerOwner()) == None)
		{
			bLive = LiveOn(GetPlayerOwner().ConsoleCommand("MOVIELIVE TOGGLE" @ class'MM_Core'.static.LiveOptions()));
			if (bLive)
			{
				if (GetParent(class'UWindowFramedWindow') != None)
					GetParent(class'UWindowFramedWindow').Close();
				Root.Console.CloseUWindow();
			}
			return;
		}
		R = class'MM_Core'.static.Get(GetPlayerOwner());
		if (R == None)
			return;
		bStarting = !R.bRecording;
		R.Toggle();
		if (bStarting && R.bRecording)
		{
			// Nothing is captured with the menu up: close it, and keep the
			// demo where it was (closing the menu unpauses it).
			if (GetParent(class'UWindowFramedWindow') != None)
				GetParent(class'UWindowFramedWindow').Close();
			Root.Console.CloseUWindow();
			R.KeepDemoHeld();
		}
		return;
	}
	if (E == DE_Click && C == BOpen)
	{
		OpenFolder();
		return;
	}
	if (E == DE_Click && C == BDefaults)
	{
		class'MM_Core'.default.CaptureFrameRate = 60.0;
		class'MM_Core'.default.bUseMovieClock = true;
		class'MM_Core'.default.bUseMovieCapture = true;
		class'MM_Core'.default.CaptureFormat = 255;
		class'MM_Core'.static.SettleFormat(GetPlayerOwner());
		class'MM_Core'.default.CaptureQuality = 70;
		class'MM_Core'.default.CapturePath = "..\\MovieMakerRecordings";
		class'MM_Core'.default.CapturePattern = "L__Y-M-D__H-O";
		class'MM_Core'.default.TakeSpeed = 1;
		class'MM_Core'.default.bMotionBlur = false;
		class'MM_Core'.default.bHearTake = false;
		class'MM_Core'.default.bUnpauseOnRecord = true;
		class'MM_Core'.default.bAllHardware = false;
		class'MM_Core'.default.BlurSamples = 10;
		class'MM_Core'.default.BlurShutter = 200.0;
		class'MM_Core'.default.BlurCurve = 1;
		class'MM_Core'.default.BlurFrameBlending = 2;
		class'MM_Core'.default.BlurGamma = 6.0;
		class'MM_Core'.default.RecordSound = 1;
		class'MM_Core'.default.bBlurFill = true;
		class'MM_Core'.default.EndWhen = 0;
		class'MM_Core'.default.EndHold = 0.0;
		class'MM_Core'.default.EndLength = 10.0;
		class'MM_Core'.default.bCustomRes = false;
		class'MM_Core'.default.bHudLock = true;
		class'MM_Core'.default.HudFilter = 0;
		class'MM_Core'.default.MusicTiming = 1;
		Save();
		class'BM_RecSmooth'.static.ResetSmoothing();
		class'BM_PassSettings'.static.ResetPasses();
		NoteScale = 0.75;
		NoteTop = 5.0;
		bNoteOn = true;
		SetNote("NoteOn", 1);
		SetNote("NoteScale", NoteScale);
		SetNote("NoteTop", NoteTop);
		AskWait = 0;
		return;
	}
	if (E == DE_Change && (C == ResWBox || C == ResHBox))
	{
		if (C == ResWBox && IsNumber(ResWBox.GetValue()))
			class'MM_Core'.default.ResW = Clamp(int(ResWBox.GetValue()), 64, 16384);
		if (C == ResHBox && IsNumber(ResHBox.GetValue()))
			class'MM_Core'.default.ResH = Clamp(int(ResHBox.GetValue()), 64, 16384);
		Save();
		ResWBox.PutText(string(class'MM_Core'.default.ResW));
		ResHBox.PutText(string(class'MM_Core'.default.ResH));
		return;
	}
	if (E == DE_Change && C == NameBox)
	{
		class'MM_Core'.default.CapturePattern = NameChars(NameBox.GetValue());
		NameBox.PutText(class'MM_Core'.default.CapturePattern);
		Save();
		AskWait = 0;
		return;
	}
	if (E == DE_Change && C == PathBox)
	{
		class'MM_Core'.default.CapturePath = Trimmed(PathBox.GetValue());
		if (class'MM_Core'.default.CapturePath == "")
			class'MM_Core'.default.CapturePath = "..\\MovieMakerRecordings";
		PathBox.PutText(class'MM_Core'.default.CapturePath);
		Save();
		AskWait = 0;
		return;
	}
	if (E != DE_Change)
		return;
	if (ActPasses(C))
		return;
	if (C == CbBlur)
		class'MM_Core'.default.bMotionBlur = CbBlur.bChecked;
	else if (C == CbFill)
		class'MM_Core'.default.bBlurFill = CbFill.bChecked;
	else if (C == CbNote)
	{
		bNoteOn = CbNote.bChecked;
		SetNote("NoteOn", float(bNoteOn));
		return;
	}
	else if (C == CbHudLock)
	{
		class'MM_Core'.default.bHudLock = CbHudLock.bChecked;
		class'MM_Core'.static.StaticSaveConfig();
	}
	else if (C == CbUnpause)
	{
		class'MM_Core'.default.bUnpauseOnRecord = CbUnpause.bChecked;
		class'MM_Core'.static.StaticSaveConfig();
	}
	else if (C == CbAll)
	{
		class'MM_Core'.default.bAllHardware = CbAll.bChecked;
		class'MM_Core'.static.StaticSaveConfig();
	}
	else if (C == CbHear)
	{
		class'MM_Core'.default.bHearTake = CbHear.bChecked;
		class'MM_Core'.static.StaticSaveConfig();
	}
	else if (C == CbSmooth)
	{
		class'BM_RecSmooth'.default.bSmoothRecorder = CbSmooth.bChecked;
		class'BM_RecSmooth'.static.StaticSaveConfig();
		return;
	}
	else if (C == CbMove || C == CbRot || C == CbSteps || C == CbSteady || C == CbNoRoll)
	{
		class'BM_RecSmooth'.default.bRecMovement = CbMove.bChecked;
		class'BM_RecSmooth'.default.bRecRotation = CbRot.bChecked;
		class'BM_RecSmooth'.default.bRecSteps = CbSteps.bChecked;
		class'BM_RecSmooth'.default.bRecSteadyEye = CbSteady.bChecked;
		class'BM_RecSmooth'.default.bRecNoRoll = CbNoRoll.bChecked;
		class'BM_RecSmooth'.static.StaticSaveConfig();
		return;
	}
	else if (C == CbPlayers || C == CbAnims || C == CbFx)
	{
		class'BM_RecSmooth'.default.bSmoothPlayers = CbPlayers.bChecked;
		class'BM_RecSmooth'.default.bSmoothAnims = CbAnims.bChecked;
		class'BM_RecSmooth'.default.bSmoothFx = CbFx.bChecked;
		class'BM_RecSmooth'.static.StaticSaveConfig();
		return;
	}
	else
		return;
	Save();
	AskWait = 0;
}

// The motion blur's settings: locked while it is off (and Gamma unless the
// pictures are mixed with it).
function SyncBlur()
{
	local bool bBlur;

	bBlur = class'MM_Core'.default.bMotionBlur;
	LockRow(5, !bBlur);
	LockRow(6, !bBlur);
	LockRow(12, !bBlur || class'MM_Core'.default.BlurFrameBlending != 2);
	LockPick(5, !bBlur);
	LockPick(8, !bBlur);
	LockCheck(CbFill, !bBlur);
}

// Ink when on, grey when off.
function color Pen(bool bOn)
{
	if (bOn)
		return Ink;
	return Grey;
}

// The smoothing's box and row, and its line: what was measured about this demo.
// Its parts are locked while it is off, the two that need Movement without it.
function SyncSmooth()
{
	local bool bOn;

	SyncCheck(CbSmooth, class'BM_RecSmooth'.default.bSmoothRecorder);
	SyncCheck(CbMove, class'BM_RecSmooth'.default.bRecMovement);
	SyncCheck(CbRot, class'BM_RecSmooth'.default.bRecRotation);
	SyncCheck(CbSteps, class'BM_RecSmooth'.default.bRecSteps);
	SyncCheck(CbSteady, class'BM_RecSmooth'.default.bRecSteadyEye);
	SyncCheck(CbNoRoll, class'BM_RecSmooth'.default.bRecNoRoll);
	bOn = class'BM_RecSmooth'.default.bSmoothRecorder;
	LockRow(3, !bOn);
	LockCheck(CbMove, !bOn);
	LockCheck(CbRot, !bOn);
	LockCheck(CbSteps, !bOn || !class'BM_RecSmooth'.default.bRecMovement);
	LockCheck(CbSteady, !bOn || !class'BM_RecSmooth'.default.bRecMovement);
	LockCheck(CbNoRoll, !bOn);
	SyncCheck(CbPlayers, class'BM_RecSmooth'.default.bSmoothPlayers);
	LockCheck(CbPlayers, Renderer == "");
	LockRow(15, Renderer == "" || !class'BM_RecSmooth'.default.bSmoothPlayers);
	SyncCheck(CbAnims, class'BM_RecSmooth'.default.bSmoothAnims);
	LockCheck(CbAnims, Renderer == "");
	SyncCheck(CbFx, class'BM_RecSmooth'.default.bSmoothFx);
	LockCheck(CbFx, Renderer == "");
}

// A change in the Passes section; true if it was one.
function bool ActPasses(UWindowDialogControl C)
{
	local int r;

	if (C == DepthFile)
	{
		class'BM_DepthSettings'.default.FileType = Clamp(DepthFile.GetSelectedIndex(), 0, 2);
		class'BM_DepthSettings'.static.StaticSaveConfig();
		return true;
	}
	if (C == ApartBox)
	{
		class'BM_PassSettings'.default.bShadersApart = ApartBox.GetSelectedIndex() == 1;
		class'BM_PassSettings'.static.StaticSaveConfig();
		AskWait = 0;
		return true;
	}
	if (C == CbCutout)
	{
		class'BM_PassSettings'.default.bMatteAlpha = CbCutout.bChecked;
		class'BM_PassSettings'.static.StaticSaveConfig();
		return true;
	}
	if (C == FxBox[6])
	{
		class'BM_DepthSettings'.default.bSaveInTakes = FxBox[6].bChecked;
		class'BM_DepthSettings'.static.StaticSaveConfig();
		return true;
	}
	for (r = 0; r < 6; r++)
		if (C == FxBox[r])
		{
			class'BM_PassSettings'.default.PassOn[r] = int(FxBox[r].bChecked);
			class'BM_PassSettings'.static.StaticSaveConfig();
			AskWait = 0;
			return true;
		}
	return false;
}

// A picture's shape, width to height: 16:9 when it is as simple as that
// (16:10 for 8:5), else as 2.37:1.
static function string RatioText(int W, int H)
{
	local int A, B, T, R;

	if (W <= 0 || H <= 0)
		return "";
	A = W;
	B = H;
	while (B != 0)
	{
		T = A - (A / B) * B;
		A = B;
		B = T;
	}
	if (W / A == 8 && H / A == 5)
		return "16:10";
	if (H / A <= 10)
		return (W / A) $ ":" $ (H / A);
	R = int(float(W) / float(H) * 100.0 + 0.5);
	return (R / 100) $ "." $ Right("0" $ (R - (R / 100) * 100), 2) $ ":1";
}

// S as wide as W at most: if it is too long, its beginning gives way to "...".
function string PathEnd(Canvas C, string S, float W)
{
	local float TW, TH;
	local string T;

	TextSize(C, S, TW, TH);
	if (TW <= W)
		return S;
	T = S;
	while (Len(T) > 4)
	{
		T = Mid(T, 1);
		TextSize(C, "..." $ T, TW, TH);
		if (TW <= W)
			return "..." $ T;
	}
	return T;
}

// Without spaces at either end.
static function string Trimmed(string S)
{
	while (Left(S, 1) == " ")
		S = Mid(S, 1);
	while (Right(S, 1) == " ")
		S = Left(S, Len(S) - 1);
	return S;
}

// What Output Name keeps of what was typed: letters, digits, - and _, and %
// for the codes. (No spaces or ; - a take's path is often pasted into a
// command line or a script, where they split it.)
function string NameChars(string S)
{
	local string Out, Ch;
	local int i, A;

	for (i = 0; i < Len(S); i++)
	{
		Ch = Mid(S, i, 1);
		A = Asc(Ch);
		if ((A >= 48 && A <= 57) || (A >= 65 && A <= 90) || (A >= 97 && A <= 122) || Ch == "-" || Ch == "_")
			Out = Out $ Ch;
	}
	return Out;
}

function float RowDefault(int Id)
{
	switch (Id)
	{
		case 1: return 60;
		case 2: return 80;
		case 3: return 3;
		case 5: return 10;
		case 6: return 220;
		case 10: return 0;
		case 11: return 10;
		case 12: return 8;
		case 15: return 50;
	}
	return NoDefault;
}

function int PickDefault(int Id)
{
	switch (Id)
	{
		case 1: return PickOfFormat(14);
		case 11: return 1;
		case 13: return 1;
		case 2: return 1;
		case 4: return 1;
	}
	return 0;
}

defaultproperties
{
	bAllHere=True
}
