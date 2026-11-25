//=============================================================================
// BM_Body - an echo that can hold a gun.
//
// The game does not draw the gun in a player's hand as a thing of its own:
// it draws it as part of drawing him, on a marked triangle of his mesh - and
// only for a Pawn, which is what the game calls players, bots and monsters.
// Nothing in script can find that triangle. So an echo that is to hold a
// gun has to be a Pawn too, and this is one: a Pawn with everything a Pawn
// does switched off. It is never put on the level's list of pawns (that is
// PreBeginPlay's doing, and PreBeginPlay does nothing here), it cannot be
// touched, hit or stood on, and it does not fall.
//
// The gun the game draws is whatever the Pawn's Weapon points at: BM_Gun,
// one to each body, dressed up as the gun the recorder held (see Hold).
//
// BM_Repeater uses these while "Gun in hand" is ticked, and plain BM_Echo
// actors while it is not.
//=============================================================================
class BM_Body extends Pawn;

var BM_Gun Gun;

// Show the gun he held: mesh M at size S, Frame into its animation Seq, with
// the look of weapon W if it is still there. M None: no gun.
function Hold(Weapon W, Mesh M, float S, name Seq, float Frame)
{
	if (M == None)
	{
		Weapon = None;
		return;
	}
	if (Gun == None || Gun.bDeleteMe)
	{
		// Owned by this body: a gun that is nobody's is taken for one lying
		// about, which some zones of a map clear away.
		Gun = Spawn(class'BM_Gun', self,, Location);
		if (Gun != None && Gun.Class != class'BM_Gun')
		{
			Gun.Destroy();
			Gun = None;
		}
	}
	if (Gun == None)
	{
		Weapon = None;
		return;
	}
	Gun.Dress(W, M, S);
	Gun.Fatness = class'BM_RepeaterSettings'.static.Fat(Gun.Fatness);
	// A frame below nothing means a gun on its way into an animation,
	// which is not shown: it would be blended from wherever this gun's
	// mesh last was.
	Gun.AnimSequence = Seq;
	Gun.AnimFrame = FMax(Frame, 0.0);
	Gun.LifeSpan = 0.0;
	// Drawn like the body it belongs to.
	Gun.Style = Style;
	Gun.ScaleGlow = ScaleGlow;
	Gun.AmbientGlow = AmbientGlow;
	Gun.bUnlit = bUnlit;
	// The game lights a gun by the place its actor is in, and a gun whose
	// actor is outside the map is drawn unlit: so it is kept with the body.
	Gun.SetLocation(Location);
	Weapon = Gun;
}

event Destroyed()
{
	Weapon = None;
	if (Gun != None && !Gun.bDeleteMe)
		Gun.Destroy();
	Gun = None;
}

// Everything a Pawn would do by itself, not done.
event PreBeginPlay() {}
event PostBeginPlay() {}
simulated event PostNetBeginPlay() {}
simulated event RenderOverlays(Canvas C) {}
event FootZoneChange(ZoneInfo NewFootZone) {}
event HeadZoneChange(ZoneInfo NewHeadZone) {}
event ZoneChange(ZoneInfo NewZone) {}
event PainTimer() {}
event SpeechTimer() {}
event UpdateEyeHeight(float DeltaTime) {}
event BaseChange() {}
event EncroachedBy(Actor Other) {}
event bool EncroachingOn(Actor Other) { return false; }
event FellOutOfWorld() {}
event Landed(vector HitNormal) {}
function Falling() {}
function TakeDamage(int Damage, Pawn InstigatedBy, vector HitLocation, vector Momentum, name DamageType) {}
function Died(Pawn Killer, name DamageType, vector HitLocation) {}
function Killed(Pawn Killer, Pawn Other, name DamageType) {}
function gibbedBy(Actor Other) {}
function BecomeViewTarget() {}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_Mesh
	Physics=PHYS_None
	bGameRelevant=True
	bCollideActors=False
	bCollideWorld=False
	bBlockActors=False
	bBlockPlayers=False
	bProjTarget=False
	bCanTeleport=False
	bStasis=False
	bIsKillGoal=False
	bRotateToDesired=False
	bIsPlayer=False
	Visibility=0
	AnimSequence=None
	PlayerReplicationInfoClass=None
	SoundRadius=0
	SoundVolume=0
}
