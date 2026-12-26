//=============================================================================
// BM_ShaderSettings - the Custom Shaders tab's settings, and telling the
// renderer about them.
//
// Custom shaders are MMOpenGL's (its MOVIESHADER command, MM_Shaders.cpp):
// files in System\MMOpenGL\CustomShaders, each run over the picture. The tab
// has a row for each, up to fifty, and rows can be added and taken away. They
// work in a demo and in a game of one's own, and the renderer sees to that: it
// keeps none of this in its own settings, refuses the command anywhere else,
// and drops all of it with the level. So it is told anew in each one.
//
// A ROW has a number of its own (Id), which stays with it for as long as it is
// there, wherever it moves: the renderer knows it by that, and so does its
// toggle key ("set BM_Keeper ShaderKey 3", see BM_Keys). The rows read like
// layers, the top one on top: it is run last.
//
// A shader can have settings of its own, by lines in its file (see the ReadMe
// there): the renderer says which (MOVIESHADER SETTINGS), a window shows them
// (BM_ShaderWindow), and what the user changes is kept here for the row and the
// file, only what is not as the file has it, as one text, "Power=1.25;Glow=0",
// which is what the renderer is sent. So one file in two rows can be set in two
// ways, and a file picked again is as it was left. The renderer is told the file of
// a row that is off as well: it says which settings that has, and does nothing with
// it.
//
// In the ini are only the rows there are (Row, "<id> <on> <file>") and only what
// has been changed (Own, "<id> <clock> <file>|<settings>"). They are read once
// (Load) and written by Save; everything else works on the lists below them.
//
// In a take with passes, those that change the picture do so on the Custom Shaders
// pass alone, or on one each (see BM_PassSettings).
//=============================================================================
class BM_ShaderSettings extends Object
	config(UTMovieMaker);

const MOST = 50;                 // rows
const ATFIRST = 3;               // rows to begin with
const KEPT = 120;

var config array<string> Row, Own;

// ---- the rows, from the top (not saved as they are here)
var bool   bLoaded;
var int    NumRows;
var int    Id[50];               // 1 to 50
var byte   On[50];
var string File[50];             // its name in the folder, "" for none
// ---- what has been changed: for which row and file, what the time goes by (0 as
// the file has it, 1 the game's, 2 real time) and the settings
var int    NumOwn;
var int    OwnId[120], OwnClock[120];
var string OwnFile[120], OwnSet[120];

var int    Changes, SentChanges; // counted up with each change, and as the renderer was told last
var string Sent[51], SentSet[51], SentOrder, SentPass;   // what it was told, by the rows' numbers

// S up to the first Ch, taken off it.
static function string Cut(out string S, string Ch)
{
	local int i;
	local string W;

	i = InStr(S, Ch);
	if (i < 0)
	{
		W = S;
		S = "";
		return W;
	}
	W = Left(S, i);
	S = Mid(S, i + Len(Ch));
	return W;
}

static function Load()
{
	local int i, k;
	local string S;

	if (default.bLoaded)
		return;
	default.bLoaded = true;
	default.NumRows = 0;
	default.NumOwn = 0;
	for (i = 0; i < default.Row.Length && default.NumRows < MOST; i++)
	{
		S = default.Row[i];
		k = int(Cut(S, " "));
		if (k < 1 || k > MOST || Find(k) >= 0)
			continue;
		default.Id[default.NumRows] = k;
		default.On[default.NumRows] = byte(int(Cut(S, " ")) != 0);
		default.File[default.NumRows] = S;
		default.NumRows++;
	}
	for (i = 0; i < default.Own.Length && default.NumOwn < KEPT; i++)
	{
		S = default.Own[i];
		k = int(Cut(S, " "));
		if (Find(k) < 0)
			continue;
		default.OwnId[default.NumOwn] = k;
		default.OwnClock[default.NumOwn] = Clamp(int(Cut(S, " ")), 0, 2);
		default.OwnFile[default.NumOwn] = Cut(S, "|");
		default.OwnSet[default.NumOwn] = S;
		default.NumOwn++;
	}
	// (never set up: some empty rows)
	if (default.Row.Length == 0)
		for (i = 0; i < ATFIRST; i++)
			Add();
	default.Changes++;
}

