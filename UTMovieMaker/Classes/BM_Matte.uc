//=============================================================================
// BM_Matte - Matte: the world black and the players white (or in colours),
// for a matte to cut them out with in a video editor.
//
// BM_Core makes one of these in every demo that is played, and calls Undress
// and Frame once a frame. While Matte is on, the renderer draws the frame as
// a matte (MOVIEMATTE, see the renderer's MM_Matte.cpp), and this says to it
// what is what:
//
// - the world is black: the renderer makes every draw of the map, of things
//   lying about and of sprites black by itself. What is translucent is left
//   out (glass, fire and flashes are gone). What is masked keeps its holes.
//   A solid thing in front of a player hides him, as it does in the game.
// - the players, their bodies, guns, projectiles, the Classes rows' actors
//   are named to the renderer each frame with their rule (MOVIEMATTERULES):
//   kept (white; in an Alpha cutout as the game draws them), cut (black),
//   or not drawn (hidden). The renderer knows each mesh's actor as it draws
//   it, so nothing of theirs is changed - no skins, no textures.
//   Translucent ones (an invisible player, the echoes when the Repeater
//   draws them so) stay as faint as they are. Whatever is not named is
//   black (cut).
// - Alpha cutout (a take's Matte pass, BM_PassSettings.bMatteAlpha): the
//   renderer draws the matte on transparency - what is kept as the game
//   draws it, what is cut as see-through that still hides what is behind.
// - the first-person gun's rule goes along too (GUN=, if its actor is not
//   named); sprites are black, not drawn, or as they are (SPRITES=).
// - no screen flash, zone tint, fog, colour grade or bloom: the renderer
//   leaves them out of a matte.
//
// In a take with passes the Matte pass is not a frame of its own: the
// renderer draws the world a second time, by these rules, into a picture
// behind the scenes, with the first pass's frame (MOVIEMATTEBG, see MM_Core).
// The Alpha Matte tab, or a take without passes, has the frame itself drawn
// as the matte (MOVIEMATTE 1).
//
// Matte works only while udemo plays a demo (BM_Core is made nowhere else).
// No textures or skins are changed: the renderer colours each draw itself.
//=============================================================================
class BM_Matte extends Actor;

const MaxDressed = 1024;
const NotDrawn = 99;            // as BM_MatteSettings.NotDrawn
const AsGame = -2;              // as BM_MatteSettings.AsGame
const WhiteGlow = 2.0;          // the glow a white player is drawn with: white at its brightest, whatever the renderer

var BM_Core Core;
var bool bOn;                   // the renderer draws matte frames

// Who was dressed up for this frame, and how they really look.
var Actor Dressed[1024];
var byte DressKind[1024];       // 1: given a texture (and, a gun not drawn, made see-through black), 2: not drawn
var Texture RealTex[1024];
var byte RealFlags[1024];       // 1: environment-mapped, 2: unlit
var float RealGlow[1024];
var float SetGlow[1024];
var EDrawType RealDraw[1024];   // its DrawType, for one that is not drawn
var ERenderStyle RealStyle[1024];   // its Style, for a gun not drawn
var int NumDressed;
var bool bTooMany;              // more than MaxDressed this frame: the rest left as they are

// What the renderer was told last, and the keep list made this frame.
var string SentMatte, SentKeep, KeepList;
var int NumKeep;

