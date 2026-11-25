//=============================================================================
// BM_ToggleRecord - the Movie Maker tab's key: starts a take, or stops it. (Like
// every toggle key, only while udemo plays a demo: see BM_Trigger.)
//=============================================================================
class BM_ToggleRecord extends BM_Trigger;

function Run()
{
	class'MM_Core'.static.Get(Self).Toggle();
}

defaultproperties
{
}
