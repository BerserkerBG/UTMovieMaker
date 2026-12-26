//=============================================================================
// MM_Batch - records a list of demos one after another, unattended: batch
// mode, for running UT from a script or on a machine nobody sits at. Set up
// in UTMovieMakerBatch.ini, reports in the log.
//
//   [UTMovieMaker.MM_Batch]
//   bRun=True               ; run the jobs the next time UT starts
//   bQuitWhenDone=True      ; quit UT once the last job is done
//   Demo[0]=mydemo
//   Demo[1]=C:\Demos\other
//   Start[1]=30
//   Length[1]=20
//   Title[1]=other_clip
//   Commands[1]=set MMOpenGL.MMOpenGLRenderDevice SSAAFactor 2
//
// Job n is the lines with [n]; only Demo is needed. Each its own line, not
// fields of one: a value is read as it is written, backslashes and spaces
// too, where a field in quotes would lose the whole job to one backslash.
//   Demo      the demo, as demoplay takes it: a name, or a path
//   Start     seconds from the demo's start where the take begins (0: its
//             first frame)
//   Length    seconds of film; 0: until the demo ends
//   Title     the take's name (Output Name codes work); none: the saved one
//   Commands  console commands run before the take, split by "|"
// Everything else is UTMovieMaker's saved settings, as the window has them.
//
// Each job: the demo is played, paused at once, sought to Start, and the
// take started from there once the seek is done, so it begins at exactly
// that frame.
//
// bRun is set back to False once the jobs have started, so the next start of
// UT is an ordinary one. Each job logs one line that starts with
// "UTMovieMaker batch:" - starting, recording, done (the take's name and
// folder), or FAILED (why) -
// and the run ends with a summary line.
//
// It lives in the entry level, which stays while each demo is loaded, and is
// spawned by BM_Watch (which starts with UT) when bRun is set.
//=============================================================================
class MM_Batch extends Actor
	config(UTMovieMakerBatch);

var config bool   bRun;
var config bool   bQuitWhenDone;
var config string Demo[64];
var config float  Start[64];
var config float  Length[64];
var config string Title[64];
var config string Commands[64];

var BM_Watch Watch;        // the watcher that spawned this (its keeper finds the player)
var int    Cur;            // the job running (index into Job)
var int    Stage;          // 0 next job, 1 waiting for the demo, 2 seeking to Start, 3 recording, 4 between jobs
var int    Wait;           // updates waited in this stage
var float  WaitFrom;       // when the demo was asked for (this level's clock: the entry level's runs at real speed)
var int    Done, Failed;
var int    LastFrames;     // the take's frames when last seen, and updates since they moved
var int    Still;
var string DemoNow, NameOpt, Cmds, Where;
var float  StartAt, LengthOpt;
var bool   SavedUnpause;
var int    SavedEndWhen;
var float  SavedEndLength;
var string SavedPattern;

const LoadWait = 60.0;     // seconds a demo may take to start playing
const StallWait = 3000;    // updates a take may go without a new frame

function PostBeginPlay()
{
	Super.PostBeginPlay();
	// started: the next start of UT is an ordinary one, whatever happens here
	bRun = false;
	SaveConfig();
	Cur = -1;
	Stage = 0;
	Report("starting -" @ CountJobs() @ "job(s)");
}

function int CountJobs()
{
	local int i, N;

	for (i = 0; i < ArrayCount(Demo); i++)
		if (Demo[i] != "")
			N++;
	return N;
}

function Report(string S)
{
	Log("UTMovieMaker batch:" @ S);
}

// The local player, the viewport's - in whatever level is being played
// (this actor's own is the entry level): through the game's window.
function PlayerPawn Viewer()
{
	if (Watch == None || Watch.Keeper == None)
		return None;
	return Watch.Keeper.GetPlayerOwner();
}

function Tick(float Delta)
{
	local PlayerPawn P;
	local MM_Core C;
	local BM_Core B;

	P = Viewer();
	switch (Stage)
	{
		case 0:
			NextJob(P);
			break;
		case 1:
			// the demo is playing once its spectator has the viewport: held
			// at once, and sought to where the take begins
			if (DemoSpec(P) != None)
			{
				RunCmds(P);
				if (P.Level.Pauser == "")
					DemoSpec(P).SetPause(true);
				B = Watch.Keeper.EnsureCore();
				if (B != None && B.Spec != None)
					B.SeekTo(SeekTarget(DemoSpec(P)));
				else
					P.ConsoleCommand("seekto" @ SeekTarget(DemoSpec(P)));
				Stage = 2;
				Wait = 0;
			}
			else if (Level.TimeSeconds - WaitFrom > LoadWait)
				Fail("the demo did not start (demoplay" @ DemoNow $ ") - is the name or path right?");
			break;
		case 2:
			if (DemoSpec(P) == None)
			{
				Fail("the demo ended before Start");
				break;
			}
			// a few frames for the seek to finish and settle
			if (DemoSpec(P).SeekTick > 0 || DemoSpec(P).bSeeking || ++Wait < 10)
				break;
			C = Core(P);
			// where the take goes ("next <name> in <folder>"), for the report
			Where = class'MM_Core'.static.RendererNext(P);
			if (Left(Where, 5) ~= "next ")
				Where = Mid(Where, 5);
			C.LastSaid = "";
			C.StartRec();
			if (!C.bRecording)
			{
				Fail("the take did not start" $ Because(C.LastSaid));
				break;
			}
			Report("job" @ Cur + 1 @ DemoNow @ "- recording from demo second" @ class'BM_Kit'.static.Fmt(C.DemoTime() - DemoSpec(P).Driver.GetStartTime()));
			Stage = 3;
			LastFrames = -1;
			Still = 0;
			break;
		case 3:
			if (!class'MM_Core'.default.bRecordingNow)
			{
				Done++;
				Report("job" @ Cur + 1 @ DemoNow @ "- done" $ Because(Where));
				EndJob(P);
				break;
			}
			C = None;
			if (P != None)
				foreach P.AllActors(class'MM_Core', C)
					break;
			if (C != None && C.Frames != LastFrames)
			{
				LastFrames = C.Frames;
				Still = 0;
			}
			else if (++Still > StallWait)
			{
				if (C != None)
					C.StopRec();
				Fail("the take stopped making frames; what was made is kept");
			}
			break;
		case 4:
			// a moment between jobs, for the demo to close
			if (++Wait > 30)
				Stage = 0;
			break;
	}
}

