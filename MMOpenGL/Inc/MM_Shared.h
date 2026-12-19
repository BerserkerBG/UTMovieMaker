/*=============================================================================
	MM_Shared.h: state shared between the MMOpenGL modules.

	Included by UTGLROpenGL.h after the GL headers. Each variable is defined
	in the file named in its group's heading. Console commands that set them
	are parsed in MM_Capture.cpp (MMCaptureExec) unless noted.
=============================================================================*/
#pragma once

#include "MM_Capture.h"

class UViewport;
class AActor;
class UTexture;
struct FCoords;
struct FSceneNode;
struct FTransTexture;

// Development switches read from the environment (MMGL_*): tests and logs
// only. Release builds leave them out.
#ifndef MM_DEV
#define MM_DEV 0
#endif

/*-----------------------------------------------------------------------------
	Background layers (MM_Background.cpp): pictures drawn alongside the frame.
-----------------------------------------------------------------------------*/

enum { MM_BG_MATTE = 0, MM_BG_WIRE = 1, MM_BG_FILL = 2, MM_BG_LAYERS = 3 };

struct FMMBgLayer
{
	UBOOL  On, Now, Drawn;          // requested; active this frame; drawn into this frame
	UBOOL  Float, NoRead;           // R32F colour plus depth texture (fill); not read back with the frame
	UBOOL  Transparent;             // cleared to alpha 0, alpha kept (matte cutout)
	GLuint LookFbo, LookTex;        // gamma/grade applied copy (cutout, see MMGpuLook)
	GLuint Fbo, Tex, Depth;
	GLuint Aux;                     // fill: each mesh pixel's triangle and place in it (see MM_Fill.cpp)
	INT    W, H;                    // frame size including supersampling
	FPlane Clear;
	GLuint Pbo[2];
	GLsync Fence[2];
	INT    PW[2], PH[2], Size[2];
	UBOOL  Valid[2];
	UBOOL  Skipped[2];              // not read back with the frame (GMMReadSkip): read from DownFbo when asked
	INT    Cur, Last;
	GLuint DownFbo, DownTex;
	INT    DW, DH;
};
extern FMMBgLayer GMMBg[MM_BG_LAYERS];
extern INT GMMBgBound;              // layer currently bound for drawing, -1 for the frame

UBOOL    MMWireHasEdges();          // outlines waiting for the wire layer or frame (MM_Wire.cpp)
void     MMBgFrame();
void     MMSkyFrame();               // per frame: which layers are active
void     MMBgReset();
uint8_t* MMBgReadLast(INT L, INT& OutW, INT& OutH, INT FallW, INT FallH);

/*-----------------------------------------------------------------------------
	Frame state and capture (MM_Capture.cpp).
-----------------------------------------------------------------------------*/

extern INT    GMMFrameTag;          // MOVIEFRAMETAG: tag requested by the mod
extern INT    GMMFrameTagDraw;      // tag of the frame being drawn (taken in Lock)
extern UBOOL  GMMNoSwap;            // MOVIESWAP 0: frames not presented during a take
// A take's time per frame, by where it went (reported at its end: MMCaptureEnd).
enum { MMPROF_LOCK, MMPROF_UNLOCK, MMPROF_CAPTURED, MMPROF_END };
void   MMProfMark(INT Stage);
UBOOL  MMShowThisFrame();           // whether this frame is presented (MOVIESWAP, and the unpaced take's limit)
UBOOL  MMTimeUnpaced();             // a take on the take clock held to no pace (Fast as possible: MM_Time.cpp)
extern UBOOL  GMMHideHud;           // MOVIEHUD 0: nothing after the world except menus/console
extern UBOOL  GMMWorldDone;         // EndFlash reached this frame
extern UBOOL  GMMBloomFaint;        // additive draws drop their dim parts (bloom's tagging draw: MM_Bloom.cpp)
extern UBOOL  GMMSpriteNow;         // SpriteNoStack at work: the world's translucent sprites go to a layer of their own (MM_Sprites.cpp)
extern UBOOL  GMMReadSkip;          // MOVIEREADBACK 0: frames are not read back as they are made (a take
                                    // whose motion blur adds them up on the graphics card; see MMCaptureFrame)

// The framebuffer the final blits draw into as "the window": 0, or the stage
// of DXGI presentation (MM_Present.cpp).
extern GLuint GMMPresentFBO;
UBOOL MMPresentDXGI();
DOUBLE MMPresentWait();            // DXGI: the swap chain's frame-latency wait after the swap, seconds
void  MMPresentStats(FOutputDevice& Ar);   // MOVIESTATS: the DXGI present's steps
void  MMPresentStatsReset();
extern DOUBLE GMMQueueLastWait;     // the frame-queue wait after the last swap, seconds

