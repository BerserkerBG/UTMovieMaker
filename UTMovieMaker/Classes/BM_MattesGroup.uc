//=============================================================================
// BM_MattesGroup - the udemo Matte tab: Alpha Matte, Depth Map and Clean Plate, the
// images a take can make to cut out or layer its picture in a video editor.
//=============================================================================
class BM_MattesGroup extends BM_GroupPage;

var int LastSub;   // the inner tab open last (its class default: kept while the game runs)

function AddPages()
{
	Pages.AddPage("Alpha Matte", class'BM_MattePage');
	Pages.AddPage("Depth Map", class'BM_DepthPage');
	Pages.AddPage("Clean Plate", class'BM_CleanPage');
}

function Marks()
{
	Pages.Mark(0, class'BM_MatteSettings'.default.bEnabled);
	Pages.Mark(1, class'BM_DepthSettings'.default.bEnabled);
	Pages.Mark(2, class'BM_CleanSettings'.default.bEnabled);
}

// Is anything of it on?
static function bool AnyOn()
{
	return class'BM_MatteSettings'.default.bEnabled || class'BM_DepthSettings'.default.bEnabled || class'BM_CleanSettings'.default.bEnabled;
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
