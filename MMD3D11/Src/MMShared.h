#pragma once

// UTMovieMaker parts shared with MMOpenGL (MMOpenGL/Src), declared for
// MMD3D11.

// MM_ActorHook.cpp: which actor's mesh is being drawn; Brighter Pawns;
// high mesh detail.
extern AActor* GMMDrawActor;
extern UBOOL   GMMActorHookOk;
extern INT     GMMDetail, GMMDetailForce;
extern INT     GMMMeshTris, GMMMeshTrisLast;
UBOOL MMActorHookInstall();
void  MMActorHookUninstall();
void  MMMeshDetailFrame(URenderBase* Render, INT Level, ULevel* World);
FTransTexture*  MMPawnLightTris(FTransTexture* Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness);
FTransTexture** MMPawnLightPoly(FTransTexture** Pts, INT NumPts, DWORD PolyFlags, FLOAT Brightness);

// MM_Time.cpp: the paced limiter (FrameLimit), the take clock (MOVIECLOCK),
// the texture clock, MOVIESTATS; where the frame is (a demo, a net game).
extern UBOOL GMMInDemo, GMMOnline;
UBOOL  MMDemoPlaying(UViewport* V);
void   MMWhere(UViewport* V);
UBOOL  MMTimeUnpaced();
DOUBLE MMTimeLockedFPS();

// MMOpenGL's development switches (MM_Dev.cpp); none in MMD3D11.
UBOOL MMDevFlag(const wchar_t* Name);

// MM_Capture.cpp: takes (MOVIECAPTURE, MOVIESHOT, MOVIEACCUM, MOVIEBLUR,
// MOVIEFRAMETAG, MOVIESWAP...) and live recordings (MOVIELIVE, MOVIEREC).
enum { MMPROF_LOCK, MMPROF_UNLOCK, MMPROF_CAPTURED, MMPROF_END };
void  MMProfMark(INT Stage);
UBOOL MMShowThisFrame();
UBOOL MMCaptureOn();
extern INT   GMMFrameTag, GMMFrameTagDraw;
extern UBOOL GMMNoSwap, GMMHideHud, GMMWorldDone, GMMReadSkip;
extern INT   GMMResW, GMMResH, GMMHudLock, GMMHudFilter, GMMResSavedX, GMMResSavedY, GMMResFboW, GMMResFboH, GMMResSettle;
extern FLOAT GMMHudScale;
extern UBOOL GMMResActive, GMMDepthView, GMMDepthViewNow, GMMDepthGot, GMMDepthViewShown;
INT   MMDevInt(const wchar_t* Name, INT Default);

// MMD3D11Capture.cpp: the frames read back for MM_Capture.cpp. Set 0 is a
// take's two buffers, set 1 a live recording's three. The back buffer as it
// is now (the finished picture) is copied into a buffer on the graphics card
// (Copy), and read from there later.
class UMMD3D11RenderDevice;
extern UMMD3D11RenderDevice* GMMD3D11;
namespace MMRead
{
	bool Copy(int Set, int i, int W, int H);
	// Into Out: W x H RGBA, rows bottom-up (as from OpenGL); waits for the card.
	bool Take(int Set, int i, uint8_t* Out, int W, int H);
	// 1 mapped (Data, Pitch: rows top-down), 0 not finished yet (without Wait), -1 failed.
	int  Map(int Set, int i, bool Wait, const void** Data, int* Pitch);
	void Unmap(int Set, int i);
	void Release(int Set = -1);
}

