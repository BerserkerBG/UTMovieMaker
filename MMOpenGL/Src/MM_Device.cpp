/*=============================================================================
	MM_Device.cpp: MMOpenGL's hooks into the stock render device.

	Each function here is called from one place in OpenGL.cpp, so the stock
	functions only gain a line each. See DEVELOPERS.md for the overall flow.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

#define CPP_PROPERTY_LOCAL(_name) _name, CPP_PROPERTY(_name)

/*-----------------------------------------------------------------------------
	Configuration.
-----------------------------------------------------------------------------*/

// Called from StaticConstructor after GammaCorrectScreenshots, keeping the
// property order of earlier versions.
void UOpenGLRenderDevice::MMStaticConstructor()
{
	SC_AddBoolConfigParam(1,  TEXT("KeepDesktopMode"), CPP_PROPERTY_LOCAL(KeepDesktopMode), 1);
	SC_AddFloatConfigParam(TEXT("GradeExposure"), CPP_PROPERTY_LOCAL(GradeExposure), 0.0f);
	SC_AddBoolConfigParam(1, TEXT("SpriteNoStack"), CPP_PROPERTY_LOCAL(SpriteNoStack), 0);
	SC_AddFloatConfigParam(TEXT("GradeContrast"), CPP_PROPERTY_LOCAL(GradeContrast), 1.0f);
	SC_AddFloatConfigParam(TEXT("GradeSaturation"), CPP_PROPERTY_LOCAL(GradeSaturation), 1.0f);
	SC_AddFloatConfigParam(TEXT("GradeVibrance"), CPP_PROPERTY_LOCAL(GradeVibrance), 0.0f);
	SC_AddFloatConfigParam(TEXT("GradeTemperature"), CPP_PROPERTY_LOCAL(GradeTemperature), 0.0f);
	SC_AddFloatConfigParam(TEXT("GradeTint"), CPP_PROPERTY_LOCAL(GradeTint), 0.0f);
	SC_AddFloatConfigParam(TEXT("GradeFilterR"), CPP_PROPERTY_LOCAL(GradeFilterR), 255.0f);
	SC_AddFloatConfigParam(TEXT("GradeFilterG"), CPP_PROPERTY_LOCAL(GradeFilterG), 255.0f);
	SC_AddFloatConfigParam(TEXT("GradeFilterB"), CPP_PROPERTY_LOCAL(GradeFilterB), 255.0f);
	SC_AddIntConfigParam(TEXT("BloomOn"), CPP_PROPERTY_LOCAL(BloomOn), 0);
	SC_AddIntConfigParam(TEXT("BloomBlend"), CPP_PROPERTY_LOCAL(BloomBlend), 0);
	SC_AddFloatConfigParam(TEXT("BloomIntensity"), CPP_PROPERTY_LOCAL(BloomIntensity), 1.0f);
	SC_AddFloatConfigParam(TEXT("BloomThreshold"), CPP_PROPERTY_LOCAL(BloomThreshold), 0.9f);
	SC_AddFloatConfigParam(TEXT("BloomSoftness"), CPP_PROPERTY_LOCAL(BloomSoftness), 0.20f);
	SC_AddFloatConfigParam(TEXT("BloomRadius"), CPP_PROPERTY_LOCAL(BloomRadius), 0.4f);
	SC_AddFloatConfigParam(TEXT("BloomAnamorphic"), CPP_PROPERTY_LOCAL(BloomAnamorphic), 0.0f);
	SC_AddFloatConfigParam(TEXT("BloomRolloff"), CPP_PROPERTY_LOCAL(BloomRolloff), 0.0f);
	SC_AddFloatConfigParam(TEXT("BloomTintR"), CPP_PROPERTY_LOCAL(BloomTintR), 255.0f);
	SC_AddFloatConfigParam(TEXT("BloomTintG"), CPP_PROPERTY_LOCAL(BloomTintG), 255.0f);
	SC_AddFloatConfigParam(TEXT("BloomTintB"), CPP_PROPERTY_LOCAL(BloomTintB), 255.0f);
	SC_AddIntConfigParam(TEXT("Bloom2Blend"), CPP_PROPERTY_LOCAL(Bloom2Blend), 0);
	SC_AddIntConfigParam(TEXT("Bloom3Blend"), CPP_PROPERTY_LOCAL(Bloom3Blend), 0);
	SC_AddIntConfigParam(TEXT("BloomSource"), CPP_PROPERTY_LOCAL(BloomSource), 0);
	SC_AddIntConfigParam(TEXT("Bloom2Source"), CPP_PROPERTY_LOCAL(Bloom2Source), 2);
	SC_AddIntConfigParam(TEXT("Bloom3Source"), CPP_PROPERTY_LOCAL(Bloom3Source), 3);
	SC_AddIntConfigParam(TEXT("Bloom1On"), CPP_PROPERTY_LOCAL(Bloom1On), 1);
	SC_AddIntConfigParam(TEXT("Bloom2On"), CPP_PROPERTY_LOCAL(Bloom2On), 0);
	SC_AddIntConfigParam(TEXT("TexturesFollowGameSpeed"), CPP_PROPERTY_LOCAL(TexturesFollowGameSpeed), 1);
	SC_AddIntConfigParam(TEXT("Bloom3On"), CPP_PROPERTY_LOCAL(Bloom3On), 0);
	SC_AddFloatConfigParam(TEXT("Bloom2Intensity"), CPP_PROPERTY_LOCAL(Bloom2Intensity), 0.6f);
	SC_AddFloatConfigParam(TEXT("Bloom2Threshold"), CPP_PROPERTY_LOCAL(Bloom2Threshold), 0.85f);
	SC_AddFloatConfigParam(TEXT("Bloom2Softness"), CPP_PROPERTY_LOCAL(Bloom2Softness), 0.15f);
	SC_AddFloatConfigParam(TEXT("Bloom2Radius"), CPP_PROPERTY_LOCAL(Bloom2Radius), 0.4f);
	SC_AddFloatConfigParam(TEXT("Bloom2Anamorphic"), CPP_PROPERTY_LOCAL(Bloom2Anamorphic), 0.0f);
	SC_AddFloatConfigParam(TEXT("Bloom2TintR"), CPP_PROPERTY_LOCAL(Bloom2TintR), 255.0f);
	SC_AddFloatConfigParam(TEXT("Bloom2TintG"), CPP_PROPERTY_LOCAL(Bloom2TintG), 255.0f);
	SC_AddFloatConfigParam(TEXT("Bloom2TintB"), CPP_PROPERTY_LOCAL(Bloom2TintB), 255.0f);
	SC_AddFloatConfigParam(TEXT("Bloom3Intensity"), CPP_PROPERTY_LOCAL(Bloom3Intensity), 0.8f);
	SC_AddFloatConfigParam(TEXT("Bloom3Threshold"), CPP_PROPERTY_LOCAL(Bloom3Threshold), 0.95f);
	SC_AddFloatConfigParam(TEXT("Bloom3Softness"), CPP_PROPERTY_LOCAL(Bloom3Softness), 0.25f);
	SC_AddFloatConfigParam(TEXT("Bloom3Radius"), CPP_PROPERTY_LOCAL(Bloom3Radius), 0.35f);
	SC_AddFloatConfigParam(TEXT("Bloom3Anamorphic"), CPP_PROPERTY_LOCAL(Bloom3Anamorphic), 0.0f);
	SC_AddFloatConfigParam(TEXT("Bloom3TintR"), CPP_PROPERTY_LOCAL(Bloom3TintR), 255.0f);
	SC_AddFloatConfigParam(TEXT("Bloom3TintG"), CPP_PROPERTY_LOCAL(Bloom3TintG), 255.0f);
	SC_AddFloatConfigParam(TEXT("Bloom3TintB"), CPP_PROPERTY_LOCAL(Bloom3TintB), 255.0f);
	// How brightness and gamma are applied:
	//   Competitive  gamma curve only: gamma = brightness * 2 + offsets (as
	//                the Vulkan and D3D11 renderers do)
	//   OpenGL  stock: brightness scales, then gamma 1 / (1 + offsets)
	//   Balanced  half OpenGL's lift, half Competitive's curve
	UEnum* GammaModeEnum = new(GetClass(), TEXT("GammaMode")) UEnum(nullptr);
	new(GammaModeEnum->Names) FName(TEXT("Competitive"));
	new(GammaModeEnum->Names) FName(TEXT("OpenGL"));
	new(GammaModeEnum->Names) FName(TEXT("Balanced"));
	SC_AddByteConfigParam(TEXT("GammaMode"), CPP_PROPERTY_LOCAL(GammaMode), 2, GammaModeEnum);   // Balanced
	// Brighter pawns (MM_ActorHook.cpp).
	SC_AddFloatConfigParam(TEXT("PawnBrightness"), CPP_PROPERTY_LOCAL(PawnBrightness), 1.0f);
	SC_AddIntConfigParam(TEXT("MeshDetail"), CPP_PROPERTY_LOCAL(MeshDetail), 0);
	// The view's flashes and zone colour (EndFlash).
	SC_AddBoolConfigParam(1, TEXT("ScreenFlashes"), CPP_PROPERTY_LOCAL(ScreenFlashes), 0);
	SC_AddBoolConfigParam(1, TEXT("DemoPauseMouse"), CPP_PROPERTY_LOCAL(DemoPauseMouse), 1);
	// Presentation through DXGI (MM_Present.cpp), Windows only; the setting
	// exists on Linux too so UTMovieMaker's settings are the same on both.
	SC_AddBoolConfigParam(1, TEXT("DXGIPresent"), CPP_PROPERTY_LOCAL(DXGIPresent), 1);
	// The notes (MM_Note.cpp): set by UTMovieMaker, not shown in the settings.
	SC_AddBoolConfigParam(1, TEXT("NoteOn"), CPP_PROPERTY_LOCAL(NoteOn), 1);
	SC_AddFloatConfigParam(TEXT("NoteScale"), CPP_PROPERTY_LOCAL(NoteScale), 0.75f);
	SC_AddFloatConfigParam(TEXT("NoteTop"), CPP_PROPERTY_LOCAL(NoteTop), 5.0f);
	// Capture (MM_Capture.cpp).
	CapturePath = TEXT("..\\MovieRecording");
	new(GetClass(), TEXT("CapturePath"), RF_Public)UStrProperty(CPP_PROPERTY(CapturePath), TEXT("Options"), CPF_Config);
	// Live recording (MM_Capture.cpp): set by UTMovieMaker, not shown in the settings.
	new(GetClass(), TEXT("LiveOptions"), RF_Public)UStrProperty(CPP_PROPERTY(LiveOptions), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("DemoRecordCommand"), RF_Public)UStrProperty(CPP_PROPERTY(DemoRecordCommand), TEXT("Options"), CPF_Config);
	UEnum* CaptureFormatEnum = new(GetClass(), TEXT("CaptureFormat")) UEnum(nullptr);
	new(CaptureFormatEnum->Names) FName(TEXT("PNG"));
	new(CaptureFormatEnum->Names) FName(TEXT("QOI"));
	new(CaptureFormatEnum->Names) FName(TEXT("JPG"));
	new(CaptureFormatEnum->Names) FName(TEXT("TGA"));
	new(CaptureFormatEnum->Names) FName(TEXT("BMP"));
	new(CaptureFormatEnum->Names) FName(TEXT("MagicYUV"));
	new(CaptureFormatEnum->Names) FName(TEXT("UTVideo"));
	new(CaptureFormatEnum->Names) FName(TEXT("FFV1"));
	new(CaptureFormatEnum->Names) FName(TEXT("ProRes"));
	new(CaptureFormatEnum->Names) FName(TEXT("DNxHR"));
	new(CaptureFormatEnum->Names) FName(TEXT("H264_NVENC"));
	new(CaptureFormatEnum->Names) FName(TEXT("HEVC_NVENC"));
	new(CaptureFormatEnum->Names) FName(TEXT("AV1_NVENC"));
	new(CaptureFormatEnum->Names) FName(TEXT("MPEG4"));
	new(CaptureFormatEnum->Names) FName(TEXT("H264_MF"));
	new(CaptureFormatEnum->Names) FName(TEXT("HEVC_MF"));
	new(CaptureFormatEnum->Names) FName(TEXT("H264_AMF"));
	new(CaptureFormatEnum->Names) FName(TEXT("HEVC_AMF"));
	new(CaptureFormatEnum->Names) FName(TEXT("AV1_AMF"));
	SC_AddByteConfigParam(TEXT("CaptureFormat"), CPP_PROPERTY_LOCAL(CaptureFormat), 0, CaptureFormatEnum);
	SC_AddIntConfigParam(TEXT("CaptureQuality"), CPP_PROPERTY_LOCAL(CaptureQuality), 92);
	SC_AddIntConfigParam(TEXT("CaptureThreads"), CPP_PROPERTY_LOCAL(CaptureThreads), 0);
	SC_AddIntConfigParam(TEXT("CaptureQueue"), CPP_PROPERTY_LOCAL(CaptureQueue), 24);
	SC_AddIntConfigParam(TEXT("CaptureMinFreeMB"), CPP_PROPERTY_LOCAL(CaptureMinFreeMB), 1024);
	SC_AddFloatConfigParam(TEXT("CaptureDepthRange"), CPP_PROPERTY_LOCAL(CaptureDepthRange), 4096.0f);
	// The sky replaced (MM_Sky.cpp).
	SC_AddIntConfigParam(TEXT("SkyOn"), CPP_PROPERTY_LOCAL(SkyOn), 0);
	SkyImage = TEXT("");
	new(GetClass(), TEXT("SkyImage"), RF_Public)UStrProperty(CPP_PROPERTY(SkyImage), TEXT("Options"), CPF_Config);
	SC_AddFloatConfigParam(TEXT("SkyExposure"), CPP_PROPERTY_LOCAL(SkyExposure), 0.0f);
	SC_AddFloatConfigParam(TEXT("SkyContrast"), CPP_PROPERTY_LOCAL(SkyContrast), 1.0f);
	SC_AddFloatConfigParam(TEXT("SkySaturation"), CPP_PROPERTY_LOCAL(SkySaturation), 1.0f);
	SC_AddFloatConfigParam(TEXT("SkyRotation"), CPP_PROPERTY_LOCAL(SkyRotation), 0.0f);
	SC_AddFloatConfigParam(TEXT("SkyRolloff"), CPP_PROPERTY_LOCAL(SkyRolloff), 0.5f);
	SC_AddFloatConfigParam(TEXT("SkyTintR"), CPP_PROPERTY_LOCAL(SkyTintR), 255.0f);
	SC_AddFloatConfigParam(TEXT("SkyTintG"), CPP_PROPERTY_LOCAL(SkyTintG), 255.0f);
	SC_AddFloatConfigParam(TEXT("SkyTintB"), CPP_PROPERTY_LOCAL(SkyTintB), 255.0f);
}

