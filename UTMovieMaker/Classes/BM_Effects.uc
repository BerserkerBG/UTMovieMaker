//=============================================================================
// BM_Effects: one tab effect at a time. Switching one of X-Ray, Alpha Matte,
// Depth, Wireframe, Echo Repeater or Clean Plate on (its Enable box or its
// toggle key) switches the others off.
// In a take with an effect pass ticked, the passes decide what each picture
// shows and the tabs' Enable boxes are not looked at; with only Main Pass, a
// take records the one effect that is on.
//=============================================================================
class BM_Effects extends Object;

// Which: 0 X-Ray, 1 Alpha Matte, 2 Depth, 3 Wireframe, 4 Echo Repeater,
// 5 Clean Plate.
// The others are switched off and saved.
static function OnlyThis(int Which)
{
	if (Which != 0 && class'BM_XRaySettings'.default.bEnabled)
	{
		class'BM_XRaySettings'.default.bEnabled = false;
		class'BM_XRaySettings'.static.StaticSaveConfig();
	}
	if (Which != 1 && class'BM_MatteSettings'.default.bEnabled)
	{
		class'BM_MatteSettings'.default.bEnabled = false;
		class'BM_MatteSettings'.static.StaticSaveConfig();
	}
	if (Which != 2 && class'BM_DepthSettings'.default.bEnabled)
	{
		class'BM_DepthSettings'.default.bEnabled = false;
		class'BM_DepthSettings'.static.StaticSaveConfig();
	}
	if (Which != 3 && class'BM_WireSettings'.default.bEnabled)
	{
		class'BM_WireSettings'.default.bEnabled = false;
		class'BM_WireSettings'.static.StaticSaveConfig();
	}
	if (Which != 4 && class'BM_RepeaterSettings'.default.bEnabled)
	{
		class'BM_RepeaterSettings'.default.bEnabled = false;
		class'BM_RepeaterSettings'.static.StaticSaveConfig();
	}
	if (Which != 5 && class'BM_CleanSettings'.default.bEnabled)
	{
		class'BM_CleanSettings'.default.bEnabled = false;
		class'BM_CleanSettings'.static.StaticSaveConfig();
	}
}

// If several are on (an ini edited by hand), only the first stays on.
static function Tidy()
{
	if (class'BM_XRaySettings'.default.bEnabled)
		OnlyThis(0);
	else if (class'BM_MatteSettings'.default.bEnabled)
		OnlyThis(1);
	else if (class'BM_DepthSettings'.default.bEnabled)
		OnlyThis(2);
	else if (class'BM_WireSettings'.default.bEnabled)
		OnlyThis(3);
	else if (class'BM_RepeaterSettings'.default.bEnabled)
		OnlyThis(4);
	else if (class'BM_CleanSettings'.default.bEnabled)
		OnlyThis(5);
}

defaultproperties
{
}
