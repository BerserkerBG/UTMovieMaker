/*=============================================================================
	MM_Capture.cpp: frame capture and the console commands that drive it.

	  MOVIECAPTURE BEGIN     create the take folder, start copying frames
	  MOVIESHOT <pass> <n>   save the last frame as
	                         <CapturePath>\CaptureK\CaptureK-<pass>-<n>.<ext>
	  MOVIEACCUM <pass>      add the last frame to a motion blur sum
	  MOVIECAPTURE END       flush, report, stop
	  MOVIECAPTURE           status

	Each take uses the lowest free CaptureK folder under CapturePath
	(default ..\MovieRecording).

	Frames are saved as presented, brightness and gamma included (the stock
	"shot" reads them before UseFramebuffer colour correction). While a take
	runs, every frame is copied into one of two PBOs just before the swap;
	MOVIESHOT on the next tick maps the finished copy, so the game does not
	wait on the GPU. Encoding runs on worker threads (MM_Encoders.cpp,
	MM_Video.cpp); MOVIESHOT blocks once CaptureQueue frames are pending,
	which is harmless with the take clock locked.

	Frame tags (MOVIEFRAMETAG) let the mod confirm that the frame read back
	is the one it set up. MMCaptureExec also parses the pass, look and
	layer commands (MOVIEWIRE, MOVIEMATTE..., MOVIEFILL, MOVIERES, ...).

	Shared with MMD3D11 (built there with MMD3D11 defined): it reads the
	frames back through MMRead (MMD3D11Capture.cpp) instead of the PBOs.
	Depth maps are read through MMRead too (MMD3D11Depth.cpp), the
	pictures behind the scenes through MMBgReadLast (MMD3D11Layers.cpp), and
	motion blur is added up on the card, with the motion fill, by
	MMD3D11Blur.cpp.
=============================================================================*/

#ifdef MMD3D11
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#define MM_LOG TEXT("MMD3D11")
#define MM_DEVICE UMMD3D11RenderDevice
#define MM_WIRE_OK 1
#define MM_LAYERS_OK 1
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")
#define MM_DEVICE UOpenGLRenderDevice
#define MM_WIRE_OK (FOpenGLBase::glPolygonMode != nullptr)
#define MM_LAYERS_OK (GetContextType() == CONTEXTTYPE_GL3)
#endif
#include "MM_Capture.h"
#include <string.h>

#ifdef _WIN32
	#include <windows.h>
	#include <shellapi.h>
#else
	#include <sys/stat.h>
	#include <sys/types.h>
	#include <sys/statvfs.h>
	#include <sys/wait.h>
	#include <unistd.h>
	#include <spawn.h>
	#include <stdlib.h>
	#include <thread>
	extern char** environ;
#endif

INT    GMMFrameTag = 0, GMMFrameTagDraw = 0;
UBOOL  GMMNoSwap = 0;
UBOOL  GMMHideHud = 0;
UBOOL  GMMWorldDone = 0;
UBOOL  GMMReadSkip = 0;
INT    GMMResW = 0, GMMResH = 0;
INT    GMMHudLock = 0, GMMHudFilter = 0;
FLOAT  GMMHudScale = 1.f;
UBOOL  GMMResActive = 0;
INT    GMMResSavedX = 0, GMMResSavedY = 0;
#ifndef MMD3D11
GLuint GMMResFBO = 0, GMMResTex = 0;
#endif
INT    GMMResFboW = 0, GMMResFboH = 0;
UBOOL  GMMLiveRes = 0;   // the recording resolution is a live recording's own (RES=): kept outside a demo, cleared when it stops
INT    GMMResSettle = 0;
UBOOL  GMMDepthView = 0, GMMDepthViewNow = 0;
UBOOL  GMMDepthGot = 0;
UBOOL  GMMDepthViewShown = 0;

// Whether a 2D draw is dropped: after the depth view, or after the world with
// MOVIEHUD 0. Menus and the console still draw, so the game stays usable;
// they are detected by the console's property names (looked up once).
UBOOL MM_DEVICE::MMHudHidden()
{
	if ( !GMMDepthViewShown && !(GMMHideHud && GMMWorldDone) )
		return 0;
	UConsole* C = Viewport ? Viewport->Console : nullptr;
	if ( !C )
		return 1;
	static UClass* Cls = nullptr;
	static UBoolProperty* Props[4] = { nullptr, nullptr, nullptr, nullptr };
	if ( C->GetClass() != Cls )
	{
		Cls = C->GetClass();
		Props[0] = FindField<UBoolProperty>(Cls, TEXT("bUWindowActive"));
		Props[1] = FindField<UBoolProperty>(Cls, TEXT("bTyping"));
		Props[2] = FindField<UBoolProperty>(Cls, TEXT("bShowConsole"));
		// a window opened over the running game from a key, as some mods do
		Props[3] = FindField<UBoolProperty>(Cls, TEXT("bQuickKeyEnable"));
	}
	for ( INT i = 0; i < 4; i++ )
		if ( Props[i] && (*(BITFIELD*)((BYTE*)C + Props[i]->Offset) & Props[i]->BitMask) )
			return 0;
	return 1;
}

// The world is drawn (up to the weapon, or all of it): read the depth for a
// depth map and draw the depth view. Once per frame.
void MM_DEVICE::MMDepthPoint()
{
	if ( GMMDepthGot )
		return;
	GMMDepthGot = 1;
	MMCaptureDepth();
	MMDepthView();
}

static FLOAT GMMFillRatio = 0.0f;   // the command's FILL=<share> (0: none)
FLOAT GMMFillGap = 0.0f;            // the command's GAP=<time since the pass's last picture> (handed back with MOTION=)

namespace MMCapDev
{
	static UBOOL   bOn = 0;
#ifndef MMD3D11
	static GLuint  Pbo[2]   = { 0, 0 };
	static GLsync  Fence[2] = { nullptr, nullptr };
#endif
	static INT     W[2] = { 0, 0 }, H[2] = { 0, 0 };
	static INT     Size[2] = { 0, 0 };        // bytes allocated per buffer
	static UBOOL   Valid[2] = { 0, 0 };
	static UBOOL   Skipped[2] = { 0, 0 };     // not read back with the frame (GMMReadSkip)
	static UBOOL   Yuv[2] = { 0, 0 };         // read back as NV12 (TakeYuv)
	// A 4:2:0 video format on OpenGL 3.3: the take's own pictures are made
	// NV12 on the graphics card and read back so (MMGpuYuv..., MM_GpuBlur.cpp).
	static UBOOL   TakeYuv = 0;
	static INT     Cur  = 0;                  // the buffer the next frame goes into
	static INT     Last = -1;                 // the buffer holding the frame just drawn
	// Which frame each buffer holds: the frame tag (MOVIEFRAMETAG) it was
	// drawn under. A take's tool sends a new tag once everything for the next
	// pass is set up, and asks MOVIESHOT ... TAG=<n>: a frame drawn before
	// that (the pass before, or no new frame at all) is not given as that
	// pass - "not ready", and the take waits a frame.
	static INT     TagOf[2] = { -1, -1 };
	static INT     DTagOf[2] = { -1, -1 };
	static INT     NotReady = 0;              // how often a take waited (reported at its end)
	static FString Folder;                    // ...\CaptureK (full path)
	static FString TakeName;                  // CaptureK
	static INT     Queued = 0;
	static INT     Missing = 0;               // MOVIESHOT with no frame to give
	static DOUBLE  StartTime = 0.0;
	static INT     Format = 0;
	static INT     TakeQuality = 92;
	static DOUBLE  TakeFps = 0.0;             // FPS= of the take; 0: the take clock's
	static UBOOL   AlsoPng = 0;
	// Depth maps (DEPTH=1): the depth buffer of every frame, read like the
	// picture into two buffers; MOVIESHOT ... DEPTH saves the last one.
	static UBOOL   DepthOn = 0;
#ifndef MMD3D11
	static GLuint  DPbo[2] = { 0, 0 };
	static GLsync  DFence[2] = { nullptr, nullptr };
#endif
	static INT     DW[2] = { 0, 0 }, DH[2] = { 0, 0 }, DSize[2] = { 0, 0 };
	static UBOOL   DValid[2] = { 0, 0 };
	static INT     DCur = 0, DLast = -1;
#ifndef MMD3D11
	static GLuint  DFbo = 0, DRb = 0;         // a picture-sized depth buffer to shrink or resolve into
	static INT     DRbW = 0, DRbH = 0;
	static GLuint  DFboBig = 0, DRbBig = 0;   // multisampled and supersampled: resolved here at full size first
	static INT     DRbBigW = 0, DRbBigH = 0;
#endif
	static UBOOL   DFailed = 0;
	static INT     DepthQueued = 0;
	// How depth maps are made (MOVIEDEPTHSET; Far is CaptureDepthRange until it is set).
	static MMCap::FDepthParams DSet;
	static UBOOL   DSetFar = 0;
	static UBOOL   DPending = 0;              // read this frame into DCur (made the last at the frame's end)               // test: PNG files of the frames as well as the video (ALSOPNG=1)

	static UBOOL Exists(const FString& Path)
	{
#ifdef _WIN32
		return GetFileAttributesW(*Path) != INVALID_FILE_ATTRIBUTES;
#else
		struct stat S;
		return stat(appToAnsi(*Path), &S) == 0;
#endif
	}

	static UBOOL MakeDir(const FString& Path)
	{
#ifdef _WIN32
		return CreateDirectoryW(*Path, nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
		return mkdir(appToAnsi(*Path), 0755) == 0 || Exists(Path);
#endif
	}

	// Every folder along the way (those that are there already are left as
	// they are; "..", a drive and the like just fail to be made).
	static UBOOL MakeDirs(const FString& Path)
	{
		FString P = Path;
		for (TCHAR* C = (TCHAR*)*P; *C; C++)
#ifdef _WIN32
			if (*C == '/')
				*C = '\\';
		const TCHAR Sep = '\\';
#else
			if (*C == '\\')
				*C = '/';
		const TCHAR Sep = '/';
#endif
		for (INT i = 1; i < P.Len(); i++)
			if ((*P)[i] == Sep)
				MakeDir(P.Left(i));
		MakeDir(P);
		return Exists(P);
	}

	static FString FullPath(const FString& Path)
	{
#ifdef _WIN32
		TCHAR Buf[2048];
		if (_wfullpath(Buf, *Path, 2048))
			return FString(Buf);
#endif
		return Path;
	}

	static DOUBLE Seconds()
	{
		return appSecondsNew();
	}
}

/*-----------------------------------------------------------------------------
	A take's time per frame. Lock to Unlock is the drawing (Render.dll's
	work on the level and ours, and the driver's); Unlock up to the
	capture's end is the copy out; the rest of Unlock is the notes, pacing
	and presenting; from the end of one Unlock to the next Lock is the game
	(the engine's tick, scripts, sound). Only while a take runs.
-----------------------------------------------------------------------------*/

namespace MMProf
{
	static DOUBLE Mark[4] = {};
	static DOUBLE Sum[4]  = {};   // game, drawing, capture, showing
	static INT    Frames  = 0;
	static INT    Shown   = 0;
	static DOUBLE LastShown = -1.0;
	static UBOOL  bRun    = 0;

	static void Reset()
	{
		for (INT i = 0; i < 4; i++)
			Mark[i] = Sum[i] = 0.0;
		Frames = Shown = 0;
		LastShown = -1.0;
		bRun = 0;
	}
}

void MMProfMark(INT Stage)
{
	using namespace MMProf;
	if (!MMCapDev::bOn)
	{
		bRun = 0;
		return;
	}
	const DOUBLE T = appSecondsNew();
	if (Stage == MMPROF_LOCK)
	{
		if (bRun && Mark[MMPROF_END] > 0.0)
			Sum[0] += T - Mark[MMPROF_END];
		Mark[MMPROF_LOCK] = T;
		Mark[MMPROF_UNLOCK] = Mark[MMPROF_CAPTURED] = 0.0;
		bRun = 1;
		return;
	}
	if (!bRun)
		return;
	Mark[Stage] = T;
	if (Stage == MMPROF_END && Mark[MMPROF_UNLOCK] > 0.0)
	{
		const DOUBLE C = Mark[MMPROF_CAPTURED] > 0.0 ? Mark[MMPROF_CAPTURED] : Mark[MMPROF_UNLOCK];
		Sum[1] += Mark[MMPROF_UNLOCK] - Mark[MMPROF_LOCK];
		Sum[2] += C - Mark[MMPROF_UNLOCK];
		Sum[3] += T - C;
		Frames++;
	}
}

// A take on the unpaced clock shows at most 30 frames a second of real
// time: presenting every one costs a copy to the window and a swap per
// frame, for frames nobody needs to see.
UBOOL MMShowThisFrame()
{
	using namespace MMProf;
	if (GMMNoSwap)
		return 0;
	if (MMCapDev::bOn && MMTimeUnpaced())
	{
		const DOUBLE T = appSecondsNew();
		if (LastShown >= 0.0 && T - LastShown < 1.0 / 30.0)
			return 0;
		LastShown = T;
	}
	if (MMCapDev::bOn)
		Shown++;
	return 1;
}

namespace MMCapDev
{
	// The last frame read, out of its buffer: RGBA rows bottom-up (from
	// MMCap::NewFrame), or NV12 when it was read so (*bYuv set). Null: Error
	// says why.
	static uint8_t* ReadLastFrame(FString& Error, UBOOL* bYuv = nullptr)
	{
		if (bYuv)
			*bYuv = 0;
#ifdef MMD3D11
		const INT i = Last;
		uint8_t* Pixels = MMCap::NewFrame((size_t)W[i] * H[i] * 4);
		if (!Pixels)
		{
			Error = TEXT("out of memory");
			return nullptr;
		}
		// (not read back with the frame: from its copy on the graphics card)
		if (Skipped[i] ? !MMGpuBlurReadLast(Pixels, W[i], H[i]) : !MMRead::Take(0, i, Pixels, W[i], H[i]))
		{
			MMCap::FreeFrame(Pixels);
			Error = TEXT("could not read the frame back from the graphics card");
			return nullptr;
		}
		return Pixels;
#else
		const INT i = Last;
		if (Fence[i])
		{
			FOpenGLBase::glClientWaitSync(Fence[i], GL_SYNC_FLUSH_COMMANDS_BIT, (GLuint64)2000000000);
			FOpenGLBase::glDeleteSync(Fence[i]);
			Fence[i] = nullptr;
		}
		const UBOOL bNv12 = Yuv[i] && !Skipped[i];
		const size_t Bytes = bNv12 ? (size_t)MMGpuYuvBytes(W[i], H[i]) : (size_t)W[i] * H[i] * 4;
		uint8_t* Pixels = MMCap::NewFrame(Bytes);
		if (!Pixels)
		{
			Error = TEXT("out of memory");
			return nullptr;
		}
		// not read back with the frame: from its copy on the graphics card, now
		if (Skipped[i])
		{
			if (!MMGpuBlurReadLast(Pixels, W[i], H[i]))
			{
				MMCap::FreeFrame(Pixels);
				Error = TEXT("could not read the frame back from the graphics card");
				return nullptr;
			}
			return Pixels;
		}
		GLint PrevPack = 0;
		FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, Pbo[i]);
		void* Data = FOpenGLBase::glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)Bytes, GL_MAP_READ_BIT);
		if (Data)
		{
			// (The C library's copy: the engine's appMemcpy read past the end of
			// the mapped buffer - seen as a crash on the second shot.)
			memcpy(Pixels, Data, Bytes);
			FOpenGLBase::glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
		}
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
		if (!Data)
		{
			MMCap::FreeFrame(Pixels);
			Error = TEXT("could not read the frame back from the graphics card");
			return nullptr;
		}
		if (bYuv)
			*bYuv = bNv12;
		return Pixels;