// Called from Init after the stock section cleanup.
void UOpenGLRenderDevice::MMConfigUpgrade(TMultiMap<FString,FString>* Section)
{
	// Sections from before GammaMode were tuned for the OpenGL curve.
	if ( Section && !Section->Find(TEXT("GammaMode")) )
		GammaMode = 1;
	// Before BloomOn, BloomIntensity 0 meant off.
	if ( Section && !Section->Find(TEXT("BloomOn")) )
	{
		BloomOn = BloomIntensity > 0.f;
		if ( BloomIntensity <= 0.f )
			BloomIntensity = 1.f;
	}
	// UseLightmapAtlas is the base class's, and its constructor clears it in
	// every device made: without this the setting was never read. (Bleeding
	// between atlased lightmaps: see FMMAtlasClamp.)
	UseLightmapAtlas = GetDefault<UOpenGLRenderDevice>()->UseLightmapAtlas;
	// No default ini ships this section: write it out whole when it is missing
	// or lacks a setting, so every option shows up in the ini.
	if ( !Section || !Section->Find(TEXT("GammaMode")) || !Section->Find(TEXT("FrameLimit")) || !Section->Find(TEXT("KeepDesktopMode")) || !Section->Find(TEXT("CaptureFormat")) || !Section->Find(TEXT("CaptureMinFreeMB")) || !Section->Find(TEXT("CaptureDepthRange")) || !Section->Find(TEXT("GradeExposure")) || !Section->Find(TEXT("BloomIntensity")) || !Section->Find(TEXT("BloomOn")) || !Section->Find(TEXT("SSAAFactor")) || !Section->Find(TEXT("PawnBrightness")) || !Section->Find(TEXT("ScreenFlashes")) || !Section->Find(TEXT("Bloom3Source")) || !Section->Find(TEXT("Bloom1On")) || !Section->Find(TEXT("MeshDetail")) || !Section->Find(TEXT("DemoPauseMouse")) )
	{
		debugf(NAME_Init, TEXT("MMOpenGL: writing its settings to [%ls]"), g_pSection);
		SaveConfig();
	}
}