static function Save()
{
	local int i;

	Load();
	// (one that says there are none, or they would be back)
	default.Row.Length = Max(default.NumRows, 1);
	default.Row[0] = "0 0 ";
	for (i = 0; i < default.NumRows; i++)
		default.Row[i] = default.Id[i] @ default.On[i] @ default.File[i];
	default.Own.Length = default.NumOwn;
	for (i = 0; i < default.NumOwn; i++)
		default.Own[i] = default.OwnId[i] @ default.OwnClock[i] @ default.OwnFile[i] $ "|" $ default.OwnSet[i];
	StaticSaveConfig();
	default.Changes++;
}

// Where row Id is, from the top, or -1.
static function int Find(int k)
{
	local int i;

	for (i = 0; i < default.NumRows; i++)
		if (default.Id[i] == k)
			return i;
	return -1;
}

// One more row at the end. Its place, or -1: there are as many as there can be.
static function int Add()
{
	local int k;

	Load();
	if (default.NumRows >= MOST)
		return -1;
	k = 1;
	while (Find(k) >= 0)
		k++;
	default.Id[default.NumRows] = k;
	default.On[default.NumRows] = 0;
	default.File[default.NumRows] = "";
	default.NumRows++;
	default.Changes++;
	return default.NumRows - 1;
}

// Row i taken away, with what was kept for it.
static function Remove(int i)
{
	local int k, n;

	if (i < 0 || i >= default.NumRows)
		return;
	k = default.Id[i];
	for (n = default.NumOwn - 1; n >= 0; n--)
		if (default.OwnId[n] == k)
			DropOwn(n);
	default.NumRows--;
	for (n = i; n < default.NumRows; n++)
	{
		default.Id[n] = default.Id[n + 1];
		default.On[n] = default.On[n + 1];
		default.File[n] = default.File[n + 1];
	}
	default.Changes++;
}

static function DropOwn(int n)
{
	default.NumOwn--;
	default.OwnId[n] = default.OwnId[default.NumOwn];
	default.OwnClock[n] = default.OwnClock[default.NumOwn];
	default.OwnFile[n] = default.OwnFile[default.NumOwn];
	default.OwnSet[n] = default.OwnSet[default.NumOwn];
}

static function SetOn(int i, bool bNew)
{
	default.On[i] = byte(bNew);
	default.Changes++;
}

static function SetFile(int i, string F)
{
	default.File[i] = F;
	default.Changes++;
}

// A row's toggle key.
static function Toggle(int k)
{
	local int i;

	Load();
	i = Find(k);
	if (i < 0)
		return;
	SetOn(i, default.On[i] == 0);
	Save();
}

// Is one of them on, with a file?
static function bool AnyOn()
{
	local int i;

	Load();
	for (i = 0; i < default.NumRows; i++)
		if (default.On[i] != 0 && default.File[i] != "")
			return true;
	return false;
}

//-----------------------------------------------------------------------------
// A shader's own settings: k the row's number, F the file.

// Where they are kept, or -1; with bMake a place is made.
static function int PlaceOf(int k, string F, optional bool bMake)
{
	local int i;

	for (i = 0; i < default.NumOwn; i++)
		if (default.OwnId[i] == k && default.OwnFile[i] ~= F)
			return i;
	if (!bMake || F == "")
		return -1;
	if (default.NumOwn == KEPT)
		DropOwn(0);
	i = default.NumOwn++;
	default.OwnId[i] = k;
	default.OwnClock[i] = 0;
	default.OwnFile[i] = F;
	default.OwnSet[i] = "";
	return i;
}

// (nothing kept is not kept)
static function Tidy(int i)
{
	if (default.OwnClock[i] == 0 && default.OwnSet[i] == "")
		DropOwn(i);
	default.Changes++;
}

static function int GetClock(int k, string F)
{
	local int i;

	i = PlaceOf(k, F);
	if (i < 0)
		return 0;
	return default.OwnClock[i];
}

static function SetClock(int k, string F, int V)
{
	local int i;

	i = PlaceOf(k, F, true);
	if (i < 0)
		return;
	default.OwnClock[i] = Clamp(V, 0, 2);
	Tidy(i);
}

