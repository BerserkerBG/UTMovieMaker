//=============================================================================
// BM_ToggleWire - the Wireframe tab's toggle key: wireframe on, or off. (Like
// every toggle key, only while udemo plays a demo: see BM_Trigger.)
//=============================================================================
class BM_ToggleWire extends BM_Trigger;

function Run()
{
	class'BM_WireSettings'.default.bEnabled = !class'BM_WireSettings'.default.bEnabled;
	if (class'BM_WireSettings'.default.bEnabled)
		class'BM_Effects'.static.OnlyThis(3);
	class'BM_WireSettings'.static.StaticSaveConfig();
	Log("Wireframe" @ class'BM_WireSettings'.default.bEnabled, 'UTMovieMaker');
}

defaultproperties
{
}
