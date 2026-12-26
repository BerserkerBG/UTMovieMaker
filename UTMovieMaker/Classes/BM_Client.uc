//=============================================================================
// BM_Client - the inside of the UTMovieMaker window: Movie Maker (the takes),
// Render Settings (Video Settings, MMOpenGL's, and Audio Settings,
// MMOpenAL's), Compositing (udemo Matte: Alpha Matte, Depth Map, Clean Plate;
// udemo Effects: X-Ray, Echo Repeater; Custom Shaders), Extras (the demo's playback)
// and About - Render Settings and Compositing with tabs of their own, and
// Compositing's with theirs (BM_GroupPage) - and under them the demo's timeline (BM_Footer), whichever
// tab is open. The tab that was open last is opened again (LastTab, for
// the rest of the game's run; a new run starts on the first tab).
//
// Opening the window for the first time also makes BM_Keeper, which is what
// keeps UTMovieMaker running after the window is closed (should it not have
// started with UT).
//=============================================================================
class BM_Client extends UWindowDialogClientWindow
	config(UTMovieMaker);

var BM_PageControl Pages;
var BM_Footer Footer;
var BM_Keeper Keeper;
var int LastTab;                // the tab open last (its class default: kept while the game runs): 0 Movie Maker, 1 Render Settings, 2 Compositing, 3 Extras, 4 About

function Created()
{
	Super.Created();
	class'BM_Effects'.static.Tidy();
	class'BM_DepthSettings'.static.SetCommand();
	Pages = BM_PageControl(CreateWindow(class'BM_PageControl', 0, 0, WinWidth, WinHeight - 44));
	Footer = BM_Footer(CreateWindow(class'BM_Footer', 0, WinHeight - 44, WinWidth, 44));
	Footer.HideWindow();   // shown while a demo plays (BeforePaint)
	Pages.AddPage("Movie Maker", class'BM_RecordPage');
	Pages.AddPage("Render Settings", class'BM_RenderGroup');
	Pages.AddPage("Compositing", class'BM_CompositingGroup');
	Pages.AddPage("Extras", class'BM_ExtrasPage');
	Pages.AddPage("About", class'BM_AboutPage');
	ShowTab(default.LastTab);

	// One keeper, however often the window is opened.
	Keeper = BM_Keeper(Root.CreateWindow(class'BM_Keeper', 0, 0, 1, 1, None, True));
	if (Keeper != None)
	{
		Keeper.SendToBack();
		Keeper.EnsureCore();
	}
}

// Tab T opened (the first if there is no such tab).
function ShowTab(int T)
{
	local UWindowPageControlPage P;
	local int i;

	P = Pages.FirstPage();
	for (i = 0; i < T && P != None; i++)
		P = P.NextPage();
	if (P != None)
		Pages.GotoTab(P, false);
}

// Which tab is open now, as a number.
function int TabNow()
{
	local UWindowPageControlPage P;
	local int i;

	for (P = Pages.FirstPage(); P != None; P = P.NextPage())
	{
		if (P == Pages.SelectedTab)
			return i;
		i++;
	}
	return 0;
}

// A tab picked is remembered at once.
function BeforePaint(Canvas C, float X, float Y)
{
	local int T;

	Super.BeforePaint(C, X, Y);
	if (Pages == None)
		return;
	// the timeline only while a demo plays; the tabs take its room otherwise
	if (Footer != None && Footer.InDemo() != Footer.bWindowVisible)
	{
		if (Footer.InDemo())
			Footer.ShowWindow();
		else
			Footer.HideWindow();
		Resized();
	}
	Pages.Mark(2, class'BM_CompositingGroup'.static.AnyOn());
	T = TabNow();
	default.LastTab = T;
}

// The tabs fill the window, the timeline under them while a demo plays.
function Resized()
{
	local float FH;

	Super.Resized();
	if (Pages == None)
		return;
	FH = 0;
	if (Footer != None && Footer.bWindowVisible)
	{
		FH = Footer.WinHeight;
		Footer.WinLeft = 0;
		Footer.WinTop = WinHeight - FH;
		Footer.SetSize(WinWidth, FH);
	}
	Pages.WinLeft = 0;
	Pages.WinTop = 0;
	Pages.SetSize(WinWidth, FMax(40.0, WinHeight - FH));
}

defaultproperties
{
}
