//=============================================================================
// MM_Anchor - owns MM_Core while a take runs, so that MM_Core's update comes
// after every other actor's in the level.
//
// An actor whose owner has not been updated yet in a frame waits until it
// has: the engine puts it on a list it works through after the rest of the
// level. This one is spawned when a take starts, after MM_Core, so it comes
// later in the level's list and MM_Core always waits for it. The world has
// then moved by the frame's step everywhere before the take reads the demo
// to the same moment (see MM_Core.PlanNext).
//
// It is updated while the level is paused as well (bAlwaysTick), as MM_Core
// is, so MM_Core is never left waiting for it.
//=============================================================================
class MM_Anchor extends Actor;

var MM_Core Core;

event Tick(float Delta)
{
	if (Core == None || Core.bDeleteMe || Core.Owner != self)
		Destroy();
}

defaultproperties
{
	bAlwaysTick=True
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
}
