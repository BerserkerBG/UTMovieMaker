//=============================================================================
// BM_Trigger - what a toggle key makes (see BM_Keys): it does its one thing
// as it is made, and goes.
//
// What it does is switch a setting, the same one as the tab's Enable box,
// and save it - only while udemo plays a demo: in a game of your own, where
// summon works too, the key does nothing. The effects follow their settings
// every frame. (Should UTMovieMaker not be running yet, it is started, so that
// the key is followed.)
//=============================================================================
class BM_Trigger extends Actor;

function PostBeginPlay()
{
	if (class'udnative'.static.DemoActive(XLevel) == 2)
	{
		Run();
		class'BM_MenuItem'.static.StartKeeper();
	}
	Destroy();
}

function Run();

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
}
