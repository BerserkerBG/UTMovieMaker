//=============================================================================
// BM_Repeater - the Repeater: repeats the recorder of a demo, a row of
// echoes behind him, each one showing him as he was a little longer ago.
//
// BM_Core makes one of these in every demo that is played, and calls Frame
// once a frame. Then it notes down where the player who recorded the demo
// is and how he looks - his place, which way he faces, his animation -
// against the demo's own time, and puts each echo (BM_Echo) where he was so
// many seconds of the demo ago: the first one Interval ago, the second twice
// that, and so on.
//
// What is noted is kept in a ring: History entries, the newest written over
// the oldest. Not every frame makes an entry - only when the demo has moved
// on by a step, which is a 250th of a second or, when the echoes reach
// further back than the ring would then hold, as much longer as it takes.
// An echo's moment mostly falls between two entries, and it is put between
// them accordingly.
//
// It goes by the demo's time and nothing else: a paused demo leaves the
// echoes standing, and slow motion spreads them no further apart. The demo's
// time is not simply asked of udemo, though: udemo's own figure is the time
// of the last packet it has read, which stands still from one packet to the
// next while the recorder, smoothed, moves on in every frame. So a time is
// kept here that runs on between packets (see Clock).
//
// A seek empties the ring: what was noted belongs to another place in the
// demo. The echoes then come back one after the other as the demo plays on,
// each when the demo has gone on for as long as the echo is behind. So does
// anything else that makes the demo's time jump by more than a second or run
// backwards, and a recorder that is another player than before.
//
// The frame's work is run from BM_Watch, after the level's own update, so
// that the recorder is noted where the frame shows him - smoothed, if
// something smooths him. It runs before Matte dresses anything up (see
// BM_Core.Frame), so the recorder is always noted as he really looks; Matte
// then dresses the echoes as it dresses him.
//
// The gun in his hand is echoed too, if the settings say so. The game draws
// a held gun as part of drawing a player, so the echoes are then of another
// kind, one the game takes for a player to that extent (BM_Body, and BM_Gun
// for the gun); without the gun they are plain meshes (BM_Echo). Changing
// the setting throws the echoes away and makes them anew.
//
// Not echoed: his shield belt or other effects, the flash at his gun's
// muzzle, and what is left of him when he dies.
//=============================================================================
class BM_Repeater extends Actor;

const History = 2048;
const MaxEchoes = 256;
const FineStep = 0.004;         // seconds: the shortest step between two entries
const Near = 60.0;              // units: echoes less than this apart lie over one another (see Even)
const Faintest = 0.002;         // a translucent echo with less brightness than this adds nothing to the picture

var BM_Core Core;               // the one that made this
var DemoPlaybackSpec Spec;      // udemo's spectator, whose screen this is (from Core)
var Pawn Rec;                   // the player echoed: the recorder (Core.Rec) or one picked by name (see Who)
var Pawn LastRec;               // the one the ring was noted for
var bool bRecSeen;              // he was to be seen in this frame, as he really is (for Status)

var Actor Echo[256];            // BM_Body while bBodies, else BM_Echo
var bool bBodies;

// Even's working space.
var Actor Lined[256];
var float Way[256];
var float WaySum[257];

// The ring. Head is the newest entry and Held how many there are.
var float RingT[2048];          // the demo's time, as Now counts it
var vector RingLoc[2048];
var rotator RingRot[2048];
var name RingSeq[2048];         // his animation, and how far into it
var float RingFrame[2048];
var Mesh RingMesh[2048];        // None: he was not to be seen
var Weapon RingGun[2048];       // the gun in his hand,
var Mesh RingGunMesh[2048];     // the mesh it had for being seen from outside (None: no gun),
var float RingGunScale[2048];   // that mesh's size,
var name RingGunSeq[2048];      // and the gun's own animation: its kick, its spin
var float RingGunFrame[2048];
var int Head, Held;

// The demo's time (see Clock).
var float Now;                  // as kept here, counted from Since
var float Since;                 // udemo's own figure when the ring was last emptied
var float Lead;                 // how far Now has run on past the last packet
var float LastRead;             // udemo's own figure in the frame before
var bool bHasLast;
var float LevelDelta;           // the time the level's last update stood for
var bool bFreshDelta;           // and that it was this frame's
var Actor Stepper;              // a recorder that steps the demo itself, if one is in the level
var int StepperWait;

// The level's own update: only its length is wanted, for Clock. A paused
// level has none.
event Tick(float Delta)
{
	LevelDelta = Delta;
	bFreshDelta = true;
}

