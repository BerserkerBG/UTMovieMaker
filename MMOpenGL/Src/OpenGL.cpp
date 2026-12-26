/*=============================================================================
	OpenGL.cpp: Unreal OpenGL support implementation for Windows and Linux.
	Copyright 1999 Epic Games, Inc. All Rights Reserved.

	OpenGL renderer by Daniel Vogel <vogel@lokigames.com>
	Loki Software, Inc.

	Other URenderDevice subclasses include:
	* USoftwareRenderDevice: Software renderer.
	* UGlideRenderDevice: 3dfx Glide renderer.
	* UDirect3DRenderDevice: Direct3D renderer.
	* UOpenGLRenderDevice: OpenGL renderer.

	Revision history:
	* Created by Daniel Vogel based on XMesaGLDrv
	* Changes (John Fulmer, Jeroen Janssen)
	* Major changes (Daniel Vogel)
	* Ported back to Win32 (Fredrik Gustafsson)
	* Unification and addition of vertex arrays (Daniel Vogel)
	* Actor triangle caching (Steve Sinclair)
	* One pass fogging (Daniel Vogel)
	* Windows gamma support (Daniel Vogel)
	* 2X blending support (Daniel Vogel)
	* Better detail texture handling (Daniel Vogel)
	* Scaleability (Daniel Vogel)
	* Texture LOD bias (Daniel Vogel)
	* RefreshRate support on Windows (Jason Dick)
	* Finer control over gamma (Daniel Vogel)
	* (NOT ALWAYS) Fixed Windows bitdepth switching (Daniel Vogel)

	* Various modifications and additions by Chris Dohnal
	* Initial TruForm based on TruForm renderer modifications by NitroGL
	* Additional TruForm and Deus Ex updates by Leonhard Gruenschloss
	* Various modifications and additions by Smirftsch / Oldunreal

	* Unreal Tournament Version 469 port (*!!)
	* Font rendering fixes by Fernando Velazquez
	* New texture upload system (+ BPTC support) by Fernando Velazquez
	* ARB shader writer by Fernando Velazquez
	* Separated into render paths by Fernando Velazquez
	** See: OpenGL_GLSL3Rendering.cpp, OpenGL_HitTesting.cpp (MMOpenGL keeps
	   the GLSL3 path only; the ARB and legacy paths were removed).
	* Framebuffer usage by Fernando Velazquez


	UseHDTextures	whether to use compressed textures
	MaxAnisotropy	maximum level of anisotropy used
	LODBias			texture lod bias
	GammaOffset		offset for the gamma correction
	GenerateMipmaps	generate mipmaps for textures without mips


TODO:
	- DOCUMENTATION!!! (especially all subtle assumptions)

=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Draw.h"

#if __UNIX__
	#include <dlfcn.h>
#endif

/*-----------------------------------------------------------------------------
	Globals.
-----------------------------------------------------------------------------*/

const TCHAR *UOpenGLRenderDevice::g_pSection = TEXT("MMOpenGL.MMOpenGLRenderDevice");

static BYTE InternalContextType = CONTEXTTYPE_DETECT;
static const TCHAR* RenderPathName = TEXT("");
static bool InvalidateMainDepthBuffer = true;

UOpenGLRenderDevice::SetGLProc UOpenGLRenderDevice::SetGL[CONTEXTTYPE_MAX] = 
{
	&UOpenGLRenderDevice::SetGLError,
	&UOpenGLRenderDevice::SetGLError,
	&UOpenGLRenderDevice::SetGL3,
	&UOpenGLRenderDevice::SetGLError,
	&UOpenGLRenderDevice::SetGLError
};

#ifdef __UNIX__
static SDL_GLContext Context = nullptr;

static void CheckContext( SDL_Window* Window=nullptr)
{
	guard(CheckContext);
	
	return; //For now

	if ( !Context )
	{
		Context = SDL_GL_GetCurrentContext();
		debugf( NAME_Init, TEXT("SDL2 OpenGL context query %s"), Context ? TEXT("success") : TEXT("failed") );
	}
	else
	{
		SDL_GLContext Current = SDL_GL_GetCurrentContext();
		if ( Current != Context )
		{
			if ( Current )
			{	
				debugf( NAME_Init, TEXT("SDL2 OpenGL context replaced") );
				FOpenGLBase::InitProcs(true);
				FOpenGLBase::InitCapabilities(true);
				Context = Current;
			}
			else if ( Window )
			{
				debugf( NAME_Init, TEXT("SDL2 OpenGL context lost") );
				SDL_GL_MakeCurrent(Window,Context);
			}
		}
	}
	
	if ( Context && Window && (Window != SDL_GL_GetCurrentWindow()) )
		SDL_GL_MakeCurrent(Window,Context);

	unguard;
}

#endif

static UEnum* ContextEnum = nullptr;

static void SetPreferredGPU( UBOOL Preferred)
{
	void* Module = nullptr;
#if __WIN32__
	Module = (void*)GetModuleHandleA(nullptr);
#elif __UNIX__
	Module = dlopen(nullptr, RTLD_LOCAL|RTLD_NOW);
#endif

	if ( Module )
	{
		INT* NV = (INT*)appGetDllExport(Module, TEXT("NvOptimusEnablement"));
		if ( NV )
			*NV = !!Preferred;

		INT* AMD = (INT*)appGetDllExport(Module, TEXT("AmdPowerXpressRequestHighPerformance"));
		if ( AMD )
			*AMD = !!Preferred;

		debugfSlow(NAME_Init, TEXT("NV=%d, AMD=%d"), NV, AMD);
	}
}

/*-----------------------------------------------------------------------------
	OpenGLDrv.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UMMOpenGLRenderDevice);


int UOpenGLRenderDevice::dbgPrintf(const char *format, ...) {
	const unsigned int DBG_PRINT_BUF_SIZE = 1024;
	char dbgPrintBuf[DBG_PRINT_BUF_SIZE];
	va_list vaArgs;
	int iRet = 0;

	va_start(vaArgs, format);

#if __WIN32__
#pragma warning(push)
#pragma warning(disable : 4996)
	iRet = vsnprintf(dbgPrintBuf, DBG_PRINT_BUF_SIZE, format, vaArgs);
	dbgPrintBuf[DBG_PRINT_BUF_SIZE - 1] = '\0';
#pragma warning(pop)

	OutputDebugStringW(appFromAnsi(dbgPrintBuf));
#endif

	va_end(vaArgs);

	return iRet;
}


void UOpenGLRenderDevice::StaticConstructor() {
	guard(UOpenGLRenderDevice::StaticConstructor);

#ifdef UTGLR_DX_BUILD
	const UBOOL UTGLR_DEFAULT_OneXBlending = 1;
#else
	const UBOOL UTGLR_DEFAULT_OneXBlending = 0;
#endif

#if defined UTGLR_DX_BUILD
	const UBOOL UTGLR_DEFAULT_UseHDTextures = 0;
#else
	const UBOOL UTGLR_DEFAULT_UseHDTextures = 1;
#endif

#define CPP_PROPERTY_LOCAL(_name) _name, CPP_PROPERTY(_name)

	//Set parameter defaults and add parameters
	SC_AddFloatConfigParam(TEXT("LODBias"), CPP_PROPERTY_LOCAL(LODBias), 0.0f);
	SC_AddFloatConfigParam(TEXT("GammaOffset"), CPP_PROPERTY_LOCAL(GammaOffset), 0.25f);
	SC_AddFloatConfigParam(TEXT("GammaOffsetRed"), CPP_PROPERTY_LOCAL(GammaOffsetRed), 0.0f);
	SC_AddFloatConfigParam(TEXT("GammaOffsetGreen"), CPP_PROPERTY_LOCAL(GammaOffsetGreen), 0.0f);
	SC_AddFloatConfigParam(TEXT("GammaOffsetBlue"), CPP_PROPERTY_LOCAL(GammaOffsetBlue), 0.0f);
	SC_AddBoolConfigParam(1,  TEXT("GammaCorrectScreenshots"), CPP_PROPERTY_LOCAL(GammaCorrectScreenshots), 1);  // MMOpenGL: default 1
	MMStaticConstructor();
	SC_AddBoolConfigParam(0,  TEXT("OneXBlending"), CPP_PROPERTY_LOCAL(OneXBlending), UTGLR_DEFAULT_OneXBlending);
	SC_AddBoolConfigParam(0,  TEXT("GenerateMipmaps"), CPP_PROPERTY_LOCAL(GenerateMipmaps), 0);   // MMOpenGL: MM_Mips.cpp
	SC_AddBoolConfigParam(0,  TEXT("UsePrecache"), CPP_PROPERTY_LOCAL(UsePrecache), 1);
	SC_AddBoolConfigParam(0,  TEXT("UseHDTextures"), CPP_PROPERTY_LOCAL(UseHDTextures), UTGLR_DEFAULT_UseHDTextures);
	SC_AddIntConfigParam(TEXT("MaxAnisotropy"), CPP_PROPERTY_LOCAL(MaxAnisotropy), 16);
	SC_AddBoolConfigParam(0,  TEXT("ForceNoSmooth"), CPP_PROPERTY_LOCAL(ForceNoSmooth), 0);
	SC_AddIntConfigParam(TEXT("RefreshRate"), CPP_PROPERTY_LOCAL(RefreshRate), 0);
	SC_AddIntConfigParam(TEXT("DetailMax"), CPP_PROPERTY_LOCAL(DetailMax), 1);
#if UNREAL_OLDUNREAL
	SC_AddBoolConfigParam(3, TEXT("UseVSync"), CPP_PROPERTY_LOCAL(UseVSync), 0);
#else
	SC_AddIntConfigParam(TEXT("SwapInterval"), CPP_PROPERTY_LOCAL(SwapInterval), 0);
	// MMOpenGL: paced limiter, fps (0 off); replaces the game's FrameRateLimit while on.
	SC_AddFloatConfigParam(TEXT("FrameLimit"), CPP_PROPERTY_LOCAL(FrameLimit), 0.0f);
	SC_AddIntConfigParam(TEXT("MaxFramesQueued"), CPP_PROPERTY_LOCAL(MaxFramesQueued), 1);
#endif
	SC_AddBoolConfigParam(2,  TEXT("ShaderAlphaHUD"), CPP_PROPERTY_LOCAL(ShaderAlphaHUD), 0);   // MMOpenGL: off by default
	SC_AddBoolConfigParam(1,  TEXT("UseDrawGouraud469"), CPP_PROPERTY_LOCAL(UseDrawGouraud469), 1);
	SC_AddBoolConfigParam(0,  TEXT("UseStaticGeometry"), CPP_PROPERTY_LOCAL(UseStaticGeometry), 0);
#if UTGLR_USES_SCENENODE_HACK
	SC_AddBoolConfigParam(1,  TEXT("SceneNodeHack"), CPP_PROPERTY_LOCAL(SceneNodeHack), 1);
#endif
	SC_AddIntConfigParam(TEXT("NumAASamples"), CPP_PROPERTY_LOCAL(NumAASamples), 8);
	SC_AddIntConfigParam(TEXT("SSAAFactor"), CPP_PROPERTY_LOCAL(SSAAFactor), 1);   // MMOpenGL: supersampling, 1 off
	SC_AddBoolConfigParam(0,  TEXT("NoAATiles"), CPP_PROPERTY_LOCAL(NoAATiles), 1);
#if UTGLR_SUPPORT_DXGI_INTEROP
	SC_AddBoolConfigParam(1, TEXT("UseLowLatencySwapchain"), CPP_PROPERTY_LOCAL(UseLowLatencySwapchain), 1);
#endif

#if defined RENDER_DEVICE_OLDUNREAL
	SC_AddBoolConfigParam(0,  TEXT("UseLightmapAtlas"), CPP_PROPERTY_LOCAL(UseLightmapAtlas), 1);
#endif

	SurfaceSelectionColor = FColor(0, 0, 31, 31);
	UStruct* ColorStruct = FindObject<UStruct>(UObject::StaticClass(), TEXT("Color"));
	if (!ColorStruct)
		ColorStruct = new(UObject::StaticClass(), TEXT("Color")) UStruct(NULL);
	ColorStruct->PropertiesSize = sizeof(FColor); 
	new(GetClass(), TEXT("SurfaceSelectionColor"), RF_Public)UStructProperty(CPP_PROPERTY(SurfaceSelectionColor), TEXT("Options"), CPF_Config, ColorStruct);

	/*UEnum* */ContextEnum = new(GetClass(),TEXT("ContextType")) UEnum(nullptr);
	new(ContextEnum->Names) FName( TEXT("AutoDetect") );
	new(ContextEnum->Names) FName( TEXT("Compatibility") );
	new(ContextEnum->Names) FName( TEXT("Core_3_3")  );
	new(ContextEnum->Names) FName( TEXT("Core_4_5")  );
	new(ContextEnum->Names) FName( TEXT("ES_3_1")  );
	// MMOpenGL: OpenGL 3.3 Core only (see DetectContextType): the mode is not a setting.

