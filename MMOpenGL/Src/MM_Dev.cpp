/*=============================================================================
	MM_Dev.cpp: development switches for MMOpenGL.

	Read from the environment; only compiled in with MM_DEV=1, otherwise
	every switch reads as off.
	  MMGL_ZLOG=1        log draws per kind before each ClearZ and EndFlash
	  MMGL_LIGHTLOG=1    log the average mesh vertex light once per frame
	  MMGL_TAGLAG=1      report every frame tag one frame late
	  MMGL_TAGSTALL=<n>  from the n-th tagged frame, 150 frames with no tag
	The last two simulate a slow driver: takes must wait and still come out
	right. Other modules ask through MMDevFlag/MMDevInt:
	  MMGL_BLOOMLOG, MMGL_BLURCHECK, MMGL_FILLCHECK, MMGL_TEXLOG,
	  MMGL_QUADLOG       logs and self-checks of those features
	  MMGL_THREADS=<n>   encoder threads; MMGL_ALSOPNG=1 PNG next to video
	  MMGL_RENDERCLOCK=1 Render.dll on the render clock always
	  MMGL_FILLRIGID=1   the fill moves meshes with their actor only (for comparison)
	  MMGL_READALL=1     every frame read back, MOVIEREADBACK 0 or not (for comparison)
	  MMGL_FILLNOBATCH=1 every fill layer draw made on its own, the older way (for comparison)
	  MMGL_FILLHUDDRAW=1 the weapon and HUD drawn into the fill layer, the older way (for comparison)
	  MMGL_FILLHUDT=<n>  how much (0-255) the weapon and HUD must change a pixel to hold it still (56)
	  MMGL_FILLSTAT=1    the fill layer's draws per frame
	  MMGL_BGNOBATCH=1   the matte and wire layers drawn draw by draw, the older way (for comparison)
	  MMGL_MOTIONLOG=1   each fill picture's motion, read at once, next to what MOTION= reports
	  MMGL_CPUYUV=1      a 4:2:0 video take's colours converted by the writer, not the card (for comparison)
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

#if MM_DEV

static INT EnvInt(const wchar_t* Name, INT Default)
{
	const wchar_t* V = _wgetenv(Name);
	return V ? _wtoi(V) : Default;
}

UBOOL MMDevFlag(const wchar_t* Name)
{
	const wchar_t* V = _wgetenv(Name);
	return V && V[0] == L'1';
}

INT MMDevInt(const wchar_t* Name, INT Default)
{
	return EnvInt(Name, Default);
}

static INT    ZLog = -1, ZCount[4] = { 0, 0, 0, 0 };
static INT    LightLog = -1, LightN = 0;
static DOUBLE LightSum = 0.0;

void MMDevCountDraw(INT Kind)
{
	if ( ZLog < 0 )
		ZLog = EnvInt(L"MMGL_ZLOG", 0) == 1;
	if ( ZLog )
		ZCount[Clamp(Kind, 0, 3)]++;
}

void MMDevLogDraws(const TCHAR* Where, UBOOL bReset)
{
	if ( ZLog < 0 )
		ZLog = EnvInt(L"MMGL_ZLOG", 0) == 1;
	if ( !ZLog )
		return;
	debugf(TEXT("MMZ %ls after world %i mesh %i sprite %i weapon %i"), Where, ZCount[0], ZCount[1], ZCount[2], ZCount[3]);
	if ( bReset )
		ZCount[0] = ZCount[1] = ZCount[2] = ZCount[3] = 0;
}

void MMDevMeshLight(const FTransTexture* Pts, INT NumPts)
{
	if ( LightLog < 0 )
		LightLog = EnvInt(L"MMGL_LIGHTLOG", 0) == 1;
	if ( !LightLog )
		return;
	for ( INT i = 0; i < NumPts; i++ )
		LightSum += Pts[i].Light.X + Pts[i].Light.Y + Pts[i].Light.Z;
	LightN += NumPts;
}

void MMDevFrameLight(UViewport* Viewport)
{
	if ( LightLog <= 0 )
		return;
	static INT Frame = 0;
	debugf(TEXT("MMLIGHT f=%i n=%i avg=%.5f paused=%i"), Frame++, LightN, LightN ? LightSum / LightN : 0.0,
		(Viewport && Viewport->Actor && Viewport->Actor->Level && Viewport->Actor->Level->Pauser.Len()) ? 1 : 0);
	LightSum = 0.0;
	LightN = 0;
}

INT MMDevFrameTag(INT Tag)
{
	static INT Lag = -1, Stall = -2, LastTag = 0, Drawn = 0;
	if ( Lag < 0 )
		Lag = _wgetenv(L"MMGL_TAGLAG") ? 1 : 0;
	if ( Stall == -2 )
		Stall = EnvInt(L"MMGL_TAGSTALL", -1);
	INT Result = Lag ? LastTag : Tag;
	LastTag = Tag;
	if ( Stall >= 0 && Tag > 0 && Drawn++ >= Stall && Drawn < Stall + 150 )
		Result = -3;
	return Result;
}

#else

UBOOL MMDevFlag(const wchar_t*) { return 0; }
INT  MMDevInt(const wchar_t*, INT Default) { return Default; }
void MMDevCountDraw(INT) {}
void MMDevLogDraws(const TCHAR*, UBOOL) {}
void MMDevMeshLight(const FTransTexture*, INT) {}
void MMDevFrameLight(UViewport*) {}
INT  MMDevFrameTag(INT Tag) { return Tag; }

#endif