// BM_Core calls this once a frame, after the level's update.
function Frame()
{
	Spec = Core.Spec;
	Rec = Who();
	if (Spec == None || Rec == None || !class'BM_RepeaterSettings'.default.bEnabled)
	{
		Clear();
		return;
	}
	// Another player than before: nothing that was noted is his.
	if (Rec != LastRec)
	{
		Clear();
		LastRec = Rec;
	}
	// Asked here, before Matte dresses him up (he may not be drawn then).
	bRecSeen = Seen();
	// A seek is still being finished: udemo counts a few frames after one.
	if (Spec.bSeeking || Spec.SeekTick != 0)
	{
		Clear();
		return;
	}
	Clock();
	Note(Now);
	// In a take's pass that does not show the echoes they are hidden, but the
	// recorder's past is still noted (see BM_PassSettings).
	if (class'BM_PassSettings'.default.bHideRep)
	{
		HideAll();
		return;
	}
	Place(Now);
}

function HideAll()
{
	local int k;

	for (k = 0; k < MaxEchoes; k++)
		Hide(k);
}

// The demo's time for this frame, in Now.
//
// udemo's own figure (Read) is the time of the last packet it has read. A
// demo has some tens of packets a second and the screen may show a few
// hundred frames, or - in slow motion - many frames to every packet; echoes
// placed by that figure would stand still between packets and then jump.
// So Now runs on by itself: by the length of the level's update, at the
// demo's speed, as udemo itself counts the time until the next packet is
// due. It is held to what udemo has read: never behind the last packet, and
// never more than a tenth of a second ahead of it.
//
// Where that would be wrong, it is not used. Paused, nothing runs on. In
// udemo's mode without a frame cap the packets are read as fast as frames
// are drawn, one each, and the packet's time is the frame's. And a recorder
// that steps the demo itself, frame by frame, holds the demo paused and
// reads it forward by its own exact step; it keeps the time it has read to
// in a variable (MM_Core: StepT, while bRecording), and that is the time
// then.
//
// A seek shows in udemo's own figure: it runs backwards, or on by more than
// a second in one frame. Then everything starts over.
//
// The sums are kept small. An hour into a demo udemo's figure is a number
// in the thousands, and a number that size cannot hold the ten-thousandth of
// a second a frame of slow motion adds: so what Now has run on past the
// last packet is kept by itself (Lead), and Now is counted from where the
// ring was last emptied (Since), not from the demo's beginning.
function Clock()
{
	local float Read, T;
	local bool bPaused;

	Read = Spec.Driver.GetCurrentTime();
	if (bHasLast && (Read < LastRead - 0.001 || Read > LastRead + 1.0))
		Clear();
	if (!bHasLast)
	{
		Since = Read;
		Lead = 0.0;
	}
	else
		// A packet has been read: that much of the lead is used up.
		Lead = FMax(Lead - (Read - LastRead), 0.0);
	LastRead = Read;
	bHasLast = true;

	FindStepper();
	if (Stepper != None && bool(Stepper.GetPropertyText("bRecording")))
	{
		T = float(Stepper.GetPropertyText("StepT"));
		// What it has read to is never behind the last packet, and not far
		// ahead of it: anything else is not this demo's time.
		if (T >= Read - 0.001 && T < Read + 1.0)
		{
			Lead = FMax(T - Read, 0.0);
			Now = (Read - Since) + Lead;
			bFreshDelta = false;
			return;
		}
	}
	bPaused = Level.Pauser != "" || Spec.Driver.IsPaused() != 0;
	if (bFreshDelta && !bPaused && Spec.Driver.PlayBackMode != 2)
		Lead += LevelDelta * Spec.Driver.mySpeed / FMax(Level.TimeDilation, 0.0001);
	bFreshDelta = false;
	Lead = FClamp(Lead, 0.0, 0.1);
	Now = (Read - Since) + Lead;
}

// The actor of a recorder that steps the demo, looked for now and then: by
// its class's name, so that nothing here depends on its being installed.
function FindStepper()
{
	local Actor A;

	if (Stepper != None && !Stepper.bDeleteMe)
		return;
	Stepper = None;
	if (StepperWait > 0)
	{
		StepperWait--;
		return;
	}
	StepperWait = 60;
	// (An actor's tag is its class's name unless something has changed it.)
	foreach AllActors(class'Actor', A, 'MM_Core')
		if (A.IsA('MM_Core') && !A.bDeleteMe)
		{
			Stepper = A;
			break;
		}
}

// Is he to be seen at all, as far as an echo is concerned.
function bool Seen()
{
	return !Rec.bHidden && Rec.Mesh != None && Rec.DrawType == DT_Mesh;
}