// The film commands' demo lock, MOVIEDETAIL, the grade (MM_Time.cpp,
// MM_ActorHook.cpp, MM_Grade.cpp).
UBOOL MMFilmCommand(const TCHAR* Cmd);
UBOOL MMDetailExec(const TCHAR* Cmd, FOutputDevice& Ar, INT MeshDetail);
extern UBOOL GMMGradeOff;
UBOOL MMPicturePure();
// MM_Wire.cpp: wireframe frames (MOVIEWIRE).
extern UBOOL  GMMWire, GMMWireNow, GMMWirePending, GMMWireChild, GMMWireStrip, GMMWireQuads, GMMWireDecals, GMMWireSurfs;
extern INT    GMMWireKind[5], GMMWireSurf[4], GMMWirePlayerTag;
extern UTexture* GMMWireTagTex;
extern FPlane GMMWireLine, GMMWireBack;
extern FLOAT  GMMWireWidth, GMMWireMergeAngle;
UBOOL MMWireHasEdges();
constexpr DWORD MMWireBlend = PF_Masked | PF_Translucent | PF_Modulated | PF_AlphaBlend;

// MM_Matte.cpp: the matte (MOVIEMATTE, MOVIEMATTERULES) and the clean plate
// (MOVIECLEAN), drawn by MMD3D11Passes.cpp.
extern UBOOL  GMMMatte, GMMClean, GMMCleanGun, GMMCleanDecals;
extern FPlane GMMMatteCol;
void  MMMatteFrame(UViewport* Viewport);
INT   MMMatteRule(INT Kind, DWORD PolyFlags);
UBOOL MMMatteExec(const TCHAR* Cmd, FOutputDevice& Ar);

// MMD3D11Layers.cpp: the pictures drawn behind the scenes with the frame
// (MM_Background.cpp's): 0 the matte (MOVIEMATTEBG), 1 the wireframe
// (MOVIEWIREBG), 2 the motion layer (MOVIEFILL, MM_Fill.cpp).
enum { MM_BG_MATTE = 0, MM_BG_WIRE = 1, MM_BG_FILL = 2, MM_BG_LAYERS = 3 };
struct FMMBgLayer
{
	UBOOL  On, Now, Drawn;          // requested; active this frame; drawn into this frame
	UBOOL  Transparent;             // cleared to alpha 0, alpha kept (matte cutout)
	FPlane Clear;
	INT    Last;                    // the read-back picture of the frame just made (-1 none)
	UBOOL  Float, NoRead;           // a float layer, never read back (the motion layer)
	INT    W, H;                    // its size
};
extern FMMBgLayer GMMBg[MM_BG_LAYERS];
extern INT    GMMBgBound;           // the layer draws go into now (-1 the frame)
extern UBOOL  GMMMatteBgDrawing;
extern FPlane GMMFillCol;           // the matte cutout's mode for the next draw (W)
void     MMBgFrame();
void     MMBgReset();
uint8_t* MMBgReadLast(INT L, INT& OutW, INT& OutH, INT FallW, INT FallH);
ID3D11ShaderResourceView* MMBgSource(INT L, INT& W, INT& H);

// MM_Fill.cpp, shared: the motion layer and the fill between a take's
// motion blur pictures; its drawing in MMD3D11Fill.cpp, its motion and
// smear in MMD3D11Blur.cpp.
struct FMMFillCam
{
	FVector O, X, Y, Z;   // the camera: where, and its axes (right, down, ahead)
	FLOAT   R, A;         // the view's width at a distance of 1 (half of it), and its height over width
	FLOAT   V[4];         // the view's place on the layer: x, y, width, height (in the layer's pixels, rows bottom-up)
	UBOOL   Ok;
};
extern DWORD  GMMFillStrip;
extern const FSceneNode*    GMMFillTriFrame;
extern const FTransTexture* GMMFillTriPts;
extern INT                  GMMFillTriNum;
void  MMFillFrame();
void  MMFillCamera(const FCoords& C, FLOAT R, FLOAT A, FLOAT VX, FLOAT VY, FLOAT VW, FLOAT VH);
UBOOL MMFillPrepare(const TCHAR* Key, FLOAT Ratio, INT W, INT H);
void  MMFillDone();
void  MMFillReset();
UBOOL MMFillExec(const TCHAR* Cmd, FOutputDevice& Ar, UBOOL bGL3);
UBOOL MMWireColourIs(INT Colour);
UBOOL MMFillDrawOk();
void  MMFillDrawQueue(const float* V, INT Floats, const float* Proj);
UBOOL MMFillCopyFrame(INT i, INT& W, INT& H);
UBOOL MMFillClipped();
const float* MMFillProjection();
struct FMMFillViews
{
	ID3D11ShaderResourceView *Code, *Depth, *Aux, *HudA, *HudB;
	INT W, H;
};
UBOOL MMFillViews(FMMFillViews& V);
UBOOL MMFillViewsOf(FMMFillViews& V);   // the layer's (MMD3D11Layers.cpp)
UBOOL MMFillBindBoth();
void  MMFillFree();
UBOOL MMGpuFillResolve(const TCHAR* Key, const FMMFillCam& Cur, const FMMFillCam& Prev, const float* Rows, INT NumRows,
	const float* Corners, INT NumTris, FLOAT HudT, INT W, INT H, FLOAT Ratio);
