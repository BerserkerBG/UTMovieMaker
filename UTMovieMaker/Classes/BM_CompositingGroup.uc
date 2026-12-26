//=============================================================================
// BM_CompositingGroup - the Compositing tab: udemo Matte (BM_MattesGroup) and
// udemo Effects (BM_EffectsGroup), each with its own row of tabs under this one's,
// and Custom Shaders (BM_ShadersPanel).
//=============================================================================
class BM_CompositingGroup extends BM_GroupPage;

var int LastSub;   // the inner tab open last (its class default: kept while the game runs)

function AddPages()
{
	Pages.AddPage("udemo Matte", class'BM_MattesGroup');
	Pages.AddPage("udemo Effects", class'BM_EffectsGroup');
	Pages.AddPage("Custom Shaders", class'BM_ShadersPage');
}

function Marks()
{
	Pages.Mark(0, class'BM_MattesGroup'.static.AnyOn());
	Pages.Mark(1, class'BM_EffectsGroup'.static.AnyOn());
	Pages.Mark(2, class'BM_ShaderSettings'.static.AnyOn());
}

// Is anything of it on?
static function bool AnyOn()
{
	return class'BM_MattesGroup'.static.AnyOn() || class'BM_EffectsGroup'.static.AnyOn() || class'BM_ShaderSettings'.static.AnyOn();
}

function int GetLastSub()
{
	return default.LastSub;
}

function SetLastSub(int i)
{
	default.LastSub = i;
}

defaultproperties
{
}