// Note him down for the demo's time T - if the demo has moved on by a step
// since the newest entry.
function Note(float T)
{
	local float Step;
	local Weapon W;

	// The ring is to reach back as far as the last echo, with a little to
	// spare.
	Step = FMax(FineStep, class'BM_RepeaterSettings'.static.Echoes() * class'BM_RepeaterSettings'.static.Gap() / (History - 16));
	if (Held > 0 && T < RingT[Head] + Step)
		return;
	Head++;
	if (Head >= History)
		Head = 0;
	if (Held < History)
		Held++;
	RingT[Head] = T;
	RingLoc[Head] = Rec.Location;
	RingRot[Head] = Rec.Rotation;
	RingSeq[Head] = Rec.AnimSequence;
	RingFrame[Head] = Rec.AnimFrame;
	if (Seen())
		RingMesh[Head] = Rec.Mesh;
	else
		RingMesh[Head] = None;
	// His gun is noted whether or not the echoes are to hold one: the
	// setting can then be changed and shows at once.
	W = Rec.Weapon;
	if (W != None && !W.bDeleteMe && W.ThirdPersonMesh != None)
	{
		RingGun[Head] = W;
		RingGunMesh[Head] = W.ThirdPersonMesh;
		RingGunScale[Head] = W.ThirdPersonScale;
		RingGunSeq[Head] = W.AnimSequence;
		RingGunFrame[Head] = W.AnimFrame;
	}
	else
	{
		RingGun[Head] = None;
		RingGunMesh[Head] = None;
	}
}

// Put every echo where he was at its moment. The echoes are asked for in
// order, each further back than the one before, so the ring is gone through
// once, from the newest entry backwards.
function Place(float T)
{
	local int k, n, i, Left;
	local float Gap, Dim, Want, Glow, F;
	local int Newer;
	local Actor E;

	// With a gun or without: echoes of the other kind go.
	if (bBodies != class'BM_RepeaterSettings'.default.bGun)
	{
		Scrap();
		bBodies = class'BM_RepeaterSettings'.default.bGun;
	}
	n = class'BM_RepeaterSettings'.static.Echoes();
	Gap = class'BM_RepeaterSettings'.static.Gap();
	Dim = class'BM_RepeaterSettings'.static.Dim();
	i = Head;           // the entry being looked at
	Left = Held;        // how many are left, this one included
	Newer = -1;         // the entry after it in time; none yet
	// The whole row's brightness, of which each echo passes on its part.
	Glow = class'BM_RepeaterSettings'.static.Bright();
	for (k = 0; k < MaxEchoes; k++)
	{
		if (k >= n)
		{
			Hide(k);
			continue;
		}
		Glow *= Dim;
		// Translucent, an echo is added to the picture by its brightness,
		// and one that has faded to nothing adds nothing: it is not drawn
		// at all then, which saves the game the work of a whole mesh. (All
		// those behind it are fainter still.) Nothing is forgotten for it -
		// the ring holds every echo's moment whether it is drawn or not, so
		// with the Fade turned up again it is back at once, where it
		// belongs.
		if (class'BM_RepeaterSettings'.default.bGhost && Rec.ScaleGlow * Glow < Faintest)
		{
			Hide(k);
			continue;
		}
		Want = T - Gap * (k + 1);
		// Back to the first entry that is not after the echo's moment.
		while (Left > 0 && RingT[i] > Want)
		{
			Newer = i;
			i--;
			if (i < 0)
				i = History - 1;
			Left--;
		}
		// The ring does not reach back that far yet: no echo - nor any of
		// those behind it.
		if (Left <= 0)
		{
			Hide(k);
			continue;
		}
		E = Echo[k];
		if (E == None || E.bDeleteMe)
		{
			if (bBodies)
				E = Spawn(class'BM_Body');
			else
				E = Spawn(class'BM_Echo');
			// (Something else in the game may answer a spawn with an
			// actor of its own: only what was asked for will do.)
			if (E != None && E.Class != class'BM_Body' && E.Class != class'BM_Echo')
			{
				E.Destroy();
				E = None;
			}
			Echo[k] = E;
			if (E == None)
				continue;
		}
		// How far from this entry to the next the moment is.
		F = 0.0;
		if (Newer >= 0 && RingT[Newer] > RingT[i])
			F = FClamp((Want - RingT[i]) / (RingT[Newer] - RingT[i]), 0.0, 1.0);
		Show(E, i, Newer, F, Glow);
	}
	if (class'BM_RepeaterSettings'.default.bGhost && class'BM_RepeaterSettings'.static.Evening() > 0.0)
		Even(n, class'BM_RepeaterSettings'.static.Evening());
}