#endif
	}

	// MOTION BLUR. A pass's frames are added up (MOVIEACCUM) and the pass's
	// next MOVIESHOT saves their average. They are added as light, not as
	// the numbers on screen: each value is turned linear first (gamma 2.2)
	// and back after the average, so a bright thing smeared over a dark one
	// stays as bright as a camera would show it.
	struct FAccum
	{
		TCHAR Pass[64];
		float* Sum;      // W x H x 3, linear light (malloc'd here, freed here)
		INT    W, H, N;
		FLOAT  WSum;     // the weights of the pictures in Sum
	};
	static FAccum Accums[16];
	static INT    NumAccums = 0;
	static float  ToLinear[256];
	static BYTE   ToScreen[65536];
	static UBOOL  bTables = 0;

	// The space the pictures are mixed in (MOVIEBLUR SPACE=): 0 light (gamma
	// 2.2 undone first: a bright thing smeared over a dark one keeps its
	// brightness, as on a camera's film), 1 the picture's own numbers (as
	// compositing programs blend frames: colours stay fuller, darks darker).
	// MOVIEBLUR GAMMA=<g> (above 0): mixed with a gamma of one's own instead
	// - as the "blur gamma" of other blur tools: high (8) lets bright
	// things dominate the smear, for strong light trails.
	static INT BlurSpace = 0;
	static FLOAT BlurGammaSet = 0.0f;
	static double TablesFor = -1.0;
	static double BlurG()
	{
		return BlurGammaSet > 0.0f ? (double)BlurGammaSet : (BlurSpace ? 1.0 : 2.2);
	}
	static void Tables()
	{
		const double G = BlurG();
		if (bTables && TablesFor == G)
			return;
		for (INT v = 0; v < 256; v++)
			ToLinear[v] = (float)appPow(v / 255.0, G);
		for (INT v = 0; v < 65536; v++)
			ToScreen[v] = (BYTE)Clamp<INT>(appRound((FLOAT)(appPow(v / 65535.0, 1.0 / G) * 255.0)), 0, 255);
		bTables = 1;
		TablesFor = G;
	}

	static FAccum* FindAccum(const TCHAR* Pass, UBOOL bMake)
	{
		for (INT a = 0; a < NumAccums; a++)
			if (appStricmp(Accums[a].Pass, Pass) == 0)
				return &Accums[a];
		if (!bMake || NumAccums >= 16)
			return nullptr;
		FAccum& A = Accums[NumAccums++];
		appStrncpy(A.Pass, Pass, 64);
		A.Sum = nullptr;
		A.W = A.H = A.N = 0;
		A.WSum = 0.0f;
		return &A;
	}

	static INT AccumThreads = 1;   // the take's threads (see MMCaptureBegin)

	// BRIGHT TRAILS (MOVIEBLUR). A camera's sensor is swamped by a light bulb:
	// the bulb is far brighter than the white it is shown as, so when it moves
	// during the shutter, every place it passes still gets more than enough
	// light, and its trail is solid. A game's picture stops at white, and an
	// average of a white thing over 16 places is a faint streak. So before the
	// pictures are added, what is nearly white (from Threshold, faded in over
	// Softness below it) is made Strength times brighter, as light; after the
	// average it is clipped per colour (a white-hot core, as on film), scaled
	// down keeping its colour, or the boost is undone (what stood still is
	// exactly as it was, and only the trails gain).
	static UBOOL BlurBright = 0;
	static FLOAT BlurThreshold = 0.9f, BlurSoftness = 0.1f, BlurStrength = 8.0f;
	static INT   BlurMode = 0;            // 0 clip, 1 keep colour, 2 roll back
	static float BoostTab[256];           // the boost, by a pixel's brightest channel
	static float BoostY[256];             // ToLinear[k] * BoostTab[k]: rising, for undoing it

	static void BrightTables()
	{
		Tables();
		const FLOAT Hi = Clamp(BlurThreshold, 0.0f, 1.0f);
		const FLOAT Lo = Hi - Clamp(BlurSoftness, 0.0f, 1.0f);
		const FLOAT K = Clamp(BlurStrength, 1.0f, 256.0f) - 1.0f;
		for (INT k = 0; k < 256; k++)
		{
			const FLOAT x = k / 255.0f;
			FLOAT t;
			if (x >= Hi)
				t = 1.0f;
			else if (x <= Lo || Hi <= Lo)
				t = 0.0f;
			else
			{
				t = (x - Lo) / (Hi - Lo);
				t = t * t * (3.0f - 2.0f * t);
			}
			BoostTab[k] = 1.0f + K * t;
			BoostY[k] = ToLinear[k] * BoostTab[k];
		}
		// strictly rising, so the boost can be undone
		for (INT k = 1; k < 256; k++)
			if (BoostY[k] <= BoostY[k - 1])
				BoostY[k] = BoostY[k - 1] + 1e-7f;
	}

	static void AddToAccum(FAccum& A, const uint8_t* RGBA, FLOAT Weight)
	{
		Tables();
		Weight = Clamp(Weight, 0.0f, 1000.0f);
		MMCap::AccumAdd(A.Sum, RGBA, (size_t)A.W * A.H, ToLinear, AccumThreads, Weight, BlurBright ? BoostTab : nullptr);
		A.N++;
		A.WSum += Weight;
	}

	// The average into RGBA (alpha set opaque), and the sum emptied for the next frame.
	static void AverageAccum(FAccum& A, uint8_t* RGBA)
	{
		Tables();
		MMCap::AccumAverage(A.Sum, RGBA, (size_t)A.W * A.H, A.WSum, ToScreen, AccumThreads, ToLinear, BlurBright ? BlurMode : 0, BoostY);
		A.N = 0;
		A.WSum = 0.0f;
	}

	// The same on the graphics card (MM_GpuBlur.cpp, MMD3D11Blur.cpp), when it can.
	static UBOOL GpuAdd(const TCHAR* Pass, INT Layer, FLOAT Weight)
	{
		Tables();
		const float* B = BlurBright ? BoostTab : nullptr;
		if (Layer < 0)
			return MMGpuBlurAdd(Pass, 0, 0, 0, 0, FPlane(0, 0, 0, 0), Weight, ToLinear, B);
		FMMBgLayer& L = GMMBg[Layer];
#ifdef MMD3D11
		if (L.Last >= 0)
			return MMGpuBlurAddLayer(Pass, Layer, Weight, ToLinear, B, L.Transparent);
#else
		if (L.Last >= 0 && L.DownTex)
			return MMGpuBlurAdd(Pass, L.DownTex, L.DW, L.DH, 0, FPlane(0, 0, 0, 0), Weight, ToLinear, B, L.Transparent);
#endif
		// no such picture this frame: its background colour
		return MMGpuBlurAdd(Pass, 0, Last >= 0 ? W[Last] : 0, Last >= 0 ? H[Last] : 0, 1,
			FPlane(L.Clear.X, L.Clear.Y, L.Clear.Z, L.Transparent ? 0.0f : 1.0f), Weight, ToLinear, B, L.Transparent);
	}

	// (test: MMGL_BLURCHECK=1 - the processor adds the main pass up as well,
	// the same pictures, and the two averages are compared in the log)
	static INT BlurCheck = -1;
	static UBOOL CheckOn()
	{
		if (BlurCheck < 0)
			BlurCheck = MMDevFlag(L"MMGL_BLURCHECK");
		return BlurCheck > 0;
	}
	static void CheckAdd(const TCHAR* Pass, FLOAT Weight)
	{
		if (!CheckOn())
			return;
		FString E;
		uint8_t* P = ReadLastFrame(E);
		if (!P)
			return;
		FString Name = FString(Pass) + TEXT("_check");
		FAccum* A = FindAccum(*Name, 1);
		if (A && (!A->Sum || A->W != W[Last] || A->H != H[Last]))
		{
			if (A->Sum)
				free(A->Sum);
			A->W = W[Last];
			A->H = H[Last];
			A->Sum = (float*)calloc((size_t)A->W * A->H * 3, sizeof(float));
			A->N = 0;
			A->WSum = 0.0f;
		}
		if (A && A->Sum)
			AddToAccum(*A, P, Weight);
		MMCap::FreeFrame(P);
	}
	static void CheckCompare(const TCHAR* Pass, const uint8_t* Gpu, INT GW, INT GH)
	{
		if (!CheckOn() || !Gpu)
			return;
		FString Name = FString(Pass) + TEXT("_check");
		FAccum* A = FindAccum(*Name, 0);
		if (!A || !A->N || A->W != GW || A->H != GH)
			return;
		uint8_t* C = MMCap::NewFrame((size_t)GW * GH * 4);
		if (!C)
			return;
		AverageAccum(*A, C);
		INT Max = 0;
		DOUBLE Sum = 0.0;
		for (size_t k = 0; k < (size_t)GW * GH * 4; k++)
		{
			if ((k & 3) == 3)
				continue;
			const INT D = Abs((INT)C[k] - (INT)Gpu[k]);
			Max = Max > D ? Max : D;
			Sum += D;
		}
		debugf(TEXT("MMBLURCHECK %ls: graphics card vs processor - most %i, average %.4f (of 255)"), Pass, Max, Sum / ((DOUBLE)GW * GH * 3));
		MMCap::FreeFrame(C);
	}

	// (bYuv: as NV12, where the card can - OpenGL)
	static uint8_t* GpuResolve(const TCHAR* Pass, INT& OutW, INT& OutH, UBOOL bYuv = 0)
	{
		Tables();
#ifdef MMD3D11
		return MMGpuBlurResolve(Pass, OutW, OutH, (FLOAT)BlurG(), BlurBright ? BlurMode : 0, ToLinear,
			BlurBright ? BoostTab : nullptr, BoostY);
#else
		return MMGpuBlurResolve(Pass, OutW, OutH, (FLOAT)BlurG(), BlurBright ? BlurMode : 0, ToLinear,
			BlurBright ? BoostTab : nullptr, BoostY, bYuv);
#endif
	}

	static void FreeAccums()
	{
		for (INT a = 0; a < NumAccums; a++)
			if (Accums[a].Sum)
				free(Accums[a].Sum);
		NumAccums = 0;
	}
}

// A live recording (MOVIELIVE, below): the game as it is played, into one
// video file at a steady frame rate, its sound with it.
namespace MMLive
{
	static UBOOL   On = 0;
	static DOUBLE  Fps = 60.0;
	static DOUBLE  Start = 0.0;           // when its first frame is due
	static DOUBLE  LastCheck = 0.0;       // the disk and the writer, looked at once a second
	static SQWORD  Scheduled = 0;         // frames of the file given a picture so far
	static INT     Carry = 0;             // frames of pictures the writer had no room for, given to the next
	// The pictures on their way out, oldest first: read into a buffer on the
	// graphics card (State 1), copied out of it on another thread once the
	// card has written it (2), then to the writer. Nothing on the game's
	// thread waits for the card or copies a picture: a frame costs it only
	// the read's queueing, whatever the window's size.
	static const INT Ring = 3;
#ifndef MMD3D11
	static GLuint  Pbo[Ring] = {};
	static GLsync  Fence[Ring] = {};
#endif
	static INT     Size[Ring] = {};
	static UBOOL   Yuv[Ring] = {};        // read back as NV12 (MMCapDev::TakeYuv)
	static INT     State[Ring] = {};      // 0 free, 1 being read back, 2 being copied out
	static INT     Count[Ring] = {};      // frames of the file the picture fills
	static INT     PW[Ring] = {}, PH[Ring] = {};
	static SQWORD  Seq[Ring] = {};        // read order
	static SQWORD  NextSeq = 0;
	static INT     Dropped = 0;
	static INT     SizeW = 0, SizeH = 0;
	static FString Says;                  // the format, as the note says it
}

/*-----------------------------------------------------------------------------
	Reading frames.
-----------------------------------------------------------------------------*/

// Whether a capture runs.
UBOOL MMCaptureOn()
{
	return MMCapDev::bOn;
}

// From Unlock, after the frame is finished and right before the swap.
void MM_DEVICE::MMCaptureFrame()
{
	using namespace MMCapDev;
#ifdef MMD3D11
	if (!bOn || !Viewport)
		return;
#else
	if (!bOn || !GL || !Viewport)
		return;
#endif
	const INT SizeX = Viewport->SizeX, SizeY = Viewport->SizeY;
	if (SizeX <= 0 || SizeY <= 0)
		return;
	if (MMLive::On)
	{
		MMLiveFrame(SizeX, SizeY);
		return;
	}
#ifdef MMD3D11
	// the finished picture, as it goes to the window, into buffer Cur - read
	// back as it is made, unless a take's motion blur adds its frames up on
	// the graphics card (then only the average comes back)
	const INT i = Cur;
	const UBOOL bRead = !GMMReadSkip || !MMGpuBlurOn();
	if (bRead && !MMRead::Copy(0, i, SizeX, SizeY))
		return;
	Skipped[i] = !bRead;
	// (and kept on the graphics card for the motion blur: MMD3D11Blur.cpp)
	MMGpuBlurTake(SizeX, SizeY);
#else
	const INT i = Cur, Bytes = SizeX * SizeY * 4;

	if (!Pbo[0])
		FOpenGLBase::glGenBuffers(2, Pbo);

	GLint PrevRead = 0, PrevPack = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);

	// the window: the finished picture - in DXGI presentation's stage when
	// that presents (GMMPresentFBO; the window's own buffer is then never
	// drawn) - or, at a recording resolution of its own, the buffer the
	// picture was made in at that size
	const UBOOL FromRes = GMMResActive && GMMResFBO && GMMResFboW == SizeX && GMMResFboH == SizeY;
	const GLuint From = FromRes ? GMMResFBO : GMMPresentFBO;
	// Read back as it is made, unless a take's motion blur adds its frames
	// up on the graphics card: there only the average comes back, and this
	// frame is kept on the card (MMGpuBlurTake, below) for anything else.
	const UBOOL bRead = !GMMReadSkip || GetContextType() != CONTEXTTYPE_GL3 || !MMGpuBlurOn();
	if (Fence[i])
		FOpenGLBase::glDeleteSync(Fence[i]);
	Fence[i] = nullptr;
	// (kept on the graphics card for the motion blur, and made NV12 from
	// there: MM_GpuBlur.cpp)
	if (GetContextType() == CONTEXTTYPE_GL3)
		MMGpuBlurTake(From, SizeX, SizeY);
	Yuv[i] = 0;
	if (bRead)
	{
		const UBOOL bNv12 = TakeYuv && GetContextType() == CONTEXTTYPE_GL3;
		const INT Want = bNv12 ? MMGpuYuvBytes(SizeX, SizeY) : Bytes;
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, Pbo[i]);
		if (Size[i] != Want)
		{
			FOpenGLBase::glBufferData(GL_PIXEL_PACK_BUFFER, Want, nullptr, GL_STREAM_READ);
			Size[i] = Want;
		}
		if (bNv12 && MMGpuYuvReadLast(SizeX, SizeY, nullptr))
			Yuv[i] = 1;
		else
		{
			if (Size[i] != Bytes)
			{
				FOpenGLBase::glBufferData(GL_PIXEL_PACK_BUFFER, Bytes, nullptr, GL_STREAM_READ);
				Size[i] = Bytes;
			}
			FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, From);
			FOpenGLBase::glReadPixels(0, 0, SizeX, SizeY, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		}
		Fence[i] = FOpenGLBase::glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	}
	Skipped[i] = !bRead;

	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
#endif

	W[i] = SizeX;
	H[i] = SizeY;
	Valid[i] = 1;
	// (a frame drawn while the buffers are still being made at a new size
	// counts as no frame: the take waits for one at the right size)
	TagOf[i] = GMMResSettle > 0 ? -2 : GMMFrameTagDraw;
	if (GMMResSettle > 0)
		GMMResSettle--;
	Last = i;
	Cur = i ^ 1;
	MMCaptureBg();   // the pictures behind the scenes (MM_Background.cpp, MMD3D11Layers.cpp)
}

#ifndef MMD3D11