static function string GetSet(int k, string F)
{
	local int i;

	i = PlaceOf(k, F);
	if (i < 0)
		return "";
	return default.OwnSet[i];
}

// Setting N has the value V; with bGone it is as the file has it again.
static function SetOwn(int k, string F, string N, string V, optional bool bGone)
{
	local int p, i;
	local string S, Before;

	p = PlaceOf(k, F, !bGone);
	if (p < 0)
		return;
	S = ";" $ default.OwnSet[p];
	i = InStr(S, ";" $ N $ "=");
	if (i >= 0)
	{
		// (taken out, and put at the end if it has a value)
		Before = Left(S, i);
		S = Mid(S, i + 1);
		i = InStr(S, ";");
		if (i >= 0)
			S = Before $ Mid(S, i);
		else
			S = Before;
	}
	S = Mid(S, 1);
	if (!bGone)
	{
		if (S != "")
			S = S $ ";";
		S = S $ N $ "=" $ V;
	}
	default.OwnSet[p] = S;
	Tidy(p);
}

// Every setting as the file has it.
static function ClearOwn(int k, string F)
{
	local int i;

	i = PlaceOf(k, F);
	if (i >= 0)
		DropOwn(i);
	default.Changes++;
}

//-----------------------------------------------------------------------------
// The renderer.

// Told, if what it should do has changed. Once a frame; bThere: in a demo or in a
// game of one's own.
static function Sync(PlayerPawn P, bool bThere)
{
	local int i, k;
	local string C, Order;
	local byte Had[51];

	if (P == None)
		return;
	if (!bThere)
	{
		if (default.SentChanges != 0)
			Forget();
		return;
	}
	Load();
	C = "MOVIESHADER PASS" @ class'BM_PassSettings'.static.ShadersNow();
	if (C != default.SentPass && (default.SentPass != "" || AnyOn()))
	{
		default.SentPass = C;
		P.ConsoleCommand(C);
	}
	if (default.SentChanges == default.Changes)
		return;
	default.SentChanges = default.Changes;
	for (i = 0; i < default.NumRows; i++)
	{
		k = default.Id[i];
		if (default.File[i] == "")
			continue;
		Had[k] = 1;
		if (default.On[i] != 0)
		{
			Order = Order @ k;
			C = "ON";
		}
		else
			C = "OFF";
		C = "MOVIESHADER" @ k @ C @ "CLOCK=" $ (GetClock(k, default.File[i]) - 1) @ "FILE=" $ default.File[i];
		if (C != default.Sent[k])
		{
			default.Sent[k] = C;
			P.ConsoleCommand(C);
		}
		if (default.On[i] == 0)
			continue;
		C = "MOVIESHADER" @ k @ "SET" @ GetSet(k, default.File[i]);
		if (C != default.SentSet[k])
		{
			default.SentSet[k] = C;
			P.ConsoleCommand(C);
		}
	}
	for (k = 1; k <= MOST; k++)
		if (Had[k] == 0 && default.Sent[k] != "")
		{
			default.Sent[k] = "";
			default.SentSet[k] = "";
			P.ConsoleCommand("MOVIESHADER" @ k @ "OFF");
		}
	if (Order != default.SentOrder)
	{
		default.SentOrder = Order;
		P.ConsoleCommand("MOVIESHADER ORDER" $ Order);
	}
}

// Another level: the renderer knows of none of it.
static function Forget()
{
	local int k;

	for (k = 0; k <= MOST; k++)
	{
		default.Sent[k] = "";
		default.SentSet[k] = "";
	}
	default.SentOrder = "";
	default.SentPass = "";
	default.SentChanges = 0;
}

static function AllOff()
{
	local int i;

	Load();
	for (i = 0; i < default.NumRows; i++)
		default.On[i] = 0;
	default.Changes++;
}

// The tab's Reset button: three empty rows. (The keys are the tab's to clear.)
static function Reset()
{
	local int i;

	default.bLoaded = true;
	default.NumRows = 0;
	default.NumOwn = 0;
	for (i = 0; i < ATFIRST; i++)
		Add();
}

defaultproperties
{
	Changes=1
}
