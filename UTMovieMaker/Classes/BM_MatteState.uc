//=============================================================================
// BM_MatteState - the textures Matte has made black, and how to give them
// their colour back.
//
// Every texture the game has in memory is gone through - those of the map,
// of the players, of the effects, of the HUD - but for those of the menus
// and of fonts (see Spare), so that windows stay readable. A texture with a
// palette (most of the game's) gets an all-black palette in place of its
// own (UTMovieMaker.Black's, see BM_Colours): every colour of it black, its
// shape unchanged, so the holes of a
// masked texture (a fence, a grate, leaves) stay holes. A texture of
// another kind is shown as a black texture of ours in its place - how the
// game shows the frames of an animated texture - which makes the walls and
// floors that have it black, holes and all.
//
// The renderer keeps its own copies of the textures it has drawn, made from
// the palette they had then: those are thrown away after every change
// (bFlushWanted; BM_Watch flushes them), and the textures are made again,
// black or in colour, as they are next drawn. That takes a moment, once.
//
// This is an object of its own, kept by BM_Watch, which lasts as long as
// the game does, and not part of BM_Matte, which ends with its level: the
// textures do not end with the level - the effects', the players' and the
// HUD's are used again in the next one - and must not be left black. So if
// a level ends without the game saying so first, BM_Watch still finds the
// textures black for a level that is gone, and gives them back their colour
// (see AppliedFor).
//
// The textures are found through the engine's own list of objects ("OBJ
// LIST CLASS=Texture", the console's command), as nothing in script can go
// through all the objects there are.
//=============================================================================
class BM_MatteState extends Object;


const MaxTex = 8192;

var Texture Tex[8192];
var Palette OldPal[8192];       // its own palette, while it has the black one
var byte How[8192];             // 1: the black palette, 2: our black texture shown in its place, 3: both
var int NumTex;
var bool bApplied;
var int AppliedFor;             // the BM_Core (by its Serial) it was done for
var bool bFlushWanted;          // the renderer's copies are out of date (see BM_Watch)
var int Paletted, Replaced, Spared, Missed;   // the last time: how many of each (for the Alpha Matte tab)
var int GivenBack;              // since then: how many were given their colour back (see ColourBack)

// Make every texture black but those spared. A asks the engine for the
// list of textures; Serial says for which BM_Core; bSkins: the skins are
// spared too (see Spare).
function Apply(Actor A, int Serial, optional bool bSkins)
{
	local int i;
	local Texture T, Black;
	local Palette BlackPal;
	local byte H;
	local bool bShown;

	if (bApplied)
		Restore();
	Black = Texture'UTMovieMaker.Black';
	BlackPal = Black.Palette;
	Collect(A);
	Paletted = 0;
	Replaced = 0;
	Spared = 0;
	GivenBack = 0;
	for (i = 0; i < NumTex; i++)
	{
		T = Tex[i];
		H = 0;
		if (Spare(T, bSkins))
		{
			Spared++;
			Tex[i] = None;
			How[i] = 0;
			continue;
		}
		// Format 0 is a texture with a palette.
		if (int(T.Format) == 0 && T.Palette != None && T.Palette != BlackPal)
		{
			OldPal[i] = T.Palette;
			T.Palette = BlackPal;
			H = H | 1;
		}
		// Of another kind, or with a compressed copy, which the renderer
		// may draw instead and in which the palette plays no part.
		if (int(T.Format) != 0 || int(T.CompFormat) != 0)
		{
			T.AnimCurrent = Black;
			H = H | 2;
			bShown = true;
		}
		How[i] = H;
		if ((H & 1) != 0)
			Paletted++;
		else if (H != 0)
			Replaced++;
		else
			Tex[i] = None;
	}
	// Ours goes on to itself, so the game, which steps an animated texture
	// on to the next frame now and then, keeps showing it.
	if (bShown)
		Black.AnimNext = Black;
	bApplied = true;
	AppliedFor = Serial;
	bFlushWanted = true;
}

// Every texture its own colour again.
function Restore()
{
	local int i;
	local Texture T, Black;

	if (!bApplied)
		return;
	Black = Texture'UTMovieMaker.Black';
	for (i = 0; i < NumTex; i++)
	{
		T = Tex[i];
		if (T != None)
		{
			if ((How[i] & 1) != 0 && T.Palette == Black.Palette)
				T.Palette = OldPal[i];
			if ((How[i] & 2) != 0 && T.AnimCurrent == Black)
				T.AnimCurrent = None;
		}
		// Nothing held on to: what the next level does not need can go.
		Tex[i] = None;
		OldPal[i] = None;
		How[i] = 0;
	}
	NumTex = 0;
	Black.AnimNext = None;
	Black.AnimCurrent = None;
	bApplied = false;
	bFlushWanted = true;
}