#if __APPLE__
	UEnum* ColorCorrectionModeEnum = new(GetClass(), TEXT("ColorCorrectionMode")) UEnum(nullptr);
	new(ColorCorrectionModeEnum->Names) FName(TEXT("InShader"));
	SC_AddByteConfigParam(TEXT("ColorCorrectionMode"), CPP_PROPERTY_LOCAL(ColorCorrectionMode), CC_InShader, ColorCorrectionModeEnum);
#else
	UEnum* ColorCorrectionModeEnum = new(GetClass(), TEXT("ColorCorrectionMode")) UEnum(nullptr);
	new(ColorCorrectionModeEnum->Names) FName(TEXT("InShader"));
	new(ColorCorrectionModeEnum->Names) FName(TEXT("UseFramebuffer"));
	SC_AddByteConfigParam(TEXT("ColorCorrectionMode"), CPP_PROPERTY_LOCAL(ColorCorrectionMode), CC_UseFramebuffer, ColorCorrectionModeEnum);
#endif

	UEnum* FramebufferBpcEnum = new(GetClass(), TEXT("FramebufferBpc")) UEnum(nullptr);
	new(FramebufferBpcEnum->Names) FName(TEXT("8bpc"));
	new(FramebufferBpcEnum->Names) FName(TEXT("10bpc"));
	new(FramebufferBpcEnum->Names) FName(TEXT("16bpc"));
	SC_AddByteConfigParam(TEXT("FramebufferBpc"), CPP_PROPERTY_LOCAL(FramebufferBpc), FB_BPC_10bit, FramebufferBpcEnum);

	UEnum* AntiAliasingModeEnum = new(GetClass(), TEXT("AntiAliasingMode")) UEnum(nullptr);
	new(AntiAliasingModeEnum->Names) FName(TEXT("Disabled"));
	new(AntiAliasingModeEnum->Names) FName(TEXT("MSAA"));
	new(AntiAliasingModeEnum->Names) FName(TEXT("CMAA_Intel"));
	new(AntiAliasingModeEnum->Names) FName(TEXT("CMAA2"));
	new(GetClass(), TEXT("AntiAliasingMode"), RF_Public) UByteProperty(CPP_PROPERTY(AntiAliasingMode), TEXT("Options"), CPF_Config, AntiAliasingModeEnum);

	// MMOpenGL: defaults (full detail, coronas on;
	// supersampling off - the Movie Maker tab turns it on). An existing ini
	// section keeps its own values.
	AntiAliasingMode = AA_None;
	ContextType = CONTEXTTYPE_GL3;
	DetailTextures = 1;
	ShinySurfaces = 1;
	HighDetailActors = 1;
	Coronas = 1;           // MMOpenGL: on, as the game was made
	VolumetricLighting = 1;    // MMOpenGL: on

	new(GetClass(), TEXT("SmoothMasking"), RF_Public) UBoolProperty(CPP_PROPERTY(SmoothMasking), TEXT("ShaderOptions"), CPF_Config);
	SmoothMasking = 1;

	new(GetClass(), TEXT("PreferDedicatedGPU"), RF_Public) UBoolProperty(CPP_PROPERTY(PreferDedicatedGPU), TEXT("Options"), CPF_Config);
	PreferDedicatedGPU = 0;

#undef CPP_PROPERTY_LOCAL
#undef CPP_PROPERTY_LOCAL_DCV

	//Driver flags
	SpanBased				= 0;
	SupportsFogMaps			= 1;
	SupportsDistanceFog		= USES_DISTANCE_FOG;
	FullscreenOnly			= 0;
#if UNREAL_OLDUNREAL
	SupportsNewBTC			= TRUE;
	DecompFormat			= TEXF_RGBA8_;
#endif

	SupportsLazyTextures	= 0;
	PrefersDeferredLoad		= 0;

#if RENDER_DEVICE_OLDUNREAL == 469 && !__LINUX_ARM__
	// Mid-frame partial lightmap atlas updates (glTexSubImage) crash and stall on
	// Mesa AMD drivers, so we leave them off on Linux. XOpenGL does the same.
#if !__UNIX__ || MACOSX
	SupportsUpdateTextureRect = 1;
#endif
	SupportsDrawTileList      = 1;
#endif

	DescFlags |= RDDESCF_Certified;

	unguard;
}


void UOpenGLRenderDevice::SC_AddBoolConfigParam(DWORD BitMaskOffset, const TCHAR *pName, UBOOL &param, ECppProperty EC_CppProperty, INT InOffset, UBOOL defaultValue) {
	//param = (((defaultValue) != 0) ? 1 : 0) << BitMaskOffset; //Doesn't exactly work like a UBOOL "// Boolean 0 (false) or 1 (true)."
	// stijn: we no longer need the manual bitmask shifting in patch 469
	param = defaultValue;
	new(GetClass(), pName, RF_Public)UBoolProperty(EC_CppProperty, InOffset, TEXT("Options"), CPF_Config);
}

void UOpenGLRenderDevice::SC_AddIntConfigParam(const TCHAR *pName, INT &param, ECppProperty EC_CppProperty, INT InOffset, INT defaultValue) {
	param = defaultValue;
	new(GetClass(), pName, RF_Public)UIntProperty(EC_CppProperty, InOffset, TEXT("Options"), CPF_Config);
}

void UOpenGLRenderDevice::SC_AddFloatConfigParam(const TCHAR *pName, FLOAT &param, ECppProperty EC_CppProperty, INT InOffset, FLOAT defaultValue) {
	param = defaultValue;
	new(GetClass(), pName, RF_Public)UFloatProperty(EC_CppProperty, InOffset, TEXT("Options"), CPF_Config);
}

void UOpenGLRenderDevice::SC_AddByteConfigParam(const TCHAR* pName, BYTE& param, ECppProperty EC_CppProperty, INT InOffset, BYTE defaultValue, UEnum* Enum) {
	param = defaultValue;
	new(GetClass(), pName, RF_Public)UByteProperty(EC_CppProperty, InOffset, TEXT("Options"), CPF_Config, Enum);
}


void UOpenGLRenderDevice::DbgPrintInitParam(const char *pName, INT value) {
	dbgPrintf("utglr: %s = %d\n", pName, value);
	return;
}

void UOpenGLRenderDevice::DbgPrintInitParam(const char *pName, FLOAT value) {
	dbgPrintf("utglr: %s = %f\n", pName, value);
	return;
}

DWORD UOpenGLRenderDevice::GetContextType()
{
	GetDefault<UOpenGLRenderDevice>()->SelectedContextType = InternalContextType;
	return InternalContextType;
}

bool UOpenGLRenderDevice::DetectContextType( DWORD PreferredContextType )
{
	guard(UOpenGLRenderDevice::DetectContextType);
	check(Viewport->GetWindow());

	DWORD NewContextType = CONTEXTTYPE_DETECT;

	// Create default Context
	FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::PROFILE, FGL::PROFILE_UNDEFINED);
	FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::MAJOR_VERSION, 0);
	FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::MINOR_VERSION, 0);
	void* Window  = Viewport->GetWindow();
	void* Context = FOpenGLBase::CreateContext(Window);

#if __WIN32__
	// Without OpenGL 3.0 there is no 3.3 Core context to ask for.
	if ( !FOpenGLBase::wglCreateContextAttribsARB )
	{
		FOpenGLBase::DeleteContext(Context);
		return false;
	}
#endif

	FOpenGLBase::DeleteContext(Context);
	Context = nullptr;

	// MMOpenGL: OpenGL 3.3 Core is the one mode. Bloom, the grade, the sky,
	// depth maps, mattes and takes at their own resolution are written for
	// it alone; the 2.1 and ES 3.1 modes drew the game without them, and 4.5
	// was never implemented.
	TArray<DWORD> TryContext;
	TryContext.AddUniqueItem(CONTEXTTYPE_GL3);

	DWORD ContextFlags = 0;
	if ( GL_DEV )
		ContextFlags |= FGL::EContextFlags::FLAGS_DEBUG;
	FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::FLAGS, ContextFlags);

	for ( INT i=0; i<TryContext.Num(); i++)
	{
		debugf( NAME_Init, TEXT("Evaluating context type %s..."), *ContextEnum->Names(TryContext(i)) );

		bool (*InitGL)() = nullptr;

		if ( TryContext(i) == CONTEXTTYPE_GL3 )
		{
			InitGL = &InitGL3;
			FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::PROFILE, FGL::PROFILE_CORE);
			FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::MAJOR_VERSION, 3);
			FOpenGLBase::SetContextAttribute( FGL::EContextAttribute::MINOR_VERSION, 3);
		}
		else
			continue; //?

		// Is this GL interface implemented?
		if ( !InitGL )
			continue;

		// Attempt to create context with desired flags (if implemented)
		Context = FOpenGLBase::CreateContext(Window);
		if ( !Context )
			continue;

		// Reacquire all procs using this context and test capabilities
		bool Success = false;
		if ( FOpenGLBase::InitProcs(true) )
		{
			FOpenGLBase::InitCapabilities(true);
			FOpenGLBase::InitInterfaces();
			Success = InitGL();
		}

		// Destroy temporary context.
		FOpenGLBase::DeleteContext(Context);
		Context = nullptr;

		if ( Success )
		{
			NewContextType = TryContext(i);
			break;
		}
	}

	InternalContextType = NewContextType;
	return NewContextType != CONTEXTTYPE_DETECT;

	unguard;
}

bool UOpenGLRenderDevice::IsGLExtensionSupported(const char *pExtensionsString, const char *pExtensionName) {
	const char *pStart;
	const char *pWhere, *pTerminator;

	pStart = pExtensionsString;
	while (1) {
		pWhere = strstr(pStart, pExtensionName);
		if (pWhere == NULL) {
			break;
		}
		pTerminator = pWhere + strlen(pExtensionName);
		if ((pWhere == pStart) || (*(pWhere - 1) == ' ')) {
			if ((*pTerminator == ' ') || (*pTerminator == '\0')) {
				return true;
			}
		}
		pStart = pTerminator;
	}

	return false;
}

UBOOL UOpenGLRenderDevice::FailedInitf(const TCHAR* Fmt, ...) {
	TCHAR TempStr[4096];
	GET_VARARGS(TempStr, ARRAY_COUNT(TempStr), Fmt); // stijn: ok if this gets truncated
	debugf(NAME_Init, TempStr);
	Exit();
	return 0;
}



void UOpenGLRenderDevice::ShutdownAfterError()
{
	guard(UOpenGLRenderDevice::ShutdownAfterError);

	debugf(NAME_Exit, TEXT("UOpenGLRenderDevice::ShutdownAfterError"));

	if (DebugBit(DEBUG_BIT_BASIC))
		dbgPrintf("utglr: ShutdownAfterError\n");

	//ChangeDisplaySettings(NULL, 0);

	unguard;
}


