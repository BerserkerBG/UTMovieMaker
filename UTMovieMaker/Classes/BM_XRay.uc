//=============================================================================
// BM_XRay - X-ray: players (and what else the X-ray tab names) drawn again
// on top of the finished picture, so they show through walls; and, if
// wanted, a ghost outline around each of them.
//
// ONLY IN DEMOS. Seeing through walls in a game would be cheating, and could
// get a player banned. So:
// - BM_Core makes this, and BM_Core exists only where udemo plays a demo:
//   no game, online or offline, ever has one.
// - this actor checks for itself, every frame, that a demo is being played
//   and that the core that made it is there; if not, it takes its hooks out
//   and destroys itself, before anything is drawn. Made any other way (by
//   summon, in a game of your own) it is gone as soon as it is made.
// - its hooks into the HUD (BM_XRayHook, BM_XRayMut) are made by it, in the
//   demo's level, and go with it.
//
// HOW. When the game has drawn the world, it draws what is in front of the
// camera's eyes (a gun) and the HUD on top. Two of the calls it makes there
// are taken over (see BM_XRayHook and BM_XRayMut). From there everything
// that a row of the X-ray tab is for is drawn once more, with the depth of
// the picture wiped first: the walls no longer hide it, but the things
// drawn this way still hide each other as they should.
//
// THE GHOST OUTLINE is drawn first: each of them in one colour, eight times
// over, shifted a few pixels up, down, to the sides and on the slants
// (PrePivot, the offset a mesh is drawn at - it does not move the actor);
// a thick one in rings of eight, every 2 pixels, so it has no gaps.
// The depth is wiped again after the outlines, and then they are drawn
// themselves, over their outlines: what is left of an outline is a rim
// around each, as thick on the screen near and far, behind every one of
// them. Only solid meshes get one (see Outlined). (Fatness, the game's
// own way to draw a mesh fatter, was tried: it goes by the world's units,
// at most 8 or so, a pixel or two away from the camera - too thin.)
//
// What is drawn is drawn as the game would draw it, or in another look for
// that moment only (see Look): everything about it is put back as it was
// straight after.
//=============================================================================
class BM_XRay extends Actor;

const NumRows = 16;
const MaxItems = 512;
const SolidGlow = 2.0;          // a solid colour at its brightest (as Matte's white)
const SeeGlow = 1.2;            // a see-through colour: clear, but what is behind it shows
const UnlitGlow = 1.5;          // "unlit": a little brighter than lit

var BM_Core Core;               // the core that made this
var BM_XRayHook Hook;           // in the spectator's gun slot (see BM_XRayHook)
var BM_XRayMut Mut;             // in the HUD's chain (see BM_XRayMut)
var HUD MutHUD;                 // whose chain
var int Frame;                  // counts the frames, see Paint
var int PaintedFrame;           // the frame it was last drawn in
var int Drawn;                  // how many things were drawn the last time
var string Status;              // for the X-ray tab (see BM_Core.XRayStatus)

// A row's mesh or class, looked up once for the name it has.
var string LookedUp[16];
var byte LookedKind[16];        // what it was looked up as (1 mesh, 2 class)
var Mesh RowMesh[16];
var class<Actor> RowClass[16];

// The classes of BM_Shots, looked up once: weapon W's are ShotClass[ShotFirst[W]]
// on, ShotCount[W] of them (0 is all weapons: every one, and Projectile).
var class<Actor> ShotClass[256];
var int ShotFirst[16], ShotCount[16];
var int NumShots;
var bool bShotsLoaded;

// The camera, as near as it is known, for the outline: where it is, and how
// many world units one pixel is per unit away from it.
var vector CamLoc;
var float PixelScale;

// What is drawn this frame, and by which row.
var Actor Item[512];
var byte ItemRow[512];
var int NumItems;

// An actor's look, while it is drawn in another.
struct LookSave
{
	var Texture Tex;
	var bool bEnv, bUnlit, bHidden;
	var float Glow;
	var ERenderStyle Style;
	var vector Pivot;
};

event PostBeginPlay()
{
	Core = BM_Core(Owner);
	// (The core is only told of this once it is made: see Allowed.)
	if (!Allowed(true))
		Destroy();
}

