//=============================================================================
// BM_Watch - sees to it, every frame, that the level being played has its
// BM_Core, and runs that core's work.
//
// It lives in the entry level: the level behind the menus, which the game
// keeps for as long as it runs and keeps updating whatever else is loaded.
// An actor there outlives every map and every demo. (udemo starts its own
// recordings from the same place.) BM_Keeper spawns one, once. Which level
// gets a BM_Core is BM_Keeper.EnsureCore's to say; and since this actor's
// update comes after the played level's own, it is also what runs the
// core's work, once a frame, before the frame is drawn (see Tick), and what
// publishes a take's next step (MM_Core.AfterLevel).
//
// It also keeps what Matte has done to the game's textures (TexState), which
// must outlast the level it was done in (see BM_MatteState), and puts it
// right when that level is gone; it flushes the renderer's copies of the
// textures when they are out of date; and it asks for every mesh at full
// detail while an effect is at work (see MeshLOD).
//
// Changing the menu skin throws the game's windows away and builds new ones,
// and the keeper goes with them. It still works from here - it only needs
// the console, which stays - but it no longer hears of a level about to go.
// So when the console has new windows, a new keeper is made in them; its
// Created takes this actor over.
//=============================================================================
class BM_Watch extends Actor;

var BM_Keeper Keeper;
var BM_MatteState TexState;
var int LastSerial;             // the number the last BM_Core was given
var bool bLODOff;               // full mesh detail was asked for an effect (see MeshLOD)
var bool bLODOurs;              // of our renderer (MOVIEDETAIL), not with "mlmode"
var int LODWait;                // frames until it is sent again
var int LastTag;                // the frame tag the renderer was given last
var float LevelClock;           // the time of the level looked at last (see Shaders)
var MM_Batch Batch;             // batch mode, when UTMovieMakerBatch.ini asks for it (see MM_Batch)

event Tick(float Delta)
{
	local WindowConsole Con;
	local BM_Keeper K, Old;
	local BM_Core C;

	if (Keeper == None || Keeper.Root == None)
	{
		Destroy();
		return;
	}
	if (Keeper.Root.FirstChildWindow != Keeper)
		Keeper.SendToBack();
	// The window key. A console command sets the keeper's flag (SET reaches
	// any object of this game, online as well); it is acted on here.
	if (Keeper.bToggleWindow)
	{
		Keeper.ClearToggle();
		class'BM_MenuItem'.static.ToggleWindow(Keeper.Root);
	}
	// and a custom shader's, where there can be one
	if (Keeper.ShaderKey != 0)
	{
		if (ShadersCan())
			class'BM_ShaderSettings'.static.Toggle(Keeper.ShaderKey);
		Keeper.ClearToggle();
	}
	Con = Keeper.Root.Console;
	if (Con != None && Con.Root != None && Con.Root != Keeper.Root)
	{
		Old = Keeper;
		K = BM_Keeper(Con.Root.CreateWindow(class'BM_Keeper', 0, 0, 1, 1, None, True));
		if (K != None && K != Old)
		{
			K.SendToBack();
			Keeper = K;
			// The old one is out of it: it must not hold on to a level.
			Old.Core = None;
			Old.Watch = None;
		}
	}
	if (TexState == None)
		TexState = new class'BM_MatteState';
	// batch mode: its jobs run from here, the entry level, across every demo
	if (Batch == None && class'MM_Batch'.default.bRun)
	{
		Batch = Spawn(class'MM_Batch');
		if (Batch != None)
			Batch.Watch = self;
	}
	// The level's own update is over by now and the frame is not drawn yet:
	// the game updates the entry level after the level being played. So this
	// is where the frame's work is done, with everyone where the frame will
	// show them.
	C = Keeper.EnsureCore();
	if (C != None && C.Serial == 0)
	{
		LastSerial++;
		C.Serial = LastSerial;
	}
	// The textures were made black for a level that is gone, without the
	// game saying so (a demo started again, or another on the same map), or
	// no demo plays now: their colour back.
	if (TexState.bApplied && (C == None || TexState.AppliedFor != C.Serial))
		TexState.Restore();
	if (C != None)
		C.Frame(self);
	Shaders();
	Flush();
	MeshLOD(C);
	SendTag();
	TakeAfterLevel(C);
}

// The player whose screen it is.
function PlayerPawn Viewer()
{
	if (Keeper != None && Keeper.Root != None && Keeper.Root.Console != None && Keeper.Root.Console.Viewport != None)
		return Keeper.Root.Console.Viewport.Actor;
	return None;
}

// Custom shaders are for demos and for a game of one's own, not for a net game. (It
// is the renderer that sees to it, by what the engine itself knows of the level:
// this only spares it the asking.)
function bool ShadersCan()
{
	local PlayerPawn P;

	P = Viewer();
	if (P == None)
		return false;
	return class'udnative'.static.DemoActive(P.XLevel) == 2 || P.Level.NetMode == NM_Standalone;
}