// Once a frame, from BM_Core, after the Repeater.
function Frame(BM_Watch W)
{
	local bool bWant, bOwn, bRepBlack, bXRayBlack, bBg;
	local string S;

	// (left out of a take's pass that does not show it: see BM_PassSettings)
	bOwn = class'BM_MatteSettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideMatte;
	// The Echo Repeater and X-ray can have the world black too (their
	// "Black world"): then the world is black as here, but the players are
	// left as the game draws them - only the echoed player with "Hide
	// everyone else". Matte itself, when on, decides (its settings win).
	bRepBlack = class'BM_RepeaterSettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideRep
		&& class'BM_RepeaterSettings'.default.bWorldBlack;
	bXRayBlack = class'BM_XRaySettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideXRay
		&& class'BM_XRaySettings'.default.bWorldBlack;
	class'BM_MatteSettings'.default.bOverride = !bOwn && (bRepBlack || bXRayBlack);
	class'BM_MatteSettings'.default.OvOthers = AsGame;
	class'BM_MatteSettings'.default.OvSprites = 2;
	class'BM_MatteSettings'.default.Subject = None;
	if (bRepBlack && Core.Repeater != None)
	{
		class'BM_MatteSettings'.default.Subject = Core.Repeater.Rec;
		if (class'BM_RepeaterSettings'.default.bIsolate)
		{
			class'BM_MatteSettings'.default.OvOthers = NotDrawn;
			class'BM_MatteSettings'.default.OvSprites = 1;
		}
	}
	bWant = (bOwn || bRepBlack || bXRayBlack) && Core.Spec != None && Core.Viewer != None;
	// A take's Matte pass drawn behind the scenes with its first pass
	// (MM_Core turns it on in the renderer: MOVIEMATTEBG): the rules are
	// needed, the frame itself is not a matte.
	bBg = class'BM_PassSettings'.default.bBgMatte && Core.Spec != None && Core.Viewer != None;
	if (!bWant && !bBg)
	{
		if (bOn)
			TurnOff();
		return;
	}
	bOn = true;
	KeepList = "";
	NumKeep = 0;
	DressAll();
	// the renderer told only what has changed
	S = "MOVIEMATTE" @ int(bWant) @ "GUN=" $ GunCode() @ "SPRITES=" $ class'BM_MatteSettings'.static.Sprites();
	if (S != SentMatte)
	{
		SentMatte = S;
		Core.Viewer.ConsoleCommand(S);
	}
	if (KeepList != SentKeep)
	{
		SentKeep = KeepList;
		Core.Viewer.ConsoleCommand("MOVIEMATTERULES" $ KeepList);
	}
}

// The first-person gun's rule: the gun of the one seen through (a colour,
// NotDrawn or AsGame).
function int FirstPersonRule()
{
	local Pawn P;

	if (Core.Spec != None)
		P = Pawn(Core.Spec.ViewTarget);
	if (P == None)
		P = Core.Rec;
	if (P == None || P == Core.Rec)
		return Gun(class'BM_MatteSettings'.static.Recorder());
	return Gun(PawnRule(P));
}

// The first-person gun's rule for the renderer: 0-8 a colour, -1 as the
// game draws it, -2 not drawn.
function int GunCode()
{
	local int Rule;

	Rule = FirstPersonRule();
	if (Rule == NotDrawn)
		return -2;
	if (Rule < 0)
		return -1;
	return Rule;
}

function TurnOff()
{
	Undress();
	if (Core != None && Core.Viewer != None)
	{
		Core.Viewer.ConsoleCommand("MOVIEMATTE 0");
		Core.Viewer.ConsoleCommand("MOVIEMATTERULES");
	}
	SentMatte = "";
	SentKeep = "";
	bOn = false;
}

// BM_Core calls this before the level goes.
function Shutdown()
{
	// nothing of this level kept in the settings (it would keep the level from being freed)
	class'BM_MatteSettings'.default.Subject = None;
	class'BM_MatteSettings'.default.bOverride = false;
	if (bOn)
		TurnOff();
	else
		Undress();
}

//-----------------------------------------------------------------------------
// The players' dress.

// Dress up whatever is to be dressed up, for the frame about to be drawn.
function DressAll()
{
	local Actor A;
	local Pawn P;
	local int Rule, GunRule;

	bTooMany = false;
	foreach AllActors(class'Actor', A)
	{
		if (A.bDeleteMe)
			continue;
		// a class of its own (the tab's Classes rows) first
		Rule = class'BM_MatteSettings'.static.ClassesRule(A);
		if (Rule != -1)
		{
			if (!A.bHidden && A.DrawType != DT_None)
				Dress(A, Rule);
			continue;
		}
		P = Pawn(A);
		if (P != None)
		{
			Rule = PawnRule(P);
			if (Rule == -1)
				continue;
			// The gun in his hand is drawn with him, and from his eyes;
			// the gun itself is hidden all the while, so it is reached
			// from him.
			if (P.Weapon != None && !P.Weapon.bDeleteMe)
			{
				GunRule = Gun(Rule);
				Dress(P.Weapon, GunRule);
			}
			if (!A.bHidden)
				Dress(A, Rule);
			continue;
		}
		if (A.bHidden || A.DrawType == DT_None)
			continue;
		// A mesh that belongs to the camera itself is a gun in first
		// person, drawn by a mod in the level in place of the game's own
		// (an actor of its own in front of the eye): as the first-person
		// gun.
		if (A.DrawType == DT_Mesh && Core.Viewer != None && A.Owner == Core.Viewer && !A.IsA('BM_Echo'))
		{
			Dress(A, FirstPersonRule());
			continue;
		}
		if (A.IsA('BM_Echo'))
			Dress(A, class'BM_MatteSettings'.static.Recorder());
		else if (A.IsA('Carcass'))
			Dress(A, class'BM_MatteSettings'.static.Bodies());
		else if (A.IsA('Projectile') && A.DrawType == DT_Mesh && !A.bParticles)
			Dress(A, class'BM_MatteSettings'.static.Projectiles());
		else if (A.DrawType == DT_Mesh && A.Style != STY_Translucent && Carried(A))
			Dress(A, Gun(PawnRule(CarriedBy(A))));
	}
}

