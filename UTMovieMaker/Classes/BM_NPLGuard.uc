//=============================================================================
// BM_NPLGuard - while a demo plays, keeps NPLoader's replication info from
// running the client code it carries.
//
// A demo recorded on a server that used NPLoader replays its client side
// too: after some seconds it checks the packages it thinks are missing,
// minimises the game and offers to install them - although playing the
// demo needs nothing more. BM_Core spawns this only in the level of a
// demo being played, with Silence NPLoader in demos on (Extras tab; see
// Frame); a game, online or not, never has one.
//
// It is silenced, not removed: the actor belongs to its demo channel, and
// udemo removes the channel's actors itself when it seeks back - one
// removed here as well would be removed twice, and the game stops. So it
// stays, with no timer, no update and no state code (Silence), every frame
// until udemo takes it away. A seek back brings a new one, silenced as it
// comes.
//
// Matched by the class's name, NPLReplicationInfo, which every NPLoader
// version uses, so nothing here depends on NPLoader being installed.
//=============================================================================
class BM_NPLGuard extends SpawnNotify;

var Actor Held[8];     // the ones in the level, silenced every frame

// Any already in the level when this came.
simulated function PostBeginPlay()
{
	local ReplicationInfo A;

	Super.PostBeginPlay();
	foreach AllActors(class'ReplicationInfo', A)
		Hold(A);
}

// A, if it is one, silenced now and kept silent.
simulated function Hold(Actor A)
{
	local int i;

	if (A == None || A.bDeleteMe || !A.IsA('NPLReplicationInfo'))
		return;
	for (i = 0; i < ArrayCount(Held); i++)
		if (Held[i] == A)
			return;
	for (i = 0; i < ArrayCount(Held); i++)
		if (Held[i] == None || Held[i].bDeleteMe)
		{
			Held[i] = A;
			Silence(A);
			Log("UTMovieMaker: silenced NPLoader's client code in the demo (" $ A $ ")");
			return;
		}
}

// No timer, no update, no state code: what NPLoader's client side runs by.
simulated function Silence(Actor A)
{
	A.SetTimer(0.0, false);
	A.Disable('Tick');
	A.Disable('Timer');
	if (A.GetStateName() != A.Class.Name)
		A.GotoState('');
}

// Again every frame: the demo can set it going again.
simulated function Tick(float Delta)
{
	local int i;

	for (i = 0; i < ArrayCount(Held); i++)
		if (Held[i] != None)
		{
			if (Held[i].bDeleteMe)
				Held[i] = None;
			else
				Silence(Held[i]);
		}
}

simulated event Actor SpawnNotification(Actor A)
{
	Hold(A);
	return A;
}

defaultproperties
{
	ActorClass=Class'Engine.ReplicationInfo'
	RemoteRole=ROLE_None
	bHidden=True
}
