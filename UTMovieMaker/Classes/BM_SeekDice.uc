//=============================================================================
// BM_SeekDice - the marks a seek of udemo's leaves on the walls, alike every
// time.
//
// How a mark is turned and which picture it has is left to chance. A seek back
// reads the demo from its beginning in one go, and one random number drawn more
// or less on the way (by the map's own actors, say) would give every mark after
// it another look: two takes of one moment, each after a seek of its own, would
// differ on every wall. So with each mark made in a seek the random numbers begin
// again, from where it is (MOVIEDICE, MMOpenGL's MM_Time.cpp).
//=============================================================================
class BM_SeekDice extends SpawnNotify;

var BM_Core Core;

simulated event Actor SpawnNotification(Actor A)
{
	if (Core != None && Core.Spec != None && Core.Spec.bSeeking && A != None)
		Core.Spec.ConsoleCommand("MOVIEDICE SEEK" @ (int(A.Location.X * 7.0 + A.Location.Y * 101.0 + A.Location.Z * 1009.0) & 268435455) @ "AGAIN");
	return A;
}

defaultproperties
{
	ActorClass=class'Engine.Decal'
	RemoteRole=ROLE_None
	bGameRelevant=True
}
