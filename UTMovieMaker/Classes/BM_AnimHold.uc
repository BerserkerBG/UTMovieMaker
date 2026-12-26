//=============================================================================
// BM_AnimHold - a demo's players with IG+'s own animations, kept right where
// a pause or a take comes in between.
//
// IG+ draws the players with animations of its own: in his update each of
// them gets one put on (a female player's dodge plays half as fast again as
// the game's, turns between two poses have frames and a mesh of their own),
// and IG+'s HUD takes it off again once the frame is drawn. The game's goes on
// underneath.
//
// A pause: a paused level updates nobody. He is drawn with the game's own,
// another pose: he jumps as the pause begins, and jumps back as it ends. So
// every frame notes what each player is drawn with (Note), and while a pause
// lasts he wears that (Wear).
//
// A take: it reads the demo on after everyone has had his update (MM_Core).
// What the server set in it is set on the animation he has on, and lost when
// that is taken off: the landing and the run after a dodge never came, and he
// slid along in the dodge's last pose. So IG+ takes its animations off before
// the read (BeforeRead), and he wears them again for the drawing (AfterRead).
//
// The game's own is given back before his next update (Release). The level
// updates an actor only once its owner has been, so meanwhile this owns the
// ones it has dressed: like them it is not updated in a paused level, and
// when it is, theirs is still to come (Tick).
//
// Made by BM_Core, which calls Frame once a frame, after the level's update
// and before the frame is drawn. Whether the level was updated is told by
// this actor's own update, not by Level.Pauser: a pause can begin in the
// middle of an update, with the players' poses put on for that frame.
//=============================================================================
class BM_AnimHold extends Actor;

const MAXHELD = 64;

var Pawn  Who[64];
var name  DrawnSeq[64], RawSeq[64];
var float DrawnFrame[64], RawFrame[64];
var Mesh  DrawnMesh[64], RawMesh[64];
var Actor RawOwner[64];
var byte  Worn[64];
var byte  Stripped[64];    // IG+ had one on him before the read
var int   Num;
var float NotedT;          // the demo's time then
var bool  bWorn;
var bool  bRan;            // the level has been updated since the last frame

var BM_Turn Turn;          // what a take waits for (MM_Core.StartRec)

var HUD    ModHUD;         // see Undress
var bool   bNoModHUD;      // IG+ has no such HUD
var int    ModLook;        // reads until it is looked for again
var Canvas NoCanvas;

event PostBeginPlay()
{
	Super.PostBeginPlay();
	Turn = Spawn(class'BM_Turn');
	if (Turn != None)
		Turn.Pair();
}

function Frame(DemoPlaybackSpec Spec)
{
	local float T;

	if (ModHUD != None && !class'MM_Core'.default.bRecordingNow)
		DropModHUD();
	T = Spec.Driver.GetCurrentTime();
	if (bRan)
	{
		bRan = false;
		// (in a take they are noted already, as they are drawn)
		if (!bWorn)
			Note(T);
		return;
	}
	// A seek in the pause: other players, or the same ones elsewhere.
	if (Spec.SeekTick != 0 || Spec.bSeeking || Abs(T - NotedT) > 0.05)
	{
		Release();
		Num = 0;
		return;
	}
	if (!bWorn)
		Wear(false);
}

function Note(float T)
{
	local Pawn P;

	Num = 0;
	NotedT = T;
	foreach AllActors(class'Pawn', P)
	{
		if (P.Role == ROLE_Authority || P.Mesh == None || P.bHidden || P.bDeleteMe)
			continue;
		Who[Num] = P;
		DrawnSeq[Num] = P.AnimSequence;
		DrawnFrame[Num] = P.AnimFrame;
		DrawnMesh[Num] = P.Mesh;
		Num++;
		if (Num >= MAXHELD)
			return;
	}
}

function bool AsDrawn(int i)
{
	return Who[i].AnimSequence == DrawnSeq[i] && Who[i].AnimFrame == DrawnFrame[i] && Who[i].Mesh == DrawnMesh[i];
}

// bTake: only those who had one of IG+'s on.
function Wear(bool bTake)
{
	local Pawn P;
	local int i;

	bWorn = true;
	for (i = 0; i < Num; i++)
	{
		P = Who[i];
		Worn[i] = 0;
		if (P == None || P.bDeleteMe || (bTake && Stripped[i] == 0) || AsDrawn(i))
			continue;
		Worn[i] = 1;
		RawSeq[i] = P.AnimSequence;
		RawFrame[i] = P.AnimFrame;
		RawMesh[i] = P.Mesh;
		RawOwner[i] = P.Owner;
		P.Mesh = DrawnMesh[i];
		P.AnimSequence = DrawnSeq[i];
		P.AnimFrame = DrawnFrame[i];
		P.SetOwner(self);
	}
}

