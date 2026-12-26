//=============================================================================
// BM_Keys - the keybinds: which console command each one runs, which keys run it
// now, and binding and clearing them.
//
// A key can only run a console command. While udemo plays a demo the way to
// reach a mod's code from one is "summon <Package>.<Class>" (udemo's
// spectator is an admin, so summon always works for it): the toggle key of a
// matte or an effect makes a BM_Trigger, which does its one thing and goes. In a
// game the same key does nothing.
//
// The window key and the custom shaders' toggle keys set a value of the keeper's
// instead (SET reaches any object, online as well), which BM_Watch acts on: the
// window opens in any game, and a shader goes on or off where shaders can be. The
// record key is the renderer's own MOVIEREC: a take while a demo plays (it summons
// BM_ToggleRecord for it), a live recording anywhere else.
//
// Binding goes the way UT's own Controls page does it, "SET Input <Key>
// <Command>", so the Controls page shows the key too, and the keys are kept
// where UT keeps them (User.ini), not in UTMovieMaker.ini. Which keys something
// has is always asked of the game, never remembered here.
//=============================================================================
class BM_Keys extends Object;

const LAST = 6;
const SHADER = 100;              // and the row's number (BM_ShaderSettings.Id)

// The command of keybind Fx: 0 the Echo Repeater, 1 Alpha Matte, 2 X-Ray, 3 a take
// or a live recording, 4 the depth view, 5 the window, 6 Clean Plate, above SHADER a
// custom shader.
static function string Cmd(int Fx)
{
	if (Fx > SHADER)
		return "set BM_Keeper ShaderKey" @ (Fx - SHADER);
	switch (Fx)
	{
		case 0: return "summon UTMovieMaker.BM_ToggleRepeater";
		case 1: return "summon UTMovieMaker.BM_ToggleMatte";
		case 2: return "summon UTMovieMaker.BM_ToggleXRay";
		case 3: return "MOVIEREC";
		case 4: return "summon UTMovieMaker.BM_ToggleDepth";
		case 5: return "set BM_Keeper bToggleWindow True";
		case 6: return "summon UTMovieMaker.BM_ToggleClean";
	}
	return "";
}

// The keybind of the custom shaders' row number k.
static function int ShaderFx(int k)
{
	return SHADER + k;
}

// Every key that runs Command, as "K, Numpad5". Empty: none.
static function string KeysFor(PlayerPawn P, string Command)
{
	local int i;
	local string KeyName, Alias, L;

	if (P == None || Command == "")
		return "";
	for (i = 0; i < 255; i++)
	{
		KeyName = P.ConsoleCommand("KEYNAME" @ i);
		if (KeyName == "")
			continue;
		Alias = P.ConsoleCommand("KEYBINDING" @ KeyName);
		if (Alias ~= Command)
		{
			if (L == "")
				L = KeyName;
			else
				L = L $ ", " $ KeyName;
		}
	}
	return L;
}

// What a key runs now. Empty: nothing.
static function string WhatIsBound(PlayerPawn P, string KeyName)
{
	if (P == None || KeyName == "")
		return "";
	return P.ConsoleCommand("KEYBINDING" @ KeyName);
}

// Every key that runs Command is cleared, but Keep.
static function UnbindAll(PlayerPawn P, string Command, optional string Keep)
{
	local int i;
	local string KeyName;

	if (P == None || Command == "")
		return;
	for (i = 0; i < 255; i++)
	{
		KeyName = P.ConsoleCommand("KEYNAME" @ i);
		if (KeyName == "" || KeyName ~= Keep)
			continue;
		if (P.ConsoleCommand("KEYBINDING" @ KeyName) ~= Command)
			P.ConsoleCommand("SET Input" @ KeyName);
	}
}

// The number of the custom shader's row that Command switches, or 0.
static function int ShaderOf(string Command)
{
	local string S;

	S = "set BM_Keeper ShaderKey ";
	if (!(Left(Command, Len(S)) ~= S))
		return 0;
	return int(Mid(Command, Len(S)));
}

// Is Command one of UTMovieMaker's?
static function bool Ours(string Command)
{
	local int i;

	if (Command == "")
		return false;
	for (i = 0; i <= LAST; i++)
		if (Command ~= Cmd(i))
			return true;
	return ShaderOf(Command) > 0;
}

// Every key of UTMovieMaker's cleared.
static function UnbindOurs(PlayerPawn P)
{
	local int i;
	local string KeyName;

	if (P == None)
		return;
	for (i = 0; i < 255; i++)
	{
		KeyName = P.ConsoleCommand("KEYNAME" @ i);
		if (KeyName != "" && Ours(P.ConsoleCommand("KEYBINDING" @ KeyName)))
			P.ConsoleCommand("SET Input" @ KeyName);
	}
}

// KeyName runs Command from now on. bAdd: as well as the keys it had;
// otherwise instead of them.
static function Bind(PlayerPawn P, string KeyName, string Command, bool bAdd)
{
	if (P == None || KeyName == "" || Command == "")
		return;
	if (!bAdd)
		UnbindAll(P, Command, KeyName);
	P.ConsoleCommand("SET Input" @ KeyName @ Command);
}
