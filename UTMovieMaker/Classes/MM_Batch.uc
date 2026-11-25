//=============================================================================
// MM_Batch - records a list of demos with no one at the game: batch mode,
// for running UT on a server or from a script. Nothing in the window; it is
// set up in UTMovieMakerBatch.ini and reports in the log.
//
//   [UTMovieMaker.MM_Batch]
//   bRun=True               ; run the jobs the next time UT starts
//   bQuitWhenDone=True      ; quit UT once the last job is done
//   Job[0]=Demo=mydemo
//   Job[1]=Demo=other;Start=30;Length=20;Name=other_clip;Cmd=set MMOpenGL.MMOpenGLRenderDevice BloomOn 1
//
// A job is key=value pairs split by ";":
//   Demo    the demo to play, as demoplay takes it (required)
//   Start   demo seconds to skip before the take starts (played fast)
//   Length  seconds of film to take; 0 or none: until the demo ends
//   Name    the take's name (Output Name codes work); none: the saved one
//   Cmd     console commands run before the take, split by "|"
// Everything else is UTMovieMaker's saved settings, as the window has them.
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
var config string Job[64];

var BM_Watch Watch;        // the watcher that spawned this (its keeper finds the player)
var int    Cur;            // the job running (index into Job)
var int    Stage;          // 0 next job, 1 waiting for the demo, 2 skipping to Start, 3 recording, 4 between jobs
var int    Wait;           // updates waited in this stage
var float  WaitFrom;       // when the demo was asked for (this level's clock: the entry level's runs at real speed)
var int    Done, Failed;
var int    LastFrames;     // the take's frames when last seen, and updates since they moved
var int    Still;
var string Demo, NameOpt, Cmds, Where;
var float  StartAt, LengthOpt;
var float  LastTime;       // the demo's time when last seen, while skipping to Start
var bool   bHadLength;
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

	for (i = 0; i < ArrayCount(Job); i++)
		if (Job[i] != "")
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

// The value of Key in job line S ("" if none).
static function string Field(string S, string Key)
{
	local int i;
	local string Part, K;

	while (S != "")
	{
		i = InStr(S, ";");
		if (i < 0)
		{
			Part = S;
			S = "";
		}
		else
		{
			Part = Left(S, i);
			S = Mid(S, i + 1);
		}
		i = InStr(Part, "=");
		if (i < 0)
			continue;
		K = Left(Part, i);
		while (Left(K, 1) == " ")
			K = Mid(K, 1);
		while (Right(K, 1) == " ")
			K = Left(K, Len(K) - 1);
		if (K ~= Key)
			return Mid(Part, i + 1);
	}
	return "";
}

function Tick(float Delta)
{
	local PlayerPawn P;
	local MM_Core C;

	P = Viewer();
	switch (Stage)
	{
		case 0:
			NextJob(P);
			break;
		case 1:
			// the demo is playing once its spectator has the viewport
			if (P != None && P.IsA('DemoPlaybackSpec') && P.Level != Level)
			{
				RunCmds(P);
				Stage = 2;
				Wait = 0;
				if (StartAt > 0)
					Core(P).SetDemoSpeed(8.0);
			}
			else if (Level.TimeSeconds - WaitFrom > LoadWait)
				Fail("the demo did not start (demoplay" @ Demo $ ") - is it in the Demos folder?");
			break;
		case 2:
			if (P == None || !P.IsA('DemoPlaybackSpec'))
			{
				Fail("the demo ended before Start (at" @ int(LastTime) @ "of" @ int(StartAt) @ "seconds)");
				break;
			}
			LastTime = Core(P).DemoTime();
			C = Core(P);
			if (StartAt > 0 && C.DemoTime() < StartAt)
				break;
			if (StartAt > 0)
				C.SetDemoSpeed(1.0);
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
			Report("job" @ Cur + 1 @ Demo @ "- recording from demo second" @ class'BM_Kit'.static.Fmt(C.DemoTime()));
			Stage = 3;
			LastFrames = -1;
			Still = 0;
			break;
		case 3:
			if (!class'MM_Core'.default.bRecordingNow)
			{
				Done++;
				Report("job" @ Cur + 1 @ Demo @ "- done" $ Because(Where));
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
	for (Cur++; Cur < ArrayCount(Job); Cur++)
		if (Job[Cur] != "")
			break;
	if (Cur >= ArrayCount(Job))
	{
		Report("finished -" @ Done @ "done," @ Failed @ "failed");
		Stage = 5;
		if (bQuitWhenDone && P != None)
			P.ConsoleCommand("exit");
		Disable('Tick');
		return;
	}
	Demo = Field(Job[Cur], "Demo");
	StartAt = FMax(float(Field(Job[Cur], "Start")), 0.0);
	LengthOpt = float(Field(Job[Cur], "Length"));
	NameOpt = Field(Job[Cur], "Name");
	Cmds = Field(Job[Cur], "Cmd");
	if (Demo == "")
	{
		Failed++;
		Report("job" @ Cur + 1 @ "- FAILED: no Demo= in" @ Job[Cur]);
		return;
	}
	if (P == None)
	{
		Cur--;
		return;
	}
	// this job's own end and name, put back after it (EndJob)
	SavedEndWhen = class'MM_Core'.default.EndWhen;
	SavedEndLength = class'MM_Core'.default.EndLength;
	SavedPattern = class'MM_Core'.default.CapturePattern;
	if (LengthOpt > 0)
	{
		class'MM_Core'.default.EndWhen = 2;
		class'MM_Core'.default.EndLength = LengthOpt;
	}
	else
		class'MM_Core'.default.EndWhen = 0;
	if (NameOpt != "")
		class'MM_Core'.default.CapturePattern = NameOpt;
	Report("job" @ Cur + 1 @ Demo @ "- starting");
	P.ConsoleCommand("demoplay" @ Demo);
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
	Report("job" @ Cur + 1 @ Demo @ "- FAILED:" @ Why);
	P = Viewer();
	EndJob(P);
}

// The saved settings back as they were; the demo closed; on to the next.
function EndJob(PlayerPawn P)
{
	class'MM_Core'.default.EndWhen = SavedEndWhen;
	class'MM_Core'.default.EndLength = SavedEndLength;
	class'MM_Core'.default.CapturePattern = SavedPattern;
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