FLOAT MMGpuFillMotion(const TCHAR* Key, FLOAT* Gap);
void  MMGpuFillMotionReset();
void  MMGpuFillOff();

// MMD3D11Blur.cpp: a take's motion blur added up on the graphics card
// (MM_GpuBlur.cpp's).
extern UBOOL GMMReadSkip;
UBOOL    MMGpuBlurOn();
void     MMGpuBlurTake(INT W, INT H);
INT      MMGpuBlurCount(const TCHAR* Pass);
UBOOL    MMGpuBlurAdd(const TCHAR* Pass, INT SrcTex, INT W, INT H, UBOOL bConst, const FPlane& Col, FLOAT Weight, const float* ToLinear, const float* Boost, UBOOL bAlpha = 0);
UBOOL    MMGpuBlurAddLayer(const TCHAR* Pass, INT Layer, FLOAT Weight, const float* ToLinear, const float* Boost, UBOOL bAlpha);
uint8_t* MMGpuBlurResolve(const TCHAR* Pass, INT& OutW, INT& OutH, FLOAT Gamma, INT Mode, const float* ToLinear, const float* Boost, const float* Y);
void     MMGpuBlurReset();
UBOOL    MMGpuBlurReadLast(uint8_t* Out, INT W, INT H);
void     MMGpuBlurFree();

// MMD3D11Passes.cpp: X-ray asked for the world's pixels (MOVIEXRAYZ): the
// frames still tagged for it, and whether this one is.
extern INT   GMMXRayFrames;
extern UBOOL GMMXRayTagged;

// MMD3D11Note.cpp: the notes on the window (MM_Note.cpp lays them out).
namespace MMNoteD3D
{
	UBOOL Setup();
	void* MakeTexture(INT W, INT H, const BYTE* RGBA);
	void  FreeTexture(void* Tex);
	void  Draw(INT PX, INT PY, const TArray<float>* Quads, void* const* PageTex, INT NumPages, INT Stride);
	void  Free();
}

// MMD3D11Bloom.cpp: MOVIEBLOOM, MOVIEVIEW.
extern INT GMMBloomPass, GMMView;

// MM_Frame.cpp: MOVIERES and the HUD lock. A HUD draw scaled crisp or as
// text with smoothed edges (MMHudFlags, MMHudTextFlags), as MMOpenGL marks it.
void MMHudSpan(FLOAT& A, FLOAT& L);
enum { PF_HudCrisp = PF_HighShadowDetail, PF_HudText = PF_LowShadowDetail };

// MMD3D11Depth.cpp: the depth for MM_Capture.cpp's depth maps, as OpenGL's
// window depth (see there), in two buffers on the card.
namespace MMRead
{
	bool CopyDepth(int i, int W, int H);
	bool TakeDepth(int i, float* Out, int W, int H);
}
