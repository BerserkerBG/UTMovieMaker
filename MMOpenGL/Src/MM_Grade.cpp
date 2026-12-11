/*=============================================================================
	MM_Grade.cpp: colour grade, applied in the final blit.

	Runs with ColorCorrectionMode "Postprocessed" (GL3/4.5/ES paths), after
	brightness and gamma, so the screen and saved frames match. With every
	setting at its default the grade is skipped entirely. Shared with
	MMD3D11 (its present shader, FileResource.cpp).

	In linear light:
	  1. Exposure in stops (-4..4).
	  2. White balance: Temperature (-1 blue..1 orange), Tint (-1 green..1
	     magenta) and Filter R, G, B (0-255), as luminance-preserving gains.
	  3. Contrast around 0.18 (1 none).
	  4. Saturation (0 grey, 1 none, 2 double); Vibrance (-1..1) mostly on
	     dull colours.
	Values are clamped to 0-1 between steps.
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

// The picture left as the game draws it - no grade, no bloom: the depth view,
// wireframe, and whatever UTMovieMaker says (MOVIEGRADE 0: Alpha Matte),
// since those are data for compositing, not a look.
UBOOL GMMGradeOff = 0;
UBOOL MMPicturePure()
{
	return GMMGradeOff || GMMWire || GMMDepthViewNow || GMMMatte;
}

void MM_DEVICE::MMGradeParams(FPlane& A, FPlane& B, FPlane& C)
{
	const FLOAT Exposure = Clamp(GradeExposure, -4.0f, 4.0f);
	const FLOAT Contrast = Clamp(GradeContrast, 0.25f, 4.0f);
	const FLOAT Sat      = Clamp(GradeSaturation, 0.0f, 3.0f);
	const FLOAT Vib      = Clamp(GradeVibrance, -1.0f, 1.0f);
	const FLOAT Temp     = Clamp(GradeTemperature, -1.0f, 1.0f);
	const FLOAT Tint     = Clamp(GradeTint, -1.0f, 1.0f);

	// White balance gains, scaled so that grey stays as bright.
	FLOAT R = 1.0f + 0.25f * Temp;
	FLOAT G = 1.0f - 0.25f * Tint;
	FLOAT Bl = 1.0f - 0.25f * Temp;
	const FLOAT Y = 0.2126f * R + 0.7152f * G + 0.0722f * Bl;
	R /= Y; G /= Y; Bl /= Y;

	// The colour filter: a colour the light is multiplied by, as a lens
	// filter would, scaled so that grey stays as bright (255,255,255: none).
	const FLOAT FR = Clamp(GradeFilterR, 0.0f, 255.0f) / 255.0f;
	const FLOAT FG = Clamp(GradeFilterG, 0.0f, 255.0f) / 255.0f;
	const FLOAT FB = Clamp(GradeFilterB, 0.0f, 255.0f) / 255.0f;
	const UBOOL Filter = FR != 1.0f || FG != 1.0f || FB != 1.0f;
	{
		const FLOAT FY = 0.2126f * FR + 0.7152f * FG + 0.0722f * FB;
		if ( Filter && FY > 0.001f )
		{
			R *= FR / FY; G *= FG / FY; Bl *= FB / FY;
		}
	}

	const UBOOL On = Exposure != 0.0f || Contrast != 1.0f || Sat != 1.0f || Vib != 0.0f || Temp != 0.0f || Tint != 0.0f
		|| Filter;
	A = FPlane(Exposure, Contrast, Sat, (On && !MMPicturePure()) ? 1.0f : 0.0f);
	B = FPlane(R, G, Bl, 1.0f);
	C = FPlane(0.0f, 1.0f, Vib, 0.0f);
}