// Whether X-ray may draw now: a demo is being played by udemo, the core of
// UTMovieMaker that made this is there and sees it, and X-ray is on.
// bStarting: this is being made, and the core does not know of it yet.
function bool Allowed(optional bool bStarting)
{
	if (Core == None || Core.bDeleteMe || (!bStarting && Core.XRay != self))
		return false;
	if (class'udnative'.static.DemoActive(XLevel) != 2)
		return false;
	if (Core.Spec == None || Core.Spec.bDeleteMe || Core.Viewer != Core.Spec)
		return false;
	return class'BM_XRaySettings'.default.bEnabled;
}

event Tick(float Delta)
{
	if (!Allowed())
	{
		Destroy();
		return;
	}
	Frame++;
	HookUp();
	// Not drawn for a few frames: nothing calls it (see BM_XRayHook and BM_XRayMut).
	if (PaintedFrame < Frame - 2)
		Status = "X-ray on, not drawn: UT's HUD is hidden. Show it, or use BersCam's Clean HUD or free cam.";
	else
		Status = "X-ray is on:" @ Drawn @ "drawn.";
}

//-----------------------------------------------------------------------------
// The hooks.

// Both hooks in place, every frame (the HUD and the spectator's gun slot can
// change hands: BersCam's Clean HUD, say, stands in for UT's HUD, and hands
// it back).
function HookUp()
{
	local Mutator M;
	local HUD H;
	local int n;

	if (Hook == None || Hook.bDeleteMe)
	{
		Hook = Spawn(class'BM_XRayHook', self);
		if (Hook != None)
			Hook.Draw = self;
	}
	if (Hook != None)
		Hook.Take(Core.Spec);
	if (Mut == None || Mut.bDeleteMe)
	{
		Mut = Spawn(class'BM_XRayMut', self);
		if (Mut != None)
			Mut.Draw = self;
		MutHUD = None;
	}
	H = Core.Spec.myHUD;
	if (Mut == None || H == None)
		return;
	if (H == MutHUD)
	{
		// (At most 64 along it: a chain that loops would hang the game.)
		for (M = H.HUDMutator; M != None && n < 64; M = M.NextHUDMutator)
		{
			if (M == Mut)
				return;
			n++;
		}
	}
	// Another HUD now (or ours was taken out of its chain): out of the old
	// HUD's chain, which closes up behind it as it was, and at the head of
	// this one's. (One add-on can be in one chain only: it has one "next".)
	UnlinkMut();
	Mut.NextHUDMutator = H.HUDMutator;
	H.HUDMutator = Mut;
	MutHUD = H;
}

// The HUD add-on out of every HUD's chain.
function UnlinkMut()
{
	local Mutator M;
	local HUD H;
	local int n;

	if (Mut == None)
		return;
	foreach AllActors(class'HUD', H)
	{
		if (H.HUDMutator == Mut)
			H.HUDMutator = Mut.NextHUDMutator;
		n = 0;
		for (M = H.HUDMutator; M != None && n < 64; M = M.NextHUDMutator)
		{
			if (M.NextHUDMutator == Mut)
				M.NextHUDMutator = Mut.NextHUDMutator;
			n++;
		}
	}
	Mut.NextHUDMutator = None;
	MutHUD = None;
}

// Both hooks out: the gun slot as it was, the HUD's chain without ours.
function Unhook()
{
	if (Hook != None && !Hook.bDeleteMe)
	{
		Hook.GiveBack();
		Hook.Destroy();
	}
	Hook = None;
	if (Mut != None && !Mut.bDeleteMe)
	{
		UnlinkMut();
		Mut.Destroy();
	}
	Mut = None;
}

event Destroyed()
{
	Unhook();
	Super.Destroyed();
}

//-----------------------------------------------------------------------------
// The drawing.

