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

enum { MM_BG_MATTE = 0, MM_BG_FILL = 1, MM_BG_LAYERS = 2 };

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

void     MMBgFrame();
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
UBOOL  MMShowSoon();                // the same, asked before its end
extern INT    GMMShow;              // the answer, -1: not worked out in this frame yet
UBOOL  MMTakeOn();                  // a take runs (not a live recording)
// What the window shows of a take and its file has not (MM_Aside.cpp)
extern INT    GMMAside;             // what is drawn now: 0 as ever, 1 aside, 2 aside and not shown, so left out
extern UBOOL  GMMAsideWorld;        // some of the world's sprites are
void   MMAsideFrame();
UBOOL  MMAsideAny();
UBOOL  MMAsideShowing();
void   MMAsidePause(UViewport* Viewport, UBOOL On);
GLuint MMWindowsMask();             // where the game's windows are, which the grade leaves alone (0: none)
UBOOL  MMTimeUnpaced();             // a take on the take clock held to no pace (Fast as possible: MM_Time.cpp)
extern UBOOL  GMMHideHud;           // MOVIEHUD 0: nothing after the world except menus/console
extern UBOOL  GMMWorldDone;         // EndFlash reached this frame
enum { MM_MAX_PASSES = 64 };        // of a take: its rows, and one for each custom shader
// The gun in the hand as this frame has it: how far it reaches from the eye (0: there is none),
// and its left, top, right and bottom in the picture, each at a distance of 1.
struct FMMGun { FLOAT Reach, X0, Y0, X1, Y1; };
extern FMMGun GMMGun;
void          MMGunDrawn();         // the mesh about to be drawn is of it
extern UBOOL  GMMNoMips;            // textures uploaded now have no mipmaps made (MM_Mips.cpp)
// For the length of a tile's draw: the HUD's and the menus' textures.
struct FMMNoMips
{
	FMMNoMips()  { GMMNoMips = GMMWorldDone; }
	~FMMNoMips() { GMMNoMips = 0; }
};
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
UBOOL  MMOpenFolder(const FString& Folder);   // shown in the system's file manager (MM_Capture.cpp)

/*-----------------------------------------------------------------------------
	Wireframe (MM_Wire.cpp).
-----------------------------------------------------------------------------*/