// From EndFlash, with the world drawn and nothing over it yet: the depth
// buffer into one of two buffers (see DepthOn; MMCaptureDepthCommit at the
// frame's end makes it the last). The scene is drawn bigger with SSAA and
// multisampled with MSAA: then the depth is shrunk (nearest sample) or
// resolved into a picture-sized depth buffer first.
// The framebuffer the depth of the frame can be read from at SizeX x SizeY:
// the scene's own, or - with SSAA or MSAA - a picture-sized copy made here
// (nearest sample: edges stay hard). Leaves the framebuffers bound as it found
// them only if the caller puts them back.
GLuint MM_DEVICE::MMDepthReadFrom(INT SizeX, INT SizeY, GLint Scissor)
{
	using namespace MMCapDev;
	GLuint Src = 0;
	UBOOL MSAA = 0;
	const INT b = Offscreen.CurrentBuffer;
	if (b >= 0 && b < FOffscreen::Buffers)
	{
		if (PrimaryRenderTarget == RENDERTARGET_Offscreen_MSAA && Offscreen.RenderTarget_MSAA[b].IsValid())
		{
			Src = Offscreen.RenderTarget_MSAA[b].FBO;
			MSAA = 1;
		}
		else if (PrimaryRenderTarget == RENDERTARGET_Swapchain && Offscreen.RenderTarget_Swapchain[b].IsValid())
			Src = Offscreen.RenderTarget_Swapchain[b].FBO;
		else if (PrimaryRenderTarget == RENDERTARGET_Offscreen && Offscreen.RenderTarget[b].IsValid())
			Src = Offscreen.RenderTarget[b].FBO;
	}
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	GLuint ReadFrom = Src;
	if (Src && (Scale > 1 || MSAA))
	{
		if (!DFbo)
			FOpenGLBase::glGenFramebuffers(1, &DFbo);
		if (!DRb || DRbW != SizeX || DRbH != SizeY)
		{
			if (DRb)
				FOpenGLBase::glDeleteRenderbuffers(1, &DRb);
			FOpenGLBase::glGenRenderbuffers(1, &DRb);
			FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, DRb);
			// the same format the scene's depth buffer is made with (a blit needs it: MMDepthFormat)
			FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER_EXT, MMDepthFormat(), SizeX, SizeY);
			FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, 0);
			FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, DFbo);
			FOpenGLBase::glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_EXT, MMDepthSlot(), GL_RENDERBUFFER_EXT, DRb);
			DRbW = SizeX;
			DRbH = SizeY;
		}
		if (Scissor)
			FOpenGLBase::glDisable(GL_SCISSOR_TEST);
		// A multisampled buffer is only resolved at its own size: with
		// supersampling too it is resolved into a full-size one first.
		if (MSAA && Scale > 1)
		{
			const INT BigX = SizeX * Scale, BigY = SizeY * Scale;
			if (!DFboBig)
				FOpenGLBase::glGenFramebuffers(1, &DFboBig);
			if (!DRbBig || DRbBigW != BigX || DRbBigH != BigY)
			{
				if (DRbBig)
					FOpenGLBase::glDeleteRenderbuffers(1, &DRbBig);
				FOpenGLBase::glGenRenderbuffers(1, &DRbBig);
				FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, DRbBig);
				FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER_EXT, MMDepthFormat(), BigX, BigY);
				FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, 0);
				FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, DFboBig);
				FOpenGLBase::glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_EXT, MMDepthSlot(), GL_RENDERBUFFER_EXT, DRbBig);
				DRbBigW = BigX;
				DRbBigH = BigY;
			}
			FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Src);
			FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, DFboBig);
			FOpenGLBase::glBlitFramebuffer(0, 0, BigX, BigY, 0, 0, BigX, BigY, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
			Src = DFboBig;
		}
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Src);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, DFbo);
		FOpenGLBase::glBlitFramebuffer(0, 0, SizeX * Scale, SizeY * Scale, 0, 0, SizeX, SizeY, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		if (Scissor)
			FOpenGLBase::glEnable(GL_SCISSOR_TEST);
		ReadFrom = DFbo;
	}

	return ReadFrom;
}

void MM_DEVICE::MMCaptureDepth()
{
	using namespace MMCapDev;
	if (!bOn || !DepthOn || !GL || !Viewport || DFailed)
		return;
	const INT SizeX = Viewport->SizeX, SizeY = Viewport->SizeY;
	if (SizeX <= 0 || SizeY <= 0)
		return;
	const INT i = DCur, Bytes = SizeX * SizeY * 4;

	FlushDrawBuffers();   // everything drawn so far into the depth buffer
	GLint PrevRead = 0, PrevDraw = 0, PrevPack = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	while (FOpenGLBase::glGetError() != GL_NO_ERROR) {}

	const GLuint ReadFrom = MMDepthReadFrom(SizeX, SizeY, Scissor);

	if (!DPbo[0])
		FOpenGLBase::glGenBuffers(2, DPbo);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, ReadFrom);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, DPbo[i]);
	if (DSize[i] != Bytes)
	{
		FOpenGLBase::glBufferData(GL_PIXEL_PACK_BUFFER, Bytes, nullptr, GL_STREAM_READ);
		DSize[i] = Bytes;
	}
	FOpenGLBase::glReadPixels(0, 0, SizeX, SizeY, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
	if (DFence[i])
		FOpenGLBase::glDeleteSync(DFence[i]);
	DFence[i] = FOpenGLBase::glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);

	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);

	const GLenum Err = FOpenGLBase::glGetError();
	if (Err != GL_NO_ERROR)
	{
		if (!DFailed)
			debugf(TEXT("%ls: the depth buffer could not be read (GL error 0x%x) - no depth maps"), MM_LOG, Err);
		DFailed = 1;
		DValid[i] = 0;
		return;
	}
	DW[i] = SizeX;
	DH[i] = SizeY;
	DValid[i] = 1;
	{
		DTagOf[i] = GMMResSettle > 0 ? -2 : GMMFrameTagDraw;
	}
	DPending = 1;
}

#else
// From EndFlash (or before the weapon), with the world drawn: the depth
// into one of two buffers on the card (MMRead::CopyDepth, MMD3D11Depth.cpp),
// the last one made at the frame's end (MMCaptureDepthCommit).
void MM_DEVICE::MMCaptureDepth()
{
	using namespace MMCapDev;
	if (!bOn || !DepthOn || !Viewport || DFailed)
		return;
	const INT SizeX = Viewport->SizeX, SizeY = Viewport->SizeY;
	if (SizeX <= 0 || SizeY <= 0)
		return;
	const INT i = DCur;
	DrawBatches();   // everything drawn so far into the depth buffer
	if (!MMRead::CopyDepth(i, SizeX, SizeY))
	{
		if (!DFailed)
			debugf(TEXT("%ls: the depth buffer could not be read - no depth maps"), MM_LOG);
		DFailed = 1;
		DValid[i] = 0;
		return;
	}
	DW[i] = SizeX;
	DH[i] = SizeY;
	DValid[i] = 1;
	DTagOf[i] = GMMResSettle > 0 ? -2 : GMMFrameTagDraw;
	DPending = 1;
}
#endif

// At the frame's end: the depth read during it is the last one.
void MM_DEVICE::MMCaptureDepthCommit()
{
	using namespace MMCapDev;
	if (!DPending)
		return;
	DPending = 0;
	DLast = DCur;
	DCur ^= 1;
}

// Whether the frame just drawn is the one asked for (TAG=<n> in Cmd; none
// asked: any). Error says why not.
static UBOOL MMTagReady(const TCHAR* Cmd, UBOOL bDepth, FString& Error)
{
	using namespace MMCapDev;
	INT Want;
	if (!Parse(Cmd, TEXT("TAG="), Want))
		return 1;
	const INT Have = bDepth ? (DLast >= 0 ? DTagOf[DLast] : -1) : (Last >= 0 ? TagOf[Last] : -1);
	if (Have == Want)
		return 1;
	NotReady++;
	Error = FString::Printf(TEXT("not ready - the frame just drawn is tag %i, this pass is tag %i"), Have, Want);
	return 0;
}

// The frame just drawn, to a file (and its depth map, with bDepth).
static FString PassFile(const TCHAR* Pass, INT FrameNo, const TCHAR* Ext);

namespace MMCapDev
{
	// A picture of a pass out: with motion blur, the pictures added up for
	// the pass and this one, averaged; then to its file (or video). Pixels
	// is taken over.
	// (bAlpha: its alpha kept in the file, where the format has one - Alpha
	// cutout; bYuv: Pixels is NV12, for a 4:2:0 video - TakeYuv, never with
	// the processor's motion blur)
	static UBOOL PictureOut(const TCHAR* Pass, INT FrameNo, uint8_t* Pixels, INT PW, INT PH, FLOAT Weight, FString& Error, UBOOL bAlpha = 0, UBOOL bYuv = 0)
	{
		const size_t Bytes = (size_t)PW * PH * 4;
		if (bYuv)
		{
			if (TakeFps <= 0.0 && MMTimeLockedFPS() > 0.0)
				MMVid::SetFps(MMTimeLockedFPS());
			FString File = FString::Printf(TEXT("%ls%ls%ls-%ls.%ls"), *Folder, PATH_SEPARATOR, *TakeName, Pass, MMCap::Extension(Format));
			MMVid::QueueYuv(*File, PW, PH, Pixels);
			Queued++;
			return 1;
		}
		FAccum* Acc = FindAccum(Pass, 0);
		if (Acc && Acc->N > 0)
		{
			if (Acc->W != PW || Acc->H != PH)
			{
				MMCap::FreeFrame(Pixels);
				Error = TEXT("the window changed size during the take - take stopped");
				return 0;
			}
			AddToAccum(*Acc, Pixels, Weight);
			AverageAccum(*Acc, Pixels);
		}
		if (MMCap::IsVideo(Format))
		{
			// one file per pass; its frame rate is set when its first frame comes
			if (TakeFps <= 0.0 && MMTimeLockedFPS() > 0.0)
				MMVid::SetFps(MMTimeLockedFPS());
			if (AlsoPng)
			{
				uint8_t* Copy = MMCap::NewFrame(Bytes);
				if (Copy)
				{
					memcpy(Copy, Pixels, Bytes);
					FString Png = PassFile(Pass, FrameNo, TEXT("png"));
					MMCap::Queue(*Png, PW, PH, Copy, MMCap::FMT_PNG, 100, bAlpha != 0);
				}
			}
			FString File = FString::Printf(TEXT("%ls%ls%ls-%ls.%ls"), *Folder, PATH_SEPARATOR, *TakeName, Pass, MMCap::Extension(Format));
			MMVid::Queue(*File, PW, PH, Pixels, bAlpha != 0);
			Queued++;
			return 1;
		}
		FString File = PassFile(Pass, FrameNo, MMCap::Extension(Format));
		MMCap::Queue(*File, PW, PH, Pixels, Format, TakeQuality, bAlpha != 0);
		Queued++;
		return 1;
	}

	// A picture added to a pass's motion blur (taken over).
	static UBOOL AccumAdd(const TCHAR* Pass, uint8_t* Pixels, INT PW, INT PH, FLOAT Weight, FString& Error)
	{
		FAccum* Acc = FindAccum(Pass, 1);
		if (!Acc)
		{
			MMCap::FreeFrame(Pixels);
			Error = TEXT("too many passes to blur (16 at most)");
			return 0;
		}
		if (Acc->N > 0 && (Acc->W != PW || Acc->H != PH))
		{
			MMCap::FreeFrame(Pixels);
			Error = TEXT("the window changed size during the take - take stopped");
			return 0;
		}
		if (!Acc->Sum || Acc->W != PW || Acc->H != PH)
		{
			if (Acc->Sum)
				free(Acc->Sum);
			Acc->W = PW;
			Acc->H = PH;
			Acc->Sum = (float*)calloc((size_t)PW * PH * 3, sizeof(float));
			Acc->N = 0;
			Acc->WSum = 0.0f;
			if (!Acc->Sum)
			{
				MMCap::FreeFrame(Pixels);
				Error = TEXT("out of memory");
				return 0;
			}
		}
		AddToAccum(*Acc, Pixels, Weight);
		MMCap::FreeFrame(Pixels);
		return 1;
	}
}

UBOOL MM_DEVICE::MMCaptureShot(const TCHAR* Pass, INT FrameNo, FString& Error, UBOOL bDepth, FLOAT Weight, UBOOL bMatte, UBOOL bNoSave, UBOOL bWire)
{
	using namespace MMCapDev;
	if (MMLive::On)
	{
		Error = TEXT("a live recording runs (MOVIELIVE STOP first)");
		return 0;
	}
	if (!bOn)
	{
		Error = TEXT("no capture running (MOVIECAPTURE BEGIN first)");
		return 0;
	}
	if (Last < 0 || !Valid[Last])
	{
		Missing++;
		Error = TEXT("no frame drawn yet since the capture began");
		return 0;
	}
	// A file that could not be written stops the take: the rest would fail
	// the same way.
	{
		MMCap::FStats S = MMCap::Stats();
		if (S.Failed > 0)
		{
			Error = FString::Printf(TEXT("writing failed (%ls) - take stopped"), S.LastError);
			return 0;
		}
	}
	// Never fill the disk: stop while CaptureMinFreeMB is still free, counting
	// what is waiting to be written as if it were already there.
	{
#ifdef _WIN32
		ULARGE_INTEGER Free;
		if (GetDiskFreeSpaceExW(*Folder, &Free, nullptr, nullptr))
		{
			MMCap::FStats S = MMCap::Stats();
			const DOUBLE Waiting = (DOUBLE)Max<INT>(0, Queued - (INT)S.Written) * (DOUBLE)W[Last] * (DOUBLE)H[Last] * 3.0;
			const DOUBLE FreeMB = ((DOUBLE)Free.QuadPart - Waiting) / (1024.0 * 1024.0);
			if (FreeMB < (DOUBLE)Max(CaptureMinFreeMB, 0))
			{
				Error = FString::Printf(TEXT("disk nearly full (%.0f MB free, CaptureMinFreeMB=%i) - take stopped"), FreeMB, CaptureMinFreeMB);
				return 0;
			}
		}
#endif
	}
	const INT i = Last;
	// with motion blur on the graphics card: this picture added there too,
	// and the average read back (MM_GpuBlur.cpp) - nothing else is
	uint8_t* Pixels = nullptr;
	UBOOL bYuv = 0;
	INT PW = W[i], PH = H[i];
	if (GMMFillRatio > 0.0f && MMGpuBlurOn())
		MMFillPrepare(Pass, GMMFillRatio, W[i], H[i]);
	if (!bNoSave && MMGpuBlurCount(Pass) > 0)
	{
		MMCapDev::CheckAdd(Pass, Weight);
		bYuv = MMCapDev::TakeYuv;
		if (!MMCapDev::GpuAdd(Pass, -1, Weight) || !(Pixels = MMCapDev::GpuResolve(Pass, PW, PH, bYuv)))
		{
			Error = TEXT("the graphics card could not finish the motion blur");
			return 0;
		}
		MMCapDev::CheckCompare(Pass, Pixels, PW, PH);
	}
	else
	{
		Pixels = MMCapDev::ReadLastFrame(Error, &bYuv);
		if (!Pixels)
			return 0;
	}
	if (bDepth)
		MMCaptureDepthSave(FrameNo);
	// the pass's own picture first (its file is the one the sound goes in),
	// then the matte drawn behind the scenes with this frame (MOVIEMATTEBG)
	if (bNoSave)
		MMCap::FreeFrame(Pixels);
	else if (!MMCapDev::PictureOut(Pass, FrameNo, Pixels, PW, PH, Weight, Error, 0, bYuv))
		return 0;
	// the pictures made behind the scenes with this frame (MM_Background.cpp)
	const UBOOL bLayer[MM_BG_LAYERS] = { bMatte, bWire };
	const TCHAR* LayerName[MM_BG_LAYERS] = { TEXT("Matte"), TEXT("Wire") };
	for (INT L = 0; L < MM_BG_LAYERS; L++)
	{
		if (!bLayer[L])
			continue;
		INT LW = 0, LH = 0;
		uint8_t* M = nullptr;
		if (MMGpuBlurCount(LayerName[L]) > 0)
		{
			if (!MMCapDev::GpuAdd(LayerName[L], L, Weight) || !(M = MMCapDev::GpuResolve(LayerName[L], LW, LH)))
			{
				Error = TEXT("the graphics card could not finish the motion blur");
				return 0;
			}
		}
		else
			M = MMBgReadLast(L, LW, LH, W[i], H[i]);
		if (M && !MMCapDev::PictureOut(LayerName[L], FrameNo, M, LW, LH, Weight, Error, GMMBg[L].Transparent))
			return 0;
	}
	return 1;
}

UBOOL MM_DEVICE::MMDepthWeapon()
{
	return MMCapDev::DSet.Weapon != 0;
}