// From either hook. Both can be called in one frame: it is drawn once.
function Paint(Canvas C)
{
	local Actor A;
	local Pawn P;
	local int i;
	local bool bAny;

	if (PaintedFrame == Frame || !Allowed())
		return;
	PaintedFrame = Frame;
	// Left out of a take's pass that does not show it (see BM_PassSettings).
	if (class'BM_PassSettings'.default.bHideXRay)
		return;
	// Only pawns are looked at, unless a row is for a mesh, a class or
	// projectiles.
	for (i = 0; i < NumRows; i++)
		if (class'BM_XRaySettings'.static.On(i) && class'BM_XRaySettings'.static.KindOf(i) != 0)
		{
			LookUp(i);
			bAny = true;
		}
	NumItems = 0;
	if (bAny)
	{
		foreach AllActors(class'Actor', A)
			Add(A);
	}
	else
	{
		foreach AllActors(class'Pawn', P)
			Add(P);
	}
	Drawn = NumItems;
	if (NumItems == 0)
		return;
	// MMOpenGL wipes the depth of the level's surfaces only, and keeps the
	// outlines outside the bodies by itself (see PaintMasked); with any
	// other renderer the whole depth is wiped, as ever.
	if (Left(Core.Spec.ConsoleCommand("MOVIEXRAYZ"), 12) ~= "xray z world")
		PaintMasked(C);
	else
		PaintPlain(C);
	// Nothing held on to from one frame to the next.
	for (i = 0; i < NumItems; i++)
		Item[i] = None;
	NumItems = 0;
}

// Whether item i's row draws only its outline.
function bool OutlineOnly(int i)
{
	return class'BM_XRaySettings'.static.LookOf(ItemRow[i]) == 4;
}

// Whether item i gets a ghost outline: its row's outline only, or the
// outline for all.
function bool WantsOutline(int i)
{
	return Outlined(Item[i]) && (OutlineOnly(i) || class'BM_XRaySettings'.default.bOutline);
}

// With MMOpenGL. Only the level's surfaces were wiped from the depth, so a
// mesh in front of what is drawn here still hides it. The bodies are drawn
// first, marking where they are (an outline-only one marks without being
// drawn), then the outlines only outside every mark: a rim round each,
// and through a wall nothing but the rim.
function PaintMasked(Canvas C)
{
	local int i;
	local bool bAny;

	Core.Spec.ConsoleCommand("MOVIEXRAYMASK 1");
	for (i = 0; i < NumItems; i++)
		if (!OutlineOnly(i))
			DrawOne(C, Item[i], ItemRow[i], false);
	for (i = 0; i < NumItems; i++)
		if (OutlineOnly(i) && WantsOutline(i))
		{
			if (!bAny)
				Core.Spec.ConsoleCommand("MOVIEXRAYMASK 3");
			bAny = true;
			DrawOne(C, Item[i], ItemRow[i], false);
		}
	FindCamera(C);
	Core.Spec.ConsoleCommand("MOVIEXRAYMASK 2");
	for (i = 0; i < NumItems; i++)
		if (WantsOutline(i))
			DrawOutline(C, Item[i], false);
	Core.Spec.ConsoleCommand("MOVIEXRAYMASK 0");
}

// Any other renderer: the whole depth wiped, the outlines first, then (the
// depth wiped again) what they go round. Outline only: the outline alone,
// a silhouette in its colour.
function PaintPlain(Canvas C)
{
	local int i;
	local bool bFirst;

	FindCamera(C);
	bFirst = true;
	for (i = 0; i < NumItems; i++)
		if (WantsOutline(i))
		{
			DrawOutline(C, Item[i], bFirst);
			bFirst = false;
		}
	bFirst = true;
	for (i = 0; i < NumItems; i++)
		if (!OutlineOnly(i))
		{
			DrawOne(C, Item[i], ItemRow[i], bFirst);
			bFirst = false;
		}
}

// A, to be drawn this frame if a row is for it.
function Add(Actor A)
{
	local int Row;

	if (NumItems >= MaxItems)
		return;
	Row = RowFor(A);
	if (Row < 0)
		return;
	Item[NumItems] = A;
	ItemRow[NumItems] = Row;
	NumItems++;
}