// With KeepDesktopMode, whether the desktop already has the requested mode,
// so SetRes can skip the mode switch (it blanks G-Sync/DSC monitors for
// seconds on every alt-tab).
#if __WIN32__
bool UOpenGLRenderDevice::MMDesktopModeMatches(INT NewX, INT NewY)
{
	if ( !KeepDesktopMode )
		return false;
	MONITORINFOEXW mi;
	ZeroMemory(&mi, sizeof(mi));
	mi.cbSize = sizeof(mi);
	DEVMODEW cur;
	ZeroMemory(&cur, sizeof(cur));
	cur.dmSize = sizeof(cur);
	bool alreadyThere = false;
	HMONITOR mon = MonitorFromWindow((HWND)Viewport->GetWindow(), MONITOR_DEFAULTTOPRIMARY);
	if (GetMonitorInfoW(mon, &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &cur))
		alreadyThere = ((INT)cur.dmPelsWidth == NewX && (INT)cur.dmPelsHeight == NewY
			&& (RefreshRate == 0 || (INT)cur.dmDisplayFrequency == RefreshRate));
	debugf(NAME_Init, TEXT("MMOpenGL: fullscreen %ix%i, desktop %ix%i %i Hz: %s"), NewX, NewY,
		(INT)cur.dmPelsWidth, (INT)cur.dmPelsHeight, (INT)cur.dmDisplayFrequency,
		alreadyThere ? TEXT("display mode left as it is") : TEXT("changing the display mode"));
	return alreadyThere;
}
#endif

