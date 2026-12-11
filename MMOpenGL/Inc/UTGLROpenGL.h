/*=============================================================================
	OpenGL.h: Unreal OpenGL support header.
	Portions copyright 1999 Epic Games, Inc. All Rights Reserved.

	Revision history:

=============================================================================*/


//Make sure valid build config selected
#undef UTGLR_VALID_BUILD_CONFIG

#if defined(UNREAL_TOURNAMENT_OLDUNREAL) && !defined(UTGLR_UT_469_BUILD)
#define UTGLR_UT_469_BUILD 1
#endif

#if UNREAL_OLDUNREAL
#define UTGLR_UNREAL_BUILD 1
#endif

#ifdef UTGLR_UT_BUILD
#define UTGLR_VALID_BUILD_CONFIG 1
#endif
#ifdef UTGLR_UT_469_BUILD
#define UTGLR_VALID_BUILD_CONFIG 1
#endif
#ifdef UTGLR_DX_BUILD
#define UTGLR_VALID_BUILD_CONFIG 1
#endif
#ifdef UTGLR_UNREAL_BUILD
#define UTGLR_VALID_BUILD_CONFIG 1
#endif

#if !UTGLR_VALID_BUILD_CONFIG
#error Valid build config not selected.
#endif
#undef UTGLR_VALID_BUILD_CONFIG

#define UTGLR_SUPPORT_DXGI_INTEROP 0


#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#ifdef WIN32
#include <tchar.h>
#define COBJMACROS
#define INITGUID
#define CINTERFACE
#define D3D11_NO_HELPERS
#include <windows.h>
#include <d3d11.h>
#endif

//#include <map>
#pragma warning(disable : 4663)
#pragma warning(disable : 4018)
//#include <vector>

#pragma warning(disable : 4244)
#pragma warning(disable : 4245)

#pragma warning(disable : 4146)

#include "c_gclip.h"


#ifndef FORCEINLINE
#define FORCEINLINE inline
#endif

//Per-game feature switches
#if UTGLR_UT_469_BUILD
#define UTGLR_USES_SCENENODE_HACK 0
#define UTGLR_USES_ALPHABLEND 1
#define USES_AMBIENTLESS_LIGHTMAPS 1
#define USES_STATIC_BSP 1
#define USES_DRAW_TILE_LIST 1
#define USES_DISTANCE_FOG 0
#undef UTGLR_NO_APP_MALLOC
#endif

#if UTGLR_UNREAL_BUILD
#define UTGLR_USES_SCENENODE_HACK 0
#define UTGLR_USES_ALPHABLEND 1
#define USES_AMBIENTLESS_LIGHTMAPS 0
#define USES_STATIC_BSP 0
#define USES_DRAW_TILE_LIST 0
#define USES_DISTANCE_FOG 1
#undef UTGLR_NO_APP_MALLOC
#endif

#define GL_DEV 0

#if GL_DEV == 2
# define GL_ERROR_ASSERT { GLenum LocalError = FOpenGLBase::glGetError(); if(LocalError) {__debugbreak();} }
# define GL_DEV_CHECK(expr) { if(!(expr)) {__debugbreak();} }
# define GL_DEV_debugf debugf
#elif GL_DEV == 1
# define GL_ERROR_ASSERT { check(!FOpenGLBase::glGetError()); }
# define GL_DEV_CHECK(expr) { verify(expr); }
# define GL_DEV_debugf debugf
#else
# define GL_ERROR_ASSERT {}
# define GL_DEV_CHECK(expr) {}
# define GL_DEV_debugf(...) {}
#endif

//Default feature switches
#ifndef HACKFLAGS_NoNearZ
#define HACKFLAGS_NoNearZ 0x1
#endif

#ifndef UTGLR_USES_ALPHABLEND
#define UTGLR_USES_ALPHABLEND 0
#endif

#ifndef UTGLR_USES_SCENENODE_HACK
#define UTGLR_USES_SCENENODE_HACK 1
#endif

#ifndef USES_AMBIENTLESS_LIGHTMAPS
#define USES_AMBIENTLESS_LIGHTMAPS 0
#endif

#ifndef USES_STATIC_BSP
#define USES_STATIC_BSP 0
#endif

#ifndef USES_DRAW_TILE_LIST
#define USES_DRAW_TILE_LIST 0
#endif

// Declare structures for missing API's
// Reason: avoid plastering the UOpenGLRenderDevice class definition
// with #ifdef whenever possible.
#if !USES_STATIC_BSP
struct FStaticBspInfoBase;
#endif

#if !USES_DRAW_TILE_LIST
struct FTileRect;
#endif

#if !UTGLR_UNREAL_BUILD
struct FFogSurf;
#endif

// Additional SSE intrinsics (TODO: remove unused/outdated code)
#if USES_SSE_INTRINSICS
	#include <xmmintrin.h>
	#include <emmintrin.h>

	//Higor: Compilers can't do abstractions for a living, so we expand on existing intrinsics.

	//Shuffle a single (float) XMM register
	#define _mm_pshufd_ps(v,i) _mm_castsi128_ps( _mm_shuffle_epi32( _mm_castps_si128(v), i))

	//Move 8 bytes from low to high
	inline __m128i _mm_movelh_si128( __m128i xmm1, __m128i xmm2) {
		return _mm_castps_si128(_mm_movelh_ps( _mm_castsi128_ps(xmm1), _mm_castsi128_ps(xmm2)));
	}

	//Load 8 bytes onto low and high
	inline __m128 _mm_load_xyxy( const float* Data) {
		__m128 xy = _mm_loadl_pi( _mm_setzero_ps(), (const __m64*)Data);
		return _mm_movelh_ps( xy, xy);
	}

	//Load 16 bytes (no cast)
	inline __m128i _mm_loadu_si128( const int* data) {
		return _mm_loadu_si128( (const __m128i*)data);
	}

	//Multiply float and int vector (float result)
	inline __m128 _mm_mul_ps_ext( __m128 xmmF, __m128i xmmI) {
		return _mm_mul_ps( xmmF, _mm_cvtepi32_ps(xmmI));
	}

	//Multiply float and int vector (float result)
	inline __m128 _mm_mul_ps_ext( __m128i xmmI, __m128 xmmF) {
		return _mm_mul_ps( _mm_cvtepi32_ps(xmmI), xmmF);
	}
#endif

//Debug defines
//#define UTGLR_DEBUG_SHOW_CALL_COUNTS
//#define UTGLR_DEBUG_WORLD_WIREFRAME
//#define UTGLR_DEBUG_ACTOR_WIREFRAME


