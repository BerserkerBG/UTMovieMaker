//=============================================================================
// BM_ToggleRepeater - the Repeater's toggle key: echoes on, or off.
//=============================================================================
class BM_ToggleRepeater extends BM_Trigger;

function Run()
{
	class'BM_RepeaterSettings'.default.bEnabled = !class'BM_RepeaterSettings'.default.bEnabled;
	if (class'BM_RepeaterSettings'.default.bEnabled)
		class'BM_Effects'.static.OnlyThis(4);
	class'BM_RepeaterSettings'.static.StaticSaveConfig();
	Log("Repeater" @ class'BM_RepeaterSettings'.default.bEnabled, 'UTMovieMaker');
}

defaultproperties
{
}
