//=============================================================================
// BM_Core - UTMovieMaker in a demo that is being played: finds who is who, and
// runs the effects, once a frame.
//
// BM_Keeper makes one in every level where udemo plays a demo, and in no
// other level: no effect of UTMovieMaker is ever put into a game, on this
// machine or on a server. BM_Watch calls Frame once a frame, after the
// level's own update and before the frame is drawn.
//
// The effects are actors of their own, made here: BM_Repeater (the echoes of
// the recorder), BM_Matte (the black world with white players) and BM_Clean
// (the clean plate). Their order in a frame matters (see Frame). And X-ray
// (BM_XRay), last.
//
// And the recorder's smoothing (BM_RecSmooth), made here once and left to
// itself: it does its work in its own update, earlier in the frame, so the
// effects see the recorder where it is drawn.
//=============================================================================
class BM_Core extends Actor;

var PlayerPawn Viewer;          // whoever's screen this is
var DemoPlaybackSpec Spec;      // the same actor, when it is udemo's spectator
var PlayerPawn Rec;             // the player who recorded the demo (None in a server's demo)
var BM_Repeater Repeater;
var BM_Matte Matte;
var BM_Clean Clean;
var BM_XRay XRay;               // X-ray, while it is on (see XRayFrame)
var BM_RecSmooth Smooth;        // the recorder's smoothing (see the top)
var BM_NPLGuard NPLGuard;       // keeps NPLoader's client code out of a demo (see Frame)
var int Serial;                 // this core's number, given by BM_Watch (see BM_MatteState)
var string SentHud, SentBloom, SentGrade;  // what the renderer was told last (MOVIEHUD, MOVIEBLOOM, MOVIEGRADE)

// Once a frame, from BM_Watch.
//
// Matte dresses players up for the frame to be drawn, and takes the dress
// off again at the start of the next frame's work (Undress), before anything
// here looks at them. So the Repeater, which comes next, notes the recorder
// as he really looks, and Matte dresses him and his echoes alike. Clean
// Plate does the same with what it leaves out (Restore, then Frame, last).
function Frame(BM_Watch W)
{
	FindDemo();
	RenderFrame();
	if (Spec != None && (Smooth == None || Smooth.bDeleteMe))
		Smooth = Spawn(class'BM_RecSmooth');
	// only in a demo: a game that uses NPLoader needs it
	if (Spec != None && (NPLGuard == None || NPLGuard.bDeleteMe))
		NPLGuard = Spawn(class'BM_NPLGuard');
	if (Matte == None || Matte.bDeleteMe)
	{
		Matte = Spawn(class'BM_Matte');
		if (Matte != None)
			Matte.Core = self;
	}
	if (Repeater == None || Repeater.bDeleteMe)
	{
		Repeater = Spawn(class'BM_Repeater');
		if (Repeater != None)
			Repeater.Core = self;
	}
	if (Clean == None || Clean.bDeleteMe)
	{
		Clean = Spawn(class'BM_Clean');
		if (Clean != None)
			Clean.Core = self;
	}
	if (Clean != None)
		Clean.Restore();
	if (Matte != None)
		Matte.Undress();
	if (Repeater != None)
		Repeater.Frame();
	if (Matte != None)
		Matte.Frame(W);
	if (Clean != None)
		Clean.Frame();
	XRayFrame();
}

// The renderer's own effects - wireframe and the depth view - as the
// Wireframe and Depth tabs (or a take's pass) want them, while a demo plays.
// Only what has changed is sent (see BM_WireSettings.Sync).
//
// And the HUD: left out (MOVIEHUD 0) in frames with wireframe, Alpha Matte,
// Clean Plate or the depth view - not with X-ray, which draws over the picture as the HUD
// does. And bloom in a take's pass as the Render Settings tab's Bloom in passes says.
function RenderFrame()
{
	local bool bWire, bView, bMatte, bXRay, bClean;
	local string S;
	local int B;

	if (Viewer == None)
		return;
	bWire = class'BM_WireSettings'.static.Wanted(Spec != None);
	bView = class'BM_DepthSettings'.static.ViewWanted(Spec != None);
	class'BM_WireSettings'.static.TagPlayers(self, bWire);
	class'BM_WireSettings'.static.Sync(Viewer, bWire);
	class'BM_DepthSettings'.static.Sync(Viewer, bView);
	bMatte = Spec != None && class'BM_MatteSettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideMatte;
	bXRay = Spec != None && class'BM_XRaySettings'.default.bEnabled && !class'BM_PassSettings'.default.bHideXRay;
	bClean = class'BM_CleanSettings'.static.Active(Spec != None);
	if ((bWire || bView || bMatte || bClean) && !bXRay)
		S = "MOVIEHUD 0";
	else
		S = "MOVIEHUD 1";
	if (S != SentHud)
	{
		SentHud = S;
		Viewer.ConsoleCommand(S);
	}
	// Alpha Matte is a mask: no colour grade, no bloom on it (the renderer
	// leaves them off by itself for wireframe and the depth view).
	if (bMatte && !bXRay)
		S = "MOVIEGRADE 0";
	else
		S = "MOVIEGRADE 1";
	if (S != SentGrade)
	{
		SentGrade = S;
		Viewer.ConsoleCommand(S);
	}
	B = class'BM_PassSettings'.static.BloomNow();
	S = "MOVIEBLOOM" @ B;
	if (S != SentBloom)
	{
		SentBloom = S;
		Viewer.ConsoleCommand(S);
	}
}