// What the demo has set meanwhile stays.
function Release()
{
	local Pawn P;
	local int i;

	if (!bWorn)
		return;
	bWorn = false;
	for (i = 0; i < Num; i++)
	{
		P = Who[i];
		if (Worn[i] == 0 || P == None || P.bDeleteMe)
			continue;
		Worn[i] = 0;
		if (P.Mesh == DrawnMesh[i])
			P.Mesh = RawMesh[i];
		if (P.AnimSequence == DrawnSeq[i])
			P.AnimSequence = RawSeq[i];
		if (P.AnimFrame == DrawnFrame[i])
			P.AnimFrame = RawFrame[i];
		if (P.Owner == self)
			P.SetOwner(RawOwner[i]);
	}
}

// From a take, on either side of its read of the demo.
function BeforeRead(DemoPlaybackSpec Spec)
{
	local int i;

	Release();
	Num = 0;
	if (!FindModHUD(Spec))
		return;
	Note(0.0);
	Undress(Spec);
	for (i = 0; i < Num; i++)
	{
		Stripped[i] = 0;
		if (!AsDrawn(i))
			Stripped[i] = 1;
	}
}

function AfterRead(DemoPlaybackSpec Spec)
{
	if (Num == 0)
		return;
	NotedT = Spec.Driver.GetCurrentTime();
	Wear(true);
}

// IG+ takes its animations off in its HUDs' PostRender, last thing. The
// plainest one is kept here and asked for it: without a spectator's
// PlayerReplicationInfo it leaves before it draws anything, and all it does
// to the canvas on its way is done to one of our own.
function Undress(DemoPlaybackSpec Spec)
{
	local PlayerReplicationInfo PRI;

	PRI = Spec.PlayerReplicationInfo;
	Spec.PlayerReplicationInfo = None;
	ModHUD.PostRender(NoCanvas);
	Spec.PlayerReplicationInfo = PRI;
}

// Made from the package the players' class is of. Its timer is the match
// announcer's: the real HUD's goes on as it is.
//
// For a take alone (Frame): a seek back takes the viewer's HUD away with the
// demo's other actors, and udemo then puts up any it finds of the same class
// before it makes a new one. This one would come up, with its timer off.
function bool FindModHUD(DemoPlaybackSpec Spec)
{
	local PlayerPawn P;
	local class<HUD> K;
	local string Pkg;
	local int i;

	if (ModHUD != None && !ModHUD.bDeleteMe && ModHUD.Owner == Spec)
		return true;
	DropModHUD();
	if (bNoModHUD || --ModLook > 0)
		return false;
	ModLook = 30;
	foreach AllActors(class'PlayerPawn', P)
		if (P.IsA('bbPlayer'))
			break;
	if (P == None)
		return false;
	Pkg = string(P.Class);
	i = InStr(Pkg, ".");
	if (i > 0)
		K = class<HUD>(DynamicLoadObject(Left(Pkg, i) $ ".PureDMHUD", class'Class', true));
	if (K != None && ClassIsChildOf(K, class'ChallengeHUD'))
		ModHUD = Spawn(K, Spec);
	bNoModHUD = ModHUD == None;
	if (bNoModHUD)
		return false;
	ModHUD.SetTimer(0, false);
	if (NoCanvas == None)
		NoCanvas = New(None) class'Canvas';
	return NoCanvas != None;
}

function DropModHUD()
{
	local ChallengeHUD H;

	H = ChallengeHUD(ModHUD);
	ModHUD = None;
	if (H == None || H.bDeleteMe)
		return;
	if (H.ServerInfo != None)
		H.ServerInfo.Destroy();
	H.Destroy();
	ModLook = 0;
}

event Tick(float Delta)
{
	Release();
	bRan = true;
}

event Destroyed()
{
	local MM_Anchor A;

	Release();
	DropModHUD();
	foreach AllActors(class'MM_Anchor', A)
		if (A.Owner != None && A.Owner == Turn)
			A.SetOwner(None);
	if (Turn != None && !Turn.bDeleteMe)
		Turn.Destroy();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
}
