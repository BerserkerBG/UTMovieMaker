//=============================================================================
// BM_ClockWatch - while udemo reads a demo through a seek, no script runs
// but what an actor spawned by the stream sets off: every one comes here,
// and BM_Core follows the game clock's replicated inputs at that moment of
// the demo (BM_Core.ClockSample). Spawned by BM_Core in the level of a demo
// being played, with Fix game clock after seeks on; nothing is changed.
//=============================================================================
class BM_ClockWatch extends SpawnNotify;

var BM_Core Core;

simulated event Actor SpawnNotification(Actor A)
{
	if (Core != None && !Core.bDeleteMe)
		Core.ClockSample(A);
	return A;
}

defaultproperties
{
	ActorClass=Class'Engine.Actor'
	RemoteRole=ROLE_None
	bHidden=True
}
