//=============================================================================
// BM_Clock - real seconds, whatever the game's clock does.
//
// A demo played Time based hands every update a time step of 0 while it is
// paused, windows included: whatever counts down by that stands still. The
// level keeps the time of day all the same.
//=============================================================================
class BM_Clock extends Object
	abstract;

// Seconds since it was asked last. Last is the asker's own, -1 to begin with. A
// long stall counts as half a second.
static final function float Since(LevelInfo L, out int Last)
{
	local int Now, D;

	Now = ((L.Hour * 60 + L.Minute) * 60 + L.Second) * 1000 + L.Millisecond;
	if (Last < 0)
		Last = Now;
	D = Now - Last;
	Last = Now;
	if (D < 0)
		D += 86400000;      // past midnight
	return FMin(D / 1000.0, 0.5);
}

defaultproperties
{
}
