//=============================================================================
// BM_XRayHook - X-ray's way in while the camera flies free: it stands in the
// spectator's gun slot.
//
// The spectator who watches a demo has no gun, but UT's HUD still calls the
// PostRender of whatever is in his gun slot every frame while the camera is
// his own and not behind a player (and BersCam's Clean HUD calls it then
// too), even with the HUD hidden. (Through a player's eyes, it is that
// player's gun the HUD calls: there BM_XRayMut does the work.) So this sits there,
// draws the X-ray (BM_XRay.Paint), and then passes the call on to what was
// there before it (BersCam's crosshair, say), which it gives back the slot
// to when X-ray goes.
//=============================================================================
class BM_XRayHook extends Weapon;

var BM_XRay Draw;
var PlayerPawn Holder;          // whose slot it is in
var Weapon Inner;               // what was there before, and still gets the calls
var int LookWait;               // frames until a gun of his is looked for again (OwnedGun)

// Nothing of a gun's start (it would look for the game's rules, and there
// is no game in a demo).
function PostBeginPlay()
{
}

// Nor of a gun lying about to be picked up.
auto state Hooked
{
}

// In S's gun slot, every frame. What took the slot meanwhile becomes the
// one passed on to.
function Take(PlayerPawn S)
{
	if (Inner != None && Inner.bDeleteMe)
		Inner = None;
	if (Holder != S)
	{
		GiveBack();
		Holder = S;
	}
	if (Holder == None)
		return;
	// With nothing to pass on to, and a HUD that would draw this in its
	// row of weapons (when the camera follows something that is not a
	// player, udemo shows the HUD as a player's), the slot is left alone:
	// the HUD then calls BM_XRayMut instead.
	if (Inner == None && ShowsWeapons(Holder))
	{
		if (Holder.Weapon == self)
			Holder.Weapon = None;
		return;
	}
	if (Holder.Weapon != self)
	{
		if (Holder.Weapon != None && !Holder.Weapon.IsA('BM_XRayHook'))
			Inner = Holder.Weapon;
		Holder.Weapon = self;
	}
	// One that would have taken the slot had it been empty (BersCam makes
	// its crosshair when its HUD is switched on, and puts it in an empty
	// slot only): it is the spectator's own, so it is found by its owner.
	if (Inner == None && --LookWait <= 0)
	{
		LookWait = 30;
		Inner = OwnedGun(Holder);
	}
	// The HUD draws its own crosshair unless the gun says it draws one: as
	// what is passed on to says, and none when there is nothing (as with
	// the slot empty).
	bOwnsCrosshair = Inner == None || Inner.bOwnsCrosshair;
}

// Whether S's HUD draws the gun in his gun slot in its row of weapons.
function bool ShowsWeapons(PlayerPawn S)
{
	if (S.PlayerReplicationInfo == None || S.PlayerReplicationInfo.bIsSpectator || S.myHUD == None)
		return false;
	return !(S.myHUD.GetPropertyText("bHideHUD") ~= "True") && !(S.myHUD.GetPropertyText("bHideAllWeapons") ~= "True");
}

// A gun of S's other than this.
function Weapon OwnedGun(PlayerPawn S)
{
	local Weapon W;

	foreach AllActors(class'Weapon', W)
		if (W.Owner == S && W != self && !W.bDeleteMe && !W.IsA('BM_XRayHook'))
			return W;
	return None;
}

// The slot as it was: what was there before, or nothing.
function GiveBack()
{
	if (Holder != None && !Holder.bDeleteMe && Holder.Weapon == self)
	{
		if (Inner != None && !Inner.bDeleteMe)
			Holder.Weapon = Inner;
		else
			Holder.Weapon = None;
	}
	Holder = None;
	Inner = None;
}

simulated function PostRender(Canvas C)
{
	if (Draw != None && !Draw.bDeleteMe)
		Draw.Paint(C);
	if (Inner != None && !Inner.bDeleteMe)
		Inner.PostRender(C);
}

// Never called in a demo (udemo calls the watched player's gun's), but if
// it ever is, what was there before still gets it.
simulated event RenderOverlays(Canvas C)
{
	if (Inner != None && !Inner.bDeleteMe)
		Inner.RenderOverlays(C);
}

event Destroyed()
{
	GiveBack();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bOwnsCrosshair=True
	bCollideActors=False
	bCollideWorld=False
	bBlockActors=False
	bBlockPlayers=False
	Physics=PHYS_None
}