// P as a demo's spectator, with its driver; None if no demo plays.
function DemoPlaybackSpec DemoSpec(PlayerPawn P)
{
	local DemoPlaybackSpec D;

	D = DemoPlaybackSpec(P);
	if (D == None || D.Driver == None || P.Level == Level)
		return None;
	return D;
}

// Where the take begins: Start seconds from the demo's own start (whose
// clock need not begin at 0), short of its last second.
function float SeekTarget(DemoPlaybackSpec D)
{
	local float T0;

	T0 = D.Driver.GetStartTime();
	return FClamp(T0 + StartAt, T0, FMax(T0, D.Driver.GetTotalTime() - 1.0));
}

// The take's core in P's level, with P as its spectator (a core just made
// learns it only once its take starts).
function MM_Core Core(PlayerPawn P)
{
	local MM_Core C;

	C = class'MM_Core'.static.Get(P);
	C.Spec = P;
	return C;
}

static function string Because(string S)
{
	if (S == "")
		return "";
	return " -" @ S;
}

function NextJob(PlayerPawn P)
{
	for (Cur++; Cur < ArrayCount(Demo); Cur++)
		if (Demo[Cur] != "")
			break;
	if (Cur >= ArrayCount(Demo))
	{
		Report("finished -" @ Done @ "done," @ Failed @ "failed");
		Stage = 5;
		if (bQuitWhenDone && P != None)
			P.ConsoleCommand("exit");
		Disable('Tick');
		return;
	}
	DemoNow = Demo[Cur];
	StartAt = FMax(Start[Cur], 0.0);
	LengthOpt = Length[Cur];
	NameOpt = Title[Cur];
	Cmds = Commands[Cur];
	if (P == None)
	{
		Cur--;
		return;
	}
	// this job's own end and name, put back after it (EndJob)
	SavedEndWhen = class'MM_Core'.default.EndWhen;
	SavedEndLength = class'MM_Core'.default.EndLength;
	SavedPattern = class'MM_Core'.default.CapturePattern;
	SavedUnpause = class'MM_Core'.default.bUnpauseOnRecord;
	// the demo is held while it seeks: the take lets it go
	class'MM_Core'.default.bUnpauseOnRecord = true;
	if (LengthOpt > 0)
	{
		class'MM_Core'.default.EndWhen = 2;
		class'MM_Core'.default.EndLength = LengthOpt;
	}
	else
		class'MM_Core'.default.EndWhen = 0;
	if (NameOpt != "")
		class'MM_Core'.default.CapturePattern = NameOpt;
	Report("job" @ Cur + 1 @ DemoNow @ "- starting");
	// a path with spaces in quotes, as one word
	if (InStr(DemoNow, " ") >= 0)
		P.ConsoleCommand("demoplay \"" $ DemoNow $ "\"");
	else
		P.ConsoleCommand("demoplay" @ DemoNow);
	Stage = 1;
	Wait = 0;
	WaitFrom = Level.TimeSeconds;
}

// Each of the job's commands, through the demo's spectator.
function RunCmds(PlayerPawn P)
{
	local string S, One;
	local int i;

	S = Cmds;
	while (S != "")
	{
		i = InStr(S, "|");
		if (i < 0)
		{
			One = S;
			S = "";
		}
		else
		{
			One = Left(S, i);
			S = Mid(S, i + 1);
		}
		if (One != "")
			P.ConsoleCommand(One);
	}
}

function Fail(string Why)
{
	local PlayerPawn P;

	Failed++;
	Report("job" @ Cur + 1 @ DemoNow @ "- FAILED:" @ Why);
	P = Viewer();
	EndJob(P);
}

// The saved settings back as they were; the demo closed; on to the next.
function EndJob(PlayerPawn P)
{
	class'MM_Core'.default.EndWhen = SavedEndWhen;
	class'MM_Core'.default.EndLength = SavedEndLength;
	class'MM_Core'.default.CapturePattern = SavedPattern;
	class'MM_Core'.default.bUnpauseOnRecord = SavedUnpause;
	if (P != None && P.IsA('DemoPlaybackSpec'))
		P.ConsoleCommand("disconnect");
	Stage = 4;
	Wait = 0;
}

defaultproperties
{
	bQuitWhenDone=True
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
}
