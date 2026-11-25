//=============================================================================
// BM_ToggleDepth - the Depth Map tab's toggle key: the depth view on, or off.
// (Like every toggle key, only while udemo plays a demo: see BM_Trigger.)
//=============================================================================
class BM_ToggleDepth extends BM_Trigger;

function Run()
{
	class'BM_DepthSettings'.default.bEnabled = !class'BM_DepthSettings'.default.bEnabled;
	if (class'BM_DepthSettings'.default.bEnabled)
		class'BM_Effects'.static.OnlyThis(2);
	class'BM_DepthSettings'.static.StaticSaveConfig();
	Log("Depth view" @ class'BM_DepthSettings'.default.bEnabled, 'UTMovieMaker');
}

defaultproperties
{
}