// Row i's mesh or class, looked up again when its name or kind has
// changed; or, for projectiles, BM_Shots' classes, once.
function LookUp(int i)
{
	local string S;
	local int K;

	K = class'BM_XRaySettings'.static.KindOf(i);
	if (K == 3)
	{
		LoadShots();
		return;
	}
	S = class'BM_XRaySettings'.static.NameOf(i);
	if (S == LookedUp[i] && LookedKind[i] == K)
		return;
	LookedUp[i] = S;
	LookedKind[i] = K;
	RowMesh[i] = None;
	RowClass[i] = None;
	if (S == "" || InStr(S, ".") < 0)
		return;
	if (K == 1)
		RowMesh[i] = Mesh(DynamicLoadObject(S, class'Mesh', true));
	else
		RowClass[i] = class<Actor>(DynamicLoadObject(S, class'Class', true));
}

// Every weapon's classes (BM_Shots), looked up by their names. One that
// cannot be found (a package not there) is left out.
function LoadShots()
{
	local int W;
	local string L, N;
	local class<Actor> C;

	if (bShotsLoaded)
		return;
	bShotsLoaded = true;
	for (W = 1; W <= class'BM_Shots'.static.Num(); W++)
	{
		ShotFirst[W] = NumShots;
		L = class'BM_Shots'.static.Classes(W);
		while (L != "")
		{
			if (InStr(L, " ") < 0)
			{
				N = L;
				L = "";
			}
			else
			{
				N = Left(L, InStr(L, " "));
				L = Mid(L, InStr(L, " ") + 1);
			}
			if (N == "" || NumShots >= ArrayCount(ShotClass))
				continue;
			C = class<Actor>(DynamicLoadObject(N, class'Class', true));
			if (C != None)
			{
				ShotClass[NumShots] = C;
				NumShots++;
			}
		}
		ShotCount[W] = NumShots - ShotFirst[W];
	}
}

// Whether A is something weapon W fires or leaves about.
function bool IsShot(Actor A, int W)
{
	local int i, First, Last;

	if (W == 0)
	{
		// Every projectile - but shell cases, which are projectiles too.
		if (A.IsA('Projectile') && !A.IsA('UT_ShellCase') && !A.IsA('ShellCase'))
			return true;
		First = 0;
		Last = NumShots;
	}
	else
	{
		First = ShotFirst[W];
		Last = First + ShotCount[W];
	}
	// The very class: a class made from one of these is another weapon's
	// (UT_WallHit's are the hammer's, the minigun's, the sniper's...).
	for (i = First; i < Last; i++)
		if (A.Class == ShotClass[i])
			return true;
	return false;
}

// Whether pawn P is one of those Who (see BM_XRaySettings) is for.
function bool IsWho(Pawn P, int Who, bool bRec, optional string Name)
{
	switch (Who)
	{
		case 0: return true;
		case 1: return bRec;
		case 2: return !bRec;
		case 3: return !bRec && IsEnemy(P);
		case 8: return Name != "" && P.PlayerReplicationInfo != None && P.PlayerReplicationInfo.PlayerName ~= Name;
	}
	// A team: 0 red, 1 blue, 2 green, 3 gold.
	return TeamOf(P) == Who - 4;
}

// Whether P is not on the recorder's team. Without a recorder (a demo a
// server recorded) there is no such team, and nobody is; in a game without
// teams, everybody but him is.
function bool IsEnemy(Pawn P)
{
	local int T;

	if (Core.Rec == None)
		return false;
	T = TeamOf(Core.Rec);
	if (T == 255)
		return true;
	return TeamOf(P) != T;
}

// P's team: 0 red, 1 blue, 2 green, 3 gold; 255 none.
function int TeamOf(Pawn P)
{
	if (P == None || P.PlayerReplicationInfo == None)
		return 255;
	return P.PlayerReplicationInfo.Team;
}