// An image of a pass: in a folder of its own inside the take's,
// ...\\Capture2\\Capture2-Depth\\Capture2-Depth-000000012.png (made as needed).
// (Video files stay in the take's folder, one per pass.)
static FString PassFile(const TCHAR* Pass, INT FrameNo, const TCHAR* Ext)
{
	using namespace MMCapDev;
	const FString Dir = FString::Printf(TEXT("%ls%ls%ls-%ls"), *Folder, PATH_SEPARATOR, *TakeName, Pass);
	static FString LastMade[16];
	static INT NextSlot = 0;
	UBOOL Made = 0;
	for (INT i = 0; i < 16; i++)
		if (LastMade[i] == Dir)
			Made = 1;
	if (!Made)
	{
		MakeDir(Dir);
		LastMade[NextSlot] = Dir;
		NextSlot = (NextSlot + 1) % 16;
	}
	return FString::Printf(TEXT("%ls%ls%ls-%ls-%09i.%ls"), *Dir, PATH_SEPARATOR, *TakeName, Pass, FrameNo, Ext);
}

// The depth map settings as they are now, with the view's angle.
MMCap::FDepthParams MM_DEVICE::MMDepthParams()
{
	using namespace MMCapDev;
	MMCap::FDepthParams P = DSet;
	if (!DSetFar)
		P.Far = Max(CaptureDepthRange, 1.0f);
#ifdef MMD3D11
	// (MMD3D11Depth.cpp gives the depth as OpenGL's with these planes)
	P.NearZ = 1.0f;
	P.FarZ = 32768.0f;
#else
	P.NearZ = zNear;
	P.FarZ = zFar;
#endif
	return P;
}

#ifndef MMD3D11

// The depth of the frame as drawn so far, read at once into Out (SizeX x
// SizeY floats, rows bottom-up): for the depth view, not for takes (it waits
// for the graphics card).
UBOOL MM_DEVICE::MMDepthReadNow(float* Out, INT SizeX, INT SizeY)
{
	FlushDrawBuffers();
	GLint PrevRead = 0, PrevDraw = 0, PrevPack = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	while (FOpenGLBase::glGetError() != GL_NO_ERROR) {}
	const GLuint ReadFrom = MMDepthReadFrom(SizeX, SizeY, Scissor);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, ReadFrom);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	FOpenGLBase::glReadPixels(0, 0, SizeX, SizeY, GL_DEPTH_COMPONENT, GL_FLOAT, Out);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
	return FOpenGLBase::glGetError() == GL_NO_ERROR;
}

#endif

// The depth map of the last frame drawn, saved as CaptureK-Depth-<n>.png (or .exr).
void MM_DEVICE::MMCaptureDepthSave(INT FrameNo)
{
	using namespace MMCapDev;
	if (!(DepthOn && DLast >= 0 && DValid[DLast]))
		return;
	const INT d = DLast;
#ifndef MMD3D11
	if (DFence[d])
	{
		FOpenGLBase::glClientWaitSync(DFence[d], GL_SYNC_FLUSH_COMMANDS_BIT, (GLuint64)2000000000);
		FOpenGLBase::glDeleteSync(DFence[d]);
		DFence[d] = nullptr;
	}
#endif
	const size_t DBytes = (size_t)DW[d] * DH[d] * 4;
	uint8_t* Z = MMCap::NewFrame(DBytes);
	if (!Z)
		return;
#ifdef MMD3D11
	if (!MMRead::TakeDepth(d, (float*)Z, DW[d], DH[d]))
	{
		MMCap::FreeFrame(Z);
		return;
	}
#else
	GLint PrevPack2 = 0;
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack2);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, DPbo[d]);
	void* ZData = FOpenGLBase::glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)DBytes, GL_MAP_READ_BIT);
	if (ZData)
	{
		memcpy(Z, ZData, DBytes);
		FOpenGLBase::glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
	}
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack2);
	if (!ZData)
	{
		MMCap::FreeFrame(Z);
		return;
	}
#endif
	const MMCap::FDepthParams P = MMDepthParams();
	if (P.Exr == 2)
	{
		// as the take's own frames: 8-bit grey in its format (images or a video of its own)
		uint8_t* Grey = MMCap::NewFrame(DBytes);
		if (Grey)
		{
			MMCap::DepthToRGBA((const float*)Z, Grey, DW[d], DH[d], P, AccumThreads);
			if (MMCap::IsVideo(Format))
			{
				FString VFile = FString::Printf(TEXT("%ls%ls%ls-Depth.%ls"), *Folder, PATH_SEPARATOR, *TakeName, MMCap::Extension(Format));
				MMVid::Queue(*VFile, DW[d], DH[d], Grey);
			}
			else
			{
				FString IFile = PassFile(TEXT("Depth"), FrameNo, MMCap::Extension(Format));
				MMCap::Queue(*IFile, DW[d], DH[d], Grey, Format, TakeQuality);
			}
			DepthQueued++;
		}
		MMCap::FreeFrame(Z);
	}
	else
	{
		FString DFile = PassFile(TEXT("Depth"), FrameNo, P.Exr ? TEXT("exr") : TEXT("png"));
		MMCap::QueueDepth(*DFile, DW[d], DH[d], Z, P);
		DepthQueued++;
	}
}

// MOVIEACCUM <pass>: the frame just drawn added to the pass's motion blur
// (the next MOVIESHOT of that pass gives the average of all of them).
UBOOL MM_DEVICE::MMCaptureAccum(const TCHAR* Pass, FString& Error, FLOAT Weight, UBOOL bMatte, UBOOL bNoSave, UBOOL bWire)
{
	using namespace MMCapDev;
	if (MMLive::On)
	{
		Error = TEXT("a live recording runs (MOVIELIVE STOP first)");
		return 0;
	}
	if (!bOn)
	{
		Error = TEXT("no capture running (MOVIECAPTURE BEGIN first)");
		return 0;
	}
	if (Last < 0 || !Valid[Last])
	{
		Missing++;
		Error = TEXT("no frame drawn yet since the capture began");
		return 0;
	}
	// On the graphics card (MM_GpuBlur.cpp, MMD3D11Blur.cpp): nothing read back at all.
	if (MMGpuBlurOn())
	{
		if (GMMFillRatio > 0.0f)
			MMFillPrepare(Pass, GMMFillRatio, W[Last], H[Last]);
		const UBOOL bLayer[MM_BG_LAYERS] = { bMatte, bWire };
		const TCHAR* LayerName[MM_BG_LAYERS] = { TEXT("Matte"), TEXT("Wire") };
		for (INT L = 0; L < MM_BG_LAYERS; L++)
			if (bLayer[L] && !GpuAdd(LayerName[L], L, Weight))
			{
				Error = TEXT("the graphics card could not add the picture up");
				return 0;
			}
		if (!bNoSave && !GpuAdd(Pass, -1, Weight))
		{
			Error = TEXT("the graphics card could not add the picture up");
			return 0;
		}
		if (!bNoSave)
			CheckAdd(Pass, Weight);
		return 1;
	}
	// the pictures behind the scenes, into their own blurs
	{
		const UBOOL bLayer[MM_BG_LAYERS] = { bMatte, bWire };
		const TCHAR* LayerName[MM_BG_LAYERS] = { TEXT("Matte"), TEXT("Wire") };
		for (INT L = 0; L < MM_BG_LAYERS; L++)
		{
			if (!bLayer[L])
				continue;
			INT LW = 0, LH = 0;
			uint8_t* M = MMBgReadLast(L, LW, LH, W[Last], H[Last]);
			if (M && !AccumAdd(LayerName[L], M, LW, LH, Weight, Error))
				return 0;
		}
	}
	if (bNoSave)
		return 1;
	FAccum* Acc = FindAccum(Pass, 1);
	if (!Acc)
	{
		Error = TEXT("too many passes to blur (16 at most)");
		return 0;
	}
	if (Acc->N > 0 && (Acc->W != W[Last] || Acc->H != H[Last]))
	{
		Error = TEXT("the window changed size during the take - take stopped");
		return 0;
	}
	uint8_t* Pixels = ReadLastFrame(Error);
	if (!Pixels)
		return 0;
	if (!Acc->Sum || Acc->W != W[Last] || Acc->H != H[Last])
	{
		if (Acc->Sum)
			free(Acc->Sum);
		Acc->W = W[Last];
		Acc->H = H[Last];
		Acc->Sum = (float*)calloc((size_t)Acc->W * Acc->H * 3, sizeof(float));
		Acc->N = 0;
		Acc->WSum = 0.0f;
		if (!Acc->Sum)
		{
			MMCap::FreeFrame(Pixels);
			Error = TEXT("out of memory");
			return 0;
		}
	}
	AddToAccum(*Acc, Pixels, Weight);
	MMCap::FreeFrame(Pixels);
	return 1;
}

// The viewport the capture commands came through (MMCaptureExec): what the
// takes are named after is read from its level.
static UViewport* GTakeViewport = nullptr;

// What a take is named after (L): the demo playing (its file's name, as
// udemo or the console's demoplay opened it), else the level being played.
static FString TakeLevel()
{
	UViewport* V = GTakeViewport;
	if (!V || !V->Actor || !V->Actor->XLevel)
		return TEXT("Take");
	ULevel* L = V->Actor->XLevel;
	UDemoRecDriver* D = L->DemoRecDriver ? Cast<UDemoRecDriver>(L->DemoRecDriver) : nullptr;
	if (D && D->ServerConnection && D->DemoFilename.Len())
	{
		FString N = D->DemoFilename;
		INT i;
		while ((i = N.InStr(TEXT("\\"))) >= 0 || (i = N.InStr(TEXT("/"))) >= 0)
			N = N.Mid(i + 1);
		if (N.Right(4).Caps() == TEXT(".DEM"))
			N = N.LeftChop(4);
		if (N.Len())
			return N;
	}
	if (L->GetOuter())
		return FString(L->GetOuter()->GetName());
	return TEXT("Take");
}

// Letters, digits, - and _ kept, the rest made _ (with [ ] ( ) kept too
// when bLevel: level and demo names use them, DM-Deck16][); at most 64.
static FString TakeSafe(const FString& In, UBOOL bLevel = 0)
{
	FString Out = In.Left(64);
	for (INT i = 0; i < Out.Len(); i++)
	{
		TCHAR& C = ((TCHAR*)*Out)[i];
		if (appIsAlnum(C) || C == '-' || C == '_')
			continue;
		if (bLevel && (C == '[' || C == ']' || C == '(' || C == ')'))
			continue;
		C = '_';
	}
	return Out;
}

// The take's name from a pattern (NAME= or PATTERN=), its codes filled in.
// A code is a capital letter standing alone (between anything but
// letters): L the level (the demo's name while one plays), Y the year (4 digits), M month, D day, H hour,
// O minute, S second (the time the take begins, local). Any other letters
// stay as they are, and anything else is letters, digits, - and _ (the
// rest made _).
static FString TakeExpand(const FString& Pattern)
{
	INT Year, Month, DayOfWeek, Day, Hour, Min, Sec, MSec;
	appSystemTime(Year, Month, DayOfWeek, Day, Hour, Min, Sec, MSec);
	FString Out;
	const TCHAR* P = *Pattern;
	while (P && *P)
	{
		if (!appIsAlpha(*P))
		{
			TCHAR One[2] = { *P++, 0 };
			Out += TakeSafe(One);
			continue;
		}
		FString W;
		while (*P && appIsAlpha(*P))
		{
			TCHAR One[2] = { *P++, 0 };
			W += One;
		}
		const TCHAR C = W.Len() == 1 ? (*W)[0] : 0;
		if (C == 'L') W = TakeSafe(TakeLevel(), 1);
		else if (C == 'Y') W = FString::Printf(TEXT("%04i"), Year);
		else if (C == 'M') W = FString::Printf(TEXT("%02i"), Month);
		else if (C == 'D') W = FString::Printf(TEXT("%02i"), Day);
		else if (C == 'H') W = FString::Printf(TEXT("%02i"), Hour);
		else if (C == 'O') W = FString::Printf(TEXT("%02i"), Min);
		else if (C == 'S') W = FString::Printf(TEXT("%02i"), Sec);
		Out += W;
	}
	return Out.Left(120);
}

// The folder the next take would get, and Base (no trailing separator):
// the pattern filled in (see TakeExpand), with _1, _2... after it when that
// name is taken; with no pattern, Capture1, Capture2... (the lowest free).
static FString NextTake(const FString& Path, FString& Base, const FString& Pattern)
{
	using namespace MMCapDev;
	Base = Path.Len() ? Path : FString(TEXT("..\\MovieRecording"));
	while (Base.Len() > 1 && (Base.Right(1) == TEXT("\\") || Base.Right(1) == TEXT("/")))
		Base = Base.LeftChop(1);
	const FString Front = Pattern.Len() ? TakeExpand(Pattern) : FString();
	if (!Front.Len())
	{
		for (INT K = 1; K < 100000; K++)
		{
			FString Take = FString::Printf(TEXT("Capture%i"), K);
			if (!Exists(Base + PATH_SEPARATOR + Take))
				return Take;
		}
		return TEXT("Capture");
	}
	if (!Exists(Base + PATH_SEPARATOR + Front))
		return Front;
	for (INT K = 1; K < 1000; K++)
	{
		FString Take = Front;
		Take += FString::Printf(TEXT("_%i"), K);
		if (!Exists(Base + PATH_SEPARATOR + Take))
			return Take;
	}
	return Front;
}

// Options a take can bring with it, overriding the settings for that take:
// FORMAT=PNG|QOI|JPG|TGA|BMP|MagicYUV|UTVideo|FFV1|ProRes|DNxHR|H264_NVENC|HEVC_NVENC|AV1_NVENC|
//        MPEG4|H264_MF|HEVC_MF|H264_AMF|HEVC_AMF|AV1_AMF|H264_VAAPI|HEVC_VAAPI|AV1_VAAPI
//        (the AMF and VA-API ones are the same AMD/Intel formats: see ForThisMachine)
// QUALITY=1-100  PATH=<folder> (quoted if it has spaces)  FPS=<frames per second, video>
// THREADS=AUTO|ALL|HALF|QUARTER|ONE|<n>  (how many of the processor's threads encode;
//        ALL: every one, at full power - see MMCap::SetFullPower)
// PATTERN="<text>" (or NAME=) the take's name, with codes (see TakeExpand):
// PATTERN="L_Y-M-D__H-O-S". Without one: Capture1, Capture2...
// The mod's AMD/Intel formats, as this machine makes them: AMD's own
// encoder (AMF) on Windows, VA-API on Linux (AMD and Intel). On Windows
// without an AMD card (Intel), H.264 and H.265 go through Windows' own
// encoder (MF). Whether AMF opens is asked once per format.
static INT ForThisMachine(INT Fmt)
{
#ifdef _WIN32
	if (Fmt >= MMCap::FMT_H264_VAAPI && Fmt <= MMCap::FMT_AV1_VAAPI)
		Fmt = Fmt - MMCap::FMT_H264_VAAPI + MMCap::FMT_H264_AMF;
	if (Fmt == MMCap::FMT_H264_AMF || Fmt == MMCap::FMT_HEVC_AMF)
	{
		static INT AmfOk[2] = { -1, -1 };
		const INT k = (Fmt == MMCap::FMT_H264_AMF) ? 0 : 1;
		if (AmfOk[k] < 0)
		{
			wchar_t Why[512] = L"";
			AmfOk[k] = MMVid::Check(Fmt, Why, 512) ? 1 : 0;
		}
		if (!AmfOk[k])
			Fmt = k ? MMCap::FMT_HEVC_MF : MMCap::FMT_H264_MF;
	}
#else
	if (Fmt >= MMCap::FMT_H264_AMF && Fmt <= MMCap::FMT_AV1_AMF)
		Fmt = Fmt - MMCap::FMT_H264_AMF + MMCap::FMT_H264_VAAPI;
#endif
	return Fmt;
}

