//=============================================================================
// BM_RenderGroup - the Render Settings tab: Video Settings (MMOpenGL's) and
// Audio Settings (MMOpenAL's), the two drivers' own settings.
//=============================================================================
class BM_RenderGroup extends BM_GroupPage;

var int LastSub;   // the inner tab open last (its class default: kept while the game runs)

function AddPages()
{
	Pages.AddPage("Video Settings", class'BM_LookPage');
	Pages.AddPage("Audio Settings", class'BM_AudioPage');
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