// Whether A is to be drawn at all, and by which row: the first that is for
// it. -1: not drawn.
function int RowFor(Actor A)
{
	local int i;
	local Pawn P;
	local bool bRec;

	if (A == None || A.bDeleteMe || A.bHidden || A.DrawType == DT_None || A.DrawType == DT_Brush)
		return -1;
	if (A.DrawType == DT_Mesh && A.Mesh == None)
		return -1;
	// Not the camera itself, nor the one whose eyes it looks through.
	if (A == Core.Spec || A.IsA('Spectator') || A == self || A == Hook)
		return -1;
	if (A == Core.Spec.ViewTarget && !Core.Spec.bBehindView)
		return -1;
	// What its owner is not to see, when the camera is in his eyes.
	if (A.bOwnerNoSee && A.Owner != None && A.Owner == Core.Spec.ViewTarget && !Core.Spec.bBehindView)
		return -1;
	P = Pawn(A);
	if (P != None)
		bRec = (P == Core.Rec || P.IsA('BM_Body'));
	for (i = 0; i < NumRows; i++)
	{
		if (!class'BM_XRaySettings'.static.On(i))
			continue;
		switch (class'BM_XRaySettings'.static.KindOf(i))
		{
			case 0:
				if (P != None && IsWho(P, class'BM_XRaySettings'.static.WhoOf(i), bRec, class'BM_XRaySettings'.default.PlayerName[i]))
					return i;
				break;
			case 1:
				if (RowMesh[i] != None && A.Mesh == RowMesh[i])
					return i;
				break;
			case 2:
				if (RowClass[i] != None && ClassIsChildOf(A.Class, RowClass[i]))
					return i;
				break;
			case 3:
				if (IsShot(A, class'BM_XRaySettings'.static.WeaponOf(i)))
					return i;
				break;
		}
	}
	return -1;
}

// Whether A gets an outline: a solid mesh only. A sprite is a flat picture,
// and a see-through mesh (Style translucent or modulated: a shock beam, a
// shock ring, a flash) is mostly made of flat pictures too; in one colour
// they would be squares and discs. A mesh of particles is sprites. (A
// solid mesh with see-through parts of its own still gets one: those
// parts come out faint in the outline's colour.)
function bool Outlined(Actor A)
{
	if (A.DrawType != DT_Mesh || A.bParticles)
		return false;
	return A.Style == STY_Normal || A.Style == STY_Masked;
}

// Where the camera is, near enough, and its field of view. Flying free it
// is the spectator; looking through a player, his eyes; behind a player, a
// little behind him; through BersCam's camera, that.
function FindCamera(Canvas C)
{
	local Actor V;
	local float FOV;

	V = Core.Spec.ViewTarget;
	if (V == None || V == Core.Spec)
		CamLoc = Core.Spec.Location + vect(0,0,1) * Core.Spec.EyeHeight;
	else if (Pawn(V) != None && !Core.Spec.bBehindView)
		CamLoc = V.Location + vect(0,0,1) * Pawn(V).EyeHeight;
	else if (Pawn(V) != None)
		CamLoc = V.Location - 150 * vector(Core.Spec.ViewRotation);
	else
		CamLoc = V.Location;
	FOV = FClamp(Core.Spec.FOVAngle, 1, 170);
	PixelScale = Tan(FOV * Pi / 360.0) / FMax(1.0, C.ClipX * 0.5);
}

// A's ghost outline: A in one colour, shifted eight ways, by the thickness
// set in pixels, crossways to the line from the camera to it - and, for a
// thick one, eight ways again for every 2 pixels short of that, each ring
// turned a little from the last. At thickness 0 it is A in that colour,
// not shifted at all: hidden behind A itself, unless A is see-through.
function DrawOutline(Canvas C, Actor A, bool bFirst)
{
	local Pawn P;
	local Actor G;
	local LookSave SA, SG;
	local vector D, Right, Up, Off;
	local float Size, Px, Turn, Dist;
	local int k, r, Rings, Ways;

	if (A == None || A.bDeleteMe)
		return;
	P = Pawn(A);
	if (P != None && P.Weapon != None && !P.Weapon.bDeleteMe)
		G = P.Weapon;
	D = A.Location - CamLoc;
	Dist = VSize(D);
	Px = class'BM_XRaySettings'.static.OutlineSizeOf();
	Rings = Clamp(int((Px + 1.99) / 2), 1, 16);
	Ways = 8;
	if (Px <= 0)
		Ways = 1;
	D = Normal(D);
	Right = Normal(D cross vect(0,0,1));
	if (VSize(Right) < 0.5)
		Right = vect(0,1,0);
	Up = Normal(Right cross D);
	SaveLook(A, SA);
	if (G != None)
		SaveLook(G, SG);
	SetLook(A, 4, 0);
	if (G != None)
		SetLook(G, 4, 0);
	for (r = 0; r < Rings; r++)
	{
		// The outermost ring at the thickness set, the others 2 pixels in
		// (but not less than 1).
		Size = Dist * PixelScale * FMax(FMin(Px, 1.0), Px - 2 * r);
		Turn = (r % 2) * Pi / 8;
		for (k = 0; k < Ways; k++)
		{
			Off = Right * Cos(k * Pi / 4 + Turn) + Up * Sin(k * Pi / 4 + Turn);
			// (Only A is shifted: the gun in his hand is drawn where his hand
			// is, and goes with him - shifted as well, it went twice as far.)
			A.PrePivot = SA.Pivot + Off * Size;
			C.DrawActor(A, false, bFirst && r == 0 && k == 0);
			A.bHidden = SA.bHidden;
		}
	}
	PutLook(A, SA);
	if (G != None)
		PutLook(G, SG);
}

