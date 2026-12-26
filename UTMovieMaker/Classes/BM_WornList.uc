//=============================================================================
// BM_WornList - the textures of whoever is watched, for the Texture Replacer's
// settings (BM_ShaderOptions), each with a small picture of it.
//
// Whoever is watched now is at the top. Those of the ones before stay below
// that for a while, so a rocket's are still there once it has blown up and the
// view has gone on to somebody else. A right click on one opens BM_WornMenu, to copy its
// name; a double click copies it at once.
//
// The renderer says what there is (MOVIESHADER WORN: a name, then a line for each
// texture with a tab between what names it, the texture and where it is).
//=============================================================================
class BM_WornList extends UWindowListBox;

const KEPT = 5;
var string Whose[5], Lines[5];  // from the top
var int Num;
var string Watched;             // who was watched when it was last told
var BM_WornMenu Menu;

// The one at place At, or a new one, comes to the top.
function Raise(int At, string Who, string All)
{
	local int i;

	if (At < 0)
	{
		At = Num;
		if (Num < KEPT)
			Num++;
		else
			At = KEPT - 1;
	}
	for (i = At; i > 0; i--)
	{
		Whose[i] = Whose[i - 1];
		Lines[i] = Lines[i - 1];
	}
	Whose[0] = Who;
	Lines[0] = All;
}

function int Find(string Who)
{
	local int i;

	for (i = 0; i < Num; i++)
		if (Whose[i] == Who)
			return i;
	return -1;
}

// The renderer's answer.
function Told(string S)
{
	local string Who;
	local int i;

	Who = class'BM_ShaderOptions'.static.Cut(S, 10);
	if (Who == "")
		return;
	i = Find(Who);
	if (Who != Watched || i < 0)
	{
		Watched = Who;
		Raise(i, Who, S);
		VertSB.Pos = 0;
	}
	else if (Lines[i] == S)
		return;
	else
		Lines[i] = S;
	Fill();
}

function Fill()
{
	local BM_WornItem It;
	local string S, L, Had;
	local int i;

	if (BM_WornItem(SelectedItem) != None)
		Had = BM_WornItem(SelectedItem).Says;
	SelectedItem = None;
	Items.Clear();
	for (i = 0; i < Num; i++)
	{
		if (i > 0)
		{
			It = BM_WornItem(Items.Append(ListClass));
			It.bHead = true;
			It.Says = Whose[i];
		}
		S = Lines[i];
		while (S != "")
		{
			L = class'BM_ShaderOptions'.static.Cut(S, 10);
			if (L == "")
				continue;
			It = BM_WornItem(Items.Append(ListClass));
			It.Says = class'BM_ShaderOptions'.static.Cut(L, 9);
			It.Path = class'BM_ShaderOptions'.static.Cut(L, 9);
			It.Where = L;
			if (SelectedItem == None && Had != "" && It.Says == Had)
			{
				SelectedItem = It;
				It.bSelected = true;
			}
		}
	}
}

function string Picked()
{
	if (BM_WornItem(SelectedItem) == None)
		return "";
	return BM_WornItem(SelectedItem).Says;
}

function SetSelectedItem(UWindowListBoxItem New1)
{
	if (BM_WornItem(New1) != None && BM_WornItem(New1).bHead)
		return;
	Super.SetSelectedItem(New1);
}

// The one it is for copies it (BM_ShaderOptions.Act).
function DoubleClickItem(UWindowListBoxItem I)
{
	Notify(DE_DoubleClick);
}

function RMouseUp(float X, float Y)
{
	local UWindowListBoxItem I;
	local float MX, MY;

	Super.RMouseUp(X, Y);
	I = GetItemAt(X, Y);
	if (I == None || BM_WornItem(I).bHead)
		return;
	SetSelectedItem(I);
	if (Menu == None)
	{
		Menu = BM_WornMenu(Root.CreateWindow(class'BM_WornMenu', 0, 0, 100, 100, Self));
		if (Menu == None)
			return;
		Menu.HideWindow();
		Menu.List = Self;
		Menu.bLeaveOnscreen = True;
	}
	WindowToGlobal(X, Y, MX, MY);
	Menu.WinLeft = MX;
	Menu.WinTop = MY;
	Menu.ShowWindow();
}

