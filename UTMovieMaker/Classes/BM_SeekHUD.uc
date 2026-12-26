//=============================================================================
// BM_SeekHUD - a HUD that draws nothing and keeps no message, lent to udemo's
// spectator for the frame a seek lands in (BM_Core.SeekFrame).
// udemo's spectator ends each seek with two client messages on where it
// landed (DemoPlaybackSpec.EndSeek: CurTime, Now); with this as its HUD they
// reach the console's log only: it says it shows messages itself
// (DisplayMessages), so the console does not draw them either.
//
// After a jump back the spectator has no HUD at that moment (the demo was
// reset; udemo makes a new one when it finds none): this is lent in the
// empty place and the place is left empty again, for udemo to fill.
//
// Given back as soon as the seek has ended (BM_Core.SeekFrame), or by this
// a few ticks on, should that not come.
//=============================================================================
class BM_SeekHUD extends HUD;

var PlayerPawn Spec;   // whose HUD this stands in for (not Owner: udemo hands its HUD's owner round while drawing)
var HUD Real;          // the spectator's own HUD, while this is lent (None: it had none)
var bool bLent;
var int Ticks;         // ticks since it was lent

function Lend(PlayerPawn P)
{
	if (P == None || BM_SeekHUD(P.myHUD) != None)
		return;
	Spec = P;
	Real = P.myHUD;
	P.myHUD = self;
	bLent = true;
	Ticks = 0;
}

function Restore()
{
	if (bLent && Spec != None && Spec.myHUD == self)
	{
		if (Real != None && Real.bDeleteMe)
			Real = None;
		Spec.myHUD = Real;
	}
	Real = None;
	bLent = false;
}

simulated function bool DisplayMessages(canvas Canvas)
{
	return true;
}

function Tick(float Delta)
{
	if (!bLent)
		return;
	Ticks++;
	if (Ticks > 6)
		Restore();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
}
