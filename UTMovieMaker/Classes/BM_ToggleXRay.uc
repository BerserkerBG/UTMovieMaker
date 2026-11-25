//=============================================================================
// BM_ToggleXRay - X-ray's toggle key: X-ray on, or off. (Like every toggle
// key, only while udemo plays a demo: see BM_Trigger.)
//=============================================================================
class BM_ToggleXRay extends BM_Trigger;

function Run()
{
	class'BM_XRaySettings'.default.bEnabled = !class'BM_XRaySettings'.default.bEnabled;
	if (class'BM_XRaySettings'.default.bEnabled)
		class'BM_Effects'.static.OnlyThis(0);
	class'BM_XRaySettings'.static.StaticSaveConfig();
	Log("X-ray" @ class'BM_XRaySettings'.default.bEnabled, 'UTMovieMaker');
}

defaultproperties
{
}