static void TakeOptions(const TCHAR* Cmd, INT& Fmt, INT& Quality, FString& Path, FString& Name)
{
	TCHAR Word[1024];
	if (Parse(Cmd, TEXT("PATTERN="), Word, ARRAY_COUNT(Word)) || Parse(Cmd, TEXT("NAME="), Word, ARRAY_COUNT(Word)))
		Name = Word;
	if (Parse(Cmd, TEXT("FORMAT="), Word, ARRAY_COUNT(Word)))
		for (INT f = 0; f < MMCap::FMT_MAX; f++)
			if (appStricmp(Word, MMCap::Name(f)) == 0)
				Fmt = f;
	INT Q;
	if (Parse(Cmd, TEXT("QUALITY="), Q))
		Quality = Clamp(Q, 1, 100);
	if (Parse(Cmd, TEXT("PATH="), Word, ARRAY_COUNT(Word)) && Word[0])
		Path = Word;
	Fmt = ForThisMachine(Fmt);

#ifndef _WIN32
	// the default and most saved paths are written with '\' ("..\MovieRecording")
	for (TCHAR* C = (TCHAR*)*Path; C && *C; C++)
		if (*C == '\\')
			*C = '/';
#endif
}

// Whether a folder is there.
static UBOOL FolderExists(const FString& Folder)
{
#ifdef _WIN32
	const DWORD A = GetFileAttributesW(*MMCapDev::FullPath(Folder));
	return A != INVALID_FILE_ATTRIBUTES && (A & FILE_ATTRIBUTE_DIRECTORY);
#else
	char Utf[4096];
	strncpy(Utf, appToAnsi(*Folder), sizeof(Utf) - 1);
	Utf[sizeof(Utf) - 1] = 0;
	struct stat St;
	return stat(Utf, &St) == 0 && S_ISDIR(St.st_mode);
#endif
}

// Folder shown in the system's file manager: Explorer on Windows, the
// desktop's own (xdg-open) on Linux, without waiting for it.
static UBOOL OpenFolder(const FString& Folder)
{
#ifdef _WIN32
	const FString Full = MMCapDev::FullPath(Folder);
	return (INT_PTR)ShellExecuteW(nullptr, L"open", *Full, nullptr, nullptr, SW_SHOWNORMAL) > 32;
#else
	char Utf[4096];
	strncpy(Utf, appToAnsi(*Folder), sizeof(Utf) - 1);
	Utf[sizeof(Utf) - 1] = 0;
	char Real[PATH_MAX];
	const char* Arg = realpath(Utf, Real) ? Real : Utf;
	char Prog[] = "xdg-open";
	char* Argv[] = { Prog, (char*)Arg, nullptr };
	pid_t Pid = 0;
	if (posix_spawnp(&Pid, Prog, nullptr, nullptr, Argv, environ) != 0)
		return 0;
	std::thread([Pid]() { int St; waitpid(Pid, &St, 0); }).detach();
	return 1;
#endif
}

static INT TakeThreads(const TCHAR* Cmd, INT Default)
{
	TCHAR Word[64];
	const INT Cores = MMCap::Cores();
	if (MMDevInt(L"MMGL_THREADS", 0) > 0)   // test: many threads on a small machine
		return MMDevInt(L"MMGL_THREADS", 0);
	if (!Parse(Cmd, TEXT("THREADS="), Word, ARRAY_COUNT(Word)))
		return Default;
	if (appStricmp(Word, TEXT("HALF")) == 0)    return Max(1, Cores / 2);
	if (appStricmp(Word, TEXT("QUARTER")) == 0) return Max(1, Cores / 4);
	if (appStricmp(Word, TEXT("ONE")) == 0)     return 1;
	if (appStricmp(Word, TEXT("AUTO")) == 0)    return 0;
	if (appStricmp(Word, TEXT("ALL")) == 0)     return Cores;
	return Max(0, appAtoi(Word));
}

// THREADS=ALL: the take at full power (before its threads are started).
static void TakePower(const TCHAR* Cmd)
{
	TCHAR Word[64];
	MMCap::SetFullPower(Parse(Cmd, TEXT("THREADS="), Word, ARRAY_COUNT(Word)) && appStricmp(Word, TEXT("ALL")) == 0);
}

UBOOL MM_DEVICE::MMCaptureBegin(FString& Reply, const TCHAR* Options)
{
	GMMReadSkip = 0;
	using namespace MMCapDev;
	if (MMLive::On)
	{
		Reply = FString::Printf(TEXT("%ls: a live recording runs (MOVIELIVE STOP first)"), MM_LOG);
		return 0;
	}
	if (bOn)
		MMCaptureEnd(Reply);

	INT Fmt = Clamp<INT>(CaptureFormat, 0, MMCap::FMT_MAX - 1);
	FString Path = CapturePath;
	TakeQuality = CaptureQuality;
	FString Name;
	TakeOptions(Options, Fmt, TakeQuality, Path, Name);
	FLOAT F = 0.f;
	TakeFps = Parse(Options, TEXT("FPS="), F) ? Max(F, 0.f) : 0.0;
	INT A = 0;
	AlsoPng = Parse(Options, TEXT("ALSOPNG="), A) && A != 0;
	A = 0;
	DepthOn = Parse(Options, TEXT("DEPTH="), A) && A != 0;
	DepthQueued = 0;
	DValid[0] = DValid[1] = 0;
	DLast = -1;
	FreeAccums();
	BlurBright = 0;   // MOVIEBLUR BRIGHT after the BEGIN, for the take
	{
		const INT T = TakeThreads(Options, CaptureThreads);
		AccumThreads = (T > 0) ? T : Max(1, MMCap::Cores() - 1);
	}
	if (MMDevFlag(L"MMGL_ALSOPNG"))
		AlsoPng = 1;

	// A video format: the libraries and the encoder are checked before any
	// folder is made.
	if (MMCap::IsVideo(Fmt))
	{
		wchar_t Why[512] = L"";
		if (!MMVid::Check(Fmt, Why, 512))
		{
			Reply = FString::Printf(TEXT("%ls: cannot record %ls - %ls"), MM_LOG, MMCap::Name(Fmt), Why);
			return 0;
		}
	}

	FString Base;
	NextTake(Path, Base, Name);
	if (!MakeDirs(Base))
	{
		Reply = FString::Printf(TEXT("%ls: could not make the folder %ls"), MM_LOG, *FullPath(Base));
		return 0;
	}
	TakeName = NextTake(Path, Base, Name);
	Folder = FullPath(Base + PATH_SEPARATOR + TakeName);
	if (!MakeDir(Folder))
	{
		Reply = FString::Printf(TEXT("%ls: could not make the folder %ls"), MM_LOG, *Folder);
		return 0;
	}

	Format = Fmt;
	TakePower(Options);
#ifdef MMD3D11
	TakeYuv = 0;
#else
	TakeYuv = MMCap::IsYuv420(Format) && !AlsoPng && GetContextType() == CONTEXTTYPE_GL3
		&& MMGpuYuvOn() && !CheckOn() && !MMDevFlag(L"MMGL_CPUYUV");   // (test: the processor's conversion)
#endif
	if (MMCap::IsVideo(Format))
	{
		const DOUBLE Fps = TakeFps > 0.0 ? TakeFps : (MMTimeLockedFPS() > 0.0 ? MMTimeLockedFPS() : 60.0);
		MMVid::Begin(Format, TakeQuality, Fps, TakeThreads(Options, CaptureThreads), Clamp(CaptureQueue, 2, 1000));
		if (AlsoPng || DepthOn)
			MMCap::Start(TakeThreads(Options, CaptureThreads), Clamp(CaptureQueue, 2, 1000));
	}
	else
		MMCap::Start(TakeThreads(Options, CaptureThreads), Clamp(CaptureQueue, 2, 1000));
	MMCap::ResetStats();
	Queued = 0;
	Missing = 0;
	NotReady = 0;
	Valid[0] = Valid[1] = 0;
	MMBgReset();
	MMGpuBlurReset();
	MMFillReset();
	TagOf[0] = TagOf[1] = DTagOf[0] = DTagOf[1] = -1;
	Last = -1;
	StartTime = Seconds();
	MMProf::Reset();
	bOn = 1;
	Reply = FString::Printf(TEXT("%ls: capture %ls to %ls (%ls, %i threads)"), MM_LOG, *TakeName, *Folder, MMCap::Name(Format),
		MMCap::IsVideo(Format) ? MMVid::Threads() : MMCap::Threads());
	return 1;
}

UBOOL MM_DEVICE::MMCaptureEnd(FString& Reply)
{
	using namespace MMCapDev;
	GMMReadSkip = 0;
	if (MMLive::On)
	{
		Reply = FString::Printf(TEXT("%ls: a live recording runs (MOVIELIVE STOP first)"), MM_LOG);
		return 0;
	}
	if (!bOn)
	{
		Reply = FString::Printf(TEXT("%ls: no capture running"), MM_LOG);
		return 0;
	}
	bOn = 0;
	GMMNoSwap = 0;
	FreeAccums();
	MMCap::Drain();
	MMVid::End();   // the video files finished and closed
	const bool bWasFull = MMCap::FullPower();
	MMCap::SetFullPower(false);
	MMCap::FStats S = MMCap::Stats();
	DOUBLE Elapsed = Seconds() - StartTime;
	Reply = FString::Printf(TEXT("%ls: capture %ls done - %i frames written, %i failed, %.1f MB, %.1f s (%.1f ms encoding per frame per thread)%ls%ls"), MM_LOG,
		*TakeName, (INT)S.Written, (INT)S.Failed, (DOUBLE)S.Bytes / (1024.0 * 1024.0), Elapsed,
		S.Written ? 1000.0 * S.EncodeSeconds / (DOUBLE)S.Written : 0.0,
		S.Failed ? TEXT(", last failed: ") : TEXT(""), S.Failed ? S.LastError : TEXT(""));
	if (Missing)
		Reply += FString::Printf(TEXT(", %i shots asked for before a frame was drawn"), Missing);
	if (NotReady)
		Reply += FString::Printf(TEXT(", %i times a frame was drawn again before its pass was ready"), NotReady);
	if (DepthOn)
		Reply += FString::Printf(TEXT(", %i depth maps"), DepthQueued);
	if (TakeYuv)
		Reply += TEXT(", colours converted on the graphics card");
	if (MMProf::Frames > 0)
	{
		const DOUBLE F = 1000.0 / (DOUBLE)MMProf::Frames;
		Reply += FString::Printf(TEXT(", per frame: game %.1f ms, drawing %.1f ms, capture %.1f ms, showing %.1f ms (%i of %i frames shown)"),
			MMProf::Sum[0] * F, MMProf::Sum[1] * F, MMProf::Sum[2] * F, MMProf::Sum[3] * F,
			MMProf::Shown, MMProf::Frames);
	}
	if (S.WaitSeconds >= 0.05)
		Reply += FString::Printf(TEXT(", %.1f s of it waiting for the frames to be written (%ls would make the take quicker)"), S.WaitSeconds,
			bWasFull ? TEXT("a faster format") : TEXT("Use all hardware resources or a faster format"));
	if (MMCap::IsVideo(Format))
	{
		wchar_t R[2048] = L"";
		MMVid::TakeReport(R, 2048);
		if (R[0])
			Reply += FString::Printf(TEXT(" - %ls"), R);
	}
	return 1;
}

void MM_DEVICE::MMCaptureExit()
{
	using namespace MMCapDev;
	if (MMLive::On)
	{
		FString Reply;
		MMLiveStop(nullptr, Reply, 0);
		debugf(TEXT("%ls"), *Reply);
	}
	if (bOn)
	{
		FString Reply;
		MMCaptureEnd(Reply);
		debugf(TEXT("%ls"), *Reply);
	}
	MMCap::Stop();
	MMVid::End();
	FreeAccums();
#ifdef MMD3D11
	MMRead::Release();
	Valid[0] = Valid[1] = 0;
	MMBgReset();
	MMGpuBlurReset();
	MMFillReset();
#else
	if (GL && Pbo[0])
	{
		for (INT i = 0; i < 2; i++)
			if (Fence[i])
				FOpenGLBase::glDeleteSync(Fence[i]);
		FOpenGLBase::glDeleteBuffers(2, Pbo);
	}
	if (GL && DPbo[0])
	{
		for (INT i = 0; i < 2; i++)
			if (DFence[i])
				FOpenGLBase::glDeleteSync(DFence[i]);
		FOpenGLBase::glDeleteBuffers(2, DPbo);
		if (DFbo)
			FOpenGLBase::glDeleteFramebuffers(1, &DFbo);
		if (DRb)
			FOpenGLBase::glDeleteRenderbuffers(1, &DRb);
		if (DFboBig)
			FOpenGLBase::glDeleteFramebuffers(1, &DFboBig);
		if (DRbBig)
			FOpenGLBase::glDeleteRenderbuffers(1, &DRbBig);
	}
	DPbo[0] = DPbo[1] = 0;
	DFence[0] = DFence[1] = nullptr;
	DSize[0] = DSize[1] = 0;
	DValid[0] = DValid[1] = 0;
	DLast = -1;
	DFbo = DRb = 0;
	DRbW = DRbH = 0;
	DFboBig = DRbBig = 0;
	DRbBigW = DRbBigH = 0;
	Pbo[0] = Pbo[1] = 0;
	Fence[0] = Fence[1] = nullptr;
	Size[0] = Size[1] = 0;
	Valid[0] = Valid[1] = 0;
	MMBgReset();
	MMGpuBlurReset();
	MMFillReset();
#endif
	Last = -1;
}

/*-----------------------------------------------------------------------------
	Live recording.

	MOVIELIVE START [options] | STOP | TOGGLE [options], MOVIEREC: the game as
	it is played - offline or online, any level, at its own speed - into one
	video file, the way a screen recorder makes one: the finished picture of
	each frame, before the notes are drawn over it. Nothing about the game
	changes. The sound is the game's own, as it plays (MM_LiveAudio.cpp).

	The file runs at a steady rate (FPS=, 60 by default): every frame drawn
	takes the file's frames that fall due by the time it is drawn, so a slow
	frame fills several and frames drawn faster than the file's rate are not
	read back at all. Picture and sound both follow the wall clock.

	The format is the first of these that this machine can make: H.264 on an
	NVIDIA card, on an AMD card, through Windows on whichever card it can (or
	on the processor, Windows' own encoder), then MPEG-4 on the processor.
	FORMAT=<a video format> picks one. The processor's formats are said in
	the note: they cost the game frames.

	Options as for MOVIECAPTURE BEGIN (PATH= PATTERN= QUALITY= THREADS=),
	FPS= and FORMAT=. Without any: LiveOptions (MOVIELIVE SET <options>,
	which UTMovieMaker's Record tab sends).
-----------------------------------------------------------------------------*/

bool MMLiveAudioBegin(wchar_t* Why, wchar_t* How, int Len);
void MMLiveAudioEnd();

namespace MMLive
{
	// How the note names a format.
	static const TCHAR* Speak(INT Fmt, UBOOL bCpu)
	{
		switch (Fmt)
		{
			case MMCap::FMT_H264_NVENC: return TEXT("H.264 on the NVIDIA card");
			case MMCap::FMT_HEVC_NVENC: return TEXT("H.265 on the NVIDIA card");
			case MMCap::FMT_AV1_NVENC:  return TEXT("AV1 on the NVIDIA card");
			case MMCap::FMT_H264_AMF:   return TEXT("H.264 on the AMD card");
			case MMCap::FMT_HEVC_AMF:   return TEXT("H.265 on the AMD card");
			case MMCap::FMT_AV1_AMF:    return TEXT("AV1 on the AMD card");
			case MMCap::FMT_H264_VAAPI: return TEXT("H.264 on the graphics card (VA-API)");
			case MMCap::FMT_HEVC_VAAPI: return TEXT("H.265 on the graphics card (VA-API)");
			case MMCap::FMT_AV1_VAAPI:  return TEXT("AV1 on the graphics card (VA-API)");
			case MMCap::FMT_H264_MF:    return bCpu ? TEXT("H.264 on the processor") : TEXT("H.264 on the graphics card");
			case MMCap::FMT_HEVC_MF:    return bCpu ? TEXT("H.265 on the processor") : TEXT("H.265 on the graphics card");
			case MMCap::FMT_MPEG4:      return TEXT("MPEG-4 on the processor");
			default:                    return MMCap::Name(Fmt);
		}
	}