UBOOL UOpenGLRenderDevice::SetRes(INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen)
{
	guard(UOpenGLRenderDevice::SetRes);

	FOpenGLBase::ActiveInstance = nullptr;

	SelectedContextType = InternalContextType;
	GetDefault<UOpenGLRenderDevice>()->SelectedContextType = InternalContextType;

	FGL::Draw::InitCmdMem();

	bool NewWindow = (GL == nullptr) || (GL->Window != Viewport->GetWindow()); // Ugly, improve this layer.
	if ( GL )
	{
		// Allow Viewport to change this renderer's container
		GL->MakeCurrent(Viewport->GetWindow());
	}

	// Do not allow 16 bit colors anymore
	NewColorBytes = 4; 

	//Get debug bits
	{
		INT i = 0;
		if (!GConfig->GetInt(g_pSection, TEXT("DebugBits"), i)) i = 0;
		m_debugBits = i;
	}
	//Display debug bits
	if (DebugBit(DEBUG_BIT_ANY)) dbgPrintf("utglr: DebugBits = %u\n", m_debugBits);

#ifdef __UNIX__
	UnsetRes();

	INT MinDepthBits;

	m_usingAA = false;
	m_curAAEnable = true;
	m_defAAEnable = true;

	// Minimum size of the depth buffer
	if (!GConfig->GetInt(g_pSection, TEXT("MinDepthBits"), MinDepthBits)) MinDepthBits = 16;
	//debugf( TEXT("MinDepthBits = %i"), MinDepthBits );
	// 16 is the bare minimum.
	if (MinDepthBits < 16) MinDepthBits = 16;

	INT RequestDoubleBuffer;
	if (!GConfig->GetInt(g_pSection, TEXT("RequestDoubleBuffer"), RequestDoubleBuffer)) RequestDoubleBuffer = 1;

	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, (NewColorBytes <= 2) ? 5 : 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, (NewColorBytes <= 2) ? 5 : 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, (NewColorBytes <= 2) ? 5 : 8);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, MinDepthBits);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, RequestDoubleBuffer ? 1 : 0);

	//TODO: Set this correctly
	m_numDepthBits = MinDepthBits;

	// Change window size.
	if ( Viewport->ResizeViewport(Fullscreen ? (BLIT_Fullscreen | BLIT_OpenGL) : (BLIT_HardwarePaint | BLIT_OpenGL), NewX, NewY, NewColorBytes) )
	{
		RequestedFramebufferWidth = NewX;
		RequestedFramebufferHeight = NewY;
		FBO_Wait = 2;
	}
#else
	debugf(TEXT("Enter SetRes()"));


	if ( GL && GL->Context && !NewWindow )
	{

		// If not fullscreen, and color bytes hasn't changed, do nothing.
		if ( !Fullscreen && !WasFullscreen && NewColorBytes == (INT)Viewport->ColorBytes )
		{
			if ( !Viewport->ResizeViewport(BLIT_HardwarePaint | BLIT_OpenGL, NewX, NewY, NewColorBytes) )
				return 0;
			RequestedFramebufferWidth = NewX;
			RequestedFramebufferHeight = NewY;
			FBO_Wait = 2;
			GL->SetViewport( 0, 0, NewX, NewY);
			return 1;
		}

		// Exit res.
		debugf(TEXT("UnSetRes() -> Context != NULL"));
		UnsetRes();
	}


	// Change display settings.
	if ( Fullscreen )
	{
		INT FindX = NewX, FindY = NewY, BestError = MAXINT;
		for (INT i = 0; i < Modes.Num(); i++)
		{
			if (Modes(i).Z==NewColorBytes*8)
			{
				INT Error
				=	(Modes(i).X-FindX)*(Modes(i).X-FindX)
				+	(Modes(i).Y-FindY)*(Modes(i).Y-FindY);
				if (Error < BestError) {
					NewX      = Modes(i).X;
					NewY      = Modes(i).Y;
					BestError = Error;
				}
			}
		}
		// MMOpenGL: keep the desktop mode when it already matches
		const bool alreadyThere = MMDesktopModeMatches(NewX, NewY);
		m_changedDisplayMode = !alreadyThere;
		if (!alreadyThere)
		{
			DEVMODEA dma;
			DEVMODEW dmw;
			bool tryNoRefreshRate = true;

			ZeroMemory(&dma, sizeof(dma));
			ZeroMemory(&dmw, sizeof(dmw));
			dma.dmSize = sizeof(dma);
			dmw.dmSize = sizeof(dmw);
			dma.dmPelsWidth = dmw.dmPelsWidth = NewX;
			dma.dmPelsHeight = dmw.dmPelsHeight = NewY;
			dma.dmBitsPerPel = dmw.dmBitsPerPel = NewColorBytes * 8;
			dma.dmFields = dmw.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_POSITION;// | DM_BITSPERPEL;
			if (RefreshRate) {
				dma.dmDisplayFrequency = dmw.dmDisplayFrequency = RefreshRate;
				dma.dmFields |= DM_DISPLAYFREQUENCY;
				dmw.dmFields |= DM_DISPLAYFREQUENCY;

				if (ChangeDisplaySettingsW(&dmw, CDS_FULLSCREEN) != DISP_CHANGE_SUCCESSFUL) {
					debugf(TEXT("ChangeDisplaySettings failed: %ix%i, %i Hz"), NewX, NewY, RefreshRate);
					dma.dmFields &= ~DM_DISPLAYFREQUENCY;
					dmw.dmFields &= ~DM_DISPLAYFREQUENCY;
				}
				else {
					tryNoRefreshRate = false;
				}
			}
			if (tryNoRefreshRate) {
				if (ChangeDisplaySettingsW(&dmw, CDS_FULLSCREEN) != DISP_CHANGE_SUCCESSFUL) {
					debugf(TEXT("ChangeDisplaySettings failed: %ix%i"), NewX, NewY);

					return 0;
				}
			}
		}
	}

	// Change window size.
	GL_DEV_debugf(NAME_DevGraphics, TEXT("Attempt (2) ResizeViewport(%i, %i, %i, %i)"), Fullscreen, NewX, NewY, NewColorBytes);
	UBOOL Result = Viewport->ResizeViewport(Fullscreen ? (BLIT_Fullscreen | BLIT_OpenGL) : (BLIT_HardwarePaint | BLIT_OpenGL), NewX, NewY, NewColorBytes);
	if (!Result) {
		if (Fullscreen && m_changedDisplayMode) {
			ChangeDisplaySettingsW(NULL, 0);
			m_changedDisplayMode = false;
		}
		return 0;
	}

	//Set default numDepthBits in case any failures might prevent it from being set later
	m_numDepthBits = 16;

	//Restrict NumAASamples range
	if (NumAASamples < 1)
		NumAASamples = 1;
	m_curAAEnable = true;
	m_defAAEnable = true;
	if ( NewWindow )
		SetPixelFormat(NewColorBytes);

#endif
	// Detect compatible context types once the first window has been created
	if ( GetContextType() == CONTEXTTYPE_DETECT )
	{
		// On success this performs the initial 'SetGL' call, reutilizing the
		// probing context.
		if ( !DetectContextType(ContextType) )
		{
			debugf( NAME_Init, TEXT("MMOpenGL: needs OpenGL 3.3 Core, which this graphics driver does not give"));
			return 0;
		}
	}

	// Context creation
	if ( !(this->*SetGL[GetContextType()])(Viewport->GetWindow()) )
		appFailAssert( "Unable to initialize OpenGL context", __FILE__, __LINE__);
	GL->MakeCurrent(GL->Window); // TEST

#if UTGLR_SUPPORT_DXGI_INTEROP
	if (!GIsEditor)
	{
		GL->CreateDXGISwapchain();
		GL->SetDXGIFullscreenState(Fullscreen);
	}
#endif

	//Reset previous SwapBuffers status to okay
	m_prevSwapBuffersStatus = true;

	debugf(NAME_Init, TEXT("Depth bits: %u"), m_numDepthBits);
	if (DebugBit(DEBUG_BIT_BASIC))
		dbgPrintf("utglr: Depth bits: %u\n", m_numDepthBits);

	//Debug parameter listing
	if (DebugBit(DEBUG_BIT_BASIC)) {
		#define UTGLR_DEBUG_SHOW_PARAM_REG(name) DbgPrintInitParam(#name, name)

		UTGLR_DEBUG_SHOW_PARAM_REG(LODBias);
		UTGLR_DEBUG_SHOW_PARAM_REG(GammaOffset);
		UTGLR_DEBUG_SHOW_PARAM_REG(GammaOffsetRed);
		UTGLR_DEBUG_SHOW_PARAM_REG(GammaOffsetGreen);
		UTGLR_DEBUG_SHOW_PARAM_REG(GammaOffsetBlue);
		UTGLR_DEBUG_SHOW_PARAM_REG(GammaCorrectScreenshots);
		UTGLR_DEBUG_SHOW_PARAM_REG(OneXBlending);
		UTGLR_DEBUG_SHOW_PARAM_REG(MaxAnisotropy);
		UTGLR_DEBUG_SHOW_PARAM_REG(RefreshRate);
		UTGLR_DEBUG_SHOW_PARAM_REG(GenerateMipmaps);
		UTGLR_DEBUG_SHOW_PARAM_REG(UsePrecache);
		UTGLR_DEBUG_SHOW_PARAM_REG(UseHDTextures);
		UTGLR_DEBUG_SHOW_PARAM_REG(ForceNoSmooth);
		UTGLR_DEBUG_SHOW_PARAM_REG(DetailMax);
#if UNREAL_OLDUNREAL
		UTGLR_DEBUG_SHOW_PARAM_REG(UseVSync);
#else
		UTGLR_DEBUG_SHOW_PARAM_REG(SwapInterval);
#endif
#if UTGLR_USES_SCENENODE_HACK
		UTGLR_DEBUG_SHOW_PARAM_REG(SceneNodeHack);
#endif
		UTGLR_DEBUG_SHOW_PARAM_REG(NumAASamples);
		UTGLR_DEBUG_SHOW_PARAM_REG(NoAATiles);
#if UTGLR_SUPPORT_DXGI_INTEROP
		UTGLR_DEBUG_SHOW_PARAM_REG(UseLowLatencySwapchain);
#endif

		#undef UTGLR_DEBUG_SHOW_PARAM_REG
		#undef UTGLR_DEBUG_SHOW_PARAM_DCV
	}

	//Special handling for WGL_EXT_swap_control
	//Restricted to a maximum of 10

#if UNREAL_OLDUNREAL
	INT SwapInterval = UseVSync ? 1 : 0;
#endif
	if ( NewWindow && (SwapInterval >= -1) && (SwapInterval <= 10))
	{
#if __WIN32__
		if ( FOpenGLBase::SUPPORTS_WGL_EXT_swap_control && FOpenGLBase::wglSwapIntervalEXT )
			if ( SwapInterval >= 0 || FOpenGLBase::SUPPORTS_WGL_EXT_swap_control_tear )
				FOpenGLBase::wglSwapIntervalEXT(SwapInterval);
#else
		SDL_GL_SetSwapInterval(SwapInterval);
#endif
	}

	//Required extensions config validation pass
	ConfigValidate_RequiredExtensions();

	//Main config validation pass (after set TMUnits)
	ConfigValidate_Main();

	UBOOL flushTextures = true;
	UpdateSamplers(flushTextures);
	UpdateTextureFormat(flushTextures);
	UpdateBuffers();

	UpdateStateLocks();

	// Flush textures.
//	Flush(1);

	//Get maximum supported Texture Size
#if UNREAL_TOURNAMENT_OLDUNREAL
	// Tell Render interface how big textures can be
	MaxTextureSize = FOpenGLBase::MaxTextureSize;
#endif

	// Init variables.
	DrawBuffer.ActiveType = 0;

	m_curBlendFlags = PF_Occlude;
	m_curPolyFlags = 0;

	//Reset current frame count
	m_currentFrameCount = 0;

	// Remember fullscreenness.
	WasFullscreen = Fullscreen;

	// Higor: why is WinDrv passing NewX, NewY as -1 in EndFullscreen()?
	if (!Fullscreen && (NewX == INDEX_NONE) && (NewY == INDEX_NONE))
	{
		NewX = Viewport->SizeX;
		NewY = Viewport->SizeY;
	}
	RequestedFramebufferWidth = NewX;
	RequestedFramebufferHeight = NewY;
	FBO_Wait = 2;

	return 1;

	unguard;
}

