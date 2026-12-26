//=============================================================================
// BM_EffectsGroup - the udemo Effects tab: X-Ray and Echo Repeater, the effects drawn
// into the picture.
//=============================================================================
class BM_EffectsGroup extends BM_GroupPage;

var int LastSub;   // the inner tab open last (its class default: kept while the game runs)

function AddPages()
{
	Pages.AddPage("X-Ray", class'BM_XRayPage');
	Pages.AddPage("Echo Repeater", class'BM_RepeaterPage');
}

function Marks()
{
	Pages.Mark(0, class'BM_XRaySettings'.default.bEnabled);
	Pages.Mark(1, class'BM_RepeaterSettings'.default.bEnabled);
}

// Is anything of it on?
static function bool AnyOn()
{
	return class'BM_XRaySettings'.default.bEnabled || class'BM_RepeaterSettings'.default.bEnabled;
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