	static UBOOL OnProcessor(INT Fmt)
	{
		return Fmt == MMCap::FMT_MPEG4 || ((Fmt == MMCap::FMT_H264_MF || Fmt == MMCap::FMT_HEVC_MF) && !MMVid::HardwareMf())
			|| (Fmt >= MMCap::FMT_MAGICYUV && Fmt <= MMCap::FMT_DNXHR);
	}

	// Megabytes free where the file is written; negative: not known.
	static DOUBLE FreeMB(const FString& Folder)
	{
#ifdef _WIN32
		ULARGE_INTEGER Free;
		if (GetDiskFreeSpaceExW(*Folder, &Free, nullptr, nullptr))
			return (DOUBLE)Free.QuadPart / (1024.0 * 1024.0);
#else
		struct statvfs V;
		if (statvfs(appToAnsi(*Folder), &V) == 0)
			return (DOUBLE)V.f_bavail * (DOUBLE)V.f_frsize / (1024.0 * 1024.0);
#endif
		return -1.0;
	}

	static void RemoveEmpty(const FString& Folder)
	{
#ifdef _WIN32
		RemoveDirectoryW(*Folder);
#else
		rmdir(appToAnsi(*Folder));
#endif
	}
}

// The pictures on their way out moved along (see MMLive::Ring), the oldest
// first and in order. bWait: until none is left (the recording stopping).
// False: a picture could not be read (Error says why).
UBOOL MM_DEVICE::MMLiveAdvance(UBOOL bWait, FString& Error)
{
	using namespace MMLive;
#ifndef MMD3D11
	GLint PrevPack = 0;
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
#endif
	UBOOL bOk = 1;
	for (;;)
	{
		INT o = -1;
		for (INT k = 0; k < Ring; k++)
			if (State[k] && (o < 0 || Seq[k] < Seq[o]))
				o = k;
		if (o < 0)
			break;
		if (State[o] == 1)
		{
#ifdef MMD3D11
			// read back yet? (never waited for while the game runs)
			const void* Data = nullptr;
			INT Pitch = 0;
			const INT M = MMRead::Map(1, o, bWait != 0, &Data, &Pitch);
			if (M == 0 && !bWait)
				break;
			if (M < 0 || !MMCap::CopyStartRows(Data, (size_t)Pitch, (size_t)PW[o] * 4, PH[o]))
			{
				if (M > 0)
					MMRead::Unmap(1, o);
				State[o] = 0;
				Error = TEXT("could not read the frame back from the graphics card");
				bOk = 0;
				break;
			}
			State[o] = 2;
		}
#else
			// read back yet? (never waited for while the game runs)
			const GLenum R = FOpenGLBase::glClientWaitSync(Fence[o], GL_SYNC_FLUSH_COMMANDS_BIT, bWait ? (GLuint64)2000000000 : 0);
			if (R == GL_TIMEOUT_EXPIRED && !bWait)
				break;
			FOpenGLBase::glDeleteSync(Fence[o]);
			Fence[o] = nullptr;
			FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, Pbo[o]);
			const size_t Bytes = Yuv[o] ? (size_t)MMGpuYuvBytes(PW[o], PH[o]) : (size_t)PW[o] * PH[o] * 4;
			const void* Data = (R == GL_WAIT_FAILED) ? nullptr
				: FOpenGLBase::glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)Bytes, GL_MAP_READ_BIT);
			if (!Data || !MMCap::CopyStart(Data, Bytes))
			{
				if (Data)
					FOpenGLBase::glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
				State[o] = 0;
				Error = TEXT("could not read the frame back from the graphics card");
				bOk = 0;
				break;
			}
			State[o] = 2;
		}
#endif
		// copied out yet?
		uint8_t* Pixels = nullptr;
		if (MMCap::CopyTake(&Pixels, bWait != 0) == 0)
			break;
#ifdef MMD3D11
		MMRead::Unmap(1, o);
#else
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, Pbo[o]);
		FOpenGLBase::glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
#endif
		State[o] = 0;
		const INT N = Count[o] + Carry;
		if (!Pixels)
		{
			Carry = N;
			Dropped++;
			continue;
		}
		// to the writer, for the file's frames it fills; with the writer
		// behind, dropped, and its frames go to the next picture (the file
		// keeps its time)
		const FString File = FString::Printf(TEXT("%ls%ls%ls.%ls"), *MMCapDev::Folder, PATH_SEPARATOR, *MMCapDev::TakeName, MMCap::Extension(MMCapDev::Format));
		if (Yuv[o] ? MMVid::QueueYuv(*File, PW[o], PH[o], Pixels, N, !bWait) : MMVid::Queue(*File, PW[o], PH[o], Pixels, false, N, !bWait))
		{
			Carry = 0;
			MMCapDev::Queued++;
		}
		else
		{
			Carry = N;
			Dropped++;
		}
	}
#ifndef MMD3D11
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
#endif
	return bOk;
}

// From MMCaptureFrame while a live recording runs.
void MM_DEVICE::MMLiveFrame(INT SizeX, INT SizeY)
{
	using namespace MMCapDev;
	FString Error;
	if (!MMLiveAdvance(0, Error))
	{
		MMLiveStop(*Error, Error, 1);
		return;
	}

	const DOUBLE Now = Seconds();
	if (Now - MMLive::LastCheck >= 1.0)
	{
		MMLive::LastCheck = Now;
		MMCap::FStats S = MMCap::Stats();
		if (S.Failed > 0)
		{
			MMLiveStop(*FString::Printf(TEXT("Writing failed: %ls"), S.LastError), Error, 1);
			return;
		}
		const DOUBLE Free = MMLive::FreeMB(Folder);
		if (Free >= 0.0 && Free < (DOUBLE)Max(CaptureMinFreeMB, 64))
		{
			MMLiveStop(TEXT("The disk is nearly full"), Error, 1);
			return;
		}
	}
	// (a frame drawn while the buffers are made at a recording resolution
	// is no picture yet)
	if (GMMResSettle > 0)
	{
		GMMResSettle--;
		return;
	}
	if (!MMLive::SizeW)
	{
		MMLive::SizeW = SizeX;
		MMLive::SizeH = SizeY;
	}
	else if (SizeX != MMLive::SizeW || SizeY != MMLive::SizeH)
	{
		MMLiveStop(TEXT("The window changed size"), Error, 1);
		return;
	}

	// the file's frames due by now
	const SQWORD Due = (SQWORD)((Now - MMLive::Start) * MMLive::Fps) + 1;
	const SQWORD N = Due - MMLive::Scheduled;
	if (N <= 0)
		return;
	MMLive::Scheduled = Due;

	// a free buffer; with none (the card or the copy behind), the newest
	// picture on its way fills these frames too
	INT i = -1, Newest = -1;
	for (INT k = 0; k < MMLive::Ring; k++)
	{
		if (!MMLive::State[k] && i < 0)
			i = k;
		if (MMLive::State[k] && (Newest < 0 || MMLive::Seq[k] > MMLive::Seq[Newest]))
			Newest = k;
	}
	if (i < 0)
	{
		if (Newest >= 0)
			MMLive::Count[Newest] += (INT)Min<SQWORD>(N, 1000000);
		return;
	}

#ifdef MMD3D11
	if (!MMRead::Copy(1, i, SizeX, SizeY))
		return;
#else
	// (NV12, made on the card, for a 4:2:0 format: see TakeYuv)
	const INT Bytes = TakeYuv ? MMGpuYuvBytes(SizeX, SizeY) : SizeX * SizeY * 4;
	if (!MMLive::Pbo[0])
		FOpenGLBase::glGenBuffers(MMLive::Ring, MMLive::Pbo);
	GLint PrevRead = 0, PrevPack = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, MMLive::Pbo[i]);
	if (MMLive::Size[i] != Bytes)
	{
		FOpenGLBase::glBufferData(GL_PIXEL_PACK_BUFFER, Bytes, nullptr, GL_STREAM_READ);
		MMLive::Size[i] = Bytes;
	}
	// the finished picture (as MMCaptureFrame): at a recording resolution of
	// its own, the buffer it was made in at that size
	const UBOOL FromRes = GMMResActive && GMMResFBO && GMMResFboW == SizeX && GMMResFboH == SizeY;
	const GLuint From = FromRes ? GMMResFBO : GMMPresentFBO;
	if (TakeYuv)
		MMGpuYuvReadFbo(From, SizeX, SizeY, nullptr);
	else
	{
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, From);
		FOpenGLBase::glReadPixels(0, 0, SizeX, SizeY, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	}
	MMLive::Fence[i] = FOpenGLBase::glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
#endif
	MMLive::State[i] = 1;
	MMLive::Yuv[i] = TakeYuv;
	MMLive::Count[i] = (INT)Min<SQWORD>(N, 1000000);
	MMLive::PW[i] = SizeX;
	MMLive::PH[i] = SizeY;
	MMLive::Seq[i] = MMLive::NextSeq++;
}

UBOOL MM_DEVICE::MMLiveStart(const TCHAR* Options, FString& Reply)
{
	using namespace MMCapDev;
	if (MMLive::On)
	{
		Reply = FString::Printf(TEXT("%ls: a live recording runs already"), MM_LOG);
		return 0;
	}
	if (bOn)
	{
		Reply = FString::Printf(TEXT("%ls: a take is being recorded"), MM_LOG);
		return 0;
	}
	auto Refuse = [&](const FString& Why)
	{
		Reply = FString::Printf(TEXT("%ls: cannot record - %ls"), MM_LOG, *Why);
		MMNoteExec(*FString::Printf(TEXT("MOVIENOTE STOP FOR=8 | Recording not started | %ls"), *Why), *GNull);
		return 0;
	};
	{
		wchar_t Why[512] = L"";
		if (!MMVid::Ready(Why, 512))
			return Refuse(FString::Printf(TEXT("no video libraries: %ls"), Why));
	}
	MMVid::SetLive(true);

	// the format: asked for, or the first this machine makes
	INT Fmt = -1;
	TCHAR Word[256];
	if (Parse(Options, TEXT("FORMAT="), Word, ARRAY_COUNT(Word)) && appStricmp(Word, TEXT("AUTO")) != 0)
	{
		for (INT f = 0; f < MMCap::FMT_MAX; f++)
			if (appStricmp(Word, MMCap::Name(f)) == 0)
				Fmt = f;
		if (Fmt < 0 || !MMCap::IsVideo(Fmt))
		{
			MMVid::SetLive(false);
			return Refuse(TEXT("a live recording is a video file (FORMAT= a video format, or AUTO)"));
		}
		Fmt = ForThisMachine(Fmt);
		wchar_t Why[512] = L"";
		if (!MMVid::Check(Fmt, Why, 512))
		{
			MMVid::SetLive(false);
			return Refuse(FString::Printf(TEXT("%ls: %ls"), MMCap::Name(Fmt), Why));
		}
	}
	else
	{
		static const INT Order[] = { MMCap::FMT_H264_NVENC, MMCap::FMT_H264_AMF, MMCap::FMT_H264_VAAPI, MMCap::FMT_H264_MF, MMCap::FMT_MPEG4 };
		wchar_t Why[512] = L"";
		for (INT k = 0; k < ARRAY_COUNT(Order) && Fmt < 0; k++)
			if (MMVid::Check(Order[k], Why, 512))
				Fmt = Order[k];
		if (Fmt < 0)
		{
			MMVid::SetLive(false);
			return Refuse(FString::Printf(TEXT("no video encoder works here (%ls)"), Why));
		}
	}

	INT Ignored = Fmt, Q = 85;
	FString Path = CapturePath, Name;
	TakeOptions(Options, Ignored, Q, Path, Name);
	FLOAT F = 60.f;
	Parse(Options, TEXT("FPS="), F);
	MMLive::Fps = Clamp<FLOAT>(F, 10.f, 240.f);

	FString Base;
	NextTake(Path, Base, Name);
	if (!MakeDirs(Base))
	{
		MMVid::SetLive(false);
		return Refuse(FString::Printf(TEXT("could not make the folder %ls"), *FullPath(Base)));
	}
	TakeName = NextTake(Path, Base, Name);
	Folder = FullPath(Base + PATH_SEPARATOR + TakeName);
	if (!MakeDir(Folder))
	{
		MMVid::SetLive(false);
		return Refuse(FString::Printf(TEXT("could not make the folder %ls"), *Folder));
	}

	Format = Fmt;
	TakeQuality = Q;
	TakeFps = MMLive::Fps;
	AlsoPng = 0;
	DepthOn = 0;
	FreeAccums();
#ifdef MMD3D11
	TakeYuv = 0;
#else
	TakeYuv = MMCap::IsYuv420(Format) && GetContextType() == CONTEXTTYPE_GL3 && MMGpuYuvOn() && !MMDevFlag(L"MMGL_CPUYUV");
#endif
	// The game comes first: the conversion and a processor encoder get a
	// quarter of the processor's threads at most (2 at least), below the
	// game's priority (all of them at full power, THREADS=ALL), and only 6
	// pictures may wait for the writer - past that a picture is left out and
	// the one before stays on screen longer in the file. Nothing in the
	// game's frame ever waits for the recording.
	{
		TakePower(Options);
		const INT Cap = MMCap::FullPower() ? MMCap::Cores() : Max(2, MMCap::Cores() / 4);
		const INT T = TakeThreads(Options, CaptureThreads);
		MMVid::Begin(Format, TakeQuality, MMLive::Fps, (T > 0) ? Min(T, Cap) : Cap, 6);
	}
	MMCap::ResetStats();

	wchar_t SoundWhy[512], SoundHow[512];
	if (!MMLiveAudioBegin(SoundWhy, SoundHow, 512))
	{
		if (MMDevFlag(L"MMGL_LIVENOSOUND"))   // test: a machine with no sound device
			swprintf(SoundHow, 512, L"none (%ls)", SoundWhy);
		else
		{
			MMVid::End();
			MMVid::SetLive(false);
			MMCap::SetFullPower(false);
			MMLive::RemoveEmpty(Folder);
			return Refuse(FString::Printf(TEXT("no sound: %ls"), SoundWhy));
		}
	}

	Queued = 0;
	Missing = 0;
	NotReady = 0;
	Valid[0] = Valid[1] = 0;
	TagOf[0] = TagOf[1] = -1;
	Last = -1;
	for (INT k = 0; k < MMLive::Ring; k++)
		MMLive::State[k] = MMLive::Count[k] = 0;
	MMLive::Carry = 0;
	MMLive::Dropped = 0;
	MMLive::Scheduled = 0;
	MMLive::SizeW = MMLive::SizeH = 0;
	StartTime = MMLive::Start = MMLive::LastCheck = Seconds();
	MMLive::Says = FString::Printf(TEXT("%ls, %g fps"), MMLive::Speak(Format, MMLive::OnProcessor(Format)), (DOUBLE)MMLive::Fps);
	bOn = 1;
	MMLive::On = 1;

	// RES=<W>x<H> [HUDLOCK=0|1 HUDFILTER=0|1|2]: recorded at a resolution of
	// its own, as a demo's take can be (MOVIERES): the game renders at that
	// size, online or off, and the window shows the picture fitted in. Put
	// back when the recording stops.
	{
		TCHAR Res[64];
		if (Parse(Options, TEXT("RES="), Res, ARRAY_COUNT(Res)))
		{
			const INT W = appAtoi(Res);
			const TCHAR* X = appStrchr(Res, 'x');
			if (!X)
				X = appStrchr(Res, 'X');
			const INT H = X ? appAtoi(X + 1) : 0;
#ifdef MMD3D11
			if (W >= 64 && H >= 64 && W <= 16384 && H <= 16384)
#else
			if (W >= 64 && H >= 64 && W <= 16384 && H <= 16384 && GetContextType() == CONTEXTTYPE_GL3)
#endif
			{
				GMMResW = W & ~1;
				GMMResH = H & ~1;
				GMMHudLock = 0;
				GMMHudFilter = 0;
				Parse(Options, TEXT("HUDLOCK="), GMMHudLock);
				Parse(Options, TEXT("HUDFILTER="), GMMHudFilter);
				GMMHudFilter = Clamp(GMMHudFilter, 0, 2);
				GMMLiveRes = 1;
				MMLive::Says += FString::Printf(TEXT(", %ix%i"), GMMResW, GMMResH);
			}
		}
	}

	// "Recording" and its dot stay on screen while it runs; the rest goes
	FString Note = FString::Printf(TEXT("MOVIENOTE REC KEEP FOR=4 | Recording | %ls"), *MMLive::Says);
	if (MMLive::OnProcessor(Format))
		Note += TEXT(" | No graphics card encoder: the processor encodes, the game may slow down");
	if (SoundHow[0])
		Note += FString::Printf(TEXT(" | Sound: %ls"), SoundHow);
	MMNoteExec(*Note, *GNull);
	Reply = FString::Printf(TEXT("%ls: live recording %ls to %ls (%ls%ls%ls)"), MM_LOG, *TakeName, *Folder, *MMLive::Says,
		SoundHow[0] ? TEXT("; sound: ") : TEXT(""), SoundHow);

	// UNPAUSE=1: a paused single-player game plays as the recording starts
	// (never an online one: its pause is the server's)
	INT Unpause = 0;
	if (Parse(Options, TEXT("UNPAUSE="), Unpause) && Unpause && Viewport && Viewport->Actor && Viewport->Actor->Level
		&& Viewport->Actor->Level->NetMode == NM_Standalone && Viewport->Actor->Level->Pauser.Len())
	{
		Viewport->Actor->Level->Pauser = TEXT("");
		Reply += TEXT(" - unpaused");
	}
	return 1;
}