/*-----------------------------------------------------------------------------
	Console commands.
-----------------------------------------------------------------------------*/

UBOOL UOpenGLRenderDevice::MMExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if ( MMTimeExec(Cmd, Ar) )
		return 1;
	// the film commands: only while a demo plays (MMFilmCommand)
	if ( MMFilmCommand(Cmd) && !MMDemoPlaying(Viewport) )
	{
		Ar.Log(TEXT("MMOpenGL: only while a demo plays"));
		return 1;
	}
	// MOVIEDETAIL (MM_ActorHook.cpp)
	if ( MMDetailExec(Cmd, Ar, MeshDetail) )
		return 1;
	if ( MMCaptureExec(Cmd, Ar) )
		return 1;
	if ( MMNoteExec(Cmd, Ar) )
		return 1;
	if ( MMSkyExec(Cmd, Ar) )
		return 1;
	// MOVIEFLUSH: drop the cached textures and palettes so they are rebuilt
	// on next use (the matte swaps textures). FLUSH would also reload every
	// texture of the level, which made takes with passes several times slower.
	if ( ParseCommand(&Cmd, TEXT("MOVIEFLUSH")) )
	{
		if ( GL && GL->Context == FOpenGLBase::CurrentContext )
		{
			TexturePool.Flush();
			PalettePool.Flush();
			Ar.Log(TEXT("MMOpenGL: textures flushed"));
		}
		else
			Ar.Log(TEXT("MMOpenGL: no context to flush"));
		return 1;
	}
	return 0;
}

