/*=============================================================================
	MM_Frame.cpp: the frame's size and its HUD, shared by MMOpenGL and
	MMD3D11 (built there with MMD3D11 defined).

	MOVIERES: the game renders at the recording resolution whatever the
	window's size (MMLockResolution, at Lock). The HUD lock lays the HUD out
	as on the screen and draws it bigger (MMHudLockFrame at EndFlash, and
	MMHudScaled, MMHudFlags, MMHudTextFlags, MMHudSpan in the 2D draws).
=============================================================================*/

#ifdef MMD3D11
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#define MM_DEVICE UMMD3D11RenderDevice
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_DEVICE UOpenGLRenderDevice
#endif

// Lock, before the frame size is read: MOVIERES makes the game render at a
// fixed size regardless of the window.
void MM_DEVICE::MMLockResolution(BYTE* InHitData)
{
	GMMHudScale = 1.f;   // (HUD lock: set again at EndFlash)
#ifdef MMD3D11
	if ( GMMResW > 0 && GMMResH > 0 && !GIsEditor && !InHitData )
#else
	if ( GMMResW > 0 && GMMResH > 0 && !GIsEditor && GetContextType() == CONTEXTTYPE_GL3 && !InHitData )
#endif
	{
		if ( !GMMResActive )
		{
			GMMResSavedX = Viewport->SizeX;
			GMMResSavedY = Viewport->SizeY;
			GMMResActive = 1;
		}
		if ( Viewport->SizeX != GMMResW || Viewport->SizeY != GMMResH )
			GMMResSettle = 4;
		if ( Viewport->PhysicalSizeX <= 0 || Viewport->PhysicalSizeY <= 0 )
		{
			Viewport->PhysicalSizeX = GMMResSavedX;
			Viewport->PhysicalSizeY = GMMResSavedY;
		}
		Viewport->SizeX = GMMResW;
		Viewport->SizeY = GMMResH;
	}
	else if ( GMMResActive )
	{
		Viewport->SizeX = GMMResSavedX;
		Viewport->SizeY = GMMResSavedY;
		GMMResActive = 0;
		GMMResSettle = 4;
	}
}

/*-----------------------------------------------------------------------------
	HUD lock (MOVIERES ... HUDLOCK=1).

	A take at a custom resolution larger than the window would lay the HUD
	out for that size: UT's fonts are picked by the canvas size and the
	crosshair is drawn at its own pixel size, so at 4K both are small, and
	the film shrunk back to the screen turns them to mush. With HUD lock the
	canvas is given the window's height (and the take's shape) once the
	world is drawn, so the HUD is laid out as it is on the screen, and each
	2D draw (tiles, text, lines) is drawn bigger by the same factor straight
	from its texture: no picture is resampled. The weapon is 3D and drawn
	at the take's full size. Only ever scaled up: a take smaller than the
	window keeps its own HUD.

	Each scaled quad's edges are rounded to whole pixels, so neighbouring
	glyphs and a crosshair's arms start on the same pixel grid.

	HUDFILTER: 0 smooth - smoothed textures bilinear; what is drawn sharp
	(NoSmooth, as a crosshair with Smooth crosshair off) and masked text
	crisp: at a scale like 1.5 nearest neighbour makes some texels 1 pixel
	and others 2, and bilinear thins masked strokes below the alpha test.
	1 crisp (sharp bilinear: each texel a flat square with a one-pixel soft
	edge) for everything, 2 nearest neighbour for everything.
-----------------------------------------------------------------------------*/

void MM_DEVICE::MMHudLockFrame()
{
	if ( !GMMHudLock || !GMMResActive || GMMHudScale != 1.f || GMMResSavedY <= 0 || GMMResH <= GMMResSavedY
		|| !Viewport || !Viewport->Canvas || GIsEditor )
		return;
	UCanvas* C = Viewport->Canvas;
	const FLOAT F = (FLOAT)GMMResH / (FLOAT)GMMResSavedY;
	C->X = Max(1, appRound(C->X / F));
	C->Y = Max(1, appRound(C->Y / F));
	C->ClipX /= F;
	C->ClipY /= F;
	C->OrgX /= F;
	C->OrgY /= F;
	C->CurX /= F;
	C->CurY /= F;
	GMMHudScale = F;
}

// Whether a 2D draw at depth Z is the HUD's, to be scaled: after the world,
// at the canvas's depth (a sprite drawn by the canvas in 3D, as part of the
// first-person view, has its own).
UBOOL MM_DEVICE::MMHudScaled(FLOAT Z)
{
	return GMMHudScale > 1.f && GMMWorldDone && Viewport && Viewport->Canvas && Abs(Z - Viewport->Canvas->Z) < 0.001f;
}

// The scaled draw's flags (see the top).
DWORD MM_DEVICE::MMHudFlags(DWORD PolyFlags)
{
	if ( GMMHudFilter == 2 )
		return PolyFlags | PF_NoSmooth;
	if ( GMMHudFilter == 1 || (PolyFlags & (PF_NoSmooth | PF_Masked)) )
		return (PolyFlags & ~PF_NoSmooth) | PF_HudCrisp;
	return PolyFlags;
}

// A scaled text draw's flags (DrawTileList: the canvas's text): in the
// smooth mode, masked and premultiplied text is drawn with smoothed edges
// (TextEdge in the shaders) - masked text blended as premultiplied so its
// anti-aliased edge shows. Everything else as MMHudFlags.
DWORD MM_DEVICE::MMHudTextFlags(DWORD PolyFlags)
{
	if ( GMMHudFilter == 0 && (PolyFlags & (PF_Masked | PF_Highlighted)) && !(PolyFlags & (PF_Translucent | PF_Modulated | PF_AlphaBlend)) )
		return (PolyFlags & ~(PF_Masked | PF_NoSmooth)) | PF_Highlighted | PF_HudText;
	return MMHudFlags(PolyFlags);
}

// A scaled span: its start and end rounded to whole pixels.
void MMHudSpan(FLOAT& A, FLOAT& L)
{
	const FLOAT S = appRound(A * GMMHudScale);
	const FLOAT E = appRound((A + L) * GMMHudScale);
	A = S;
	L = E - S;
}