void UOpenGLRenderDevice::UnsetRes()
{
	guard(UOpenGLRenderDevice::UnsetRes);

	//Flush textures, buffers, objects
	Flush(1);
	MMPresentStop();

#if __WIN32__
	if (WasFullscreen && m_changedDisplayMode)
		ChangeDisplaySettingsW(NULL, 0);
	m_changedDisplayMode = false;
#endif

	unguard;
}


void UOpenGLRenderDevice::CheckGLErrorFlag(const TCHAR *pTag)
{
	const TCHAR* ErrorText = FOpenGLBase::GetGLError();
	if ( ErrorText && DebugBit(DEBUG_BIT_GL_ERROR))
		debugf(TEXT("OpenGL Error: %s (%s)"), ErrorText, pTag);
}


void UOpenGLRenderDevice::ConfigValidate_RequiredExtensions(void)
{
	if (!FOpenGLBase::SupportsLODBias)               LODBias = 0;
}

template<INT M> inline bool IsPowerOfTwo( INT N)
{
	static_assert(TBits<M>::MostSignificant == M, "IsPowerOfTwo: maximum is not power of two");
	for ( INT MM=M; MM>0; MM>>=1)
		if ( N == MM )
			return true;
	return false;
}

void UOpenGLRenderDevice::ConfigValidate_Main(void) {

	// Limit DetailMax
	DetailMax = Clamp<INT>( DetailMax, 1, 3);

	// Normalize
	ForceNoSmooth = (ForceNoSmooth != 0);

	// Limit to hardware capabilities
	MaxAnisotropy = Clamp<INT>( MaxAnisotropy, 0, FOpenGLBase::MaxAnisotropy);

	// Must be a power of two
	if ( !IsPowerOfTwo<16>(NumAASamples) )
		NumAASamples = 2;

	FramebufferBpc = Clamp<BYTE>(FramebufferBpc, FB_BPC_8bit, FB_BPC_16bit);

#if RENDER_DEVICE_OLDUNREAL == 469
	SupportsStaticBsp = true;
#endif

#if USES_AMBIENTLESS_LIGHTMAPS
	// Notify the render interface this Render Device supports this feature.
	UseAmbientlessLightmaps = true;
#endif

	// Keep context type display accurate
	SelectedContextType = InternalContextType;
	GetDefault<UOpenGLRenderDevice>()->SelectedContextType = InternalContextType; // Accept this context type

	return;
}


UBOOL UOpenGLRenderDevice::Init(UViewport* InViewport, INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen)
{
	guard(UOpenGLRenderDevice::Init);

	debugf(TEXT("Initializing OpenGLDrv..."));

	SetPreferredGPU(PreferDedicatedGPU);

	if (NumDevices == 0)
	{
		m_SamplerInit = false;
	}
	m_DGT = 1;
	Offscreen.RenderTargetScale = 1;

	// Load library but delay context creation and capability scanning until we have a window
	if ( !FOpenGLBase::InitLibrary() )
		return 0;

#ifdef __UNIX__
	CheckContext();
#else

	// Get list of device modes.
	for ( INT i=0; ; i++)
	{
		DEVMODEW Tmp;
		appMemzero(&Tmp, sizeof(Tmp));
		Tmp.dmSize = sizeof(Tmp);
		if ( !EnumDisplaySettingsW(NULL, i, &Tmp) )
			break;
		if ( Tmp.dmBitsPerPel < 32 )
			continue;
		Modes.AddUniqueItem(FPlane(Tmp.dmPelsWidth, Tmp.dmPelsHeight, Tmp.dmBitsPerPel, Tmp.dmDisplayFrequency));
	}
#endif

	NumDevices++;
	Viewport = InViewport;

#if 0
	{
		//Print all PFD's exposed
		INT pf;
		INT pfCount = DescribePixelFormat(m_hDC, 0, 0, NULL);
		for (pf = 1; pf <= pfCount; pf++) {
			PrintFormat(m_hDC, pf);
		}
	}
#endif

	guard(UpdateConfig);
	TMultiMap<FString,FString>* Section = GConfig->GetSectionPrivate( g_pSection, 0, 0);
	if ( Section )
	{
		INT R = 0;

		// Remove beta or ancient options that may be carried over from other INIs
		R += Section->Remove(TEXT("Translucency"));
		R += Section->Remove(TEXT("TextureClampHack"));
		R += Section->Remove(TEXT("DisableSpecialDT"));
		R += Section->Remove(TEXT("MaxLogTextureSize"));
		R += Section->Remove(TEXT("MinLogTextureSize"));
		R += Section->Remove(TEXT("MaxLogVOverU"));
		R += Section->Remove(TEXT("MaxLogUOverV"));
		R += Section->Remove(TEXT("UseVertexSpecular"));
		R += Section->Remove(TEXT("UseCVA"));
		R += Section->Remove(TEXT("UseBGRATextures"));
		R += Section->Remove(TEXT("UseS3TC"));
		R += Section->Remove(TEXT("UseTNT"));
		R += Section->Remove(TEXT("UseFilterSGIS"));
		R += Section->Remove(TEXT("Use4444Textures"));
		R += Section->Remove(TEXT("UseTexPool"));
		R += Section->Remove(TEXT("UseTexIdPool"));
		R += Section->Remove(TEXT("CacheStaticMaps"));
		R += Section->Remove(TEXT("TexDXT1ToDXT3"));
		R += Section->Remove(TEXT("RequestHighResolutionZ"));
		R += Section->Remove(TEXT("NoMaskedS3TC"));
		R += Section->Remove(TEXT("DynamicTexIdRecycleLevel"));
		R += Section->Remove(TEXT("SinglePassFog"));
		R += Section->Remove(TEXT("ShaderGammaCorrectHUD"));
		R += Section->Remove(TEXT("BufferTileQuads"));
		R += Section->Remove(TEXT("BufferActorTris"));
#if !UTGLR_USES_SCENENODE_HACK
		R += Section->Remove(TEXT("SceneNodeHack"));
#endif
		R += Section->Remove(TEXT("UseFragmentProgram"));
		R += Section->Remove(TEXT("ShaderType"));
		R += Section->Remove(TEXT("SinglePassFog"));
		R += Section->Remove(TEXT("SinglePassDetail"));
		R += Section->Remove(TEXT("UseSSE"));
		R += Section->Remove(TEXT("UseSSE2"));
		R += Section->Remove(TEXT("ZRangeHack"));
		R += Section->Remove(TEXT("BufferClippedActorTris"));
		R += Section->Remove(TEXT("UseZTrick"));
		R += Section->Remove(TEXT("MaxTMUnits"));
		R += Section->Remove(TEXT("ColorizeDetailTextures"));
		R += Section->Remove(TEXT("RenderPath"));
		R += Section->Remove(TEXT("UseSamplerObjects"));
		R += Section->Remove(TEXT("NoFiltering"));
		R += Section->Remove(TEXT("ShaderMasking"));
		R += Section->Remove(TEXT("Use16BitTextures"));
		R += Section->Remove(TEXT("UseTrilinear"));
		R += Section->Remove(TEXT("UseAA"));

		if ( R > 0 )
			SaveConfig();
	}
	MMConfigUpgrade(Section);
	unguard;

	UpdateStateLocks();
	if ( !SetRes(NewX, NewY, NewColorBytes, Fullscreen) )
		return FailedInitf(LocalizeErrorTCHAR("ResFailed"));

	return 1;
	unguard;
}

UBOOL UOpenGLRenderDevice::Exec( const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UOpenGLRenderDevice::Exec);

	if ( URenderDevice::Exec(Cmd, Ar) )
		return 1;
	if ( MMExec(Cmd, Ar) )
		return 1;
	if ( ParseCommand(&Cmd, TEXT("DGL")) )
	{
		if ( ParseCommand(&Cmd, TEXT("BUILD")) )
		{
			debugf( TEXT("OpenGL renderer built: %s %s"), appFromAnsi(__DATE__), appFromAnsi(__TIME__));
			return 1;
		}
		else if ( ParseCommand(&Cmd, TEXT("AA")) )
		{
			if (m_usingAA)
			{
				m_defAAEnable = !m_defAAEnable;
				debugf(TEXT("AA Enable [%u]"), (m_defAAEnable) ? 1 : 0);
			}
			return 1;
		}
		else if ( ParseCommand(&Cmd, TEXT("NoInmutable")) )
		{
			FOpenGLBase::SupportsTextureStorage = false;
			debugf(TEXT("Disabled inmutable texture storage."));
			Flush(1);
			return 1;
		}
		else if ( ParseCommand(&Cmd, TEXT("Remaps")) )
		{
			TexturePool.Remaps.Dump(Ar);
			return 1;
		}
		else if ( ParseCommand(&Cmd, TEXT("PaletteExpansion")) )
		{
			static GLuint SavedPaletteTextureUpdate = 0;
			Exchange(FOpenGLBase::Compute.Programs.PaletteTextureUpdate, SavedPaletteTextureUpdate);
			Ar.Logf(TEXT("%s compute palette texture update."), SavedPaletteTextureUpdate ? TEXT("Disabled") : TEXT("Enabled"));
			return 1;
		}
#if UTGLR_UT_469_BUILD
		else if ( ParseCommand(&Cmd, TEXT("UpdateRect")) )
		{
			SupportsUpdateTextureRect = !SupportsUpdateTextureRect;
			Ar.Logf(TEXT("%s texture update rect."), !SupportsUpdateTextureRect ? TEXT("Disabled") : TEXT("Enabled"));
			return 1;
		}
#endif
#if USES_DRAW_TILE_LIST
		else if ( ParseCommand(&Cmd, TEXT("MultiTile")) )
		{
			SupportsDrawTileList = !SupportsDrawTileList;
			Ar.Logf(TEXT("%s multi-tile draw."), !SupportsDrawTileList ? TEXT("Disabled") : TEXT("Enabled"));
			return 1;
		}
#endif
		else if ( ParseCommand(&Cmd, TEXT("DepthInvalidate")) )
		{
			InvalidateMainDepthBuffer = !InvalidateMainDepthBuffer;
			Ar.Logf(TEXT("%s depth invalidation."), !InvalidateMainDepthBuffer ? TEXT("Disabled") : TEXT("Enabled"));
			return 1;
		}
	}
	else if ( ParseCommand(&Cmd, TEXT("GetRes")) )
	{
#ifdef __UNIX__
		// Moved to SDLDrv for SDL3
# if SDL2BUILD
		FString Str = TEXT("");
		// Available fullscreen video modes
		INT display_count = 0, display_index = 0, mode_index = 0, i = 0;
		SDL_DisplayMode mode = { SDL_PIXELFORMAT_UNKNOWN, 0, 0, 0, 0 };

		if ((display_count = SDL_GetNumDisplayModes(0)) < 1)
		{
			debugf(NAME_Init, TEXT("No available fullscreen video modes"));
		}
		//debugf(TEXT("SDL_GetNumVideoDisplays returned: %i"), display_count);

		INT PrevW = 0, PrevH = 0;
		for (i = 0; i < display_count; i++)
		{
			mode.format = 0;
			mode.w = 0;
			mode.h = 0;
			mode.refresh_rate = 0;
			mode.driverdata = 0;
			if (SDL_GetDisplayMode(display_index, i, &mode) != 0)
				debugf(TEXT("SDL_GetDisplayMode failed: %ls"), SDL_GetError());			
//			debugf(TEXT("SDL_GetDisplayMode(0, 0, &mode):\t\t%i bpp\t%i x %i"), SDL_BITSPERPIXEL(mode.format), mode.w, mode.h);

			if (mode.w != PrevW || mode.h != PrevH)
				Str += FString::Printf(TEXT("%ix%i "), mode.w, mode.h);
			PrevW = mode.w;
			PrevH = mode.h;
		}
		// Send the resolution string to the engine.
		Ar.Log(*Str.LeftChop(1));
		return 1;
# endif // SDL2BUILD
#else
		TArray<FPlane> Relevant;
		INT i;
		for (i = 0; i < Modes.Num(); i++) {
			if (Modes(i).Z == (Viewport->ColorBytes * 8))
				if
				(	(Modes(i).X!=320 || Modes(i).Y!=200)
				&&	(Modes(i).X!=640 || Modes(i).Y!=400) )
				Relevant.AddUniqueItem(FPlane(Modes(i).X, Modes(i).Y, 0, 0));
		}
		appQsort(&Relevant(0), Relevant.Num(), sizeof(FPlane), (QSORT_COMPARE)CompareRes);
		FString Str;
		for (i = 0; i < Relevant.Num(); i++) {
			Str += FString::Printf(TEXT("%ix%i "), (INT)Relevant(i).X, (INT)Relevant(i).Y);
		}
		Ar.Log(*Str.LeftChop(1));
		return 1;
#endif
	}

	return 0;

	unguard;
}

