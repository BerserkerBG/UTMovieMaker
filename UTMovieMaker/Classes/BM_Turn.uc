//=============================================================================
// BM_Turn - keeps a take's own update behind the players' (BM_AnimHold).
//
// An actor whose owner has not been updated yet in a frame waits: the engine
// works through those that wait after the rest of the level, the last to be
// put off first. BM_AnimHold owns the players it has dressed, so these wait.
// The take's actors were put off after them (MM_Anchor) and would come first:
// the demo's new positions would be read before the players have moved by
// their step, and be moved past. So the take waits for this one, and this one
// for another that follows it in the level's list: it is put off as well, has
// its turn along with the players, and the take's comes in the round after.
//
// Updated in a paused level too, as the take's actors are, so they are never
// left waiting.
//=============================================================================
class BM_Turn extends Actor;

var BM_Turn Next;       // the one it waits for

function Pair()
{
	Next = Spawn(class'BM_Turn');
	SetOwner(Next);
}

event Destroyed()
{
	if (Next != None && !Next.bDeleteMe)
		Next.Destroy();
	Super.Destroyed();
}

defaultproperties
{
	bAlwaysTick=True
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
}
