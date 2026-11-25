//=============================================================================
// BM_Keys - the toggle keys: which console command each effect's key runs,
// which keys run it now, and binding and clearing them.
//
// A key can only run a console command. While udemo plays a demo the way to
// reach a mod's code from one is "summon <Package>.<Class>" (udemo's
// spectator is an admin, so summon always works for it): the key makes a
// BM_Trigger, which does its one thing and goes. In a game the same key does
// nothing, as summon is not allowed there. The window key sets a flag of
// the keeper instead (SET reaches any object, online as well), which
// BM_Watch acts on: it opens the window in any game. The record key is the
// renderer's own MOVIEREC: a take while a demo plays (it runs the summon
// below for it, set by the Record tab), a live recording anywhere else.
//
// Binding goes the way UT's own Controls page does it, "SET Input <Key>
// <Command>", so the Controls page shows the key too, and the keys are kept
// where UT keeps them (User.ini), not in UTMovieMaker.ini. Which keys an effect
// has is always asked of the game, never remembered here.
//=============================================================================
class BM_Keys extends Object;

// The command of effect Fx's toggle key: 0 the Repeater, 1 Matte, 2 X-ray,
// 3 a take (start or stop), 4 wireframe, 5 the depth view, 6 the window.
static function string Cmd(int Fx)
{
	switch (Fx)
	{
		case 0: return "summon UTMovieMaker.BM_ToggleRepeater";
		case 1: return "summon UTMovieMaker.BM_ToggleMatte";
		case 2: return "summon UTMovieMaker.BM_ToggleXRay";
		case 3: return "MOVIEREC";
		case 4: return "summon UTMovieMaker.BM_ToggleWire";
		case 5: return "summon UTMovieMaker.BM_ToggleDepth";
		case 6: return "set BM_Keeper bToggleWindow True";
	}
	return "";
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
