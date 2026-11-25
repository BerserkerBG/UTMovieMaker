//=============================================================================
// BM_XRayMut - X-ray's way in while the camera looks through a player: it is
// one of the HUD's add-ons (a HUD mutator), whose PostRender UT's HUD calls
// every frame while it is shown. It draws the X-ray (BM_XRay.Paint) and
// passes the call on down the chain.
//=============================================================================
class BM_XRayMut extends Mutator;

var BM_XRay Draw;

simulated event PostRender(Canvas C)
{
	if (Draw != None && !Draw.bDeleteMe)
		Draw.Paint(C);
	if (NextHUDMutator != None)
		NextHUDMutator.PostRender(C);
}

defaultproperties
{
	RemoteRole=ROLE_None
	bAddToPackageMap=False
}