/*-----------------------------------------------------------------------------
	Per frame.
-----------------------------------------------------------------------------*/

// (MOVIERES: MMLockResolution, MM_Frame.cpp)

// After the world: a mesh was drawn (the gun in first person) and no tile
// since. The gun is drawn with a depth of its own (ClearZ), and the HUD's
// tiles are depth-tested: where a gun pokes through the near plane - close
// to the camera, as some animations bring it - its depth beats the tiles
// and it is drawn over the HUD, in every renderer. So the first tile after
// such a mesh clears the depth: the HUD goes on top, in the order it is drawn.
static UBOOL GMMHudMesh = 0;

void UOpenGLRenderDevice::MMHudOnTop(INT Kind)
{
	if ( !GMMWorldDone )
		return;
	if ( Kind == 1 || Kind == 3 || Kind == 4 )
		GMMHudMesh = 1;
	else if ( Kind == 2 && GMMHudMesh )
	{
		FlushDrawBuffers();
		SetBlend(PF_Occlude);
		FOpenGLBase::glClear(GL_DEPTH_BUFFER_BIT);
		GMMHudMesh = 0;
	}
}

/*-----------------------------------------------------------------------------
	The demo lock.

	What changes what is seen of the players or the level - wireframe, the
	mattes, the fill, the depth view and depth maps, the X-ray depth, motion
	blur's many pictures, a recording resolution of its own - are for films
	of demos. Outside a demo's playback, in a game online or off, their
	commands are refused here, in the renderer, whoever sends them; what a
	demo left switched on is switched off before the next frame is drawn.
	The one exception is a live recording's own resolution (MOVIELIVE ...
	RES=, MM_Capture.cpp): it only changes the size the frame is drawn at,
	and it lasts as long as the recording.
	The actor hook (MM_ActorHook.cpp) is put in wherever the game runs
	(demos, offline, online), for Brighter Pawns and bloom's sources.
-----------------------------------------------------------------------------*/

