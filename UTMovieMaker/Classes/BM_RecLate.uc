//=============================================================================
// BM_RecLate - does BM_RecSmooth's work for the frame, after the recorder has
// had its own update.
//
// The recorder's own update moves its eye height towards BaseEyeHeight, the
// way the game smooths a step, and a pose written before it would be moved
// too. The recorder owns this actor, and an actor whose owner has not updated
// yet waits until it has, wherever the two are in the level's list - a
// backward seek rebuilds the recorder, after everything spawned before it.
// BM_RecSmooth spawns one of these for each recorder it follows and works
// from its Tick (see BM_RecSmooth.Tick). One that is no longer BM_RecSmooth's
// removes itself.
//
// While a frame-locked capture runs it also has to come after the capture's
// own update, which reads the demo forward: where that comes later in the
// frame than the recorder's, the capture's actor is the owner for as long as
// it captures (see BM_RecSmooth.OrderLate).
//=============================================================================
class BM_RecLate extends Actor;

var BM_RecSmooth Smooth;
// Spawned with no owner, because one with an owner went without its update
// (see BM_RecSmooth.Tick): it is given none again.
var bool bLoose;

event Tick(float Delta)
{
	if (Smooth == None || Smooth.bDeleteMe || Smooth.Late != self)
	{
		Destroy();
		return;
	}
	if (!bLoose)
		Smooth.OrderLate(self);
	Smooth.LateIdle = 0;
	Smooth.RunFrame(Delta);
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
}