// MOVIERES W H: the game renders at W x H into GMMResFBO; the window shows it
// letterboxed. 0 0 is off.
extern INT    GMMResW, GMMResH;
extern UBOOL  GMMLiveRes;           // GMMResW/H set by a live recording (MOVIELIVE RES=), kept outside a demo
extern INT    GMMHudLock;           // MOVIERES ... HUDLOCK=1: the HUD laid out at the window's size and scaled up
extern INT    GMMHudFilter;         // ... HUDFILTER= 0 smooth, 1 crisp, 2 nearest neighbour
extern FLOAT  GMMHudScale;          // this frame's HUD scale (1: none) - set at EndFlash
void MMHudSpan(FLOAT& A, FLOAT& L);  // a span of the HUD scaled, its ends on whole pixels
extern UBOOL  GMMResActive;
extern INT    GMMResSavedX, GMMResSavedY;
extern GLuint GMMResFBO, GMMResTex;
extern INT    GMMResFboW, GMMResFboH;
extern INT    GMMResSettle;         // frames left before a resized frame counts as ready

// MOVIEDEPTHVIEW: show the world as its depth map.
extern UBOOL  GMMDepthView, GMMDepthViewNow;
extern UBOOL  GMMDepthGot;          // depth read this frame
extern UBOOL  GMMDepthViewShown;    // depth view drawn; later 2D draws are dropped

UBOOL  MMCaptureOn();
DOUBLE MMTimeLockedFPS();           // MM_Time.cpp

/*-----------------------------------------------------------------------------
	Wireframe (MM_Wire.cpp).
-----------------------------------------------------------------------------*/

void MMMeshDetailFrame(class URenderBase* Render, INT Level, class ULevel* World);
extern INT    GMMDetail, GMMDetailForce;   // meshes at full detail: 0 off, 1 pawns, 2 all (this frame; asked for by MOVIEDETAIL)
extern INT    GMMMeshTris, GMMMeshTrisLast; // mesh triangles drawn this frame, and in the last
void MMWhere(class UViewport* V);
extern UBOOL  GMMOnline;            // a net game, as client or host, and no demo played: no sky image, none of the game's code changed (MM_Time.cpp)
extern UBOOL  GMMInDemo;            // a demo is being played: the film commands and the actor hook only then (MM_Time.cpp)
UBOOL MMDemoPlaying(class UViewport* V);
UBOOL MMFilmCommand(const TCHAR* Cmd);   // (MM_Time.cpp)
UBOOL MMDetailExec(const TCHAR* Cmd, FOutputDevice& Ar, INT MeshDetail);   // MOVIEDETAIL (MM_ActorHook.cpp)
extern INT    GMMXRayFrames;
extern UBOOL  GMMWire;              // MOVIEWIRE 1
extern UBOOL  GMMWireNow;           // drawing a wireframe world now (frame or layer)
extern UBOOL  GMMWirePending;       // wireframe frame starts at the first scene node
extern INT    GMMWireKind[5];       // world, meshes/decals, sprites, weapon, players: 0 lines, 1 solid, 2 hidden
extern INT    GMMWireSurf[4];       // normal, masked, translucent, modulated: 0 filled+outline, 1 outline, 2 hidden
extern INT    GMMWirePlayerTag;     // fallback player detection by the WireTag skin (1 players, 2 others)
extern UTexture* GMMWireTagTex;
extern UBOOL  GMMWireChild;         // scene node is a child (sky, mirror, warp zone)
extern UBOOL  GMMWireStrip;         // draw without its blend flags
extern FPlane GMMWireLine, GMMWireBack;
extern FLOAT  GMMWireWidth;
extern UBOOL  GMMWireQuads;         // mesh outlines as quads (MM_Wire.cpp works them out)
extern UBOOL  GMMWireDecals;
extern FLOAT  GMMWireMergeAngle;    // degrees: flatter neighbours share no line
extern UBOOL  GMMWireSurfs;         // merge across surfaces

constexpr DWORD MMWireBlend = PF_Masked | PF_Translucent | PF_Modulated | PF_AlphaBlend;
constexpr DWORD MMSeeThrough = PF_Translucent | PF_Modulated | PF_Highlighted | PF_AlphaBlend;   // drawn over what is behind

UBOOL MMWireColourIs(INT Colour);

/*-----------------------------------------------------------------------------
	Matte (MM_Matte.cpp), motion layer (MM_Fill.cpp), actors (MM_ActorHook.cpp).
-----------------------------------------------------------------------------*/

extern UBOOL  GMMMatte;             // MOVIEMATTE 1: the frame is drawn as the matte
extern UBOOL  GMMMatteBgDrawing;    // drawing into the matte layer now
extern FPlane GMMMatteCol;          // colour of the next draw (W 1: used)
extern UBOOL  GMMClean;             // MOVIECLEAN 1: the frame is a clean plate
extern UBOOL  GMMCleanGun;          // ... without the first-person gun
extern UBOOL  GMMCleanDecals;       // ... without decals

void  MMMatteFrame(UViewport* Viewport);
INT   MMMatteRule(INT Kind, DWORD PolyFlags);
UBOOL MMMatteExec(const TCHAR* Cmd, FOutputDevice& Ar);

extern FPlane GMMFillCol;           // next draw's value: X = actor id * 8 + kind; W = cutout cover mode
extern DWORD  GMMFillStrip;         // blend flags removed for draws into the fill layer