void UOpenGLRenderDevice::Lock(FPlane InFlashScale, FPlane InFlashFog, FPlane ScreenClear, DWORD RenderLockFlags, BYTE* InHitData, INT* InHitSize)
{
	// MMOpenGL: animated textures follow the texture clock (MM_Time.cpp)
	MMTimeTexture();
	MMProfMark(MMPROF_LOCK);

	UTGLR_DEBUG_CALL_COUNT(Lock);
	guard(UOpenGLRenderDevice::Lock);
	check(LockCount == 0);
	++LockCount;

	//Reset stats
	BindCycles = ImageCycles = ComplexCycles = GouraudCycles = TileCycles = 0;

	m_AASwitchCount = 0;
	m_sceneNodeCount = 0;
#if UTGLR_USES_SCENENODE_HACK
	m_sceneNodeHackCount = 0;
#endif
	m_shaderAlphaHUD = 0;
	m_ShaderColorCorrection = (ColorCorrectionMode == CC_InShader) || (ColorCorrectionMode == CC_UseFramebuffer && !MainFramebuffer_Required);

#ifdef __WIN32__
#else
	if ( GIsEditor )
		FOpenGLBase::CurrentContext = SDL_GL_GetCurrentContext();
	CheckContext( reinterpret_cast<SDL_Window*>(Viewport->GetWindow()) );
#endif
	GL->MakeCurrent(GL->Window);

	MMLockResolution(InHitData);

	if ( !WasFullscreen && Viewport->SizeX > 0 && Viewport->SizeY > 0 &&
		(Viewport->SizeX != RequestedFramebufferWidth || Viewport->SizeY != RequestedFramebufferHeight) )
	{
		RequestedFramebufferWidth  = Viewport->SizeX;
		RequestedFramebufferHeight = Viewport->SizeY;
		FBO_Wait = 2;
	}

	// Set GL state and clear the Z buffer if needed.
	GL->ViewportInfo.ForceSet = 1;
	FOpenGLBase::SetAnisotropy(MaxAnisotropy);
	FOpenGLBase::SetLODBias(LODBias);
	FOpenGLBase::glClearColor(ScreenClear.X, ScreenClear.Y, ScreenClear.Z, ScreenClear.W);
	FOpenGLBase::glClearDepthf(1.0f);
	FOpenGLBase::glDepthRangef(0.0f, 1.0f);
	FOpenGLBase::glPolygonOffset(-1.0f, -1.0f);
	SetBlend(PF_Occlude);
	if ( UpdateMainFramebuffer() )
		LockMainFramebuffer();
	// MMOpenGL: the stencil too, where bloom tags what drew each pixel (MM_Bloom.cpp)
	FOpenGLBase::glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT | ((RenderLockFlags & LOCKR_ClearScreen) ? GL_COLOR_BUFFER_BIT : 0));
	UpdateBuffers();

#if UTGLR_SUPPORT_DXGI_INTEROP
	if (UseLowLatencySwapchain)
		GL->LockDXGIFramebuffer();
#endif

	// Anti-aliasing state depends on whether we're using a AA back buffer or a AA framebuffer
	m_usingAA = UsingFBOMultisampling();
	FOpenGLBase::SetDervMapping(SmoothMasking && m_usingAA);

	//Required extensions config validation pass
	ConfigValidate_RequiredExtensions();

	//Main config validation pass
	ConfigValidate_Main();

	FLOAT Brightness = GIsEditor ? 1.f : Clamp(Viewport->GetOuterUClient()->Brightness * 2.0, 0.05, 2.99);
	// MMOpenGL: gamma is always applied in the shader, after the effects (bloom,
	// grade) that need the picture as the game lit it.
	if ( GIsEditor )
		FOpenGLBase::SetColorCorrection(Brightness);
	else if ( GammaMode == 0 )
	{
		// MMOpenGL, GammaMode=Competitive: gamma = slider (x2) + offsets.
		FOpenGLBase::SetColorCorrectionPow(
			1.0f / Max(Brightness + GammaOffset + GammaOffsetRed, 0.001f),
			1.0f / Max(Brightness + GammaOffset + GammaOffsetGreen, 0.001f),
			1.0f / Max(Brightness + GammaOffset + GammaOffsetBlue, 0.001f));
	}
	else if ( GammaMode == 2 )
	{
		// MMOpenGL, GammaMode=Balanced: half the OpenGL lift (the
		// brightness the shader adds to the middle tones, black and white
		// kept) and half the Competitive curve, offsets on the curve.
		const FLOAT Lift  = 1.0f + 0.5f * (Brightness - 1.0f);
		const FLOAT Curve = 1.0f + 0.5f * (Brightness - 1.0f);
		FOpenGLBase::SetColorCorrectionPow(
			1.0f / Max(Curve + GammaOffset + GammaOffsetRed, 0.001f),
			1.0f / Max(Curve + GammaOffset + GammaOffsetGreen, 0.001f),
			1.0f / Max(Curve + GammaOffset + GammaOffsetBlue, 0.001f),
			Lift);
	}
	else
		FOpenGLBase::SetColorCorrection(Brightness, GammaOffset+GammaOffsetRed, GammaOffset+GammaOffsetGreen, GammaOffset+GammaOffsetBlue);

	// Remember stuff.
	FlashScale = InFlashScale;
	FlashFog   = InFlashFog;

	//Selection setup
	m_HitData = InHitData;
	m_HitSize = InHitSize;
	m_HitCount = 0;
	if (m_HitData) {
		m_HitBufSize = *m_HitSize;
		*m_HitSize = 0;

		//Start selection
		m_gclip.SelectModeStart();
	}

	// Setup or update texture format list if needed.
	UBOOL FlushResources = false;
	if ( (DetailTextures != PL_DetailTextures) && !DetailTextures )
		FlushResources = true;
	UpdateSamplers(FlushResources);
	UpdateTextureFormat(FlushResources);

	//Flush if necessary due to config change
	GL_ERROR_ASSERT
	if ( FlushResources )
		Flush(1);
	GL_ERROR_ASSERT

	TexturePool.Lock();
	FOpenGLBase::ActiveInstance->Lock();
	UpdateStateLocks();



	// Init clip plane counter
	NumClipPlanes = 0;

	// Select rendering paths for all subsequent calls
	DWORD CurrentContextType = GetContextType();
	if ( m_HitData )
	{
		// HitTesting render path
		m_pDrawComplexSurface   = &UOpenGLRenderDevice::DrawComplexSurface_HitTesting;
		m_pDrawGouraudPolygon   = &UOpenGLRenderDevice::DrawGouraudPolygon_HitTesting;
		m_pDrawTile             = &UOpenGLRenderDevice::DrawTile_HitTesting;
		m_pDrawTileList         = nullptr;
		m_pDraw3DLine           = &UOpenGLRenderDevice::Draw3DLine_HitTesting;
		m_pDraw2DLine           = &UOpenGLRenderDevice::Draw2DLine_HitTesting;
		m_pDraw2DPoint          = &UOpenGLRenderDevice::Draw2DPoint_HitTesting;
		m_pDrawGouraudTriangles = nullptr;
		m_pSetSceneNode         = &UOpenGLRenderDevice::SetSceneNode_HitTesting;
		m_pFillScreen           = nullptr;
		m_pPreDrawGouraud       = nullptr;
		m_pPostDrawGouraud      = nullptr;
		m_pFlushDrawBuffers     = nullptr;
		m_pBlitFramebuffer      = nullptr;
		RenderPathName          = TEXT("HitTesting");
	}
	else if ( CurrentContextType == CONTEXTTYPE_GL3 )
	{
		// GLSL3 rendering
		m_pDrawComplexSurface   = &UOpenGLRenderDevice::DrawComplexSurface_GLSL3;
		m_pDrawGouraudPolygon   = &UOpenGLRenderDevice::DrawGouraudPolygon_GLSL3;
		m_pDrawTile             = &UOpenGLRenderDevice::DrawTile_GLSL3;
		m_pDrawTileList         = &UOpenGLRenderDevice::DrawTileList_GLSL3;
		m_pDraw3DLine           = &UOpenGLRenderDevice::Draw3DLine_GLSL3;
		m_pDraw2DLine           = &UOpenGLRenderDevice::Draw2DLine_GLSL3;
		m_pDraw2DPoint          = &UOpenGLRenderDevice::Draw2DPoint_GLSL3;
		m_pDrawGouraudTriangles = &UOpenGLRenderDevice::DrawGouraudTriangles_GLSL3;
		m_pSetSceneNode         = &UOpenGLRenderDevice::SetSceneNode_GLSL3;
		m_pFillScreen           = &UOpenGLRenderDevice::FillScreen_GLSL3;
		m_pPreDrawGouraud       = &UOpenGLRenderDevice::PreDrawGouraud_GLSL3;
		m_pPostDrawGouraud      = &UOpenGLRenderDevice::PostDrawGouraud_GLSL3;
		m_pFlushDrawBuffers     = &UOpenGLRenderDevice::ExecDraws_GLSL3; //!!!
		m_pBlitFramebuffer      = &UOpenGLRenderDevice::BlitFramebuffer_GLSL3;
		DrawBuffer.ActiveType = DRAWBUFFER_CommandBuffer;
		RenderPathName        = TEXT("GLSL3");
	}
	else
	{
		// No rendering
		m_pDrawComplexSurface   = nullptr;
		m_pDrawGouraudPolygon   = nullptr;
		m_pDrawTile             = nullptr;
		m_pDrawTileList         = nullptr;
		m_pDraw3DLine           = nullptr;
		m_pDraw2DLine           = nullptr;
		m_pDraw2DPoint          = nullptr;
		m_pDrawGouraudTriangles = nullptr;
		m_pSetSceneNode         = nullptr;
		m_pFillScreen           = nullptr;
		m_pPreDrawGouraud       = nullptr;
		m_pPostDrawGouraud      = nullptr;
		m_pFlushDrawBuffers     = nullptr;
		m_pBlitFramebuffer      = nullptr;
		RenderPathName          = TEXT("");
	}

	// BUG: glClear does not set color in FBO Texture attachment, render a tile to properly apply color correction.
	if ( (RenderLockFlags & LOCKR_ClearScreen) && (ScreenClear.X + ScreenClear.Y + ScreenClear.Z > 0) && Offscreen.IsActive() && m_pFillScreen )
	{
		// BUG: MSVC forces aligned load on unaligned function parameter
		FPlane FillColor;
		FillColor.X = ScreenClear.X;
		FillColor.Y = ScreenClear.Y;
		FillColor.Z = ScreenClear.Z;
		FillColor.W = 1.0f;
		(this->*m_pFillScreen)( nullptr, &FillColor, 0);
	}

	if ( !UseDrawGouraud469 )
		m_pDrawGouraudTriangles = nullptr;

	MMLockFrame(InHitData);

	unguard;
}