// (GMMInDemo, GMMOnline, MMWhere and MMFilmCommand: MM_Time.cpp)

// (The mouse through a pause, MMPauseMouseFrame: MM_Time.cpp)

// End of Lock: decide what this frame draws.
void UOpenGLRenderDevice::MMLockFrame(BYTE* InHitData)
{
	// the demo lock: outside a demo nothing of the films' is on
	MMWhere(Viewport);
	MMPresentFrame();   // the present test, and which way frames reach the screen (MM_Time.cpp)
	if ( !GMMInDemo )
	{
		GMMWire = 0;
		GMMMatte = 0;
		GMMClean = 0;
		GMMDepthView = 0;
		for ( INT L = 0; L < MM_BG_LAYERS; L++ )
			GMMBg[L].On = 0;
		if ( !GMMLiveRes )
			GMMResW = GMMResH = 0;
		GMMXRayFrames = 0;
		GMMDetailForce = 0;
	}
	// high mesh detail (MM_ActorHook.cpp): the setting, or what MOVIEDETAIL asks for
	{
		const INT Want = Max(Clamp(MeshDetail, 0, 2), GMMInDemo ? GMMDetailForce : 0);
		UEngine* Engine = Viewport && Viewport->GetOuterUClient() ? Viewport->GetOuterUClient()->Engine : nullptr;
		MMMeshDetailFrame(Engine ? Engine->Render : nullptr, GIsEditor ? 0 : Want, Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr);
	}
	GMMMeshTrisLast = GMMMeshTris;
	GMMMeshTris = 0;
	MMPauseMouseFrame();
	// A wireframe frame starts at the first scene node, once its target is bound.
	GMMWireNow = 0;
	GMMWirePending = GMMWire && FOpenGLBase::glPolygonMode && m_pFillScreen && !GIsEditor && !InHitData;
	GMMDepthViewNow = GMMDepthView && GetContextType() == CONTEXTTYPE_GL3 && m_pFillScreen && !GIsEditor && !InHitData;
	GMMDepthGot = 0;
	GMMDepthViewShown = 0;
	GMMWorldDone = 0;
	GMMWireChild = 0;
	GMMHudMesh = 0;
	MMBloomFrame();
	MMBgFrame();
	MMSkyFrame();
	MMMatteFrame(Viewport);
	MMSpriteBegin();
	GMMFrameTagDraw = MMDevFrameTag(GMMFrameTag);
}