void MMMeshDetailFrame(class URenderBase* Render, INT Level, class ULevel* World);
extern INT    GMMDetail, GMMDetailForce;   // meshes at full detail: 0 off, 1 pawns, 2 all (this frame; asked for by MOVIEDETAIL)
extern INT    GMMMeshTris, GMMMeshTrisLast; // mesh triangles drawn this frame, and in the last
void MMWhere(class UViewport* V);
void MMTakeDraw(class UViewport* V, UBOOL Begin);   // from the end of Lock to the start of Unlock: see "The same take twice", MM_Time.cpp
void MMTakeWorld(UBOOL Begin);                      // from the world's first node to EndFlash: the same
extern UBOOL  GMMOnline;            // a net game, as client or host, and no demo played: no sky image, none of the game's code changed (MM_Time.cpp)
extern UBOOL  GMMInDemo;            // a demo is being played: the film commands and the actor hook only then (MM_Time.cpp)
UBOOL MMDemoPlaying(class UViewport* V);
UBOOL MMAlone(class UViewport* V);       // a level of one's own: no server, no other player's, no demo played (MM_Time.cpp)
UBOOL MMFilmCommand(const TCHAR* Cmd);   // (MM_Time.cpp)
UBOOL MMShaderCommand(const TCHAR* Cmd);
// Seconds of film (MM_Time.cpp), and the demo's own time (MM_Players.cpp)
DOUBLE MMFilmTime();
DOUBLE MMTexClock();                // the clock animated textures without a frame rate go by
DOUBLE MMDemoNow(ULevel* Level);
// The engine's own functions, for another file's hook (MM_Time.cpp): one by its
// exported name, the slot for it in an object's table of functions, a pointer
// written there.
void*  MMEngineExport(const char* WinName, const char* NixName);
void** MMFindSlot(UObject* Obj, void* Fn);
UBOOL  MMPokeSlot(void** Slot, void* Value);
// Textures of the game's shown as other pictures, for custom shaders (MM_Swaps.cpp)
extern INT    GMMSwaps;
UBOOL         MMIsPicture(const FString& Name);      // a picture's file, not a texture's name
void          MMSwapsClear();
void          MMSwapsFrame();
FString       MMSwapAdd(const FString& What, const FString& With);
UTexture*     MMSwapStand(const FString& With, FString& Why);
FTextureInfo* MMSwapFor(FTextureInfo* Info, UBOOL bMasked, URenderDevice* RenDev);
// Meshes of the game's shown as others, for custom shaders (MM_Meshes.cpp)
extern INT    GMMMeshSwaps;
void          MMMeshesClear();
void          MMMeshesFrame(ULevel* Level);
INT           MMMeshAdd(const FString& What, const FString& As, UBOOL Player, UTexture* const* Stand);
FString       MMMeshSay(INT i);
FString       MMMeshSlots(const FString& What, const FString& As, UBOOL Player, ULevel* Level);
DWORD         MMMeshUses(class UMesh* Mesh);
class APlayerReplicationInfo* MMPlayerOf(const class AActor* A);
struct FMMMeshPut
{
	class AActor*   A;            // who has another mesh now, or null
	class UMesh*    Mesh;
	class UTexture* Skin;
	class UTexture* Texture;
	class UTexture* MultiSkins[8];
	FLOAT    DrawScale;
	FVector  PrePivot;
	UBOOL    bEnviro;
	FName    AnimSequence;
	FLOAT    AnimFrame;
	FMMMeshPut() : A(nullptr) {}
	FMMMeshPut(class AActor* Of);
	~FMMMeshPut();
	void Put(class AActor* Of, const void* How);   // (as one swap of MM_Meshes.cpp's has it)
	void Shape(class UMesh* To, const class AActor* Like, const void* How, UBOOL bShines);
};
// What is in the middle of the picture, by name, for their settings, and who is
// called what (MM_Look.cpp)
extern INT    GMMLook;
void          MMLookFrame();
void          MMLookDrop();
void          MMLookFacet(const FSceneNode* Frame, const FSurfaceFacet& Facet);
void          MMLookPoly(const FSceneNode* Frame, struct FTransTexture* const* Pts, INT Num);
void          MMLookTris(const FSceneNode* Frame, const struct FTransTexture* Pts, INT Num);
FString       MMLookMiddle();
FString       MMLookWorn(UViewport* Viewport);
class AActor* MMWatched(UViewport* Viewport);
UBOOL         MMPlayerNamed(ULevel* Level, const FString& Names, const class APlayerReplicationInfo* Who);
// The view shaken by hits, for custom shaders (MM_Shake.cpp)
struct FMMShake
{
	enum { KINDS = 16 };
	INT     Motion;
	FLOAT   Strength, Length, Ease, Speed, Move, Turn, Reach, Walls, Build, Limit;   // 1 = 100 percent
	UBOOL   Free, Eyes;           // in which views
	INT     Who;                  // whose hits: 0 everybody's, 1 the recorder's, 2 those named
	FString Names;
	FLOAT   Kind[KINDS];          // each weapon's
};
void          MMShakeFrame(UViewport* Viewport, const FMMShake* Set, FLOAT Went, FLOAT WentTrial, UBOOL bAgain, UBOOL bAsk = 0);
class APlayerReplicationInfo* MMWhose(ULevel* Level, INT Kind, const FVector& At);
void          MMShakeTest(const TCHAR* Which);
UBOOL         MMShakeOn();
UBOOL         MMShakeView(UViewport* Viewport, FVector& Location, FRotator& Rotation);
// The sky as a picture or adjusted, for a custom shader with //@sky (MM_Sky.cpp)
struct FMMSky
{
	FString File;                 // a panorama, with its path; empty: the level's own sky
	SQWORD  Stamp;                // it is read again when this or its size changes
	INT     Size;
	FLOAT   Exposure, Contrast, Saturation, Rotation, Rolloff;
	FLOAT   Tint[3];              // 0 to 1
};
void          MMSkySet(const FMMSky* Set);   // nullptr: the level's own
const TCHAR*  MMSkySay();                    // what is wrong with the picture, or nothing
void          MMSkyDrop();
// Bloom, for a custom shader with //@bloom (MM_Bloom.cpp)
struct FMMBloom
{
	enum { LAYERS = 3 };
	struct FLayer
	{
		UBOOL On;
		FLOAT Intensity, Threshold, Softness, Radius, Anamorphic;
		FLOAT Tint[3];            // 0 to 1
		INT   Blend;              // 0 screen, 1 add, 2 light
		INT   Source;             // what it glows from: 0 everything, 1 the world, 2 meshes, 3 sprites
	};
	FLayer Layer[LAYERS];
	FLOAT  Rolloff;
	INT    View;                  // 0 the picture, 1 the glow alone, 2 no glow on the left half
};
UBOOL         MMShadersBloomTags();          // one of them that is on glows from a source of its own (MM_Shaders.cpp)
// The view on its way into the game's URender (MM_View.cpp)
void          MMViewFrame(UViewport* Viewport);
void          MMViewExit();
// The pictures of an animated sprite faded into one another, in demos only (MM_Fades.cpp)
extern UBOOL  GMMFades, GMMFading;
void          MMFadeBegin(class AActor* Of, UViewport* Viewport);
void          MMFadeEnd();
FTextureInfo* MMFadeFor(FTextureInfo* Info, DWORD PolyFlags, UBOOL bMaskedStorage, URenderDevice* RenDev);
void          MMFadesFrame(UViewport* Viewport);
UBOOL         MMFadesExec(const TCHAR* Cmd, FOutputDevice& Ar);
// Smooth players and animations, in demos only (MM_Players.cpp, MM_Poses.cpp)
UBOOL MMPlayersExec(const TCHAR* Cmd, FOutputDevice& Ar, UViewport* Viewport);
void  MMPlayersFrame(UViewport* Viewport);
void  MMPlayersBack(ULevel* Level);
UBOOL MMPosesExec(const TCHAR* Cmd, FOutputDevice& Ar);
void  MMPosesFrame(UViewport* Viewport);
void  MMPosesExit();
UBOOL MMDetailExec(const TCHAR* Cmd, FOutputDevice& Ar, INT MeshDetail);   // MOVIEDETAIL (MM_ActorHook.cpp)
extern INT    GMMXRayFrames;
extern UBOOL  GMMXRayTagged;        // this frame's world is tagged
// The world as lines and plain surfaces, for a custom shader with //@wire (MM_Wire.cpp)
struct FMMWire
{
	enum { SHADED_LINES, SHADED, LINES, NORMAL, HIDDEN };                           // how a thing is drawn
	enum { FACING, ONE_COLOUR, ONE_LIGHT, LEVEL_LIGHT, TEXTURES };                  // what a surface's colour goes by
	enum { PLAYERS, GUN, PICKUPS, OTHERS, MODELS };
	INT    World, Shade;
	FPlane Floor, Wall, Ceiling, Colour;
	FLOAT  Soften;                // 0 to 1: how gradually floors, walls and ceilings change into one another
	FLOAT  LightTurn, LightHeight, LightStrength;   // degrees, and 0 to 1
	INT    Holes, Glass;          // surfaces with holes in their texture, and see-through ones
	struct { INT As; FPlane Colour; } Model[MODELS];
	INT    ModelShade;            // ONE_COLOUR, ONE_LIGHT or LEVEL_LIGHT
	UBOOL  Teams;                 // players and flags in their team's colour
	FPlane Line;
	UBOOL  TextureLines;          // each in the colour of its texture
	FLOAT  Width;                 // pixels
	UBOOL  Borders;               // lines between two surfaces of one flat face too
	UBOOL  Quads;                 // models: none between two triangles that make one
	FPlane Back;
	UBOOL  Effects;               // sprites and see-through models as the game draws them
	FLOAT  Fade;                  // so many units away everything has FadeColour; 0: never
	FPlane FadeColour;
};
void          MMWireAs(const FMMWire* W);   // from the frame that begins now on; nullptr: as ever
UBOOL         MMWireQuads();
extern UBOOL  GMMWire;              // this frame is one
extern UBOOL  GMMWireNow;           // ... and its world is being drawn
extern UBOOL  GMMWirePending;       // it starts at the first scene node
extern UBOOL  GMMWireChild;         // scene node is a child (sky, mirror, warp zone)
extern DWORD  GMMWireStrip;         // draw without these of its flags
FPlane        MMExactColour(const FPlane& C, UBOOL bBlit, const FPlane& Gamma);   // what to draw for the screen to show C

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
UBOOL          MMGunActor(const class UViewport* Viewport);   // it is a gun in the hand, shown by a mod
// Brighter pawns (MM_ActorHook.cpp): the points to draw, lit copies or the ones given.
FTransTexture*  MMPawnLightTris(FTransTexture* Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness);
FTransTexture** MMPawnLightPoly(FTransTexture** Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness);
extern UBOOL   GMMActorHookOk;

UBOOL MMActorHookInstall();
UBOOL MMSpriteHookInstall();        // the calls that draw sprites, for MM_Fades.cpp
void  MMActorHookUninstall();

/*-----------------------------------------------------------------------------
	Look (MM_Grade.cpp, MM_Bloom.cpp, MM_GpuBlur.cpp).
-----------------------------------------------------------------------------*/

extern UBOOL  GMMGradeOff;          // MOVIEGRADE 0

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