void UOpenGLRenderDevice::SetSceneNode(FSceneNode* Frame)
{
	UTGLR_DEBUG_CALL_COUNT(SetSceneNode);
	guard(UOpenGLRenderDevice::SetSceneNode);

	MMSceneNodeBegin(Frame);

	// Flush vertex array before changing the projection matrix!
	FlushDrawBuffers(); 

	m_sceneNodeCount++;

	//No need to set default AA state here
	//No need to set default projection state as this function always sets/initializes it

	// Precompute stuff.
	FLOAT rcpFrameFX = 1.0f / Frame->FX;
	m_Aspect = Frame->FY * rcpFrameFX;
	m_RProjZ = appTan(Viewport->Actor->FovAngle * PI / 360.0);
	m_RFX2 = 2.0f * m_RProjZ * rcpFrameFX;
	m_RFY2 = 2.0f * m_RProjZ * rcpFrameFX;

#if UTGLR_USES_SCENENODE_HACK
	//Remember Frame->X and Frame->Y for scene node hack
	m_sceneNodeX = Frame->X;
	m_sceneNodeY = Frame->Y;
#endif

	// Is Framebuffer needed for this Viewport?
	MainFramebuffer_Required = false;
	if ( Viewport->Actor )
	{
		switch ( Viewport->Actor->RendMap )
		{
		case REN_None:
		case REN_Wire:
		case REN_TexView:
		case REN_TexBrowser:
			break;
		default:
			MainFramebuffer_Required = true;
			break;
		}
	}

	// Render Path
	if ( m_pSetSceneNode )
		(this->*m_pSetSceneNode)(Frame);

	MMSceneNodeEnd(Frame);

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::Unlock(UBOOL Blit)
{
	UTGLR_DEBUG_CALL_COUNT(Unlock);
	guard(UOpenGLRenderDevice::Unlock);	
	MMProfMark(MMPROF_UNLOCK);
	MMTakeDraw(Viewport, 0);
	MMAsideEnd();             // MMOpenGL: (in case whoever began it did not end it)
	MMAsidePause(Viewport, 0);

	FlushDrawBuffers();
	if ( GMMWireNow )
		MMWireEnd();

	// Disable active clip planes
	while ( NumClipPlanes > 0 )
		FOpenGLBase::glDisable( GL_CLIP_DISTANCE0 + (--NumClipPlanes) );

	// MMOpenGL: the depth read at EndFlash belongs to this frame;
	// the frame with the weapon and HUD on (MM_Fill.cpp)
	if ( Blit )
		MMCaptureDepthCommit();
	MMBgFlushBatches(1);
	MMFillHudCopy(1);

	MMWindowsEnd();           // MMOpenGL: where the game's windows are (MM_Aside.cpp)
	MMShadersRun(1);          // MMOpenGL: custom shaders on the whole picture (MM_Shaders.cpp)

	if ( Blit )
		MMPresentPrepare();   // MMOpenGL: DXGI presentation's stage (MM_Present.cpp)
	BlitMainFramebuffer();

	BOOL SwappedBuffers = false;
#if UTGLR_SUPPORT_DXGI_INTEROP
	if (UseLowLatencySwapchain)
		SwappedBuffers = GL->UnlockDXGIFramebuffer();
#endif

	SetDefaultAAState();
	SetDefaultSamplerState();

	if ( GL )
		GL->Unlock();

	// Unlock and render.
	check(LockCount == 1);

	//glFlush();

	if (Blit)// && !SwappedBuffers) // stijn: for some reason, we still have to call SwapBuffers...
	{
		CheckGLErrorFlag(TEXT("please report this bug"));

		MMUnlockFrame();   // MMOpenGL: capture copy and frame pacing

		// Invalidate depth buffer, this prevents a flush to VRAM in tiled GPU's (Apple, VideoCore)
		// (MMOpenGL: after the capture copy, which can still read depth, and only
		// on the window's framebuffer - GL_DEPTH names no attachment of an FBO)
		if ( FOpenGLBase::SupportsDataInvalidation && InvalidateMainDepthBuffer )
		{
			GLint DrawFBO = 0;
			FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &DrawFBO);
			if ( DrawFBO == 0 )
			{
				const GLenum Attachments[] = { GL_DEPTH };
				FOpenGLBase::glInvalidateFramebuffer(GL_FRAMEBUFFER, ARRAY_COUNT(Attachments), Attachments);
			}
		}

		//Swap buffers (MMOpenGL: skipped with MOVIESWAP 0, and for most
		//frames of an unpaced take: MMShowThisFrame)
		if ( MMShowThisFrame() )
		{
#ifdef __UNIX__
		guard(SwapWindow)
		SDL_Window* Window = reinterpret_cast<SDL_Window*>(Viewport->GetWindow());
		if ( Window )
			SDL_GL_SwapWindow(Window);
		unguard;
#else
		if ( !MMPresentShow() )
		{
			HDC DC = GL->WindowDC_Get((HWND)Viewport->GetWindow());
			bool SwapBuffersStatus = (SwapBuffers(DC)) ? true : false;

			if (!m_prevSwapBuffersStatus)
				check(SwapBuffersStatus);
			m_prevSwapBuffersStatus = SwapBuffersStatus;
		}
#endif
		MMQueueAfterSwap();
		}
	}

	TexturePool.Unlock();
	MMProfMark(MMPROF_END);

	--LockCount;

	//If doing selection, end and return hits
	if (m_HitData) {
		INT i;

		//End selection
		m_gclip.SelectModeEnd();

		*m_HitSize = m_HitCount;

		//Disable clip planes
		for (i = 0; i < 5; i++) {
			m_gclip.SetCpEnable(i, false);
		}
	}

	//Increment current frame count
	m_currentFrameCount++;

#if 0
	dbgPrintf("AA switch count = %u\n", m_AASwitchCount);
	dbgPrintf("Scene node count = %u\n", m_sceneNodeCount);
	dbgPrintf("Scene node hack count = %u\n", m_sceneNodeHackCount);
	dbgPrintf("Stat 0 count = %u\n", m_stat0Count);
	dbgPrintf("Stat 1 count = %u\n", m_stat1Count);
#endif


	unguard;
}


