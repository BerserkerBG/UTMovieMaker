//=============================================================================
// BM_Gun - the gun in an echo's hand (see BM_Body).
//
// It is a Weapon only because that is the kind of thing a Pawn can hold. It
// is never anybody's weapon: it cannot be picked up, fired or switched to,
// it is in no one's inventory, and nothing a Weapon does by itself is done.
// It stays hidden - the game draws a held gun with the one who holds it,
// from what is written here: the mesh for a gun seen from outside
// (ThirdPersonMesh), its size, its skins, and how far into its own
// animation it is - the kick of a shot, a minigun's spin. That animation
// does not run here; BM_Body sets it, every frame.
//=============================================================================
class BM_Gun extends Weapon;

// Look like weapon W seen from outside: mesh M, size S, as BM_Repeater noted
// them at the time. W's skins are taken as they are now, if W is still
// there; without it the mesh shows its own.
function Dress(Weapon W, Mesh M, float S)
{
	local int k;

	ThirdPersonMesh = M;
	ThirdPersonScale = S;
	if (W != None && !W.bDeleteMe)
	{
		// (as they really are, not as wireframe has marked them)
		Skin = class'BM_WireSettings'.static.RealSkin(W, -1);
		Texture = W.Texture;
		for (k = 0; k < 8; k++)
			MultiSkins[k] = class'BM_WireSettings'.static.RealSkin(W, k);
		bMeshEnviroMap = W.bMeshEnviroMap;
		bMeshCurvy = W.bMeshCurvy;
		bNoSmooth = W.bNoSmooth;
		Fatness = W.Fatness;
		PrePivot = W.PrePivot;
		LODBias = W.LODBias;
		return;
	}
	Skin = None;
	Texture = default.Texture;
	for (k = 0; k < 8; k++)
		MultiSkins[k] = None;
	bMeshEnviroMap = false;
	bMeshCurvy = default.bMeshCurvy;
	bNoSmooth = default.bNoSmooth;
	Fatness = default.Fatness;
	PrePivot = vect(0,0,0);
	LODBias = default.LODBias;
}

// Everything a Weapon would do by itself, not done. (Left alone it would
// ask the game's rules whether weapons stay, and there are none in a demo;
// and it would set itself up as something lying about to be picked up.)
function PreBeginPlay() {}
function PostBeginPlay() {}
simulated event SetInitialState() { bScriptInitialized = true; }
function Destroyed() {}
simulated event RenderOverlays(Canvas C) {}
event ZoneChange(ZoneInfo NewZone) {}
event Touch(Actor Other) {}
event Landed(vector HitNormal) {}
event Timer() {}
event FellOutOfWorld() {}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	Physics=PHYS_None
	bGameRelevant=True
	bCollideActors=False
	bCollideWorld=False
	bBlockActors=False
	bBlockPlayers=False
	bProjTarget=False
	AmbientGlow=0
	bTravel=False
	bIsItemGoal=False
	bFixedRotationDir=False
	bFirstFrame=False
	bSteadyFlash3rd=False
	MuzzleFlashMesh=None
	PickupMessage=""
	ItemName=""
	RespawnTime=0.000000
	MaxDesireability=0.000000
	AIRating=0.000000
}
