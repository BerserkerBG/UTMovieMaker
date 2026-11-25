//=============================================================================
// BM_ToggleMatte - Matte's toggle key: the matte on, or off.
//=============================================================================
class BM_ToggleMatte extends BM_Trigger;

function Run()
{
	class'BM_MatteSettings'.default.bEnabled = !class'BM_MatteSettings'.default.bEnabled;
	if (class'BM_MatteSettings'.default.bEnabled)
		class'BM_Effects'.static.OnlyThis(1);
	class'BM_MatteSettings'.static.StaticSaveConfig();
	Log("Matte" @ class'BM_MatteSettings'.default.bEnabled, 'UTMovieMaker');
}

defaultproperties
{
}