// Draw A as row Row says, over everything drawn before it. bFirst: the
// first of its pass this frame, which wipes the picture's depth.
function DrawOne(Canvas C, Actor A, int Row, bool bFirst)
{
	local Pawn P;
	local Actor G;
	local LookSave SA, SG;
	local int L;

	if (A == None || A.bDeleteMe)
		return;
	L = class'BM_XRaySettings'.static.LookOf(Row);
	if (L == 4)
		L = 0;   // outline only: drawn only as a mark (see PaintMasked)
	// The looks are for meshes: a sprite would turn into a square of colour.
	if (A.DrawType != DT_Mesh)
		L = 0;
	// The gun in a pawn's hand is drawn with him: it takes his look.
	P = Pawn(A);
	if (P != None && P.Weapon != None && !P.Weapon.bDeleteMe)
		G = P.Weapon;
	// The renderer marks what it has drawn this way as hidden (measured):
	// that is put back too, on him and on the gun.
	SaveLook(A, SA);
	if (G != None)
		SaveLook(G, SG);
	if (L != 0)
	{
		SetLook(A, L, Row);
		if (G != None)
			SetLook(G, L, Row);
	}
	C.DrawActor(A, false, bFirst);
	PutLook(A, SA);
	if (G != None)
		PutLook(G, SG);
}

function SaveLook(Actor A, out LookSave S)
{
	S.Tex = A.Texture;
	S.bEnv = A.bMeshEnviroMap;
	S.bUnlit = A.bUnlit;
	S.bHidden = A.bHidden;
	S.Glow = A.ScaleGlow;
	S.Style = A.Style;
	S.Pivot = A.PrePivot;
}

function PutLook(Actor A, LookSave S)
{
	A.Texture = S.Tex;
	A.bMeshEnviroMap = S.bEnv;
	A.bUnlit = S.bUnlit;
	A.bHidden = S.bHidden;
	A.ScaleGlow = S.Glow;
	A.Style = S.Style;
	A.PrePivot = S.Pivot;
}

// Look L on A, for the moment it is drawn: 1 unlit, 2 row Row's colour, 3
// that colour see-through, 4 the ghost outline (its colour, solid or
// see-through). A colour is a plain texture (BM_Colours) as an
// environment map, unlit: the whole mesh that colour, evenly.
function SetLook(Actor A, int L, int Row)
{
	if (L == 1)
	{
		A.bUnlit = true;
		if (A.Style != STY_Translucent)
			A.ScaleGlow = UnlitGlow;
		return;
	}
	A.bMeshEnviroMap = true;
	A.bUnlit = true;
	if (L == 4)
	{
		A.Texture = class'BM_Colours'.static.Tex(class'BM_XRaySettings'.static.OutlineColourOf());
		if (class'BM_XRaySettings'.default.bOutlineSee)
		{
			A.Style = STY_Translucent;
			A.ScaleGlow = SeeGlow;
		}
		else
		{
			A.Style = STY_Normal;
			A.ScaleGlow = SolidGlow;
		}
		return;
	}
	A.Texture = class'BM_Colours'.static.Tex(class'BM_XRaySettings'.static.ColourOf(Row));
	if (L == 3)
	{
		A.Style = STY_Translucent;
		A.ScaleGlow = SeeGlow;
	}
	else if (A.Style != STY_Translucent)
		A.ScaleGlow = SolidGlow;
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bAlwaysTick=True
}