void UOpenGLRenderDevice::DrawComplexSurface( FSceneNode* Frame, FSurfaceInfo& Surface, FSurfaceFacet& Facet)
{
	UTGLR_DEBUG_CALL_COUNT(DrawComplexSurface);
	guard(UOpenGLRenderDevice::DrawComplexSurface);
	if ( MMSkyBefore(Frame) )
		return;   // MMOpenGL: the sky zone, replaced by the sky image (MM_Sky.cpp)

	ApplySceneNodeHack(Frame);
	const DWORD OrigPolyFlags = Surface.PolyFlags;
	if ( !GIsEditor )
		Surface.PolyFlags &= ~(PF_Selected|PF_FlatShaded);
	else
	{
		// Adjust flat shading
		DWORD ColorFlags = Surface.PolyFlags & (PF_Selected|PF_FlatShaded);
		switch (ColorFlags)
		{
		case (PF_Selected|PF_FlatShaded):
			Surface.PolyFlags &= (~PF_Selected);
			Surface.FlatColor.R = Min( (INT)Surface.FlatColor.R*3/2, 255);
			Surface.FlatColor.G = Min( (INT)Surface.FlatColor.G*3/2, 255);
			Surface.FlatColor.B = Min( (INT)Surface.FlatColor.B*3/2, 255);
			Surface.FlatColor.A = 255;
			break;
		case (PF_FlatShaded):
			Surface.FlatColor.A = 216;
			break;
		case (PF_Selected):
			Surface.FlatColor = SurfaceSelectionColor; //FColor(0,0,127,71);
			Surface.PolyFlags &= (~PF_Selected);
			Surface.PolyFlags |= PF_FlatShaded;
			break;
		default:
			break;
		}
	}

	// Adjust PolyFlags
	UBOOL UseMaskedStorage;
	Surface.PolyFlags = FixPolyFlags(Surface.PolyFlags, UseMaskedStorage) & (PF_Masked|PF_Translucent|PF_Invisible|PF_Modulated|PF_Highlighted|PF_AlphaBlend|PF_NoSmooth|PF_Occlude|PF_FlatShaded|PF_Selected);
	if ( ForceNoSmooth )
		Surface.PolyFlags |= PF_NoSmooth;

	// Adjust CacheID
	if ( Surface.Texture )
		FGL::FixCacheID(*Surface.Texture, UseMaskedStorage);
	FTextureInfo* const OwnTexture = Surface.Texture;
	if ( GMMLook )
		MMLookFacet(Frame, Facet);   // MMOpenGL: what is in the picture (MM_Look.cpp)
	Surface.Texture = MMSwapFor(OwnTexture, UseMaskedStorage, this);   // MMOpenGL: a custom shader's picture in its place (MM_Swaps.cpp)

	// Deal with DetailTexture
	// TODO: Deal with this in UnRender
	FTextureInfo* SavedDetailTexture = Surface.DetailTexture;
	if ( !DetailTextures )
		Surface.DetailTexture = nullptr;

	// Render path (MMOpenGL: wireframe, matte and background layers, see MM_Draw.h)
	MMDrawWorld(m_pDrawComplexSurface != nullptr, Frame, OrigPolyFlags, Surface.PolyFlags,
		[&]{ (this->*m_pDrawComplexSurface)(Frame,(FSurfaceInfo_DrawComplex&)Surface,Facet); },
		[&]{ MMWireCollect(Frame, Surface, Facet); },
		[&](INT L, const FPlane& C){ if ( L == MM_BG_FILL ) MMFillQueueFacet(Facet); else MMBgQueueFacet(L, Facet, C); });

	Surface.Texture = OwnTexture;
	// TODO: Deal with this in UnRender
	if ( !DetailTextures )
		Surface.DetailTexture = SavedDetailTexture;

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::DrawGouraudPolygon( FSceneNode* Frame, FTextureInfo& Info, FTransTexture** InPts, INT NumPts, DWORD PolyFlags, FSpanBuffer* Span)
{
	FTransTexture** Pts = MMPawnLightPoly(InPts, NumPts, PolyFlags, PawnBrightness);   // MMOpenGL: brighter pawns
	GMMMeshTris += Max(NumPts - 2, 0);
	UTGLR_DEBUG_CALL_COUNT(DrawGouraudPolygon);
	guard(UOpenGLRenderDevice::DrawGouraudPolygon);
	if ( MMSkyBefore(Frame) )
		return;   // MMOpenGL: the sky zone, replaced by the sky image (MM_Sky.cpp)
	if ( MMHudHidden() )
		return;   // the depth view: no HUD over it (see MMHudHidden)
	
	//Reject invalid polygons early so that other parts of the code do not have to deal with them
	if (NumPts < 3)
		return;

	ApplySceneNodeHack(Frame);
	// Adjust PolyFlags
	UBOOL UseMaskedStorage;
	PolyFlags = FixPolyFlags(PolyFlags, UseMaskedStorage);
	if ( !(PolyFlags & PF_Modulated) )
		PolyFlags |= PF_Gouraud;
	if ( PolyFlags & PF_Translucent )
		PolyFlags &= ~PF_RenderFog;
	if ( ForceNoSmooth )
		PolyFlags |= PF_NoSmooth;
	if ( GUglyHackFlags & HACKFLAGS_NoNearZ )
		PolyFlags |= PF_NoNearZ;

	// Adjust CacheID
	FGL::FixCacheID(Info, UseMaskedStorage);

	// Make surface
	FSurfaceInfo_DrawGouraud Surface;
	Surface.PolyFlags     = PolyFlags;
	Surface.Texture       = MMSwapFor(&Info, UseMaskedStorage, this);
	if ( GMMLook )
		MMLookPoly(Frame, InPts, NumPts);   // MMOpenGL: what is in the picture (MM_Look.cpp)
	if ( DetailTextures && m_DGT )
		Surface.DetailTexture = FGL::Draw::LockDetailTexture(Info);
	else
		Surface.DetailTexture = nullptr;

	// Render path (MMOpenGL: see MM_Draw.h)
	MMDrawMesh(m_pDrawGouraudPolygon != nullptr, PolyFlags, Surface.PolyFlags,
		[&]{ (this->*m_pDrawGouraudPolygon)(Frame,Surface,Pts,NumPts); },
		[&]{
			FTransTexture Tmp[32];
			const INT n = Min(NumPts, 32);
			for ( INT i = 0; i < n; i++ )
				Tmp[i] = *Pts[i];
			MMWireMeshLines(Frame, Tmp, n, 0, &Info);
		});

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::DrawTile(FSceneNode* Frame, FTextureInfo& Info, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, class FSpanBuffer* Span, FLOAT Z, FPlane Color, FPlane Fog, DWORD PolyFlags)
{
	UTGLR_DEBUG_CALL_COUNT(DrawTile);
	guard(UOpenGLRenderDevice::DrawTile);
	if ( MMSkyBefore(Frame) )
		return;   // MMOpenGL: the sky zone, replaced by the sky image (MM_Sky.cpp)
	if ( MMHudHidden() )
		return;   // the depth view: no HUD over it (see MMHudHidden)
	if ( GMMAsideWorld && !GMMWorldDone && MMAsideSprite(Frame, Info.Texture, X, Y, XL, YL, U, V, UL, VL, Z, Color, Fog, PolyFlags) )
		return;   // MMOpenGL: drawn at EndFlash, for the window alone (MM_Aside.cpp)
	FMMNoMips NoMips;

	// stijn: fix for invisible actor icons in ortho viewports
	if (GIsEditor &&
		Frame->Viewport->Actor &&
		(Frame->Viewport->IsOrtho() || Abs(Z) <= SMALL_NUMBER))
	{
		Z = 1.f;
	}

	ApplySceneNodeHack(Frame);

	// Adjust PolyFlags
	UBOOL UseMaskedStorage;
	PolyFlags = FixPolyFlags(PolyFlags, UseMaskedStorage);
	bool bUnlit = !!(PolyFlags & PF_Modulated);

	// MMOpenGL: HUD lock - the HUD's draws scaled up (MM_Device.cpp)
	if ( MMHudScaled(Z) )
	{
		MMHudSpan(X, XL);
		MMHudSpan(Y, YL);
		PolyFlags = MMHudFlags(PolyFlags);
	}

	PolyFlags |= PF_Gouraud;              // All tile flags buffer the color
	PolyFlags &= ~(PF_Unlit|PF_TwoSided); // These flags are irrelevant and must be removed

	// Adjust CacheID
	FGL::FixCacheID(Info, UseMaskedStorage);

	// Make surface
	FSurfaceInfo_DrawTile Surface;
	Surface.PolyFlags       = PolyFlags;
	*(DWORD*)&Surface.Color = FPlaneTo_RGBAClamped(&Color);
//	*(DWORD*)&Surface.Fog   = FPlaneTo_RGBAClamped(&Fog);
	Surface.Texture         = GMMFading ? MMFadeFor(&Info, PolyFlags, UseMaskedStorage, this) : MMSwapFor(&Info, UseMaskedStorage, this);   // (an animated sprite: MM_Fades.cpp)

	if ( bUnlit )
		*(DWORD*)&Surface.Color |= RGBA_MAKE(255, 255, 255, 0);

	// Render path (MMOpenGL: see MM_Draw.h; aside: MM_Aside.cpp)
	if ( GMMAside )
		(this->*m_pDrawTile)(Frame,Surface,X,Y,XL,YL,U,V,UL,VL,Z);
	else
		MMDrawSprite(m_pDrawTile != nullptr, PolyFlags, Surface.PolyFlags,
			[&]{ (this->*m_pDrawTile)(Frame,Surface,X,Y,XL,YL,U,V,UL,VL,Z); });

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::Draw3DLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector P1, FVector P2)
{
	UTGLR_DEBUG_CALL_COUNT(Draw3DLine);
	guard(UOpenGLRenderDevice::Draw3DLine);

	// Render path
	if ( m_pDraw3DLine )
		(this->*m_pDraw3DLine)(Frame,Color,LineFlags,P1,P2);

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::Draw2DLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector P1, FVector P2)
{
	UTGLR_DEBUG_CALL_COUNT(Draw2DLine);
	guard(UOpenGLRenderDevice::Draw2DLine);
	if ( MMHudHidden() )
		return;   // the depth view: no HUD over it (see MMHudHidden)

	// MMOpenGL: HUD lock - the HUD's lines scaled up (MM_Device.cpp)
	if ( MMHudScaled(P1.Z) )
	{
		P1.X *= GMMHudScale;
		P1.Y *= GMMHudScale;
		P2.X *= GMMHudScale;
		P2.Y *= GMMHudScale;
	}

	// Render path
	if ( m_pDraw2DLine )
		(this->*m_pDraw2DLine)(Frame,Color,LineFlags,P1,P2);

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::Draw2DPoint(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z)
{
	UTGLR_DEBUG_CALL_COUNT(Draw2DPoint);
	guard(UOpenGLRenderDevice::Draw2DPoint);
	if ( MMHudHidden() )
		return;   // the depth view: no HUD over it (see MMHudHidden)

	// Higor:
	// Absurd bug in Editor, Z is the actual point's Z location in world so anything under the mid plane won't draw.
	// This also messes up Hit testing!!
	if ( GIsEditor )
		Z = 1.0f;

	// Render path
	if ( m_pDraw2DPoint )
		(this->*m_pDraw2DPoint)(Frame,Color,LineFlags,X1,Y1,X2,Y2,Z);

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::PreDrawGouraud( FSceneNode* Frame, FFogSurf& FogSurf )
{
	if ( GUglyHackFlags & HACKFLAGS_DrawingDecal )
		return;

	//Render path
	if ( m_pPreDrawGouraud )
	{
		(this->*m_pPreDrawGouraud)(Frame,FogSurf);
	}
}

void UOpenGLRenderDevice::PostDrawGouraud( FSceneNode* Frame, FFogSurf& FogSurf )
{
	if ( GUglyHackFlags & HACKFLAGS_DrawingDecal )
		return;

	//Render path
	if ( m_pPostDrawGouraud )
	{
		(this->*m_pPostDrawGouraud)(Frame,FogSurf);
	}
}

void UOpenGLRenderDevice::DrawGouraudTriangles( const FSceneNode* Frame, const FTextureInfo& Info, FTransTexture* const InPts, INT NumPts, DWORD PolyFlags, DWORD DataFlags, FSpanBuffer* Span)
{
	FTransTexture* const Pts = MMPawnLightTris(InPts, NumPts, PolyFlags, PawnBrightness);   // MMOpenGL: brighter pawns
	GMMMeshTris += NumPts / 3;
	guard(UOpenGLRenderDevice::DrawGouraudTriangles);
	if ( MMSkyBefore(Frame) )
		return;   // MMOpenGL: the sky zone, replaced by the sky image (MM_Sky.cpp)
	if ( MMHudHidden() )
		return;   // the depth view: no HUD over it (see MMHudHidden)
	MMDevMeshLight(Pts, NumPts);

	// TODO: Evaluate removing this
	if ( NumPts < 3 )
		return;

	m_DGT = 1;
	// Render path
	if ( m_pDrawGouraudTriangles )
	{
		// Adjust PolyFlags
		UBOOL UseMaskedStorage;
		PolyFlags = FixPolyFlags(PolyFlags, UseMaskedStorage);
		if ( !(PolyFlags & PF_Modulated) )
			PolyFlags |= PF_Gouraud;
		if ( PolyFlags & PF_Translucent )
			PolyFlags &= ~PF_RenderFog;
		if ( ForceNoSmooth )
			PolyFlags |= PF_NoSmooth;
		if ( GUglyHackFlags & HACKFLAGS_NoNearZ )
			PolyFlags |= PF_NoNearZ;

		// Adjust CacheID
		FGL::FixCacheID(((FTextureInfo&)Info), UseMaskedStorage);

		// Make Surface
		FSurfaceInfo_DrawGouraudTris Surface;
		Surface.PolyFlags     = PolyFlags;
		Surface.Texture       = MMSwapFor((FTextureInfo*)&Info, UseMaskedStorage, this);
		Surface.DetailTexture = FGL::Draw::LockDetailTexture(Info);
		Surface.ClipPlaneID   = 0;
		if ( GMMLook )
			MMLookTris(Frame, InPts, NumPts);   // MMOpenGL: what is in the picture (MM_Look.cpp)

		// MMOpenGL: see MM_Draw.h
		GMMFillTriFrame = Frame; GMMFillTriPts = Pts; GMMFillTriNum = NumPts;
		MMDrawMesh(true, PolyFlags, Surface.PolyFlags,
			[&]{ (this->*m_pDrawGouraudTriangles)(Frame,Surface,Pts,NumPts,DataFlags); },
			[&]{ MMWireMeshLines(Frame, Pts, NumPts, 1, &Info); });
		GMMFillTriPts = nullptr;
	}
#if UTGLR_UT_469_BUILD
	else // Default to DrawGouraudPolygon calls when no Render Path is active
		Super::DrawGouraudTriangles( Frame, Info, Pts, NumPts, PolyFlags, DataFlags, Span);
#endif
	m_DGT = 0;

	unguardf((TEXT("%s"),RenderPathName));
}

void UOpenGLRenderDevice::DrawTileList(const FSceneNode* Frame, const FTextureInfo& Info, const FTileRect* Tiles, INT NumTiles, FSpanBuffer* Span, FLOAT Z, FPlane Color, FPlane Fog, DWORD PolyFlags)
{
#if USES_DRAW_TILE_LIST
	guard(UOpenGLRenderDevice::DrawTileList);
	if ( MMSkyBefore(Frame) )
		return;   // MMOpenGL: the sky zone, replaced by the sky image (MM_Sky.cpp)
	if ( MMHudHidden() )
		return;   // the depth view: no HUD over it (see MMHudHidden)
	FMMNoMips NoMips;

	// Adjust PolyFlags
	UBOOL UseMaskedStorage;
	PolyFlags = FixPolyFlags(PolyFlags, UseMaskedStorage) & ~(PF_Unlit|PF_TwoSided);
	PolyFlags |= PF_Gouraud; // Always buffer color

	// MMOpenGL: HUD lock - the HUD's tiles scaled up (MM_Device.cpp)
	static TArray<FTileRect> HudTiles;
	if ( MMHudScaled(Z) && NumTiles > 0 )
	{
		HudTiles.SetSize(NumTiles);
		for ( INT i = 0; i < NumTiles; i++ )
		{
			FTileRect& T = HudTiles(i);
			T = Tiles[i];
			MMHudSpan(T.X, T.XL);
			MMHudSpan(T.Y, T.YL);
		}
		Tiles = &HudTiles(0);
		PolyFlags = MMHudTextFlags(PolyFlags);
	}

	// Adjust CacheID
	FGL::FixCacheID((FTextureInfo&)Info, UseMaskedStorage);

	// Make surface
	FSurfaceInfo_DrawTile Surface;
	Surface.PolyFlags       = PolyFlags;
	*(DWORD*)&Surface.Color = FPlaneTo_RGBAClamped(&Color);
//	*(DWORD*)&Surface.Fog   = FPlaneTo_RGBAClamped(&Fog);
	Surface.Texture         = MMSwapFor((FTextureInfo*)&Info, UseMaskedStorage, this);

	// Render path (MMOpenGL: see MM_Draw.h)
	MMDrawSprite(m_pDrawTileList != nullptr, PolyFlags, Surface.PolyFlags,
		[&]{ (this->*m_pDrawTileList)(Frame,Surface,Tiles,NumTiles,Z); });

	unguardf((TEXT("%s"),RenderPathName));
#endif
}


void UOpenGLRenderDevice::ClearZ(FSceneNode* Frame)
{
	UTGLR_DEBUG_CALL_COUNT(ClearZ);
	guard(UOpenGLRenderDevice::ClearZ);

	FlushDrawBuffers();
	MMDevLogDraws(TEXT("ClearZ"), 0);

	SetBlend(PF_Occlude);
	FOpenGLBase::glClear(GL_DEPTH_BUFFER_BIT);
	MMBgClearZ();   // MMOpenGL: background layers too

	unguard;
}

void UOpenGLRenderDevice::PushHit(const BYTE* Data, INT Count) {
	guard(UOpenGLRenderDevice::PushHit);

	INT i;

	FlushDrawBuffers();

	//Add to stack
	for (i = 0; i < Count; i += 4) {
		DWORD hitName = *(DWORD *)(Data + i);
		m_gclip.PushHitName(hitName);
	}

	unguard;
}

void UOpenGLRenderDevice::PopHit(INT Count, UBOOL bForce) {
	guard(UOpenGLRenderDevice::PopHit);

	FlushDrawBuffers();

	INT i;
	bool selHit;

	//Handle hit
	selHit = m_gclip.CheckNewSelectHit();
	if (selHit || bForce) {
		size_t nHitNameBytes;

		nHitNameBytes = m_gclip.GetHitNameStackSize() * 4;
		if (nHitNameBytes <= m_HitBufSize) {
			m_gclip.GetHitNameStackValues((unsigned int *)m_HitData, nHitNameBytes / 4);
			m_HitCount = static_cast<INT>(nHitNameBytes);
		}
		else {
			m_HitCount = 0;
		}
	}

	//Remove from stack
	for (i = 0; i < Count; i += 4) {
		m_gclip.PopHitName();
	}

	unguard;
}

void UOpenGLRenderDevice::GetStats(TCHAR* Result) {
	guard(UOpenGLRenderDevice::GetStats);

	double msPerCycle = GSecondsPerCycleLong * 1000.0;
	appSprintf( // stijn: mem safety NOT OK
		Result,
		TEXT("OpenGL stats: Bind=%04.1f Image=%04.1f Complex=%04.1f Gouraud=%04.1f Tile=%04.1f"),
		msPerCycle * BindCycles,
		msPerCycle * ImageCycles,
		msPerCycle * ComplexCycles,
		msPerCycle * GouraudCycles,
		msPerCycle * TileCycles
	);

	unguard;
}

#if UTGLR_UNREAL_BUILD
void UOpenGLRenderDevice::ReadPixels(FColor* Pixels, UBOOL bGammaCorrectOutput) {
#else
void UOpenGLRenderDevice::ReadPixels(FColor* Pixels) {
#endif
	guard(UOpenGLRenderDevice::ReadPixels);

	INT x, y;
	INT SizeX, SizeY;

	SizeX = Viewport->SizeX;
	SizeY = Viewport->SizeY;

	// Read from the offscreen scene FBO when available so we get the render
	// resolution rather than the (potentially upscaled) backbuffer.
	GLuint PrevReadFBO = 0, PrevDrawFBO = 0;
	bool   ReadingFBO  = false;
	GLuint ShotFBO = 0, ShotRB = 0;   // MMOpenGL: picture-sized copy for SSAA/MSAA
	{
		INT i = Offscreen.CurrentBuffer;
		// (MMOpenGL: an upscaled target is read through the picture-sized copy below)
		if (i >= 0 && i < Offscreen.Buffers && Offscreen.RenderTarget[i].IsValid())
		{
			GLint CurrentReadFBO = 0, CurrentDrawFBO = 0;
			FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &CurrentReadFBO);
			FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &CurrentDrawFBO);
			PrevReadFBO = (GLuint)CurrentReadFBO;
			PrevDrawFBO = (GLuint)CurrentDrawFBO;
			ReadingFBO = true;

			// MMOpenGL: with SSAA the scene target is larger and with MSAA it is
			// unresolved, so reading it directly gave a quarter of the picture or the
			// previous frame. Downsample/resolve into a picture-sized buffer and read that.
			INT  Scale = Max<INT>(Offscreen.RenderTargetScale, 1);
			bool MSAA  = Offscreen.RenderTarget_MSAA[i].IsValid();
			if ( (Scale > 1 || MSAA) && FOpenGLBase::glBlitFramebuffer && FOpenGLBase::glGenRenderbuffers )
			{
				FOpenGLBase::glGenFramebuffers(1, &ShotFBO);
				FOpenGLBase::glGenRenderbuffers(1, &ShotRB);
				FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, ShotRB);
				FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER_EXT, GL_RGBA8, SizeX, SizeY);
				FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, ShotFBO);
				FOpenGLBase::glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, ShotRB);
				GLint Scissor = 0;
				FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
				if ( Scissor )
					FOpenGLBase::glDisable(GL_SCISSOR_TEST);
				INT SrcX = SizeX * Scale, SrcY = SizeY * Scale;
				// a multisampled buffer is only resolved at its own size: with
				// supersampling it is resolved into the scene's target first
				if ( MSAA && Scale > 1 )
				{
					CopyFramebuffer(Offscreen.RenderTarget_MSAA[i].FBO, Offscreen.RenderTarget[i].FBO, SrcX, SrcY, false);
					MSAA = false;
					FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, ShotFBO);
				}
				FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, MSAA ? Offscreen.RenderTarget_MSAA[i].FBO : Offscreen.RenderTarget[i].FBO);
				FOpenGLBase::glBlitFramebuffer(0, 0, SrcX, SrcY, 0, 0, SizeX, SizeY, GL_COLOR_BUFFER_BIT, (Scale > 1) ? GL_LINEAR : GL_NEAREST);
				if ( Scissor )
					FOpenGLBase::glEnable(GL_SCISSOR_TEST);
				FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, PrevDrawFBO);
				FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, ShotFBO);
			}
			else
				FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Offscreen.RenderTarget[i].FBO);
		}
	}

	FOpenGLBase::glReadPixels(0, 0, SizeX, SizeY, GL_RGBA, GL_UNSIGNED_BYTE, Pixels);

	if (ReadingFBO)
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, PrevReadFBO);
	if (ShotFBO)
	{
		FOpenGLBase::glDeleteFramebuffers(1, &ShotFBO);
		FOpenGLBase::glDeleteRenderbuffers(1, &ShotRB);
	}
	for (y = 0; y < SizeY / 2; y++) {
		for (x = 0; x < SizeX; x++) {
			DWORD& A = *(DWORD*)&Pixels[x + y * SizeX];
			DWORD& B = *(DWORD*)&Pixels[x + (SizeY - 1 - y) * SizeX];
			DWORD  T = A;
			// Swap B, R and set A=1
			A = RGBA_to_BGRA(B) | 0xFF000000; 
			B = RGBA_to_BGRA(T) | 0xFF000000;
//			Exchange(Pixels[x + y * SizeX].R, Pixels[x + (SizeY - 1 - y) * SizeX].B);
//			Exchange(Pixels[x + y * SizeX].G, Pixels[x + (SizeY - 1 - y) * SizeX].G);
//			Exchange(Pixels[x + y * SizeX].B, Pixels[x + (SizeY - 1 - y) * SizeX].R);
		}
	}

	unguard;
}