// Translucent echoes are added to the picture, light on light: where
// several lie over one another the picture gets their sum, and a row of
// them on one spot is a white blot. Turning them all down does not cure
// that - the blot stays a blot long after the echoes that stand alone are
// gone. So each echo is turned down by how many others it shares its place
// with: an echo that stands alone keeps its brightness, ten on one spot get
// a tenth each, and their sum is one echo's again. How much of that is done
// is the setting (Amount: 0 none, 1 all of it).
//
// "Shares its place" is measured along the row: how far it is from echo to
// echo, added up. Every echo less than Near away that way counts, the more
// the nearer it is - so nothing jumps when one comes within reach. (Along
// the row, because that takes one walk through it however many echoes
// there are. Echoes of another part of the path that happen to cross are
// not counted.)
function Even(int n, float Amount)
{
	local int k, m, Lo, Hi;
	local float Sum, Cut, Run;
	local Actor E, Last;
	local BM_Body Body;

	// The echoes that show, in order, each with its way along the row
	// (Way) and the ways added up so far (WaySum).
	for (k = 0; k < n; k++)
	{
		E = Echo[k];
		if (E == None || E.bHidden)
			continue;
		if (Last != None)
			Run += VSize(E.Location - Last.Location);
		Last = E;
		Lined[m] = E;
		Way[m] = Run;
		WaySum[m + 1] = WaySum[m] + Run;
		m++;
	}
	// Lo and Hi: the first and the last echo within Near of echo k. Both
	// only ever move on.
	Lo = 0;
	Hi = 0;
	for (k = 0; k < m; k++)
	{
		while (Way[k] - Way[Lo] >= Near)
			Lo++;
		if (Hi < k)
			Hi = k;
		while (Hi + 1 < m && Way[Hi + 1] - Way[k] < Near)
			Hi++;
		// Each of them counts 1 less its distance over Near: the count,
		// less the distances added up, over Near.
		Sum = (Hi - Lo + 1)
			- (((k - Lo) * Way[k] - (WaySum[k] - WaySum[Lo]))
			+ ((WaySum[Hi + 1] - WaySum[k + 1]) - (Hi - k) * Way[k])) / Near;
		if (Sum <= 1.001)
			continue;
		E = Lined[k];
		Cut = Sum ** (-Amount);
		E.ScaleGlow *= Cut;
		if (E.AmbientGlow != 255)
			E.AmbientGlow = byte(E.AmbientGlow * Cut);
		Body = BM_Body(E);
		if (Body != None && Body.Weapon != None && Body.Gun != None)
		{
			Body.Gun.ScaleGlow = E.ScaleGlow;
			Body.Gun.AmbientGlow = E.AmbientGlow;
		}
	}
	for (k = 0; k < m; k++)
		Lined[k] = None;
}

