//=============================================================================
// BM_EffectsGroup - the Effects tab: X-Ray, Wireframe and Echo Repeater, the
// effects drawn into the picture.
//=============================================================================
class BM_EffectsGroup extends BM_GroupPage;

var int LastSub;   // the inner tab open last (its class default: kept while the game runs)

function AddPages()
{
	Pages.AddPage("X-Ray", class'BM_XRayPage');
	Pages.AddPage("Wireframe", class'BM_WirePage');
	Pages.AddPage("Echo Repeater", class'BM_RepeaterPage');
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