// Why: said in the note (null: stopped as asked). bNote 0: no note (the
// renderer shutting down).
void MM_DEVICE::MMLiveStop(const TCHAR* Why, FString& Reply, UBOOL bNote)
{
	using namespace MMCapDev;
	if (!MMLive::On)
	{
		Reply = FString::Printf(TEXT("%ls: no live recording"), MM_LOG);
		return;
	}
	// the pictures still on their way, for their frames
	{
		FString E;
		MMLiveAdvance(1, E);
		for (INT k = 0; k < MMLive::Ring; k++)
		{
#ifndef MMD3D11
			if (MMLive::Fence[k])
				FOpenGLBase::glDeleteSync(MMLive::Fence[k]);
			MMLive::Fence[k] = nullptr;
#endif
			MMLive::State[k] = MMLive::Count[k] = MMLive::Size[k] = 0;
		}
#ifdef MMD3D11
		MMRead::Release(1);
#else
		if (MMLive::Pbo[0])
			FOpenGLBase::glDeleteBuffers(MMLive::Ring, MMLive::Pbo);
		appMemzero(MMLive::Pbo, sizeof(MMLive::Pbo));
#endif
		MMCap::CopyStop();
	}
	MMLiveAudioEnd();
	MMLive::On = 0;
	bOn = 0;
	if (GMMLiveRes)
	{
		GMMResW = GMMResH = 0;
		GMMHudLock = 0;
		GMMHudFilter = 0;
		GMMLiveRes = 0;
	}
	MMVid::End();
	MMVid::SetLive(false);
	MMCap::SetFullPower(false);
	MMCap::FStats S = MMCap::Stats();
	const DOUBLE Secs = (DOUBLE)MMLive::Scheduled / MMLive::Fps;
	Reply = FString::Printf(TEXT("%ls: live recording %ls done - %.1f s at %g fps, %i pictures, %.1f MB"), MM_LOG,
		*TakeName, Secs, (DOUBLE)MMLive::Fps, Queued, (DOUBLE)S.Bytes / (1024.0 * 1024.0));
	if (MMLive::Dropped)
		Reply += FString::Printf(TEXT(", %i pictures left out (the encoder was behind)"), MMLive::Dropped);
	if (S.Failed)
		Reply += FString::Printf(TEXT(", failed: %ls"), S.LastError);
	if (Why)
		Reply += FString::Printf(TEXT(" - stopped: %ls"), Why);
	{
		wchar_t R[2048] = L"";
		MMVid::TakeReport(R, 2048);
		if (R[0])
			Reply += FString::Printf(TEXT(" - %ls"), R);
	}
	Last = -1;
	Valid[0] = Valid[1] = 0;
	// stopped by a fault (Why), or with files that failed: what happened
	// under "Recording stopped"
	if (bNote)
		MMNoteExec(Why
			? *FString::Printf(TEXT("MOVIENOTE FAIL FOR=10 | Recording stopped | %ls | Saved in %ls"), Why, *Folder)
			: S.Failed
			? *FString::Printf(TEXT("MOVIENOTE FAIL FOR=10 | Recording stopped | Writing failed: %ls | Saved in %ls"), S.LastError, *Folder)
			: *FString::Printf(TEXT("MOVIENOTE STOP FOR=6 | Recording saved | Saved in %ls"), *Folder), *GNull);
	debugf(TEXT("%ls"), *Reply);
}

UBOOL MM_DEVICE::MMLiveExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	// MOVIEREC: the record key. While a demo plays, the demo's own recording
	// (DemoRecordCommand, set by UTMovieMaker); otherwise a live recording
	// started or stopped with LiveOptions.
	if (ParseCommand(&Cmd, TEXT("MOVIEREC")))
	{
		static UBOOL bIn = 0;
		if (!MMLive::On && MMDemoPlaying(Viewport) && DemoRecordCommand.Len() && Viewport && !bIn)
		{
			bIn = 1;
			Viewport->Exec(*DemoRecordCommand, Ar);
			bIn = 0;
			return 1;
		}
		FString Reply;
		if (MMLive::On)
			MMLiveStop(nullptr, Reply, 1);
		else
			MMLiveStart(*LiveOptions, Reply);
		Ar.Log(*Reply);
		return 1;
	}
	if (!ParseCommand(&Cmd, TEXT("MOVIELIVE")))
		return 0;
	FString Reply;
	// SET <options>: MOVIEREC's options; DEMOCMD <command>: MOVIEREC while a
	// demo plays. Kept in the ini (UTMovieMaker's Record tab sets both).
	if (ParseCommand(&Cmd, TEXT("SET")))
	{
		LiveOptions = Cmd;
		SaveConfig();
		Ar.Logf(TEXT("%ls: live options set"), MM_LOG);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("DEMOCMD")))
	{
		DemoRecordCommand = Cmd;
		SaveConfig();
		Ar.Logf(TEXT("%ls: demo record command set"), MM_LOG);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("START")))
		MMLiveStart(*Cmd ? Cmd : *LiveOptions, Reply);
	else if (ParseCommand(&Cmd, TEXT("STOP")))
		MMLiveStop(nullptr, Reply, 1);
	else if (ParseCommand(&Cmd, TEXT("TOGGLE")))
	{
		if (MMLive::On)
			MMLiveStop(nullptr, Reply, 1);
		else
			MMLiveStart(*Cmd ? Cmd : *LiveOptions, Reply);
	}
	else if (MMLive::On)
		Reply = FString::Printf(TEXT("%ls: live recording %ls to %ls (%ls), %.1f s"), MM_LOG, *MMCapDev::TakeName, *MMCapDev::Folder,
			*MMLive::Says, (DOUBLE)MMLive::Scheduled / MMLive::Fps);
	else
		Reply = FString::Printf(TEXT("%ls: live recording off"), MM_LOG);
	Ar.Log(*Reply);
	return 1;
}

UBOOL MM_DEVICE::MMCaptureExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	GTakeViewport = Viewport;
	using namespace MMCapDev;
	if (MMLiveExec(Cmd, Ar))
		return 1;
	if (MMMatteExec(Cmd, Ar))
		return 1;
#ifndef MMD3D11
	if (MMXRayExec(Cmd, Ar))
		return 1;