// Nothing of a level is held on to when it goes.
function NotifyBeforeLevelChange()
{
	Super.NotifyBeforeLevelChange();
	LetGo();
}

function WindowHidden()
{
	Super.WindowHidden();
	LetGo();
	if (Menu != None && Menu.bWindowVisible)
		Menu.CloseUp();
}

function LetGo()
{
	local UWindowList I;

	for (I = Items.Next; I != None; I = I.Next)
	{
		BM_WornItem(I).Pic = None;
		BM_WornItem(I).bLooked = false;
	}
}

function Ink(Canvas C, int R, int G, int B)
{
	C.DrawColor.R = R;
	C.DrawColor.G = G;
	C.DrawColor.B = B;
}

function Paint(Canvas C, float X, float Y)
{
	Ink(C, 255, 255, 255);
	DrawStretchedTexture(C, 0, 0, WinWidth, WinHeight, Texture'UWindow.WhiteTexture');
	Super.Paint(C, X, Y);
	Ink(C, 110, 110, 110);
	DrawStretchedTexture(C, 0, 0, WinWidth, 1, Texture'UWindow.WhiteTexture');
	DrawStretchedTexture(C, 0, WinHeight - 1, WinWidth, 1, Texture'UWindow.WhiteTexture');
	DrawStretchedTexture(C, 0, 0, 1, WinHeight, Texture'UWindow.WhiteTexture');
	DrawStretchedTexture(C, WinWidth - 1, 0, 1, WinHeight, Texture'UWindow.WhiteTexture');
	Ink(C, 255, 255, 255);
}

function DrawItem(Canvas C, UWindowList Item, float X, float Y, float W, float H)
{
	local BM_WornItem I;
	local float TW, TH, WW;

	I = BM_WornItem(Item);
	if (I.bHead)
	{
		C.Font = Root.Fonts[F_Bold];
		TextSize(C, "A", TW, TH);
		Ink(C, 160, 160, 160);
		DrawStretchedTexture(C, X + 2, Y + 1, W - 4, 1, Texture'UWindow.WhiteTexture');
		Ink(C, 90, 90, 90);
		ClipText(C, X + 3, Y + (H - TH) / 2 + 1, I.Says);
		Ink(C, 255, 255, 255);
		return;
	}
	if (I.bSelected)
	{
		Ink(C, 0, 0, 128);
		DrawStretchedTexture(C, X + 1, Y, W - 1, H, Texture'UWindow.WhiteTexture');
	}
	if (!I.bLooked)
	{
		I.bLooked = true;
		I.Pic = Texture(DynamicLoadObject(I.Path, class'Texture', true));
	}
	Ink(C, 0, 0, 0);
	DrawStretchedTexture(C, X + 2, Y + 1, H - 2, H - 2, Texture'UWindow.WhiteTexture');
	Ink(C, 255, 255, 255);
	if (I.Pic != None)
		DrawStretchedTexture(C, X + 2, Y + 1, H - 2, H - 2, I.Pic);
	C.Font = Root.Fonts[F_Normal];
	TextSize(C, I.Where, WW, TH);
	TextSize(C, I.Says, TW, TH);
	if (!I.bSelected)
		Ink(C, 0, 0, 0);
	ClipText(C, X + H + 3, Y + (H - TH) / 2, I.Says);
	// where it is, if there is room left for that
	if (I.Where != "" && X + H + 3 + TW + 8 + WW < X + W - 3)
	{
		if (!I.bSelected)
			Ink(C, 120, 120, 120);
		ClipText(C, X + W - 3 - WW, Y + (H - TH) / 2, I.Where);
	}
	Ink(C, 255, 255, 255);
}

defaultproperties
{
	ListClass=Class'BM_WornItem'
	ItemHeight=26
}