// Whether T is one made black here.
function bool IsBlack(Texture T)
{
	if (T == None || !bApplied)
		return false;
	return T.Palette == Texture'UTMovieMaker.Black'.Palette || T.AnimCurrent == Texture'UTMovieMaker.Black';
}

// T its own colour again, while the rest stay black - and the frames it is
// animated with (AnimNext), which are textures of their own. For sprites
// drawn as they are (Default; see BM_Matte.DressAll): what a sprite is drawn
// with is found as it is drawn, as nothing says beforehand which textures
// are a sprite's. Also for Matte's Default players: what a player wears
// (see BM_Matte.AsTheGame). A texture given back its own palette needs the
// renderer's copies made anew, as when Matte is switched on (bFlushWanted),
// the first time only: it stays in colour from then on.
function ColourBack(Texture T)
{
	local int i, n;
	local Texture Black, First;

	Black = Texture'UTMovieMaker.Black';
	if (T == Black)
		return;
	First = T;
	for (n = 0; n < 64 && T != None; n++)
	{
		if (T.Palette == Black.Palette || T.AnimCurrent == Black)
		{
			for (i = 0; i < NumTex; i++)
				if (Tex[i] == T)
				{
					if ((How[i] & 1) != 0 && T.Palette == Black.Palette)
					{
						T.Palette = OldPal[i];
						bFlushWanted = true;
					}
					if ((How[i] & 2) != 0 && T.AnimCurrent == Black)
						T.AnimCurrent = None;
					Tex[i] = None;
					OldPal[i] = None;
					How[i] = 0;
					GivenBack++;
					break;
				}
		}
		T = T.AnimNext;
		// Back at the first frame: the whole loop is done.
		if (T == First || T == Black)
			break;
	}
}

// The textures that stay as they are: those of fonts, and of the packages
// that draw menus and windows - the game's, udemo's, BersCam's and ours -
// which includes the colours Matte and X-ray paint with (BM_Colours).
// (A HUD's textures do go black, but for its fonts: text stays readable.
// Hide the HUD for a clean matte.) bSkins: also the skins of meshes, for
// Matte's Default: the textures of a group called Skins (Botpack.Skins, where
// the guns' are) and of a package whose name ends in Skins (SoldierSkins and
// the other players' skin packages).
function bool Spare(Texture T, optional bool bSkins)
{
	local Object O;
	local string P;

	if (T == None)
		return true;
	O = T;
	while (O.Outer != None)
	{
		O = O.Outer;
		if (O.IsA('Font'))
			return true;
		if (bSkins && O.Outer != None && string(O.Name) ~= "Skins")
			return true;
	}
	P = string(O.Name);
	if (bSkins && Len(P) > 5 && Right(P, 5) ~= "Skins")
		return true;
	return P ~= "UTMovieMaker" || P ~= "BersCam" || P ~= "UWindow" || P ~= "UMenu" || P ~= "UTMenu"
		|| P ~= "UBrowser" || P ~= "UTBrowser" || P ~= "udemo" || P ~= "UWindowFonts" || P ~= "LadderFonts";
}

// Every texture in memory, into Tex. The engine's list comes as one long
// text: each texture as its class and full name, then two numbers and its
// flags, the next one straight after (no line breaks). The full names are
// the only words in it with a dot: those are looked up.
//
// The text is long, and the game copies a whole text every time a part of
// it is taken. So the runs of blanks are closed up first, and the words are
// then taken from a short piece of the text at a time, not from the whole
// of it. (With some 700 textures this takes about a twentieth of a second.)
function Collect(Actor A)
{
	local string S, Piece, W;
	local int i;
	local Texture T;

	NumTex = 0;
	Missed = 0;
	S = A.ConsoleCommand("OBJ LIST CLASS=Texture");
	// Long runs first: closing them two blanks at a time takes many times
	// longer, the text being copied whole each time.
	S = Repl(S, "                ", " ");
	S = Repl(S, "    ", " ");
	while (InStr(S, "  ") >= 0)
		S = Repl(S, "  ", " ");
	while (true)
	{
		i = InStr(Piece, " ");
		if (i < 0)
		{
			if (S == "")
			{
				if (Piece == "")
					break;
				W = Piece;
				Piece = "";
			}
			else
			{
				Piece = Piece $ Left(S, 2048);
				S = Mid(S, 2048);
				continue;
			}
		}
		else
		{
			W = Left(Piece, i);
			Piece = Mid(Piece, i + 1);
		}
		// Not a name: a number with a decimal point (the total at the end).
		if (InStr(W, ".") < 0 || InStr(W, "(") >= 0 || InStr(W, ")") >= 0)
			continue;
		T = Texture(DynamicLoadObject(W, class'Texture', true));
		if (T == None)
			continue;
		if (NumTex >= MaxTex)
		{
			Missed++;
			continue;
		}
		Tex[NumTex] = T;
		How[NumTex] = 0;
		NumTex++;
	}
}

defaultproperties
{
}