void UOpenGLRenderDevice::EndFlash()
{
	UTGLR_DEBUG_CALL_COUNT(EndFlash);
	guard(UOpenGLRenderDevice::EndFlash);

	m_shaderAlphaHUD = (ShaderAlphaHUD != 0);

	MMEndFlash();

	// stijn: Render calls EndFlash when it is done drawing the world.
	// Render path
	// (no screen flash or zone tint over an Alpha Matte frame)
	// (MMOpenGL: only with ScreenFlashes)
	if ( ScreenFlashes && !GMMMatte && ((FlashScale != FPlane(0.5f, 0.5f, 0.5f, 0.0f)) || (FlashFog != FPlane(0.0f, 0.0f, 0.0f, 0.0f))) )
	{
		if ( m_pFillScreen )
		{
			FPlane FogColor( FlashFog.X, FlashFog.Y, FlashFog.Z, 1.0f - Min(FlashScale.X * 2.0f, 1.0f));
			(this->*m_pFillScreen)( nullptr, &FogColor, PF_Highlighted);
		}
	}
	MMFillHudCopy(0);   // MMOpenGL: the frame before the weapon and HUD (MM_Fill.cpp)


	unguard;
}


void UOpenGLRenderDevice::SetBlendNoCheck(DWORD blendFlags) {
	guardSlow(UOpenGLRenderDevice::SetBlend);

	// Detect changes in the blending modes.
	DWORD Xor = m_curBlendFlags ^ blendFlags;

	//Save copy of current blend flags
	DWORD curBlendFlags = m_curBlendFlags;

	//Update main copy of current blend flags early
	m_curBlendFlags = blendFlags;

	const DWORD PF_Masked_Conditional = m_SmoothMasking ? PF_Masked : 0;
	const DWORD GL_BLEND_FLAG_BITS = PF_Translucent | PF_Modulated | PF_Highlighted | PF_AlphaBlend | PF_Masked_Conditional;
	if (Xor & GL_BLEND_FLAG_BITS) {
		if (!(blendFlags & GL_BLEND_FLAG_BITS)) {
			FOpenGLBase::glDisable(GL_BLEND);
		}
		else {
			if (!(curBlendFlags & GL_BLEND_FLAG_BITS)) {
				FOpenGLBase::glEnable(GL_BLEND);
			}
			if (blendFlags & PF_Translucent) {
				FOpenGLBase::glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);				
			}
			else if (blendFlags & PF_Modulated) {
				FOpenGLBase::glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
			}
			else if (blendFlags & PF_Highlighted) {
				FOpenGLBase::glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			}
			else if (blendFlags & (PF_AlphaBlend|PF_Masked_Conditional)) {
				FOpenGLBase::glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			}
		}
	}
	if (Xor & PF_Invisible) {
		UBOOL flag = ((blendFlags & PF_Invisible) == 0) ? GL_TRUE : GL_FALSE;
		FOpenGLBase::glColorMask(flag, flag, flag, flag);
	}
	if (Xor & PF_Occlude) {
		UBOOL flag = ((blendFlags & PF_Occlude) == 0) ? GL_FALSE : GL_TRUE;
		FOpenGLBase::glDepthMask(flag);
	}
	if (Xor & PF_NoZReject) {
		UBOOL flag = ((blendFlags & PF_NoZReject) == 0) ? GL_LEQUAL : GL_ALWAYS;
		FOpenGLBase::glDepthFunc(flag);
	}

	unguardSlow;
}

void UOpenGLRenderDevice::SetAAStateNoCheck(bool AAEnable)
{
	//Save new AA state
	m_curAAEnable = AAEnable;
	m_AASwitchCount++;

	//Set new AA state
	if (AAEnable)
		FOpenGLBase::glEnable(GL_MULTISAMPLE_ARB);
	else
		FOpenGLBase::glDisable(GL_MULTISAMPLE_ARB);
}

// TODO: This is part of rendering specification
inline DWORD UOpenGLRenderDevice::FixPolyFlags( DWORD PolyFlags, UBOOL& UseMaskedStorage)
{
	UseMaskedStorage = (PolyFlags & PF_Masked) 
		&& ((PolyFlags & PF_Translucent) || !(PolyFlags & (PF_Highlighted|PF_AlphaBlend)));

	PolyFlags &= ~PF_Clear;
	if ( PolyFlags & (PF_Translucent|PF_Highlighted|PF_AlphaBlend) )
		PolyFlags &= ~PF_Masked;
	if ( PolyFlags & PF_Translucent )
		PolyFlags &= ~(PF_Modulated|PF_Highlighted|PF_AlphaBlend);
	return PolyFlags;
}

inline void UOpenGLRenderDevice::ApplySceneNodeHack( FSceneNode* Frame)
{
#if UTGLR_USES_SCENENODE_HACK
	if ( SceneNodeHack )
	{
		if ( (Frame->X != m_sceneNodeX) || (Frame->Y != m_sceneNodeY))
		{
			m_sceneNodeHackCount++;
			SetSceneNode(Frame);
		}
	}
#endif
}




// Static variables.
INT UOpenGLRenderDevice::NumDevices = 0;
INT UOpenGLRenderDevice::LockCount  = 0;


/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