// A new level: the renderer is told everything again.
event PostBeginPlay()
{
	class'BM_WireSettings'.default.Sent = "";
	class'BM_DepthSettings'.default.SentSet = "";
	class'BM_DepthSettings'.default.SentView = "";
}

// X-ray (BM_XRay) is made while X-ray is on and taken away when it is
// switched off. Like everything here, only where udemo plays a demo: this
// core is made nowhere else, finds out every frame whether a demo still
// plays (FindDemo: Spec), and goes with its level, its actors with it.
// BM_XRay checks all of that again for itself, every frame.
function XRayFrame()
{
	if (class'BM_XRaySettings'.default.bEnabled && Spec != None)
	{
		if (XRay != None && XRay.bDeleteMe)
			XRay = None;
		if (XRay == None)
			XRay = Spawn(class'BM_XRay', self);
	}
	else if (XRay != None)
	{
		if (!XRay.bDeleteMe)
			XRay.Destroy();
		XRay = None;
	}
}

// What the X-ray tab says under its Enable box.
function string XRayStatus()
{
	if (Spec == None)
		return "No demo is playing.";
	if (!class'BM_XRaySettings'.default.bEnabled)
		return "A demo is playing. X-ray is off.";
	if (XRay == None || XRay.bDeleteMe)
		return "X-ray is starting.";
	return XRay.Status;
}

// The demo that is playing: udemo's spectator, and the player who recorded
// it if there is one.
function FindDemo()
{
	local PlayerPawn P;

	if (Viewer == None || Viewer.bDeleteMe || Viewport(Viewer.Player) == None)
	{
		Viewer = None;
		foreach AllActors(class'PlayerPawn', P)
			if (!P.bDeleteMe && Viewport(P.Player) != None)
			{
				Viewer = P;
				break;
			}
	}
	Spec = DemoPlaybackSpec(Viewer);
	Rec = None;
	if (Spec == None || Spec.Driver == None || class'udnative'.static.DemoActive(XLevel) != 2)
	{
		Spec = None;
		return;
	}
	// A demo recorded by a server has no such player.
	Rec = Spec.PlayerLinked;
	if (Rec != None && Rec.bDeleteMe)
		Rec = None;
}

// BM_Keeper calls this before the level goes: everything back as it was.
function Shutdown()
{
	// the renderer's wireframe and depth view off: nothing of them outside a demo
	class'BM_WireSettings'.static.Untag();
	if (Viewer != None)
	{
		class'BM_WireSettings'.static.Sync(Viewer, false);
		class'BM_DepthSettings'.static.Sync(Viewer, false);
		Viewer.ConsoleCommand("MOVIEHUD 1");
		Viewer.ConsoleCommand("MOVIEBLOOM -1");
		Viewer.ConsoleCommand("MOVIEGRADE 1");
		SentHud = "";
		SentBloom = "";
		SentGrade = "";
	}
	if (Matte != None && !Matte.bDeleteMe)
		Matte.Shutdown();
	if (Repeater != None && !Repeater.bDeleteMe)
		Repeater.Shutdown();
	if (Clean != None && !Clean.bDeleteMe)
		Clean.Shutdown();
	if (XRay != None && !XRay.bDeleteMe)
		XRay.Destroy();
	XRay = None;
}

event Destroyed()
{
	class'BM_WireSettings'.static.Untag();
	if (Matte != None && !Matte.bDeleteMe)
		Matte.Destroy();
	if (Repeater != None && !Repeater.bDeleteMe)
		Repeater.Destroy();
	if (Clean != None && !Clean.bDeleteMe)
		Clean.Destroy();
	if (XRay != None && !XRay.bDeleteMe)
		XRay.Destroy();
	Super.Destroyed();
}

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_None
	bGameRelevant=True
}
