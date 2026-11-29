//=============================================================================
// BM_Clean - Clean Plate: the shot with the action taken out of it (see
// BM_CleanSettings).
//
// BM_Core makes one of these in every demo that is played, and calls Restore
// and Frame once a frame, as it does Matte's Undress and Frame. While the
// frame about to be drawn is a clean plate, every actor of a kind the tab
// removes is given DrawType DT_None for that frame, and given its own back at
// the start of the next frame's work (Restore), before anything else looks at
// it. A take with passes holds the demo between its passes, so the demo never
// sees the change. What the demo itself sets meanwhile wins.
//
// The renderer leaves out what is not drawn by an actor's DrawType: the
// first-person gun (drawn by the HUD) and decals - shadows, scorch marks and
// blood (MOVIECLEAN GUN=1 DECALS=1). The map, its movers and the lights'
// coronas are always drawn. The HUD is left out of a clean plate (BM_Core).
//=============================================================================
class BM_Clean extends Actor;

const MaxHidden = 2048;

var BM_Core Core;
var bool bOn;                   // this frame is a clean plate
var Actor Hidden[2048];         // what was given DT_None for this frame,
var EDrawType RealDraw[2048];   // and its own DrawType
var int NumHidden;
var string Sent;                // what the renderer was told last (nothing is said while it stays off)
var int Removed;                // how many were left out of the last clean frame (for Status)

// Once a frame, from BM_Core, after Matte.
function Frame()
{
	local bool bWant;
	local string S;

	bWant = Core.Spec != None && Core.Viewer != None && class'BM_CleanSettings'.static.Active(true);
	S = class'BM_CleanSettings'.static.Command(bWant);
	if (Core.Viewer != None && S != Sent)
	{
		Sent = S;
		Core.Viewer.ConsoleCommand(S);
	}
	bOn = bWant;
	if (!bWant)
		return;
	HideAll();
	Removed = NumHidden;
}

// Every actor the tab removes, not drawn in the frame about to be drawn.
function HideAll()
{
	local Actor A;
	local int Rule;

	foreach AllActors(class'Actor', A)
	{
		if (A.bDeleteMe || A.bHidden || A.DrawType == DT_None || A.DrawType == DT_Brush)
			continue;
		if (A == Core.Viewer || A.IsA('Decal') || A.IsA('Mover'))
			continue;
		if (A.IsA('BM_Clean') || A.IsA('BM_Core'))
			continue;
		Rule = class'BM_CleanSettings'.static.ClassesRule(A);
		if (Rule == -1)
			Rule = KindRule(A);
		if (Rule == 0)
			Hide(A);
	}
}

// 0 Remove, 1 Keep, by what A is.
function int KindRule(Actor A)
{
	local Pawn P;

	P = Pawn(A);
	if (P != None)
	{
		if (P.IsA('Spectator'))
			return 1;
		return PawnMode(P);
	}
	if (A.IsA('BM_Echo'))
		return class'BM_CleanSettings'.default.RecorderMode;
	// a gun in a player's hand, or what stands on him (a flag, a hat, a
	// power-up's shell): with the player
	if (Pawn(A.Owner) != None && Pawn(A.Owner).Weapon == A)
	{
		if (FirstPersonGun(A))
			return 1;   // the renderer's (GunMode)
		return PawnMode(Pawn(A.Owner));
	}
	if (Pawn(A.Base) != None && !A.IsA('Weapon'))
		return PawnMode(Pawn(A.Base));
	if (A.IsA('Carcass'))
		return class'BM_CleanSettings'.default.BodyMode;
	if (A.IsA('Projectile'))
		return class'BM_CleanSettings'.default.ProjMode;
	if (A.IsA('Effects'))
		return class'BM_CleanSettings'.default.EffectMode;
	if (A.IsA('Inventory'))
	{
		if (A.Owner == None)
			return class'BM_CleanSettings'.default.PickupMode;
		return PawnMode(Pawn(A.Owner));
	}
	// a mesh the camera itself carries is a mod's first-person gun
	if (A.DrawType == DT_Mesh && A.Owner != None && A.Owner == Core.Viewer)
		return class'BM_CleanSettings'.default.GunMode;
	return class'BM_CleanSettings'.default.OtherMode;
}

function int PawnMode(Pawn P)
{
	if (P == None)
		return class'BM_CleanSettings'.default.OtherMode;
	if (P == Core.Rec || P.IsA('BM_Body'))
		return class'BM_CleanSettings'.default.RecorderMode;
	return class'BM_CleanSettings'.default.PlayerMode;
}

// Whether A is the gun the camera sees in first person (the renderer leaves
// it out by GunMode; as an actor it stays as it is, so the HUD can draw it).
function bool FirstPersonGun(Actor A)
{
	local Actor Seen;

	if (Core.Spec == None || Core.Spec.bBehindView)
		return false;
	Seen = Core.Spec.ViewTarget;
	if (Seen == None)
		Seen = Core.Spec;
	return A.Owner == Seen;
}

function Hide(Actor A)
{
	if (NumHidden >= MaxHidden)
		return;
	Hidden[NumHidden] = A;
	RealDraw[NumHidden] = A.DrawType;
	NumHidden++;
	A.DrawType = DT_None;
}

// Everything as it really is. What the demo has set since stays as the demo
// has it.
function Restore()
{
	local int i;
	local Actor A;

	for (i = 0; i < NumHidden; i++)
	{
		A = Hidden[i];
		Hidden[i] = None;   // nothing held on to from one frame to the next
		if (A == None || A.bDeleteMe)
			continue;
		if (A.DrawType == DT_None)
			A.DrawType = RealDraw[i];
	}
	NumHidden = 0;
}

// What the Clean Plate tab says under its Enable box.
function string Status()
{
	if (Core.Spec == None)
		return "No demo is playing.";
	if (class'BM_PassSettings'.default.bInTake)
		return "A take with passes: the Clean Plate pass decides.";
	if (!class'BM_CleanSettings'.default.bEnabled)
		return "A demo is playing. Clean Plate is off.";
	if (!bOn)
		return "Clean Plate is starting.";
	return "Clean Plate is on:" @ Removed @ "actors left out.";
}

function TurnOff()
{
	Restore();
	if (Sent != default.Sent && Core != None && Core.Viewer != None)
		Core.Viewer.ConsoleCommand(default.Sent);
	Sent = default.Sent;
	bOn = false;
}

// BM_Core calls this before the level goes.
function Shutdown()
{
	TurnOff();
}

event Destroyed()
{
	TurnOff();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bGameRelevant=True
	Sent="MOVIECLEAN 0"
}
