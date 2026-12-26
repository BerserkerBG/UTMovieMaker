//=============================================================================
// BM_GroupPage - a tab that holds tabs of its own: a row of inner tabs under
// the window's, each page as it would be on its own. The subclasses add their
// pages in AddPages and keep the inner tab open last (LastSub, the
// subclass's own default: while the game runs). A tab that has something on is
// ticked (Marks).
//=============================================================================
class BM_GroupPage extends UWindowPageWindow;

var BM_PageControl Pages;

function Created()
{
	Super.Created();
	Pages = BM_PageControl(CreateWindow(class'BM_PageControl', 0, 0, WinWidth, WinHeight));
	AddPages();
	ShowSub(GetLastSub());
}

// The inner tabs, in order (subclasses).
function AddPages();

// Which of them have something on (subclasses: Pages.Mark).
function Marks();

// The inner tab open last, and remembering it while the game runs (subclasses, each its own).
function int GetLastSub()
{
	return 0;
}

function SetLastSub(int i);

function ShowSub(int T)
{
	local UWindowPageControlPage P;
	local int i;

	P = Pages.FirstPage();
	for (i = 0; i < T && P != None; i++)
		P = P.NextPage();
	if (P != None)
		Pages.GotoTab(P, false);
}

function int SubNow()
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

// An inner tab picked is remembered at once.
function BeforePaint(Canvas C, float X, float Y)
{
	local int T;

	Super.BeforePaint(C, X, Y);
	if (Pages == None)
		return;
	Marks();
	T = SubNow();
	if (T != GetLastSub())
		SetLastSub(T);
}

// The inner tabs fill the page.
function Resized()
{
	Super.Resized();
	if (Pages == None)
		return;
	Pages.WinLeft = 0;
	Pages.WinTop = 0;
	Pages.SetSize(WinWidth, WinHeight);
}

defaultproperties
{
}
