//=============================================================================
// BM_ToggleClean - the Clean Plate tab's toggle key: the clean plate on, or off.
// (Like every toggle key, only while udemo plays a demo: see BM_Trigger.)
//=============================================================================
class BM_ToggleClean extends BM_Trigger;

function Run()
{
	class'BM_CleanSettings'.default.bEnabled = !class'BM_CleanSettings'.default.bEnabled;
	if (class'BM_CleanSettings'.default.bEnabled)
		class'BM_Effects'.static.OnlyThis(4);
	class'BM_CleanSettings'.static.StaticSaveConfig();
	Log("Clean plate" @ class'BM_CleanSettings'.default.bEnabled, 'UTMovieMaker');
}

defaultproperties
{
}