// The renderer told what the Custom Shaders tab says (BM_ShaderSettings). In a new
// level it is told anew: known by its clock, as the same map can be loaded again.
function Shaders()
{
	local PlayerPawn P;

	P = Viewer();
	if (P == None)
		return;
	if (P.Level.TimeSeconds < LevelClock)
		class'BM_ShaderSettings'.static.Forget();
	LevelClock = P.Level.TimeSeconds;
	class'BM_ShaderSettings'.static.Sync(P, ShadersCan());
}

// A take's next step, published once all of this frame's work is done and
// before the next frame's update begins (see MM_Core.AfterLevel).
function TakeAfterLevel(BM_Core C)
{
	local MM_Core R;

	if (C == None || !class'MM_Core'.default.bRecordingNow)
		return;
	foreach C.AllActors(class'MM_Core', R)
		if (R.bRecording)
			R.AfterLevel();
}

// The frame tag to the renderer, last thing before the frame is drawn (see
// BM_PassSettings.FrameTag): everything for the frame is set up by now.
function SendTag()
{
	local PlayerPawn P;

	// (every frame of a take, in case the renderer was started anew meanwhile)
	if (class'BM_PassSettings'.default.FrameTag == LastTag && !class'MM_Core'.default.bRecordingNow)
		return;
	P = Viewer();
	if (P == None)
		return;
	LastTag = class'BM_PassSettings'.default.FrameTag;
	P.ConsoleCommand("MOVIEFRAMETAG" @ LastTag);
}

// Mesh detail. While a demo plays with any effect on (or a take's fill
// runs), every mesh is drawn at its full detail. (Far away, the game draws
// meshes with fewer of their points, which would make the echoes, the
// matte and the outlines jump about.) MMOpenGL is asked with MOVIEDETAIL
// 2, over its own High mesh detail setting, and MOVIEDETAIL 0 gives the
// setting its say back. Any other renderer: the game's "mlmode 0", and
// "mlmode 1" afterwards. Asked again every 60 frames, in case something
// else changed it meanwhile. Nothing is sent while no effect has ever been
// at work.
function MeshLOD(BM_Core C)
{
	local bool bWant;

	// (and in a take with motion blur's fill: it follows each mesh's own
	// triangles from one picture to the next, which a change of detail
	// would leave nothing to follow)
	bWant = C != None && C.Spec != None
		&& (class'BM_RepeaterSettings'.default.bEnabled || class'BM_MatteSettings'.default.bEnabled
			|| class'BM_XRaySettings'.default.bEnabled
			|| (class'MM_Core'.default.bRecordingNow && class'MM_Core'.default.bMotionBlur && class'MM_Core'.default.bBlurFill));
	if (bWant)
	{
		if (!bLODOff || --LODWait <= 0)
		{
			bLODOurs = class'MM_Core'.static.Ours(ViewCommand("MOVIEDETAIL 2"));
			if (!bLODOurs)
				ConsoleCommand("mlmode 0");
			if (!bLODOff)
				Log("mesh detail: full, for the effects.", 'UTMovieMaker');
			bLODOff = true;
			LODWait = 60;
		}
	}
	else if (bLODOff)
		LODBack();
}

// Mesh detail as it was before an effect needed it full.
function LODBack()
{
	bLODOff = false;
	if (bLODOurs)
		ViewCommand("MOVIEDETAIL 0");
	else
		ConsoleCommand("mlmode 1");
	Log("mesh detail: back to as it is set.", 'UTMovieMaker');
}

// A command for the renderer, asked through the player: one from this
// actor, in the entry level, does not reach it.
function string ViewCommand(string Cmd)
{
	if (Viewer() != None)
		return Viewer().ConsoleCommand(Cmd);
	return "";
}

// The renderer's copies of the textures are made anew as they are next
// drawn, black or in colour, if they are out of date.
function Flush()
{

	if (TexState != None && TexState.bFlushWanted)
	{
		TexState.bFlushWanted = false;
		// Our renderer can throw away just its texture copies, which is
		// all this needs; the game's FLUSH reloads every texture of the level
		// at once (slow, and "PRECACHING" is shown) - fine now and then, not
		// for every frame of a take with passes.
		if (InStr(class'MM_Core'.static.Said(ViewCommand("MOVIEFLUSH")), "textures flushed") != 0)
			ConsoleCommand("FLUSH");
	}
}

event Destroyed()
{
	if (TexState != None && TexState.bApplied)
	{
		TexState.Restore();
		Flush();
	}
	if (bLODOff)
		LODBack();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bAlwaysTick=True
	bGameRelevant=True
}