// Start of SetSceneNode: lines collected for the previous scene node (a sky
// or mirror) are drawn while its projection is still set.
void UOpenGLRenderDevice::MMSceneNodeBegin(FSceneNode* Frame)
{
	MMBgFlushBatches();   // the layers' batches were made with the previous projection (and go before the wire lines)
	if ( GMMWireNow )
		MMWireFlush();
	else if ( GMMBg[MM_BG_WIRE].Now && MMWireHasEdges() && !GMMWorldDone && MMWireBgBegin() )
	{
		MMWireFlush();
		MMWireBgEnd();
	}
	GMMWireChild = Frame && Frame->Parent != nullptr;
}

// End of SetSceneNode.
void UOpenGLRenderDevice::MMSceneNodeEnd(FSceneNode* Frame)
{
	// The camera of the main view, for the fill layer's motion vectors.
	if ( GMMBg[MM_BG_FILL].Now && !Frame->Parent && !Frame->Viewport->IsOrtho() )
	{
		const FLOAT S = (FLOAT)Max<INT>((INT)Offscreen.RenderTargetScale, 1);
		MMFillCamera(Frame->Coords, m_RProjZ, m_Aspect, Frame->XB * S, (Viewport->SizeY - Frame->Y - Frame->YB) * S, Frame->X * S, Frame->Y * S);
	}
	if ( GMMWirePending && m_pSetSceneNode )
		MMWireFrameBegin(Frame);
}

// Unlock, after the frame is finished and before the swap.
void UOpenGLRenderDevice::MMUnlockFrame()
{
	MMCaptureFrame();   // copy the frame for MOVIESHOT while a take runs
	MMProfMark(MMPROF_CAPTURED);
	MMNoteDraw();       // the notes on the window, never in a take (MM_Note.cpp)
	MMDevFrameLight(Viewport);
	MMTimePace();       // frame limiter
}

// EndFlash: the world is done; the weapon and HUD follow.
void UOpenGLRenderDevice::MMEndFlash()
{
	MMBgFlushBatches();   // the layers' world complete before the wire lines, the weapon and HUD
	MMSpriteEnd();        // the weapon and HUD blend as the game's
	if ( GMMWireNow )
		MMWireEnd();
	else if ( GMMBg[MM_BG_WIRE].Now && MMWireHasEdges() && !GMMWorldDone && MMWireBgBegin() )
	{
		MMWireFlush();
		MMWireBgEnd();
	}
	MMDevLogDraws(TEXT("EndFlash"), 1);
	MMBloomTagEnd();

	// Depth for a depth map: the world only, before the weapon (drawn after
	// ClearZ) and the HUD.
	MMDepthPoint();
	if ( GMMMatte )
		MMWireSet(0, 0, 0);   // what follows the world draws normally
	if ( GetContextType() == CONTEXTTYPE_GL3 && !GIsEditor )
		MMBloomScene();
	GMMWorldDone = 1;
	MMHudLockFrame();
}

// (HUD lock: MM_Frame.cpp)