// The mesh triangles being drawn (DrawGouraudTriangles), for MMFillQueueTris;
// null outside such a draw.
extern const FSceneNode*    GMMFillTriFrame;
extern const FTransTexture* GMMFillTriPts;
extern INT                  GMMFillTriNum;

void  MMFillFrame();
void  MMFillCamera(const FCoords& C, FLOAT R, FLOAT A, FLOAT VX, FLOAT VY, FLOAT VW, FLOAT VH);
UBOOL MMFillPrepare(const TCHAR* Key, FLOAT Ratio, INT W, INT H);
void  MMFillDone();
void  MMFillReset();
FLOAT MMGpuFillMotion(const TCHAR* Key, FLOAT* Gap);   // a recent picture's motion in pixels (and its GAP=), -1 unknown (MM_GpuBlur.cpp)
extern FLOAT GMMFillGap;              // the command's GAP= (MM_Capture.cpp)
void  MMGpuFillMotionReset();
UBOOL MMFillExec(const TCHAR* Cmd, FOutputDevice& Ar, UBOOL bGL3);

extern AActor* GMMDrawActor;        // actor whose mesh is being drawn, or null
// Brighter pawns (MM_ActorHook.cpp): the points to draw, lit copies or the ones given.
FTransTexture*  MMPawnLightTris(FTransTexture* Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness);
FTransTexture** MMPawnLightPoly(FTransTexture** Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness);
extern UBOOL   GMMActorHookOk;

UBOOL MMActorHookInstall();
void  MMActorHookUninstall();

/*-----------------------------------------------------------------------------
	Look (MM_Grade.cpp, MM_Bloom.cpp, MM_GpuBlur.cpp).
-----------------------------------------------------------------------------*/

extern UBOOL  GMMGradeOff;          // MOVIEGRADE 0
extern INT    GMMBloomPass;         // bloom layer shown alone, -1 none
extern INT    GMMView;              // 0 final, 1 glow alone, 2 split

UBOOL MMPicturePure();
void  MMGpuLook(FMMBgLayer& B, INT W, INT H, UBOOL bCC, const FPlane& CC, const FPlane& GA, const FPlane& GB, const FPlane& GC);

// Motion blur accumulated on the GPU (MM_GpuBlur.cpp).
UBOOL    MMGpuBlurOn();
void     MMGpuBlurTake(GLuint SrcFbo, INT W, INT H);
INT      MMGpuBlurCount(const TCHAR* Pass);
UBOOL    MMGpuBlurAdd(const TCHAR* Pass, GLuint SrcTex, INT W, INT H, UBOOL bConst, const FPlane& Col, FLOAT Weight, const float* ToLinear, const float* Boost, UBOOL bAlpha = 0);
// (bYuv: as NV12, rows top-down, MMGpuYuvBytes - when MMGpuYuvOn)
uint8_t* MMGpuBlurResolve(const TCHAR* Pass, INT& OutW, INT& OutH, FLOAT Gamma, INT Mode, const float* ToLinear, const float* Boost, const float* Y, UBOOL bYuv = 0);
void     MMGpuBlurReset();
UBOOL    MMGpuBlurReadLast(uint8_t* Out, INT W, INT H);   // the frame MMGpuBlurTake kept, read now
// Pictures for the 4:2:0 video formats turned into NV12 on the card (BT.709
// limited range, rows top-down, the odd last column and row left out), read
// into the pack buffer bound (Out null) or into Out.
UBOOL    MMGpuYuvOn();
INT      MMGpuYuvBytes(INT W, INT H);
UBOOL    MMGpuYuvReadLast(INT W, INT H, uint8_t* Out);
UBOOL    MMGpuYuvReadFbo(GLuint SrcFbo, INT W, INT H, uint8_t* Out);
void     MMGpuFillOff();

/*-----------------------------------------------------------------------------
	Development switches (MM_Dev.cpp). No-ops unless built with MM_DEV=1.
-----------------------------------------------------------------------------*/

UBOOL MMDevFlag(const wchar_t* Name);   // environment switch set to 1
INT  MMDevInt(const wchar_t* Name, INT Default);
void MMDevCountDraw(INT Kind);      // MMGL_ZLOG: draws per kind
void MMDevLogDraws(const TCHAR* Where, UBOOL bReset);
void MMDevMeshLight(const FTransTexture* Pts, INT NumPts);   // MMGL_LIGHTLOG
void MMDevFrameLight(UViewport* Viewport);
INT  MMDevFrameTag(INT Tag);        // MMGL_TAGLAG, MMGL_TAGSTALL

// Linux: finding and patching the engine's code (MM_Elf.cpp).
#ifndef _WIN32
bool   MMElfLib(const char* Lib, BYTE*& Base, BYTE** Text, SIZE_T* TextSize);
void** MMElfGotSlot(const char* Lib, const char* Sym);
bool   MMElfIsPltCallTo(const BYTE* P, void** Slot, const BYTE* Lo, const BYTE* Hi);
bool   MMElfWrite(void* At, const void* From, SIZE_T Size);
#endif