// How pawn P is to look: a colour (BM_Colours), NotDrawn, AsGame, or -1:
// left alone.
function int PawnRule(Pawn P)
{
	if (P == None || P == Core.Viewer || P.IsA('Spectator') || P.Mesh == None)
		return -1;
	if (class'BM_MatteSettings'.default.bOverride && class'BM_MatteSettings'.default.Subject != None)
	{
		// lent to the Echo Repeater: its player is "the recorder" here
		if (P == class'BM_MatteSettings'.default.Subject)
			return class'BM_MatteSettings'.static.Recorder();
		return class'BM_MatteSettings'.static.Players();
	}
	if (P == Core.Rec || P.IsA('BM_Body'))
		return class'BM_MatteSettings'.static.Recorder();
	return class'BM_MatteSettings'.static.Players();
}

// How the gun of one who looks Rule is to look. The gun of one who is not
// drawn is not drawn either.
function int Gun(int Rule)
{
	local int G;

	if (Rule == -1)
		return -1;
	if (Rule == NotDrawn)
		return NotDrawn;
	G = class'BM_MatteSettings'.static.Guns();
	if (G == -1)
		return Rule;
	return G;
}

// Something a player carries along, stuck on him (a mod's hat, say): it
// stands on him. (Not merely his: what he shoots is his too, and flies off.)
function bool Carried(Actor A)
{
	return CarriedBy(A) != None && !A.IsA('Weapon') && !A.IsA('Decal');
}

function Pawn CarriedBy(Actor A)
{
	return Pawn(A.Base);
}

// A's rule for the renderer (MOVIEMATTERULES): Rule a colour (BM_Colours),
// NotDrawn or AsGame. The renderer knows each mesh's actor as it draws it,
// so nothing of A is changed: it is only named, with its rule. An actor not
// named is black.
function Dress(Actor A, int Rule)
{
	local int Code;

	if (A == None || Rule == -1)
		return;
	if (NumKeep >= 512 || InStr(KeepList $ " ", " " $ A.Name $ "=") >= 0)
		return;
	if (Rule == NotDrawn)
		Code = -2;
	else if (Rule == AsGame)
		Code = -1;
	else
		Code = Rule;
	KeepList = KeepList @ A.Name $ "=" $ Code;
	NumKeep++;
}

// Everyone as they really look. What the demo has changed since they were
// dressed stays as the demo has it.
function Undress()
{
	local int i;
	local Actor A;
	local Texture T;

	for (i = 0; i < NumDressed; i++)
	{
		A = Dressed[i];
		T = RealTex[i];
		// Nothing held on to from one frame to the next.
		Dressed[i] = None;
		RealTex[i] = None;
		if (A == None || A.bDeleteMe)
			continue;
		if (DressKind[i] == 2)
		{
			if (A.DrawType == DT_None)
				A.DrawType = RealDraw[i];
			continue;
		}
		// Given another texture meanwhile, it has a new look, the demo's (a
		// power-up's, which sets the texture, the environment map and the
		// light together): all three stay as the demo has them.
		if (class'BM_Colours'.static.Ours(A.Texture))
		{
			A.Texture = T;
			A.bMeshEnviroMap = (RealFlags[i] & 1) != 0;
			if (A.bUnlit)
				A.bUnlit = (RealFlags[i] & 2) != 0;
			A.Style = RealStyle[i];
		}
		if (A.ScaleGlow == SetGlow[i])
			A.ScaleGlow = RealGlow[i];
	}
	NumDressed = 0;
}

//-----------------------------------------------------------------------------

// What the Alpha Matte tab says under its Enable box.
function string Status()
{
	local string T;

	if (Core.Spec == None)
		return "No demo is playing.";
	if (!class'BM_MatteSettings'.default.bEnabled)
		return "A demo is playing. Matte is off.";
	if (!bOn)
		return "Matte is starting.";
	T = "Matte is on:" @ NumKeep @ "players and things in their own look, the rest black.";
	return T;
}

event Destroyed()
{
	class'BM_MatteSettings'.default.Subject = None;
	class'BM_MatteSettings'.default.bOverride = false;
	if (bOn)
		TurnOff();
	else
		Undress();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bGameRelevant=True
}