#endif
	if (MMFillExec(Cmd, Ar, MM_LAYERS_OK))
		return 1;
	if (ParseCommand(&Cmd, TEXT("MOVIESHOT")))
	{
		// Answered on the console only: one line a frame would fill the log.
		TCHAR Pass[64] = TEXT("");
		if (!ParseToken(Cmd, Pass, ARRAY_COUNT(Pass), 0) || !Pass[0])
			appStrcpy(Pass, TEXT("Main"));
		for (TCHAR* C = Pass; *C; C++)
			if (!appIsAlnum(*C) && *C != '_')
				*C = '_';
		while (*Cmd == ' ')
			Cmd++;
		INT FrameNo = *Cmd ? appAtoi(Cmd) : Queued;
		// "DEPTH" after the number: the frame's depth map as well;
		// "W=<weight>": this picture's weight in the pass's motion blur
		const UBOOL bDepth = appStrfind(Cmd, TEXT("DEPTH")) != nullptr;
		FLOAT Weight = 1.0f;
		Parse(Cmd, TEXT("W="), Weight);
		FString Error;
		if (bOn && (!MMTagReady(Cmd, 0, Error) || (bDepth && DepthOn && !MMTagReady(Cmd, 1, Error))))
		{
			Ar.Logf(TEXT("%ls: %ls"), MM_LOG, *Error);
			return 1;
		}
		// "MATTE": the matte drawn behind the scenes saved too (as pass Matte);
		// "NOSAVE": this pass's own picture not saved (only what comes with it)
		const UBOOL bMatte = appStrfind(Cmd, TEXT("MATTE")) != nullptr;
		const UBOOL bNoSave = appStrfind(Cmd, TEXT("NOSAVE")) != nullptr;
		const UBOOL bWireL = appStrfind(Cmd, TEXT("WIRE")) != nullptr;   // the wireframe behind the scenes too (as pass Wire)
		// "FILL=<share>": the gaps between the blur's pictures filled (MM_Fill.cpp)
		GMMFillRatio = 0.0f;
		Parse(Cmd, TEXT("FILL="), GMMFillRatio);
		GMMFillGap = 0.0f;
		Parse(Cmd, TEXT("GAP="), GMMFillGap);
		const UBOOL bShot = MMCaptureShot(Pass, FrameNo, Error, bDepth, Weight, bMatte, bNoSave, bWireL);
		MMFillDone();
		const UBOOL bFilled = GMMFillRatio > 0.0f;
		FLOAT MotionGap = 0.0f;
		GMMFillRatio = 0.0f;
		if (bShot && bFilled && MMGpuFillMotion(Pass, &MotionGap) >= 0.0f)
			Ar.Logf(TEXT("%ls: shot MOTION=%.2f GAP=%.5f"), MM_LOG, MMGpuFillMotion(Pass, &MotionGap), MotionGap);
		else if (bShot)
			Ar.Logf(TEXT("%ls: shot"), MM_LOG);
		else
			Ar.Logf(TEXT("%ls: no shot - %ls"), MM_LOG, *Error);
		return 1;
	}
	// MOVIEBLOOM 1|0|-1: bloom left out (0) or not for the frames from now (a take's pass), -1 as the settings say - never on while BloomOn is off.
	// MOVIEVIEW 0|1|2: the final picture, the bloom's glow alone on black, or split (the left half
	// before bloom and grade) - for setting them up by eye.
	if (ParseCommand(&Cmd, TEXT("MOVIEBLOOM")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			GMMBloomPass = Clamp(appAtoi(Cmd), -1, 1);
		Ar.Logf(TEXT("%ls: bloom %ls"), MM_LOG, GMMBloomPass < 0 ? TEXT("as set") : (GMMBloomPass ? TEXT("on") : TEXT("off")));
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIEVIEW")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			GMMView = Clamp(appAtoi(Cmd), 0, 2);
		Ar.Logf(TEXT("%ls: view %ls"), MM_LOG, GMMView == 1 ? TEXT("the glow alone") : (GMMView == 2 ? TEXT("split") : TEXT("final")));
		return 1;
	}
	// MOVIEHUD 1|0: 0 leaves out everything drawn after the world (the HUD,
	// messages) but menus and the console - for Alpha Matte, wireframe...
	if (ParseCommand(&Cmd, TEXT("MOVIEHUD")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			GMMHideHud = appAtoi(Cmd) == 0;
		Ar.Logf(TEXT("%ls: HUD %ls"), MM_LOG, GMMHideHud ? TEXT("hidden") : TEXT("shown"));
		return 1;
	}
	// MOVIEWIREBG 1|0: in a take, the wireframe drawn behind the scenes with
	// every frame (MM_Background.cpp, layer 1) - as MOVIEWIRE's settings say -
	// and saved with it by MOVIESHOT ... WIRE as the pass "Wire".
	if (ParseCommand(&Cmd, TEXT("MOVIEWIREBG")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
		{
			GMMBg[1].On = appAtoi(Cmd) != 0 && MM_WIRE_OK && MM_LAYERS_OK;
			GMMBg[1].Clear = GMMWireBack;
			if (GMMBg[1].On)
			{
				MMActorHookInstall();
			}
		}
		Ar.Logf(TEXT("%ls: background wireframe %ls"), MM_LOG, GMMBg[1].On ? TEXT("on") : TEXT("off"));
		return 1;
	}
	// MOVIEWIRE 1|0: the frames from the next on drawn as wireframe - the
	// world and its meshes as lines on black (the weapon and HUD as ever) -
	// for a take's Wire pass. Needs glPolygonMode (not OpenGL ES).
	if (ParseCommand(&Cmd, TEXT("MOVIEWIRE")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd >= '0' && *Cmd <= '9')
			GMMWire = appAtoi(Cmd) != 0;
		// the players told apart by actor (MM_ActorHook.cpp)
		if (GMMWire)
		{
			MMActorHookInstall();
		}
		// options: WORLD= MESH= PLAYER= (0 lines, 1 solid, 2 left out), TAG=0|1|2 (1 players marked, 2 other meshes marked: see
		// GMMWirePlayerTag), NORMAL= MASKED= TRANS= MOD= (surfaces by blending: 0 filled and outlined,
		// 1 outlined only, 2 left out), SURFS=0|1, LINE=TEX or LINE=r,g,b (0-255), BACK=r,g,b, WIDTH=1-8
		INT K;
		if (Parse(Cmd, TEXT("PLAYER="), K)) GMMWireKind[4] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("TAG="), K))
		{
			GMMWirePlayerTag = Clamp(K, 0, 2);
			// UTMovieMaker's mark (looked up anew: a package can be reloaded)
			GMMWireTagTex = GMMWirePlayerTag ? (UTexture*)UObject::StaticFindObject(UTexture::StaticClass(), ANY_PACKAGE, TEXT("WireTag")) : nullptr;
		}
		if (Parse(Cmd, TEXT("NORMAL="), K)) GMMWireSurf[0] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("MASKED="), K)) GMMWireSurf[1] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("TRANS="), K))  GMMWireSurf[2] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("MOD="), K))    GMMWireSurf[3] = Clamp(K, 0, 2);
		{
			if (Parse(Cmd, TEXT("QUADS="), K))  GMMWireQuads = K != 0;
			if (Parse(Cmd, TEXT("DECALS="), K)) GMMWireDecals = K != 0;
		}
		if (Parse(Cmd, TEXT("WORLD="), K))  GMMWireKind[0] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("MESH="), K))   GMMWireKind[1] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("SPRITE="), K)) GMMWireKind[2] = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("WEAPON="), K)) GMMWireKind[3] = Clamp(K, 0, 2);
		FLOAT Mg;
		if (Parse(Cmd, TEXT("MERGE="), Mg)) GMMWireMergeAngle = Clamp(Mg, 0.0f, 89.0f);
		if (Parse(Cmd, TEXT("SURFS="), K)) GMMWireSurfs = K != 0;
		FLOAT Wd;
		if (Parse(Cmd, TEXT("WIDTH="), Wd)) GMMWireWidth = Clamp(Wd, 1.0f, 8.0f);
		// (read here, not with Parse: it stops at a comma)
		const TCHAR* At = appStrfind(Cmd, TEXT("LINE="));
		if (At)
		{
			At += 5;
			if (appStrnicmp(At, TEXT("TEX"), 3) == 0)
				GMMWireLine.W = 0.0f;
			else
			{
				INT R = 255, G = 255, B = 255;
				swscanf(At, L"%d,%d,%d", &R, &G, &B);
				GMMWireLine = FPlane(Clamp(R, 0, 255) / 255.0f, Clamp(G, 0, 255) / 255.0f, Clamp(B, 0, 255) / 255.0f, 1.0f);
			}
		}
		At = appStrfind(Cmd, TEXT("BACK="));
		if (At)
		{
			INT R = 0, G = 0, B = 0;
			swscanf(At + 5, L"%d,%d,%d", &R, &G, &B);
			GMMWireBack = FPlane(Clamp(R, 0, 255) / 255.0f, Clamp(G, 0, 255) / 255.0f, Clamp(B, 0, 255) / 255.0f, 1.0f);
		}
		Ar.Logf(TEXT("%ls: wireframe %ls%ls"), MM_LOG, GMMWire ? TEXT("on") : TEXT("off"),
			MM_WIRE_OK ? TEXT("") : TEXT(" (not available in this OpenGL mode)"));
		return 1;
	}
	// MOVIEBLUR OFF | MOVIEBLUR BRIGHT T=<0-1> S=<0-1> K=<1-256> MODE=<0-2>:
	// bright trails for the take's motion blur (see BrightTables). A take
	// begins with them off.
	if (ParseCommand(&Cmd, TEXT("MOVIEBLUR")))
	{
		INT Sp;
		FLOAT Ga;
		UBOOL bNew = 0;
		if (Parse(Cmd, TEXT("SPACE="), Sp))
		{
			BlurSpace = Clamp(Sp, 0, 1);
			bNew = 1;
		}
		if (Parse(Cmd, TEXT("GAMMA="), Ga))
		{
			BlurGammaSet = Ga > 0.0f ? Clamp(Ga, 0.1f, 16.0f) : 0.0f;
			bNew = 1;
		}
		if (bNew)
		{
			Tables();
			if (BlurBright)
				BrightTables();
		}
		if (ParseCommand(&Cmd, TEXT("BRIGHT")))
		{
			Parse(Cmd, TEXT("T="), BlurThreshold);
			Parse(Cmd, TEXT("S="), BlurSoftness);
			Parse(Cmd, TEXT("K="), BlurStrength);
			Parse(Cmd, TEXT("MODE="), BlurMode);
			BlurThreshold = Clamp(BlurThreshold, 0.0f, 1.0f);
			BlurSoftness = Clamp(BlurSoftness, 0.0f, 1.0f);
			BlurStrength = Clamp(BlurStrength, 1.0f, 256.0f);
			BlurMode = Clamp(BlurMode, 0, 2);
			BlurBright = 1;
			BrightTables();
		}
		else if (ParseCommand(&Cmd, TEXT("OFF")))
			BlurBright = 0;
		if (BlurBright)
			Ar.Logf(TEXT("%ls: bright trails from %.2f (soft %.2f), %.1f times, %ls"), MM_LOG, BlurThreshold, BlurSoftness, BlurStrength,
				BlurMode == 2 ? TEXT("rolled back") : (BlurMode == 1 ? TEXT("keeping colour") : TEXT("clipped")));
		else
			Ar.Logf(TEXT("%ls: bright trails off"), MM_LOG);
		return 1;
	}
	// MOVIEACCUM <pass> [W=<weight>]: the frame just drawn into the pass's motion blur.
	// MOVIEREADY TAG=<n> [DEPTH]: whether the frame just drawn (and its depth
	// map) carries tag n - "ready", or "not ready - ..." (nothing is saved).
	if (ParseCommand(&Cmd, TEXT("MOVIEREADY")))
	{
		FString Error;
		const UBOOL bDepth = appStrfind(Cmd, TEXT("DEPTH")) != nullptr;
		if (!bOn || (MMTagReady(Cmd, 0, Error) && (!bDepth || !DepthOn || DFailed || MMTagReady(Cmd, 1, Error))))
			Ar.Logf(TEXT("%ls: ready"), MM_LOG);
		else
			Ar.Logf(TEXT("%ls: %ls"), MM_LOG, *Error);
		return 1;
	}
	// MOVIERES <W> <H>: the recording resolution (see GMMResW in OpenGL.cpp);
	// MOVIERES 0 0: the window's own again.
	if (ParseCommand(&Cmd, TEXT("MOVIERES")))
	{
		TCHAR A[32], B[32];
		INT W = 0, H = 0;
		if (ParseToken(Cmd, A, ARRAY_COUNT(A), 0))
			W = appAtoi(A);
		if (ParseToken(Cmd, B, ARRAY_COUNT(B), 0))
			H = appAtoi(B);
		// HUDLOCK=1 [HUDFILTER=0|1|2]: see MMHudLockFrame (MM_Device.cpp)
		GMMHudLock = 0;
		GMMHudFilter = 0;
		Parse(Cmd, TEXT("HUDLOCK="), GMMHudLock);
		Parse(Cmd, TEXT("HUDFILTER="), GMMHudFilter);
		GMMHudFilter = Clamp(GMMHudFilter, 0, 2);
#ifdef MMD3D11
		if (W >= 64 && H >= 64 && W <= 16384 && H <= 16384)
#else
		if (W >= 64 && H >= 64 && W <= 16384 && H <= 16384 && GetContextType() == CONTEXTTYPE_GL3)
#endif
		{
			GMMResW = W & ~1;
			GMMResH = H & ~1;
			Ar.Logf(TEXT("%ls: recording resolution %ix%i%ls"), MM_LOG, GMMResW, GMMResH,
				GMMHudLock ? (GMMHudFilter == 2 ? TEXT(", HUD lock (nearest neighbour)") : GMMHudFilter == 1 ? TEXT(", HUD lock (crisp)") : TEXT(", HUD lock (smooth)")) : TEXT(""));
		}
		else
		{
			GMMResW = GMMResH = 0;
			Ar.Logf(TEXT("%ls: recording resolution as the window"), MM_LOG);
		}
		return 1;
	}
	// MOVIEGRADE 1|0: 0 - no colour grade and no bloom (MM_Grade.cpp).
	if (ParseCommand(&Cmd, TEXT("MOVIEGRADE")))
	{
		GMMGradeOff = appAtoi(Cmd) == 0;
		return 1;
	}
	// MOVIEFRAMETAG <n>: frames drawn from now on carry this tag (see TagOf).
	if (ParseCommand(&Cmd, TEXT("MOVIEFRAMETAG")))
	{
		GMMFrameTag = appAtoi(Cmd);
		return 1;   // quiet: sent every pass
	}
	// MOVIESWAP 1|0: 0 - while a capture runs, frames are not shown (they are
	// still saved): a take's other passes do not flash on the screen.
	// MOVIEREADBACK 0|1: 0 - while this capture runs, frames are not read
	// back as they are made (a take whose motion blur adds every picture up
	// on the graphics card needs only the averages: MMCaptureFrame). Back to
	// 1 when the capture ends.
	if (ParseCommand(&Cmd, TEXT("MOVIEREADBACK")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd)
			GMMReadSkip = appAtoi(Cmd) == 0 && bOn && !MMDevFlag(L"MMGL_READALL");
		Ar.Logf(TEXT("%ls: frames read back %ls"), MM_LOG, GMMReadSkip ? TEXT("only as motion blur averages") : TEXT("as they are made"));
		debugf(TEXT("%ls: frames read back %ls"), MM_LOG, GMMReadSkip ? TEXT("only as motion blur averages") : TEXT("as they are made"));
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIESWAP")))
	{
		GMMNoSwap = appAtoi(Cmd) == 0;
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIEACCUM")))
	{
		TCHAR Pass[64] = TEXT("");
		if (!ParseToken(Cmd, Pass, ARRAY_COUNT(Pass), 0) || !Pass[0] || appStrnicmp(Pass, TEXT("W="), 2) == 0)
			appStrcpy(Pass, TEXT("Main"));
		for (TCHAR* C = Pass; *C; C++)
			if (!appIsAlnum(*C) && *C != '_')
				*C = '_';
		FLOAT Weight = 1.0f;
		Parse(Cmd, TEXT("W="), Weight);
		FString Error;
		if (bOn && !MMTagReady(Cmd, 0, Error))
		{
			Ar.Logf(TEXT("%ls: %ls"), MM_LOG, *Error);
			return 1;
		}
		const UBOOL bMatte = appStrfind(Cmd, TEXT("MATTE")) != nullptr;
		const UBOOL bNoSave = appStrfind(Cmd, TEXT("NOSAVE")) != nullptr;
		const UBOOL bWireL = appStrfind(Cmd, TEXT("WIRE")) != nullptr;
		GMMFillRatio = 0.0f;
		Parse(Cmd, TEXT("FILL="), GMMFillRatio);
		GMMFillGap = 0.0f;
		Parse(Cmd, TEXT("GAP="), GMMFillGap);
		const UBOOL bAdded = MMCaptureAccum(Pass, Error, Weight, bMatte, bNoSave, bWireL);
		MMFillDone();
		const UBOOL bFilled = GMMFillRatio > 0.0f;
		FLOAT MotionGap = 0.0f;
		GMMFillRatio = 0.0f;
		// MOTION=: how far a recent picture of the pass moved since the one
		// before it, in pixels, and GAP= the GAP= that picture came with
		// (MMGpuFillMotion): UTMovieMaker goes by it for how many
		// pictures a frame needs
		if (bAdded && bFilled && MMGpuFillMotion(Pass, &MotionGap) >= 0.0f)
			Ar.Logf(TEXT("%ls: added MOTION=%.2f GAP=%.5f"), MM_LOG, MMGpuFillMotion(Pass, &MotionGap), MotionGap);
		else if (bAdded)
			Ar.Logf(TEXT("%ls: added"), MM_LOG);
		else
			Ar.Logf(TEXT("%ls: not added - %ls"), MM_LOG, *Error);
		return 1;
	}
	// MOVIEDEPTHSET NEAR=<units> FAR=<units> CURVE=0|1|2 WHITE=NEAR|FAR
	// FILE=PNG|EXR|SAME: how depth maps (and the depth view) are made.
	if (ParseCommand(&Cmd, TEXT("MOVIEDEPTHSET")))
	{
		FLOAT F;
		INT K;
		TCHAR Word[32];
		if (Parse(Cmd, TEXT("NEAR="), F)) DSet.Near = Clamp(F, 0.0f, 100000.0f);
		if (Parse(Cmd, TEXT("FAR="), F)) { DSet.Far = Clamp(F, 1.0f, 100000.0f); DSetFar = 1; }
		if (Parse(Cmd, TEXT("CURVE="), K)) DSet.Curve = Clamp(K, 0, 2);
		if (Parse(Cmd, TEXT("WHITE="), Word, ARRAY_COUNT(Word))) DSet.WhiteFar = appStricmp(Word, TEXT("FAR")) == 0;
		if (Parse(Cmd, TEXT("FILE="), Word, ARRAY_COUNT(Word))) DSet.Exr = appStricmp(Word, TEXT("EXR")) == 0 ? 1 : (appStricmp(Word, TEXT("SAME")) == 0 ? 2 : 0);
		if (Parse(Cmd, TEXT("WEAPON="), K)) DSet.Weapon = K != 0;
		const MMCap::FDepthParams P = MMDepthParams();
		Ar.Logf(TEXT("%ls: depth %.0f to %.0f units, %ls, white %ls, %ls%ls"), MM_LOG, P.Near, P.Far,
			P.Curve == 1 ? TEXT("logarithmic") : (P.Curve == 2 ? TEXT("inverse") : TEXT("even")),
			P.WhiteFar ? TEXT("far") : TEXT("near"),
			P.Exr == 1 ? TEXT("EXR (32-bit float units)") : (P.Exr == 2 ? TEXT("as the take's frames (8-bit)") : TEXT("PNG (16-bit)")), P.Weapon ? TEXT(", with the weapon") : TEXT(""));
		return 1;
	}
	// MOVIEDEPTHVIEW 1|0: the world shown as its depth map (as MOVIEDEPTHSET
	// makes it, with the weapon or not), the HUD over it.
	if (ParseCommand(&Cmd, TEXT("MOVIEDEPTHVIEW")))
	{
		while (*Cmd == ' ')
			Cmd++;
		if (*Cmd >= '0' && *Cmd <= '9')
			GMMDepthView = appAtoi(Cmd) != 0;
		Ar.Logf(TEXT("%ls: depth view %ls"), MM_LOG, GMMDepthView ? TEXT("on") : TEXT("off"));
		return 1;
	}
	// MOVIEDEPTH <n>: the depth map of the frame just drawn (a take with DEPTH=1).
	if (ParseCommand(&Cmd, TEXT("MOVIEDEPTH")))
	{
		while (*Cmd == ' ')
			Cmd++;
		FString Error;
		if (bOn && DepthOn && !MMTagReady(Cmd, 1, Error))
		{
			Ar.Logf(TEXT("%ls: %ls"), MM_LOG, *Error);
			return 1;
		}
		if (bOn)
			MMCaptureDepthSave(appAtoi(Cmd));
		Ar.Logf(TEXT("%ls: depth"), MM_LOG);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIECAPTURE")))
	{
		FString Reply;
		if (ParseCommand(&Cmd, TEXT("BEGIN")))
			MMCaptureBegin(Reply, Cmd);
		else if (ParseCommand(&Cmd, TEXT("NEXT")))
		{
			// Where the next take would go (nothing is made): for a menu to show.
			INT Fmt = Clamp<INT>(CaptureFormat, 0, MMCap::FMT_MAX - 1), Q = CaptureQuality;
			FString Path = CapturePath, Base;
			FString Name;
			TakeOptions(Cmd, Fmt, Q, Path, Name);
			FString Next = NextTake(Path, Base, Name);
			Reply = FString::Printf(TEXT("%ls: next %ls in %ls"), MM_LOG, *Next, *FullPath(Base));
			Ar.Log(*Reply);   // asked for often: console only
			return 1;
		}
		else if (ParseCommand(&Cmd, TEXT("OPEN")))
		{
			// The takes' folder (PATH=, or CapturePath) shown in the system's
			// file manager, if it is there (a take makes it).
			INT Fmt = Clamp<INT>(CaptureFormat, 0, MMCap::FMT_MAX - 1), Q = CaptureQuality;
			FString Path = CapturePath, Base, Name;
			TakeOptions(Cmd, Fmt, Q, Path, Name);
			NextTake(Path, Base, Name);
			if (!FolderExists(Base))
				Reply = FString::Printf(TEXT("%ls: no folder %ls yet"), MM_LOG, *FullPath(Base));
			else if (OpenFolder(Base))
				Reply = FString::Printf(TEXT("%ls: opened %ls"), MM_LOG, *FullPath(Base));
			else
				Reply = FString::Printf(TEXT("%ls: could not open %ls"), MM_LOG, *FullPath(Base));
		}
		else if (ParseCommand(&Cmd, TEXT("LIBS")))
		{
			// Whether the video libraries (System\MMOpenGL) are there and load.
			wchar_t Why[512] = L"";
			Reply = MMVid::Ready(Why, 512) ? FString::Printf(TEXT("%ls: video libraries ok"), MM_LOG)
				: FString::Printf(TEXT("%ls: no video libraries - %ls"), MM_LOG, Why);
		}
		else if (ParseCommand(&Cmd, TEXT("CHECK")))
		{
			// Whether a take with these options can be made: "ok", or why not.
			INT Fmt = Clamp<INT>(CaptureFormat, 0, MMCap::FMT_MAX - 1), Q = CaptureQuality;
			FString Path = CapturePath;
			FString Name;
			TakeOptions(Cmd, Fmt, Q, Path, Name);
			wchar_t Why[512] = L"";
			if (!MMCap::IsVideo(Fmt) || MMVid::Check(Fmt, Why, 512))
				Reply = FString::Printf(TEXT("%ls: ok - %ls"), MM_LOG, MMCap::Name(Fmt));
			else
				Reply = FString::Printf(TEXT("%ls: cannot record %ls - %ls"), MM_LOG, MMCap::Name(Fmt), Why);
		}
		else if (ParseCommand(&Cmd, TEXT("END")))
			MMCaptureEnd(Reply);
		else if (bOn)
		{
			MMCap::FStats S = MMCap::Stats();
			Reply = FString::Printf(TEXT("%ls: capture %ls running, %i frames asked for, %i written, %.1f MB"), MM_LOG, *TakeName, Queued, (INT)S.Written, (DOUBLE)S.Bytes / (1024.0 * 1024.0));
		}
		else
			Reply = FString::Printf(TEXT("%ls: no capture running (CapturePath %ls, %ls)"), MM_LOG, *FullPath(CapturePath), MMCap::Name(Clamp<INT>(CaptureFormat, 0, MMCap::FMT_MAX - 1)));
		Ar.Log(*Reply);
		if (&Ar != GLog)
			GLog->Log(*Reply);
		return 1;
	}
	return 0;
}