#ifdef UTGLR_DEBUG_SHOW_CALL_COUNTS
#define UTGLR_DEBUG_CALL_COUNT(name) \
	{ \
		static unsigned int s_c; \
		dbgPrintf("utglr: " #name " = %u\n", s_c); \
		s_c++; \
	}
#else
#define UTGLR_DEBUG_CALL_COUNT(name)
#endif

#ifdef UTGLR_DEBUG_SHOW_TEX_CONVERT_COUNTS
#define UTGLR_DEBUG_TEX_CONVERT_COUNT(name) \
	{ \
		static unsigned int s_c; \
		dbgPrintf("utglr: " #name " = %u\n", s_c); \
		s_c++; \
	}
#else
#define UTGLR_DEBUG_TEX_CONVERT_COUNT(name)
#endif


/*-----------------------------------------------------------------------------
	Globals.
-----------------------------------------------------------------------------*/

#ifdef _WIN32
#define GL_DLL ("OpenGL32.dll")
#endif


//
// Projection constants
//
constexpr FLOAT zNear = 0.5f;
constexpr FLOAT zFar  = 49152.0f;
constexpr FLOAT dA = zFar / (zFar - zNear);
constexpr FLOAT dB = zFar * zNear / ( zNear - zFar );

constexpr FLOAT Tile_Depth = ( dA + dB / 1.00f );


//
// Compare two coordinate systems
// Note: Win32 has this check optimized using 3 XMM vector comparisons
//
static inline bool SameCoords( const FCoords& A, const FCoords& B)
{
#if USES_TRAWDATA
	if ( sizeof(FCoords) == 12 * sizeof(FLOAT) )
		return TRawData<FCoords>::Equals( A, B);
#endif
	return A.Origin == B.Origin && A.XAxis == B.XAxis && A.YAxis == B.YAxis && A.ZAxis == B.ZAxis;
}


//
// For games that support it, get ZoneNumber of a surface.
//
static inline DWORD GetZoneNumber( const FSurfaceInfo& Surface)
{
#if RENDER_DEVICE_OLDUNREAL >= 469
	return Surface.Zone->Region.ZoneNumber;
#else
	return 0;
#endif
}


//
// Stream data into a buffer, modifies pointer.
// Note: Compiler will optimize out writes to Stream pointer if code has no branches.
//
template <class P> static inline void StreamData( P&& Data, void*& Stream)
{
	*(P*)Stream = Data;
	((BYTE*&)Stream) += sizeof(Data);
}


/*-----------------------------------------------------------------------------
	OpenGLDrv.
-----------------------------------------------------------------------------*/

class FOpenGLBase;
class  FOpenGL3;
class  FOpenGL45;
class FOpenGLTexture;
#include "MM_Shared.h"

// MMOpenGL is this renderer built as a package of its own, so it can
// sit next to OpenGLDrv. Its class is UMMOpenGLRenderDevice; the code
// keeps the stock name, so it stays comparable with OpenGLDrv line for line.
// Only DECLARE_CLASS and IMPLEMENT_CLASS use the real name.
#define UOpenGLRenderDevice UMMOpenGLRenderDevice

class UOpenGLRenderDevice;
struct FPendingTexture;
struct FTextureUploadState;

namespace FGL
{
	namespace Draw
	{
		class Command;
		class CommandChain;
	};
	namespace DrawBuffer
	{
		struct FBase;
	};
};



// Utils
#include "DataWrapper.h"
#include "FFreeIndexList.h"
#include "TArrayExt.h"
#include "TMapExt.h"
#include "TemplateQueue.h"
#include "FCharWriter.h"

// Render model
#include "OpenGL_Color.h"
#include "OpenGL_SurfaceModel.h"
#include "OpenGL_SamplerModel.h"
#include "OpenGL_ProgramModel.h"
#include "OpenGL_CacheID.h"
#include "OpenGL_Primitives.h"

// Render interface
#include "FOpenGLBase.h"
#include "FOpenGLUniform.h"
#include "FOpenGLTexture.h"
#include "FOpenGLRenderTarget.h"
#include "FOpenGLDistanceFogParams.h"
#include "FOpenGLBase_Inlines.h"
#include "OpenGL_UBO.h"
#include "OpenGL_VBO.h"

#include "OpenGL_PalettePool.h"
#include "OpenGL_TexturePool.h"
#include "OpenGL_DrawCommand.h"

// VBO BspNode to surface mapping
struct FBspNodeVBOMapping
{
	INT VertexStart;
	INT VertexCount;
};


#ifdef _WIN32
typedef struct
{
	INT NewColorBytes;
	// TODO: Specify Context profile here (?)
} InitARBPixelFormatWndProcParams_t;
#endif

enum EColorCorrectionMode
{
	CC_InShader,
	CC_UseFramebuffer,
};

//PolyFlags extension
enum EPolyFlagsExt
{
	// Unused bits that can be repurposed
	PF_Clear         = PF_SpecialLit|PF_Memorized|PF_Portal|PF_NoMerge|PF_LowShadowDetail|PF_HighShadowDetail,

	// Repurposed polyflags
	PF_AlphaHack     = PF_NoMerge,
	PF_NoZReject     = PF_Memorized,
	PF_NoNearZ       = PF_Portal,
	PF_HudCrisp      = PF_HighShadowDetail,   // MMOpenGL: HUD lock, crisp scaling (MMHudFlags)
	PF_HudText       = PF_LowShadowDetail,    // MMOpenGL: HUD lock, text with smoothed edges (MMHudTextFlags)
#if !UTGLR_USES_ALPHABLEND
	PF_AlphaBlend    = 0,
#endif

	// PolyFlags that impact texture object state
	PF_Dynamic       = PF_NoSmooth,

	// PolyFlags that are not compatible with multi-buffering
	PF_NoMultiBuffering = PF_Translucent|PF_AlphaBlend|PF_Highlighted|PF_Modulated,
};

//Render path modes
enum EContextType
{
	CONTEXTTYPE_DETECT = 0,
	CONTEXTTYPE_GL1,
	CONTEXTTYPE_GL3,
	CONTEXTTYPE_GL4,
	CONTEXTTYPE_GLES,

	CONTEXTTYPE_MAX,
};

//Render target types
enum ERenderTarget
{
	RENDERTARGET_System,
	RENDERTARGET_Swapchain,
	RENDERTARGET_Offscreen,
	RENDERTARGET_Offscreen_MSAA,
};

// Anti-alias modes
enum EAntiAliasingMethod
{
	AA_None,
	AA_MSAA,
	AA_CMAA_Intel,
	AA_CMAA2,
};

//Color modes for framebuffers
enum EFramebufferBpc
{
	FB_BPC_8bit,
	FB_BPC_10bit,
	FB_BPC_16bit,

	FB_BPC_MAX
};

//Draw buffering mode
enum EDrawBufferMode
{
	DRAWBUFFER_GouraudPolygon     = 1 <<  0,
	DRAWBUFFER_Line               = 1 <<  1,
	DRAWBUFFER_Quad               = 1 <<  2,
	DRAWBUFFER_ComplexSurface     = 1 <<  3,
	DRAWBUFFER_ComplexSurfaceVBO  = 1 <<  4,
	DRAWBUFFER_Decal              = 1 <<  5,

	DRAWBUFFER_CommandBuffer      = 1 << 31, // This is a command buffer, always exec draws

	DRAWBUFFER_ALL                = 0xFFFFFFFF,
};

#include "OpenGL_DrawBuffer.h"

//
// An OpenGL rendering device attached to a viewport.
//
#if RENDER_DEVICE_OLDUNREAL == 469
class UOpenGLRenderDevice : public URenderDeviceOldUnreal469 {
	DECLARE_CLASS(UMMOpenGLRenderDevice, URenderDeviceOldUnreal469, CLASS_Config, MMOpenGL)
#else
class UOpenGLRenderDevice : public URenderDevice {
	DECLARE_CLASS(UMMOpenGLRenderDevice, URenderDevice, CLASS_Config, MMOpenGL)
#endif



	//Debug print function
	int dbgPrintf(const char *format, ...);

	//Debug bits
	DWORD m_debugBits;
	inline bool FASTCALL DebugBit(DWORD debugBit) {
		return ((m_debugBits & debugBit) != 0);
	}
	enum {
		DEBUG_BIT_BASIC		= 0x00000001,
		DEBUG_BIT_GL_ERROR	= 0x00000002,
		DEBUG_BIT_ANY		= 0xFFFFFFFF
	};

	// Conflict resolution for other engines
	#if RENDER_DEVICE_OLDUNREAL == 469
		//..
	#else
		static constexpr UBOOL UseLightmapAtlas = 0;
	#endif

	FLOAT m_csUDot;
	FLOAT m_csVDot;

	UBOOL WasFullscreen;

	bool m_prevSwapBuffersStatus;

	// Resource pooling systems
	static FGL::FPalettePool PalettePool;
	static FGL::FTexturePool TexturePool;

	TArray<FPlane> Modes;

	//Use UViewport* in URenderDevice
	//UViewport* Viewport;


	// Timing.
	DWORD BindCycles, ImageCycles, ComplexCycles, GouraudCycles, TileCycles;

	DWORD m_AASwitchCount;
	DWORD m_sceneNodeCount;
#if UTGLR_USES_SCENENODE_HACK
	DWORD m_sceneNodeHackCount;
#endif

	BYTE ContextType;
	BYTE SelectedContextType;
	BYTE m_padding0;
	BYTE m_padding1;
	static DWORD GetContextType();
	bool DetectContextType( DWORD PreferredContextType);

	FLOAT LODBias;
	BYTE ColorCorrectionMode;
	BYTE FramebufferBpc;
	BYTE AntiAliasingMode;
	BYTE m_padding3;
	FLOAT GammaOffset;
	FLOAT GammaOffsetRed;
	FLOAT GammaOffsetGreen;
	FLOAT GammaOffsetBlue;
	UBOOL GammaCorrectScreenshots;
	UBOOL OneXBlending;
	INT MaxAnisotropy;
	INT RefreshRate;
	UBOOL AlwaysMipmap;
	UBOOL UsePrecache;
	UBOOL UseHDTextures;
	UBOOL ForceNoSmooth;
	INT DetailMax;
#if UNREAL_OLDUNREAL
	UBOOL UseVSync;
#endif
	UBOOL ShaderAlphaHUD;
	UBOOL UseDrawGouraud469;
	UBOOL UseStaticGeometry;
#if !UNREAL_OLDUNREAL
	INT SwapInterval;
#endif
#if UTGLR_USES_SCENENODE_HACK
	UBOOL SceneNodeHack;
#endif

	INT NumAASamples;
	UBOOL NoAATiles;

	FColor SurfaceSelectionColor;

	// stijn: GL on DXGI support
#if UTGLR_SUPPORT_DXGI_INTEROP
	UBOOL UseLowLatencySwapchain;
	ID3D11DeviceContext* D3DContext;
	IDXGISwapChain* DXGISwapChain;

	ID3D11Device* D3DDevice;
	HANDLE D3DDeviceInteropHandle;

	ID3D11RenderTargetView* D3DColorView;
	HANDLE D3DColorViewInteropHandle;

	ID3D11DepthStencilView* D3DDepthStencilView;
	HANDLE D3DDepthStencilViewInteropHandle;
#endif

	// Shader config
	UBOOL SmoothMasking;
	UBOOL m_SmoothMasking;

	UBOOL PreferDedicatedGPU;

	//Previous lock variables
	//Used to detect changes in settings
	BITFIELD PL_DetailTextures;
	UBOOL PL_ForceNoSmooth;
	UBOOL PL_AlwaysMipmap;
	INT PL_MaxAnisotropy;
	FLOAT PL_LODBias;
	INT PL_DetailMax;
	FLOAT PL_ShaderBrightness;

	DWORD m_numDepthBits;

	INT m_rpPassCount;
	INT m_rpTMUnits;
	bool m_rpForceSingle;
	bool m_rpMasked;
	bool m_rpSetDepthEqual;
	bool m_padding_2;

	// Hit info.
	BYTE* m_HitData;
	INT* m_HitSize;
	INT m_HitBufSize;
	INT m_HitCount;
	CGClip m_gclip;


	DWORD m_currentFrameCount;

	// Lock variables.
	FPlane FlashScale, FlashFog;
	FLOAT m_RProjZ, m_Aspect;
	FLOAT m_RFX2, m_RFY2;
	GLdouble m_NearClip[4];
#if UTGLR_USES_SCENENODE_HACK
	INT m_sceneNodeX, m_sceneNodeY;
#endif

	bool m_usingAA;
	bool m_curAAEnable;
	bool m_defAAEnable;

	enum {
		PF2_NEAR_Z_RANGE_HACK   = 0x01,
		PF2_SHADER_ALPHA_HUD    = 0x02
	};
	DWORD m_curBlendFlags;
	DWORD m_curPolyFlags;
	DWORD m_shaderAlphaHUD;

	// Static variables.
	static const TCHAR* g_pSection;
	static INT NumDevices;
	static INT LockCount;

	// FOpenGLBase initializator proxies.
	typedef bool (*InitGLProc)();
	static bool InitGL3();
//	static bool InitGL4();
//	static bool InitGLES();

	FOpenGLBase* GL;
	typedef UBOOL (UOpenGLRenderDevice::*SetGLProc)( void* Window);
	static SetGLProc SetGL[CONTEXTTYPE_MAX];
	UBOOL SetGLError( void* Window) { return false; }
	UBOOL SetGL3( void* Window);


	// UObject interface.
	void StaticConstructor();


	// Implementation.
	void FASTCALL SC_AddBoolConfigParam(DWORD BitMaskOffset, const TCHAR *pName, UBOOL &param, ECppProperty EC_CppProperty, INT InOffset, UBOOL defaultValue);
	void FASTCALL SC_AddIntConfigParam(const TCHAR *pName, INT &param, ECppProperty EC_CppProperty, INT InOffset, INT defaultValue);
	void FASTCALL SC_AddFloatConfigParam(const TCHAR *pName, FLOAT &param, ECppProperty EC_CppProperty, INT InOffset, FLOAT defaultValue);
	void FASTCALL SC_AddByteConfigParam(const TCHAR *pName, BYTE &param, ECppProperty EC_CppProperty, INT InOffset, BYTE defaultValue, UEnum* Enum=nullptr);

	void FASTCALL DbgPrintInitParam(const char *pName, INT value);
	void FASTCALL DbgPrintInitParam(const char *pName, FLOAT value);

	static bool FASTCALL IsGLExtensionSupported(const char *pExtensionsString, const char *pExtensionName);

	UBOOL FailedInitf(const TCHAR* Fmt, ...);
	void Exit();
	void ShutdownAfterError();

	UBOOL SetRes(INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen);
	void UnsetRes();

	void CheckGLErrorFlag(const TCHAR *pTag);

	void UpdateStateLocks();
	void ConfigValidate_RequiredExtensions(void);
	void ConfigValidate_Main(void);

#ifdef _WIN32
	void FASTCALL SetBasicPixelFormat(INT NewColorBytes);
	bool FASTCALL SetPixelFormat(INT NewColorBytes);
#endif


#ifndef __UNIX__
	void PrintFormat(HDC hDC, INT nPixelFormat) {
		guard(UOpenGlRenderDevice::PrintFormat);
		FString Flags;
		PIXELFORMATDESCRIPTOR pfd;
		DescribePixelFormat(hDC, nPixelFormat, sizeof(pfd), &pfd);
		if (pfd.dwFlags & PFD_DRAW_TO_WINDOW) Flags += TEXT(" PFD_DRAW_TO_WINDOW");
		if (pfd.dwFlags & PFD_DRAW_TO_BITMAP) Flags += TEXT(" PFD_DRAW_TO_BITMAP");
		if (pfd.dwFlags & PFD_SUPPORT_GDI) Flags += TEXT(" PFD_SUPPORT_GDI");
		if (pfd.dwFlags & PFD_SUPPORT_OPENGL) Flags += TEXT(" PFD_SUPPORT_OPENGL");
		if (pfd.dwFlags & PFD_GENERIC_ACCELERATED) Flags += TEXT(" PFD_GENERIC_ACCELERATED");
		if (pfd.dwFlags & PFD_GENERIC_FORMAT) Flags += TEXT(" PFD_GENERIC_FORMAT");
		if (pfd.dwFlags & PFD_NEED_PALETTE) Flags += TEXT(" PFD_NEED_PALETTE");
		if (pfd.dwFlags & PFD_NEED_SYSTEM_PALETTE) Flags += TEXT(" PFD_NEED_SYSTEM_PALETTE");
		if (pfd.dwFlags & PFD_DOUBLEBUFFER) Flags += TEXT(" PFD_DOUBLEBUFFER");
		if (pfd.dwFlags & PFD_STEREO) Flags += TEXT(" PFD_STEREO");
		if (pfd.dwFlags & PFD_SWAP_LAYER_BUFFERS) Flags += TEXT("PFD_SWAP_LAYER_BUFFERS");
		debugf(NAME_Init, TEXT("Pixel format %i:"), nPixelFormat);
		debugf(NAME_Init, TEXT("   Flags:%s"), *Flags);
		debugf(NAME_Init, TEXT("   Pixel Type: %i"), pfd.iPixelType);
		debugf(NAME_Init, TEXT("   Bits: Color=%i R=%i G=%i B=%i A=%i"), pfd.cColorBits, pfd.cRedBits, pfd.cGreenBits, pfd.cBlueBits, pfd.cAlphaBits);
		debugf(NAME_Init, TEXT("   Bits: Accum=%i Depth=%i Stencil=%i"), pfd.cAccumBits, pfd.cDepthBits, pfd.cStencilBits);
		unguard;
	}
#endif

	UBOOL Init(UViewport* InViewport, INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen);

	static QSORT_RETURN CDECL CompareRes(const FPlane* A, const FPlane* B) {
		return (QSORT_RETURN) (((A->X - B->X) != 0.0f) ? (A->X - B->X) : (A->Y - B->Y));
	}

	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);

	/*-------------------------------------------------------------------------
		MMOpenGL (MM_*.cpp; see DEVELOPERS.md).
	-------------------------------------------------------------------------*/

	// Config.
	UBOOL KeepDesktopMode;       // no display mode switch when the desktop already matches
	BYTE  GammaMode;             // 0 Competitive (curve only, as Vulkan and D3D11), 1 OpenGL (stock: scale, then curve), 2 Balanced (half OpenGL's, half Competitive's)
	INT   MeshDetail;            // meshes at full detail: 0 off, 1 pawns and what they carry, 2 every mesh (MM_ActorHook.cpp)
	FLOAT PawnBrightness;        // pawns and what they carry lit this many times brighter (MM_ActorHook.cpp)
	UBOOL DemoPauseMouse;        // in a window, the mouse stays with a paused demo (MM_Time.cpp)
	UBOOL ScreenFlashes;         // the view's flashes (hits, pickups, firing) and its zone's colour (water, slime, lava) over the world
	INT   SSAAFactor;            // supersampling, the scale per axis: 1 off, 2-4 (3 and 4 need the GL3 path); with any AntiAliasingMode
	FLOAT FrameLimit;            // paced frame limiter, frames per second, 0 off
	INT   MaxFramesQueued;       // frames the graphics card may still be working on when the next one starts (0 = the driver decides, 1 by default): MM_Time.cpp
	INT   TexturesFollowGameSpeed;   // animated textures follow game speed outside takes too
	FLOAT GradeExposure, GradeContrast, GradeSaturation, GradeVibrance, GradeTemperature, GradeTint;
	FLOAT GradeFilterR, GradeFilterG, GradeFilterB;   // 0-255 each; 255,255,255 is none
	INT   BloomOn, BloomBlend, Bloom2Blend, Bloom3Blend;   // a layer's blend: 0 screen, 1 add, 2 light
	INT   BloomSource, Bloom2Source, Bloom3Source;         // what a layer glows from: 0 everything, 1 world, 2 meshes, 3 sprites
	FLOAT BloomIntensity, BloomThreshold, BloomSoftness, BloomRadius, BloomAnamorphic, BloomRolloff, BloomTintR, BloomTintG, BloomTintB;
	INT   Bloom1On, Bloom2On, Bloom3On;    // each glow layer on or off; the ones on are added together
	FLOAT Bloom2Intensity, Bloom2Threshold, Bloom2Softness, Bloom2Radius, Bloom2Anamorphic, Bloom2TintR, Bloom2TintG, Bloom2TintB;
	FLOAT Bloom3Intensity, Bloom3Threshold, Bloom3Softness, Bloom3Radius, Bloom3Anamorphic, Bloom3TintR, Bloom3TintG, Bloom3TintB;
	FStringNoInit CapturePath;   // takes go to CapturePath\CaptureN
	UBOOL SpriteNoStack;         // translucent sprites over each other do not add up (MM_Sprites.cpp)
	UBOOL DXGIPresent;           // frames to the screen through a DXGI flip-model swap chain, Windows (MM_Present.cpp)
	UBOOL NoteOn;                // MOVIENOTE's text drawn at all
	FLOAT NoteScale;             // MOVIENOTE's text size, 0.5-2 (1: a 50th of the window's height; 0.7 by default)
	FLOAT NoteTop;               // MOVIENOTE's top, percent of the window's height from the top
	FStringNoInit LiveOptions;   // MOVIEREC's and MOVIELIVE's options (UTMovieMaker keeps them)
	FStringNoInit DemoRecordCommand;   // MOVIEREC while a demo plays (UTMovieMaker's take)
	BYTE  CaptureFormat;         // MMCap::EFormat
	INT   CaptureQuality;        // JPG quality 1-100
	INT   CaptureThreads;        // encoder threads, 0 = cores - 1
	INT   CaptureQueue;          // frames queued before MOVIESHOT blocks
	INT   CaptureMinFreeMB;      // stop the take below this much free disk
	FLOAT CaptureDepthRange;     // depth map: black at the camera, white at this distance (MOVIEDEPTHSET WHITE=NEAR turns it round)
	INT   SkyOn;                 // the sky replaced by SkyImage (MM_Sky.cpp)
	FStringNoInit SkyImage;      // a panorama (equirectangular): EXR, HDR, PNG, JPG, TGA, BMP, PSD, GIF, QOI
	FLOAT SkyExposure, SkyContrast, SkySaturation, SkyRotation, SkyRolloff, SkyTintR, SkyTintG, SkyTintB;

	bool  m_changedDisplayMode;  // SetRes changed the mode and must restore it
	GLuint MMBgMain;

	// Hooks called from the stock functions (MM_Device.cpp).
	void  MMStaticConstructor();
	void  MMConfigUpgrade(TMultiMap<FString,FString>* Section);
	bool  MMDesktopModeMatches(INT NewX, INT NewY);
	UBOOL MMExec(const TCHAR* Cmd, FOutputDevice& Ar);
	void  MMLockResolution(BYTE* InHitData);
	void  MMLockFrame(BYTE* InHitData);
	void  MMPauseMouseFrame();
	void  MMSceneNodeBegin(FSceneNode* Frame);
	UBOOL MMSkyWanted();
	UBOOL MMSkyBefore(const FSceneNode* Frame);
	void  MMSkyDraw(FSceneNode* Frame);
	UBOOL MMSkyExec(const TCHAR* Cmd, FOutputDevice& Ar);
	UBOOL MMNoteExec(const TCHAR* Cmd, FOutputDevice& Ar);
	void  MMNoteDraw();
	void  MMNoteFree();
	void  MMSceneNodeEnd(FSceneNode* Frame);
	void  MMUnlockFrame();
	void  MMEndFlash();
	UBOOL MMResBlitPrepare();    // final blit (MM_Display.cpp)
	void  MMResBlitViewport();
	void  MMResBlitCapture();

	// Drawing one primitive into the frame and layers (MM_Draw.h).
	template<class FDraw, class FCollect, class FQueue> void MMDrawWorld(bool bPath, FSceneNode* Frame, DWORD OrigFlags, DWORD& SurfFlags, FDraw Draw, FCollect Collect, FQueue Queue);
	template<class FDraw, class FLines> void MMDrawMesh(bool bPath, const FTextureInfo& Info, DWORD PolyFlags, DWORD& SurfFlags, FDraw Draw, FLines Lines);
	template<class FDraw, class FLines> void MMDrawMeshWire(bool bPath, INT Kind, INT Wire, FDraw& Draw, FLines& Lines);
	template<class FDraw> void MMDrawSprite(bool bPath, DWORD PolyFlags, DWORD& SurfFlags, FDraw Draw);

	// Clock and pacing (MM_Time.cpp).
	void  MMTimeSetup();
	void  MMTimeTexture();
	void  MMTimePace();
	void  MMQueueAfterSwap();    // the frame-queue limit, after the swap (MM_Time.cpp)
	void  MMPresentFrame();      // the present test and the presentation note (MM_Time.cpp)
	UBOOL MMPresentWanted();     // DXGI presentation (MM_Present.cpp)
	void  MMPresentPrepare();
	UBOOL MMPresentShow();
	void  MMPresentStop();
	void  MMTimeExit();
	UBOOL MMTimeExec(const TCHAR* Cmd, FOutputDevice& Ar);

	// Grade and bloom (MM_Grade.cpp, MM_Bloom.cpp).
	void   MMGradeParams(FPlane& A, FPlane& B, FPlane& C);
	UBOOL  MMBloomWanted();
	void   MMSpriteBegin();
	void   MMSpriteRoute(DWORD PolyFlags);
	void   MMSpriteEnd();
	void   MMBloomSpriteLayer(GLuint LayerTex, GLuint SumTex, INT W, INT H, GLuint Target);
	void   MMBloomComposite(const GLuint* Glow, const INT* Blend);
	void   MMBloomParams(FPlane& A);
	GLuint MMBloomRun(GLuint SceneTex, INT W, INT H, INT Ly);
	GLuint MMBloomMasked(INT Kind, INT W, INT H);
	void   MMBloomFrame();
	UBOOL  MMXRayExec(const TCHAR* Cmd, FOutputDevice& Ar);
	void   MMBloomTag(INT Kind);
	void   MMBloomTagEnd();
	void   MMHudOnTop(INT Kind);
	UBOOL  MMBloomTagPre(DWORD PolyFlags);
	void   MMBloomTagBright(UBOOL bOn);
	GLuint MMBloomShrink(GLuint SceneTex, INT W, INT H, INT N, INT K);
	void   MMBloomExit();
	void   MMBloomScene();

	// Capture and depth (MM_Capture.cpp).
	void  MMCaptureFrame();
	void  MMCaptureDepth();
	GLuint MMDepthReadFrom(INT SizeX, INT SizeY, GLint Scissor);
	UBOOL MMDepthReadNow(float* Out, INT SizeX, INT SizeY);
	MMCap::FDepthParams MMDepthParams();
	void  MMDepthView();
	void  MMDepthPoint();
	UBOOL MMHudHidden();
	UBOOL MMDepthWeapon();
	void  MMCaptureBg();
	void  MMCaptureDepthCommit();
	void  MMCaptureDepthSave(INT FrameNo);
	UBOOL MMCaptureAccum(const TCHAR* Pass, FString& Error, FLOAT Weight = 1.0f, UBOOL bMatte = 0, UBOOL bNoSave = 0, UBOOL bWire = 0);
	UBOOL MMCaptureShot(const TCHAR* Pass, INT FrameNo, FString& Error, UBOOL bDepth = 0, FLOAT Weight = 1.0f, UBOOL bMatte = 0, UBOOL bNoSave = 0, UBOOL bWire = 0);
	UBOOL MMCaptureBegin(FString& Reply, const TCHAR* Options = TEXT(""));
	UBOOL MMCaptureEnd(FString& Reply);
	void  MMCaptureExit();
	UBOOL MMCaptureExec(const TCHAR* Cmd, FOutputDevice& Ar);
	void  MMLiveFrame(INT SizeX, INT SizeY);
	UBOOL MMLiveAdvance(UBOOL bWait, FString& Error);
	UBOOL MMLiveStart(const TCHAR* Options, FString& Reply);
	void  MMLiveStop(const TCHAR* Why, FString& Reply, UBOOL bNote);
	UBOOL MMLiveExec(const TCHAR* Cmd, FOutputDevice& Ar);

	// Wireframe (MM_Wire.cpp). Kinds: 0 world, 1 mesh/decal, 2 sprite,
	// 3 first-person weapon, 4 player. See MMWireBegin for the return codes.
	INT   MMWireBegin(INT Kind, DWORD PolyFlags = 0);
	INT   MMWireDecide(INT Kind, DWORD PolyFlags);   // its wireframe part, shared with MMD3D11
	void  MMHudLockFrame();
	UBOOL MMHudScaled(FLOAT Z);
	DWORD MMHudFlags(DWORD PolyFlags);
	DWORD MMHudTextFlags(DWORD PolyFlags);
	INT   MMMeshKind(const FTextureInfo& Info);
	void  MMWireFrameBegin(FSceneNode* Frame);
	void  MMWireCollect(FSceneNode* Frame, FSurfaceInfo& Surface, FSurfaceFacet& Facet);
	void  MMWireFlush();
	void  MMWireSecond();
	void  MMWireSet(UBOOL bLine, INT Colour, UBOOL bOffset);
	void  MMWireEnd();
	void  MMWireMeshLines(const FSceneNode* Frame, const FTransTexture* Pts, INT NumPts, UBOOL bTriangles, const FTextureInfo* Info = nullptr);

	// Background layers (MM_Background.cpp, MM_Matte.cpp, MM_Fill.cpp).
	UBOOL MMBgBind(INT L);
	void  MMBgUnbind();
	void  MMBgClearZ();
	UBOOL MMBgQueueOk(INT L, DWORD PolyFlags);
	void  MMBgQueueFacet(INT L, FSurfaceFacet& Facet, const FPlane& C);
	void  MMBgQueueTris(INT L, const FSceneNode* Frame, const FTransTexture* Pts, INT NumPts, DWORD PolyFlags, const FPlane& C);
	void  MMBgFlushBatch(INT L);
	void  MMBgFlushBatches(UBOOL bEnd = 0);
	void  MMWireStateBack();
	INT   MMWireBgWorldMode(FSceneNode* Frame, DWORD PolyFlags);
	UBOOL MMMatteBgFlat(FPlane& C);
	UBOOL MMMatteBgWant(INT Kind, DWORD PolyFlags);
	void  MMMatteBgBegin(DWORD PolyFlags);
	void  MMMatteBgEnd();
	UBOOL MMWireBgBegin(DWORD PolyFlags = 0);
	void  MMWireBgEnd();
	INT   MMFillBgBegin(INT Kind, DWORD PolyFlags, UBOOL bCanQueue);
	void  MMFillQueueFacet(FSurfaceFacet& Facet);
	void  MMFillQueueTris(DWORD PolyFlags);
	void  MMFillFlush();
	void  MMFillHudCopy(INT i);
	void  MMFillBgEnd();
	void Lock(FPlane InFlashScale, FPlane InFlashFog, FPlane ScreenClear, DWORD RenderLockFlags, BYTE* InHitData, INT* InHitSize);
	void SetSceneNode(FSceneNode* Frame);
	void Unlock(UBOOL Blit);
	void Flush(UBOOL AllowPrecache);

	void DrawComplexSurface(FSceneNode* Frame, FSurfaceInfo& Surface, FSurfaceFacet& Facet);
	void DrawGouraudPolygon(FSceneNode* Frame, FTextureInfo& Info, FTransTexture** Pts, INT NumPts, DWORD PolyFlags, FSpanBuffer* Span);
	void DrawTile(FSceneNode* Frame, FTextureInfo& Info, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, class FSpanBuffer* Span, FLOAT Z, FPlane Color, FPlane Fog, DWORD PolyFlags);
	void Draw3DLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DPoint(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z);

	void ClearZ(FSceneNode* Frame);
	void PushHit(const BYTE* Data, INT Count);
	void PopHit(INT Count, UBOOL bForce);
	void GetStats(TCHAR* Result);
#if UTGLR_UNREAL_BUILD
	void ReadPixels(FColor* Pixels, UBOOL bGammaCorrectOutput);
#else
	void ReadPixels(FColor* Pixels);
#endif
	void EndFlash();
	void PrecacheTexture(FTextureInfo& Info, DWORD PolyFlags);

	// Unreal 227 extended interface
	void PreDrawGouraud(FSceneNode* Frame, FFogSurf& FogSurf);
	void PostDrawGouraud(FSceneNode* Frame, FFogSurf& FogSurf);

	// OldUnreal UT extended interface
	void DrawGouraudTriangles(const FSceneNode* Frame, const FTextureInfo& Info, FTransTexture* const Pts, INT NumPts, DWORD PolyFlags, DWORD DataFlags, FSpanBuffer* Span) ;
	UBOOL SupportsTextureFormat(ETextureFormat Format);
	void UpdateTextureRect( FTextureInfo& Info, INT U, INT V, INT UL, INT VL);

	void SetStaticBsp( struct FStaticBspInfoBase& StaticBspInfo);
//	void DrawStaticBspNode( INT iNode, FSurfaceInfo& Surface) {};
//	void DrawStaticBspSurf( INT iSurf, FSurfaceInfo& Surface) {};
	void DrawTileList(const FSceneNode* Frame, const FTextureInfo& Info, const FTileRect* Tiles, INT NumTiles, FSpanBuffer* Span, FLOAT Z, FPlane Color, FPlane Fog, DWORD PolyFlags);

	// General operations
	DWORD FixPolyFlags( DWORD PolyFlags, UBOOL& UseMaskedStorage); // Inline defined in OpenGL.cpp
	void ApplySceneNodeHack( FSceneNode* Frame); // Inline defined in OpenGL.cpp


	// Draw Mode procs.
	void (UOpenGLRenderDevice::*m_pDrawComplexSurface)(FSceneNode*,FSurfaceInfo_DrawComplex&,FSurfaceFacet&);
	void (UOpenGLRenderDevice::*m_pDrawGouraudPolygon)(FSceneNode*,FSurfaceInfo_DrawGouraud&,FTransTexture**,INT);
	void (UOpenGLRenderDevice::*m_pDrawTile)(FSceneNode*,FSurfaceInfo_DrawTile&,FLOAT,FLOAT,FLOAT,FLOAT,FLOAT,FLOAT,FLOAT,FLOAT,FLOAT);
	void (UOpenGLRenderDevice::*m_pDraw3DLine)(FSceneNode*,FPlane&,DWORD,FVector,FVector);
	void (UOpenGLRenderDevice::*m_pDraw2DLine)(FSceneNode*,FPlane&,DWORD,FVector,FVector);
	void (UOpenGLRenderDevice::*m_pDraw2DPoint)(FSceneNode*,FPlane&,DWORD,FLOAT,FLOAT,FLOAT,FLOAT,FLOAT);
	void (UOpenGLRenderDevice::*m_pDrawGouraudTriangles)(const FSceneNode*,FSurfaceInfo_DrawGouraudTris&,FTransTexture* const,INT,DWORD);
	void (UOpenGLRenderDevice::*m_pDrawTileList)(const FSceneNode*,FSurfaceInfo_DrawTile&,const FTileRect*,INT,FLOAT);
	void (UOpenGLRenderDevice::*m_pSetSceneNode)(FSceneNode*);
	void (UOpenGLRenderDevice::*m_pFillScreen)(const FOpenGLTexture* Texture, const FPlane* Color, DWORD PolyFlags);
	void (UOpenGLRenderDevice::*m_pPreDrawGouraud)(FSceneNode* Frame, FFogSurf& FogSurf);
	void (UOpenGLRenderDevice::*m_pPostDrawGouraud)(FSceneNode* Frame, FFogSurf& FogSurf);
	void (UOpenGLRenderDevice::*m_pFlushDrawBuffers)(DWORD BuffersToFlush);
	void (UOpenGLRenderDevice::*m_pBlitFramebuffer)();

	// Hit testing
	void DrawComplexSurface_HitTesting(FSceneNode* Frame, FSurfaceInfo_DrawComplex& Surface, FSurfaceFacet& Facet);
	void DrawGouraudPolygon_HitTesting(FSceneNode* Frame, FSurfaceInfo_DrawGouraud& Surface, FTransTexture** Pts, INT NumPts);
	void DrawTile_HitTesting(FSceneNode* Frame, FSurfaceInfo_DrawTile& Surface, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z);
	void Draw3DLine_HitTesting(FSceneNode* Frame, FPlane& Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DLine_HitTesting(FSceneNode* Frame, FPlane& Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DPoint_HitTesting(FSceneNode* Frame, FPlane& Color, DWORD LineFlags, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z);
	// TODO: DrawGouraudTriangles
	void SetSceneNode_HitTesting(FSceneNode* Frame);

	// GLSL3
	void DrawComplexSurface_GLSL3(FSceneNode* Frame, FSurfaceInfo_DrawComplex& Surface, FSurfaceFacet& Facet);
	void DrawGouraudPolygon_GLSL3(FSceneNode* Frame, FSurfaceInfo_DrawGouraud& Surface, FTransTexture** Pts, INT NumPts);
	void DrawTile_GLSL3(FSceneNode* Frame, FSurfaceInfo_DrawTile& Surface, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z);
	void DrawTileCompute_GLSL3(FSceneNode* Frame, FSurfaceInfo_DrawTile& Surface, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z);
	void Draw3DLine_GLSL3(FSceneNode* Frame, FPlane& Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DLine_GLSL3(FSceneNode* Frame, FPlane& Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DPoint_GLSL3(FSceneNode* Frame, FPlane& Color, DWORD LineFlags, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z);
	void PreDrawGouraud_GLSL3(FSceneNode* Frame, FFogSurf& FogSurf);
	void PostDrawGouraud_GLSL3(FSceneNode* Frame, FFogSurf& FogSurf);
	void DrawGouraudTriangles_GLSL3(const FSceneNode* Frame, FSurfaceInfo_DrawGouraudTris& Surface, FTransTexture* const Pts, INT NumPts, DWORD DataFlags);
	void DrawTileList_GLSL3(const FSceneNode* Frame, FSurfaceInfo_DrawTile& Surface, const FTileRect* TileList, INT TileCount, FLOAT Z);
	void DrawTileListCompute_GLSL3(const FSceneNode* Frame, FSurfaceInfo_DrawTile& Surface, const FTileRect* TileList, INT TileCount, FLOAT Z);
	void SetSceneNode_GLSL3(FSceneNode* Frame);
	void FillScreen_GLSL3(const FOpenGLTexture* Texture, const FPlane* Color, DWORD PolyFlags);
	void BlitFramebuffer_GLSL3();

	//
	// General internal states
	//
	INT NumClipPlanes;
	BYTE m_LightUVAtlas;
	BYTE m_FogUVAtlas;
	BYTE m_DGT;

	//
	// Draw buffering system
	//
	struct FDrawBuffer
	{
		GLuint               BufferId;
		DWORD                ActiveType;
		UBOOL                MultiBuffer;
		UBOOL                StreamBufferInit;

		FGL::DrawBuffer::FBase* Complex;
		FGL::DrawBuffer::FBase* ComplexStatic;
		FGL::DrawBuffer::FBase* Gouraud;
		FGL::DrawBuffer::FBase* Quad;
		FGL::DrawBuffer::FBase* Line;
		FGL::DrawBuffer::FBase* Fill;
		FGL::DrawBuffer::FBase* Decal;

		FGL::DataSource::Base* GeneralBuffer[3];

		FGL::Draw::CommandChain Draw;
		FGL::Draw::CommandChain DrawDecals;

		~FDrawBuffer() { Destroy(); }
		void Destroy();

	};
	static FDrawBuffer DrawBuffer;

	FORCEINLINE void FlushDrawBuffers( DWORD BuffersToFlush=DRAWBUFFER_ALL)
	{
		if ( ((BuffersToFlush & DrawBuffer.ActiveType) != 0) && m_pFlushDrawBuffers )
			(this->*m_pFlushDrawBuffers)(BuffersToFlush);
	}

	bool FASTCALL SetDrawBuffering( DWORD NewDrawBufferType, bool NewSupportsMulti)
	{
		if ( !NewSupportsMulti || !DrawBuffer.MultiBuffer )
			FlushDrawBuffers( DrawBuffer.MultiBuffer ? DRAWBUFFER_ALL : ~NewDrawBufferType );
		if ( !(DrawBuffer.ActiveType & NewDrawBufferType) )
		{
			DrawBuffer.ActiveType |= NewDrawBufferType;
			DrawBuffer.MultiBuffer = NewSupportsMulti;
			return true;
		}
		return false;
	}

	// GLSL3 DrawBuffer
	void ExecDraw_ComplexSurface_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraw_ComplexSurfaceALT_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraw_ComplexSurfaceMultiVolumetric_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraw_GouraudTriangles_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraw_Quad_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraw_Line_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraw_Decal_GLSL3( FGL::Draw::Command* Draw);
	void ExecDraws_GLSL3( DWORD Unused=0);


	// General DrawBuffer
	template<INT ArraySize> static FORCEINLINE bool CompareTextures( const FGL::Draw::TextureList& TexDrawList, const FPendingTexture (&PendingTextures)[ArraySize])
	{
		// Check Base, LightMap and FogMap only (others are assumed dependent on Base)
		if ( TexDrawList.TexRemaps[0] && TexDrawList.TexRemaps[0]->PoolIndex != PendingTextures[0].PoolID )
			return false;
		if ( (ArraySize > TMU_LightMap) && TexDrawList.TexRemaps[TMU_LightMap] && TexDrawList.TexRemaps[TMU_LightMap]->PoolIndex != PendingTextures[TMU_LightMap].PoolID )
			return false;
		if ( (ArraySize > TMU_FogMap) && TexDrawList.TexRemaps[TMU_FogMap] && TexDrawList.TexRemaps[TMU_FogMap]->PoolIndex != PendingTextures[TMU_FogMap].PoolID )
			return false;
		return true;
	}



	//
	// Framebuffer
	//
	INT    RequestedFramebufferWidth;
	INT    RequestedFramebufferHeight;
	INT    FBO_Wait;
	UBOOL  MainFramebuffer_Locked;
	UBOOL  MainFramebuffer_Required;


	ERenderTarget                     PrimaryRenderTarget;  // Render target the renderer writes to, owns the depth buffer

	struct FOffscreen
	{
		static constexpr INT Buffers = 2;
		INT CurrentBuffer;

		INT Width;
		INT Height;
		INT Samples;
		DWORD Bpc;

		DWORD RenderTargetScale;

		FOpenGLRenderTarget RenderTarget[Buffers]; // Optional
		FOpenGLRenderTarget RenderTarget_MSAA[Buffers];
		FOpenGLRenderTarget RenderTarget_Swapchain[Buffers]; // Screen swapchain
		static constexpr INT TotalBuffers = Buffers * 3;

		FOpenGLFBOAttachment_Texture ColorAttachment[Buffers];
		FOpenGLFBOAttachment_RenderBuffer ColorAttachment_MSAA[Buffers];
		FOpenGLFBOAttachment_RenderBuffer DepthAttachment[Buffers];

		struct FCMAA2
		{
			UBOOL Initialized; // TODO

			FOpenGLTexture        Color[Buffers];
			FOpenGLTexture        Edges[Buffers];
			FOpenGLBuffer         Candidates[Buffers];
			FOpenGLBufferIndirect Indirect[Buffers];
		} CMAA2;

		bool IsActive()                { return DepthAttachment[0].IsValid(); }
		bool IsPresentingToSwapchain() { return RenderTarget_Swapchain[0].IsValid(); }
		bool IsMSAA()                  { return RenderTarget_MSAA[0].IsValid(); }
		bool IsCMAA2()                 { return CMAA2.Edges[0].Texture != 0; } // TODO: Initialized
	} Offscreen;

	bool UpdateMainFramebuffer();
	void LockMainFramebuffer();
	void DestroyMainFramebuffer();
	void BlitMainFramebuffer();
	void CopyFramebuffer( GLuint Source, GLuint Target, GLint Width, GLint Height, bool InvalidateSrc);

	static bool CMAA2_Init   ( FOffscreen& InOffscreen );
	static void CMAA2_Run    ( FOffscreen& InOffscreen );
	static void CMAA2_Destroy( FOffscreen& InOffscreen );


	//
	// Texture sampler model
	//
	UBOOL m_SamplerInit;
	GLuint SamplerList[FGL::SamplerModel::SAMPLER_COMBINATIONS];
	GLuint SamplerBindings[TMU_EXTENDED_MAX];
	void UpdateSamplers( UBOOL& FlushTextures);
	void DestroySamplers();
	void SetDefaultSamplerState();
	void FASTCALL SetSampler( INT Multi, UBOOL Mips, UBOOL AlwaysSmooth, DWORD PolyFlags);
	void FASTCALL SetNoSampler( INT Multi);

	//
	// Texture upload system
	//
	bool FASTCALL UploadTexture( const FGL::Draw::TextureList& TexDrawList, INT TexIndex);

	//
	// Texture converter model
	//
	void UpdateTextureFormat( UBOOL& FlushTextures);

	//
	// Shader system
	//
	UBOOL m_ShaderColorCorrection;
	FProgramID FASTCALL GetProgramID( const FPendingTexture* Pending, DWORD Num);
	FProgramID FASTCALL GetProgramID( const FGL::Draw::TextureList& TexDrawList);
	FProgramID FASTCALL GetProgramID( DWORD PolyFlags);
	FLOAT FASTCALL GetAlphaTest( DWORD PolyFlags);

	//
	// Buffer system
	// TODO: Need flush tracker so other contexts bind UBO's again.
	//
	static GLuint bufferId_StaticGeometryVBO;
	static FGL::VBO::FFill FillScreenData[4];
	       FGlobalRender_UBO        GlobalRenderData;
	static FStaticBsp_UBO           StaticBspData;
	static FComplexSurfaceScale_UBO csTextureScaleData;
	static TArray<FBspNodeVBOMapping> VBONodeMappings;

	struct FBuffers
	{
		FLightMapParams_TBO LightMapParams;
	};
	static FBuffers Buffers;

	void UpdateBuffers();
	static void DestroyBufferObjects();
	static void FlushStaticGeometry();
	UBOOL FASTCALL CanBufferStaticComplexSurfaceGeometry_VBO( FSurfaceInfo& Surface, FSurfaceFacet& Facet);
	static void UpdateTextureParamsUBO( INT Element=INDEX_NONE);
	static INT csGetTextureScaleIndexUBO( FGL::Draw::TextureList& TexList);
	static void csUpdateTextureScaleUBO();

	//
	// Matrix transformation system
	//
	enum ETransformationMode
	{
		MATRIX_OrthoProjection,
		MATRIX_Projection,
	};
	struct FSceneParams
	{
		DWORD   Mode;
		FLOAT   FovAngle;
		FLOAT   FX, FY;
		FCoords Coords;
	};
	FSceneParams SceneParams;


	inline void FASTCALL SetBlend(DWORD PolyFlags) {
		// stijn: As per our conversation in the #227-dev channel on Discord on July 24, 2026: this is wrong.
		// Drawcalls for alphablended surfs should not write to the depth buffer (which is what PF_Occlude implies).
		// Instead, we need to update all callees of DrawComplexSurface to render back to front.
		// In the meantime, I'm leaving this temporary code here for 227, since we currently
		// need this for emitters.
#if UNREAL_OLDUNREAL
		if (!(PolyFlags & (PF_Translucent | PF_Modulated | PF_AlphaBlend | PF_Highlighted))) {
#else
		if (!(PolyFlags & (PF_Translucent | PF_Modulated | PF_Highlighted))) {
#endif
			PolyFlags |= PF_Occlude;
		}

		//Only check relevant blend flags
		DWORD blendFlags = PolyFlags & (PF_Translucent | PF_Modulated | PF_Invisible | PF_Occlude | PF_Masked | PF_Highlighted | PF_AlphaBlend | PF_NoZReject);
		if (m_curBlendFlags != blendFlags) {
			SetBlendNoCheck(blendFlags);
		}
	}
	inline void FASTCALL SetBlendNoOcclude(DWORD PolyFlags) {
		//Only check relevant blend flags
		DWORD blendFlags = PolyFlags & (PF_Translucent | PF_Modulated | PF_Invisible | PF_Masked | PF_Highlighted | PF_AlphaBlend | PF_NoZReject);
		if (m_curBlendFlags != blendFlags) {
			SetBlendNoCheck(blendFlags);
		}
	}
	void FASTCALL SetBlendNoCheck(DWORD blendFlags);

	inline bool UsingFBOMultisampling()
	{
		return Offscreen.IsActive() && Offscreen.IsMSAA();
	}

	inline void SetDefaultAAState(void) {
		if (m_defAAEnable != m_curAAEnable/* && !UsingFBOMultisampling()*/) {
			SetAAStateNoCheck(m_defAAEnable);
		}
	}
	inline void SetDisabledAAState(void) {
		if (m_curAAEnable && m_usingAA/* && !UsingFBOMultisampling()*/) {
			SetAAStateNoCheck(false);
		}
	}
	void FASTCALL SetAAStateNoCheck(bool AAEnable);
};

//
// Resolve a Program ID from Pending Textures array
//
inline FProgramID FASTCALL UOpenGLRenderDevice::GetProgramID( const FPendingTexture* Pending, DWORD Num)
{
	DWORD TextureBits = 0;
	for ( DWORD i=0; i<Num; i++)
		if ( Pending[i].PoolID >= 0 )
			TextureBits |= 1 << i;
	return FProgramID(TextureBits);
}

//
// Resolve a Program ID from a Texture Draw List
//
inline FProgramID FASTCALL UOpenGLRenderDevice::GetProgramID( const FGL::Draw::TextureList& TexDrawList)
{
	FProgramID ProgramID = GetProgramID(TexDrawList.PolyFlags[0]);
	for ( DWORD i=0; i<ARRAY_COUNT(TexDrawList.TexRemaps); i++)
		if ( TexDrawList.TexRemaps[i] != nullptr )
			ProgramID |= (1 << i);
	return ProgramID;
}

//
// Resolve a Program ID from PolyFlags
//
inline FProgramID FASTCALL UOpenGLRenderDevice::GetProgramID( DWORD PolyFlags)
{
	FProgramID ProgramID;

	// Color Correction
	if ( !(PolyFlags & PF_Modulated) )
	{
		if ( m_ShaderColorCorrection )
		{
			ProgramID |= FGL::Program::ColorCorrection;
			if ( PolyFlags & PF_Highlighted )
				ProgramID |= FGL::Program::ColorCorrectionAlpha;
		}
		if ( PolyFlags & PF_AlphaHack )
			ProgramID |= FGL::Program::AlphaHack;
	}

	// MMOpenGL: SpriteNoStack (MM_Sprites.cpp) - a translucent draw keeps
	// how near it is in alpha, for the sprites' layer
	if ( GMMSpriteNow && (PolyFlags & PF_Translucent) && !(PolyFlags & PF_Modulated) )
		ProgramID |= FGL::Program::SpriteDepth;

	// MMOpenGL: HUD lock, crisp scaling (MM_Device.cpp)
	if ( PolyFlags & PF_HudCrisp )
		ProgramID |= FGL::Program::Crisp;
	if ( PolyFlags & PF_HudText )
		ProgramID |= FGL::Program::TextEdge;

	// Alpha Test (MMOpenGL: and additive draws while bloom tags the stencil)
	if ( PolyFlags & (PF_Masked|PF_AlphaBlend|PF_Highlighted) || (GMMBloomFaint && (PolyFlags & PF_Translucent)) )
		ProgramID |= FGL::Program::AlphaTest;

	// DervMapping
	if ( PolyFlags & PF_Masked )
		ProgramID |= FGL::Program::DervMapped;

	// Gouraud shading
	if ( PolyFlags & PF_Gouraud )
	{
		ProgramID |= FGL::Program::Color0;
		if ( PolyFlags & PF_RenderFog )
			ProgramID |= FGL::Program::Color1;
	}
	else if ( PolyFlags & PF_FlatShaded /*==PF_RenderFog*/ )
		ProgramID |= FGL::Program::Color0;

	// NoNearZ
	if ( PolyFlags & PF_NoNearZ )
		ProgramID |= FGL::Program::NoNearZ;

	return ProgramID;
}

inline FLOAT FASTCALL UOpenGLRenderDevice::GetAlphaTest( DWORD PolyFlags)
{
	if ( PolyFlags & (PF_AlphaBlend|PF_Highlighted) )
		return 0.01f;
	if ( PolyFlags & PF_Masked )
		return (m_SmoothMasking != 0) ? 0.2f : 0.5f;
	if ( GMMBloomFaint && (PolyFlags & PF_Translucent) )
		return -0.25f;   // MMOpenGL: the dim parts dropped (see the shader writer)
	return 0.0f;
}

// MMOpenGL: the scene's depth buffer has a stencil too (desktop GL), which
// bloom uses to tell world, meshes and sprites apart (MM_Bloom.cpp). Its
// copies for the depth map are made in the same format, as a blit needs.
inline GLenum MMDepthFormat()
{
	return GL_DEPTH24_STENCIL8;
}
inline GLenum MMDepthSlot()
{
	return GL_DEPTH_STENCIL_ATTACHMENT;
}

#if __STATIC_LINK
#define AUTO_INITIALIZE_REGISTRANTS_OPENGLDRV \
	UOpenGLRenderDevice::StaticClass();
	
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