// Echo E as the recorder was between entry A and the one after it, B: F of
// the way from the one to the other.
function Show(Actor E, int A, int B, float F, float Glow)
{
	local vector L;
	local rotator R;
	local float Fr, GunFr;
	local int k;
	local BM_Body Body;

	if (RingMesh[A] == None)
	{
		E.bHidden = true;
		return;
	}
	L = RingLoc[A];
	R = RingRot[A];
	Fr = RingFrame[A];
	GunFr = RingGunFrame[A];
	// Between two entries: his place and the way he faced on the straight
	// line from one to the other. Not across a jump - a teleporter, a new
	// life - which is told by its length: there the echo stays at the older
	// place until its moment has passed the jump. His animation only where
	// it ran on in the same sequence; where it began anew or changed, the
	// older entry's stands.
	if (B >= 0 && F > 0.0 && RingMesh[B] != None && VSize(RingLoc[B] - L) < 200.0)
	{
		L += (RingLoc[B] - L) * F;
		R.Pitch += Turn(RingRot[B].Pitch - R.Pitch) * F;
		R.Yaw += Turn(RingRot[B].Yaw - R.Yaw) * F;
		R.Roll += Turn(RingRot[B].Roll - R.Roll) * F;
		if (RingSeq[B] == RingSeq[A] && RingFrame[B] >= Fr && Fr >= 0.0)
			Fr += (RingFrame[B] - Fr) * F;
		// His gun's animation by the same rule.
		if (RingGunMesh[A] != None && RingGunMesh[B] == RingGunMesh[A] && RingGunSeq[B] == RingGunSeq[A]
			&& RingGunFrame[B] >= GunFr && GunFr >= 0.0)
			GunFr += (RingGunFrame[B] - GunFr) * F;
	}
	E.SetLocation(L);
	E.SetRotation(R);
	E.Mesh = RingMesh[A];
	E.AnimSequence = RingSeq[A];
	E.AnimFrame = Fr;
	// How he looks is taken from him as he is now: his skins, his size.
	E.Skin = Rec.Skin;
	for (k = 0; k < 8; k++)
		E.MultiSkins[k] = Rec.MultiSkins[k];
	E.Texture = Rec.Texture;
	E.DrawScale = Rec.DrawScale;
	E.PrePivot = Rec.PrePivot;
	E.Fatness = class'BM_RepeaterSettings'.static.Fat(Rec.Fatness);
	E.bMeshEnviroMap = Rec.bMeshEnviroMap;
	E.bMeshCurvy = Rec.bMeshCurvy;
	E.bNoSmooth = Rec.bNoSmooth;
	E.LODBias = Rec.LODBias;
	// Unlit: drawn at full brightness, whatever light there is where it
	// stands.
	E.bUnlit = Rec.bUnlit || class'BM_RepeaterSettings'.default.bUnlit;
	// Translucent, each echo fainter than the one before; or drawn as he is
	// himself, and each one darker. The light he gives himself is dimmed
	// with the rest (but for 255, which is not an amount: it makes a mesh
	// pulse).
	if (class'BM_RepeaterSettings'.default.bGhost)
		E.Style = STY_Translucent;
	else
		E.Style = Rec.Style;
	E.ScaleGlow = FClamp(Rec.ScaleGlow * Glow, 0.0, 16.0);
	if (Rec.AmbientGlow == 255)
		E.AmbientGlow = 255;
	else
		E.AmbientGlow = byte(FMin(Rec.AmbientGlow * Glow, 254.0));
	// The gun he held then, drawn like the echo that holds it. (After the
	// look above, which the gun takes over.)
	Body = BM_Body(E);
	if (Body != None)
		Body.Hold(RingGun[A], RingGunMesh[A], RingGunScale[A], RingGunSeq[A], GunFr);
	E.bHidden = false;
}

// A difference between two rotation values, the short way round.
function int Turn(int D)
{
	D = D & 65535;
	if (D > 32767)
		D -= 65536;
	return D;
}

function Hide(int k)
{
	if (Echo[k] != None && !Echo[k].bDeleteMe)
		Echo[k].bHidden = true;
}

// Every echo there is, destroyed (an BM_Body takes its gun with it).
function Scrap()
{
	local int k;

	for (k = 0; k < MaxEchoes; k++)
	{
		if (Echo[k] != None && !Echo[k].bDeleteMe)
			Echo[k].Destroy();
		Echo[k] = None;
	}
}

// Nothing noted, no echo to be seen: the start, and every new start.
function Clear()
{
	local int k;

	Held = 0;
	Head = 0;
	bHasLast = false;
	for (k = 0; k < MaxEchoes; k++)
		Hide(k);
}

// What the Echo Repeater tab says under its Enable box.
// The player to echo: the recorder, or the one whose name the settings
// give (as the scoreboard shows it; None while he is not in the level).
function Pawn Who()
{
	local Pawn P;
	local string N;

	if (class'BM_RepeaterSettings'.default.Target == 0)
		return Core.Rec;
	N = class'BM_RepeaterSettings'.default.TargetName;
	if (N == "")
		return None;
	foreach AllActors(class'Pawn', P)
		if (!P.bDeleteMe && P.PlayerReplicationInfo != None && P.PlayerReplicationInfo.PlayerName ~= N && !P.IsA('Spectator'))
			return P;
	return None;
}

function string Status()
{
	if (Core.Spec == None)
		return "No demo is playing.";
	if (class'BM_RepeaterSettings'.default.Target == 1 && Rec == None)
		return "No player named \"" $ class'BM_RepeaterSettings'.default.TargetName $ "\" is here now.";
	if (class'BM_RepeaterSettings'.default.Target == 0 && Core.Rec == None)
		return "This demo has no recorder to echo (a server's demo).";
	if (!class'BM_RepeaterSettings'.default.bEnabled)
		return "A demo is playing. The Repeater is off.";
	if (Rec == None || !bRecSeen)
		return "The player echoed is not to be seen just now.";
	if (Rec.PlayerReplicationInfo != None)
		return "Echoing" @ Rec.PlayerReplicationInfo.PlayerName $ ".";
	return "Echoing the recorder.";
}

// BM_Core calls this before a level change.
function Shutdown()
{
	Clear();
}

event Destroyed()
{
	Scrap();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bGameRelevant=True
}
