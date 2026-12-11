/*=============================================================================
	MM_Matte.cpp: the matte pass.

	The world in black with selected actors in flat colours, for keying.
	Each world draw before EndFlash is decided by its actor (known through
	MM_ActorHook.cpp) and the rules from UTMovieMaker:

	  MOVIEMATTERULES <actor>=<rule> ...  0-8 a colour (White, Black,
	      Yellow, Red, Orange, Magenta, Green, Cyan, Blue), -1 as drawn,
	      -2 hidden. Unnamed actors are black. Weapons and carried items
	      are named separately.
	  GUN=   first-person weapon if its actor is not named
	  SPRITES=  0 hidden, 1 black, 2 as drawn

	BSP is black. Black translucent, modulated or alpha-blended draws are
	skipped (they would add nothing or darken). Masked keeps its holes;
	solid occluders still hide what is behind.

	  MOVIEMATTE 1    the frame itself is drawn as the matte (preview, or a
	                  take without passes)
	  MOVIEMATTEBG 1  the frame draws normally and the matte goes to
	                  background layer 0, saved with it (MOVIESHOT ... MATTE)

	The colour goes through WireColor in the shaders, like wire lines. No
	screen flash, grade or bloom in matte frames.

	Alpha cutout (MOVIEMATTEBG 1 ALPHA=1): the layer is cleared to alpha 0
	and kept actors draw exactly as in the game (rule -1), premultiplied:
	  - cut (BSP, actors not kept): holdout, drawn as 0,0,0,0
	  - kept, solid or masked: alpha 1
	  - kept, translucent: alpha = brightest channel, which matches the
	    game's screen-like blend when composited "over"
	  - kept, alpha-blended: its own alpha
	  - kept, modulated: skipped
	Brightness, gamma and grade are applied at the end (MMGpuLook); no bloom.
	Motion blur sums alpha with colour. Alpha is written where the format
	has it (PNG, QOI, TGA, MagicYUV, UTVideo, FFV1, ProRes 4444).

	Game state is never changed: no skins or textures are swapped.

	Clean plate (MOVIECLEAN 1 GUN=0|1 DECALS=0|1): the frame as the game
	draws it, without the first-person gun (GUN=1) and decals (DECALS=1).
	UTMovieMaker leaves the other actors out itself, by their DrawType.

	Shared with MMD3D11, whose scene shader takes the colour the same way;
	its own are the matte layer's drawing and the clean plate's
	(MMD3D11Passes.cpp, MMD3D11Layers.cpp).
=============================================================================*/

#ifdef MMD3D11
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#define MM_LOG TEXT("MMD3D11")
#define MM_DEVICE UMMD3D11RenderDevice
#define MM_LAYERS_OK 1
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")
#define MM_DEVICE UOpenGLRenderDevice
#define MM_LAYERS_OK (GetContextType() == CONTEXTTYPE_GL3)
#endif

UBOOL  GMMMatte = 0;            // MOVIEMATTE 1: the frames are drawn as the matte
UBOOL  GMMMatteBgDrawing = 0;   // a draw into the matte behind the scenes is being made now (MM_Background.cpp, layer 0)
INT    GMMMatteGun = -1;        // the first-person gun, its actor not named: 0-8 a colour, -1 as ever, -2 not drawn, -3 black
INT    GMMMatteSprites = 1;     // sprites: 0 not drawn, 1 black, 2 as ever
FPlane GMMMatteCol(0, 0, 0, 0); // the colour of the draw about to be made (W 1: put in)
UTexture* GMMMatteTex = nullptr;   // (the texture of the mesh draw about to be made; not used now)
static INT GMMMatteRuleNow = -3;   // the rule of the draw about to be made (MMMatteRule)
UBOOL  GMMClean = 0;            // MOVIECLEAN 1: the frame is a clean plate
UBOOL  GMMCleanGun = 0;         // ... without the first-person gun
UBOOL  GMMCleanDecals = 0;      // ... without decals


// BM_Colours's colours, in its order.
static const BYTE MatteRGB[9][3] = { {255,255,255}, {0,0,0}, {255,230,40}, {255,40,40},
	{255,140,20}, {255,60,255}, {40,255,60}, {40,235,255}, {50,90,255} };

static FPlane ColourOf(INT c)
{
	c = Clamp(c, 0, 8);
	return FPlane(MatteRGB[c][0] / 255.0f, MatteRGB[c][1] / 255.0f, MatteRGB[c][2] / 255.0f, 1.0f);
}

// The rules: by name as given, by actor as found this frame.
static TArray<FString> RuleNames;
static TArray<INT>     RuleCodes;
static TArray<AActor*> RuleActors;
static TArray<INT>     RuleActorCodes;
static UBOOL           HookOk = 0;

// Once a frame (Lock): the rules' actors found, as they are now; whether
// this frame draws the matte behind the scenes.
void MMMatteFrame(UViewport* Viewport)
{
	RuleActors.Empty();
	RuleActorCodes.Empty();
	if ( (!GMMMatte && !GMMBg[0].Now && !GMMBg[1].Now) || !Viewport || !Viewport->Actor || !Viewport->Actor->XLevel )
		return;
	UObject* Outer = Viewport->Actor->XLevel->GetOuter();
	for ( INT i = 0; i < RuleNames.Num(); i++ )
	{
		AActor* A = (AActor*)UObject::StaticFindObject(AActor::StaticClass(), Outer, *RuleNames(i));
		if ( !A || A->bDeleteMe )
			continue;
		RuleActors.AddItem(A);
		RuleActorCodes.AddItem(RuleCodes(i));
	}
}

// The rule for actor A: found (Code set), or not named.
static UBOOL RuleOf(AActor* A, INT& Code)
{
	static AActor* LastA = nullptr;
	static INT LastI = -1;
	if ( !A )
		return 0;
	if ( A == LastA && LastI >= 0 && LastI < RuleActors.Num() && RuleActors(LastI) == A )
	{
		Code = RuleActorCodes(LastI);
		return 1;
	}
	for ( INT i = 0; i < RuleActors.Num(); i++ )
		if ( RuleActors(i) == A )
		{
			LastA = A;
			LastI = i;
			Code = RuleActorCodes(i);
			return 1;
		}
	return 0;
}

// How the draw about to be made is drawn in the matte: 0 not at all, 1
// drawn - with GMMMatteCol put in if its W is 1. Kind: 0 the map, 1 a mesh,
// 2 a sprite, 3 the first-person gun.
INT MMMatteRule(INT Kind, DWORD PolyFlags)
{
	const UBOOL bSeeThrough = (PolyFlags & (PF_Translucent | PF_Modulated | PF_Highlighted
#ifdef PF_AlphaBlend
		| PF_AlphaBlend
#endif
		)) != 0;
	GMMMatteCol = FPlane(0, 0, 0, 0);
	INT Rule = -3;   // black
	if ( Kind == 2 )
		Rule = GMMMatteSprites == 0 ? -2 : GMMMatteSprites == 2 ? -1 : -3;
	else if ( Kind == 1 || Kind == 3 )
	{
		INT Code;
		if ( RuleOf(GMMDrawActor, Code) )
			Rule = Code;
		else if ( Kind == 3 )
			Rule = GMMMatteGun;
	}
	GMMMatteRuleNow = Rule;
	if ( Rule == -2 )
		return 0;
	if ( Rule == -1 )
		return 1;
	if ( Rule >= 0 )
	{
		// (see-through: as faint as it is)
		GMMMatteCol = ColourOf(Rule);
		return 1;
	}
	// black: what is see-through would add nothing, or darken - left out
	if ( bSeeThrough )
		return 0;
	GMMMatteCol = FPlane(0, 0, 0, 1);
	return 1;
}

// MOVIEMATTE 0|1 [GUN=n] [SPRITES=n]; MOVIEMATTEBG 0|1; MOVIEMATTERULES name=rule ...;
// MOVIECLEAN 0|1 [GUN=0|1] [DECALS=0|1]
UBOOL MMMatteExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if ( ParseCommand(&Cmd, TEXT("MOVIECLEAN")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		if ( *Cmd )
		{
			GMMClean = appAtoi(Cmd) != 0;
			Parse(Cmd, TEXT("GUN="), GMMCleanGun);
			Parse(Cmd, TEXT("DECALS="), GMMCleanDecals);
		}
		Ar.Logf(TEXT("%ls: clean plate %ls%ls%ls"), MM_LOG, GMMClean ? TEXT("on") : TEXT("off"),
			(GMMClean && GMMCleanGun) ? TEXT(", no first-person gun") : TEXT(""),
			(GMMClean && GMMCleanDecals) ? TEXT(", no decals") : TEXT(""));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("MOVIEMATTERULES")) )
	{
		RuleNames.Empty();
		RuleCodes.Empty();
		FString Word;
		while ( ParseToken(Cmd, Word, 0) )
		{
			const INT Eq = Word.InStr(TEXT("="));
			if ( Eq <= 0 )
				continue;
			RuleNames.AddItem(Word.Left(Eq));
			RuleCodes.AddItem(appAtoi(*Word.Mid(Eq + 1)));
		}
		Ar.Logf(TEXT("%ls: matte rules %i"), MM_LOG, RuleNames.Num());
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("MOVIEMATTEBG")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		if ( *Cmd )
		{
			GMMBg[0].On = appAtoi(Cmd) != 0;
			GMMBg[0].Clear = FPlane(0, 0, 0, 1);
			INT Alpha = 0;
			Parse(Cmd, TEXT("ALPHA="), Alpha);
			GMMBg[0].Transparent = GMMBg[0].On && Alpha != 0;
			if ( GMMBg[0].On )
				HookOk = MMActorHookInstall();
			Parse(Cmd, TEXT("GUN="), GMMMatteGun);
			Parse(Cmd, TEXT("SPRITES="), GMMMatteSprites);
		}
		Ar.Logf(TEXT("%ls: background matte %ls%ls%ls"), MM_LOG, GMMBg[0].On ? TEXT("on") : TEXT("off"),
			GMMBg[0].Transparent ? TEXT(" (alpha cutout)") : TEXT(""),
			(GMMBg[0].On && !HookOk) ? TEXT(" (but the actors cannot be told apart: all black)") : TEXT(""));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("MOVIEMATTE")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		if ( *Cmd )
		{
			GMMMatte = appAtoi(Cmd) != 0;
			if ( GMMMatte )
				HookOk = MMActorHookInstall();
			Parse(Cmd, TEXT("GUN="), GMMMatteGun);
			Parse(Cmd, TEXT("SPRITES="), GMMMatteSprites);
		}
		Ar.Logf(TEXT("%ls: matte %ls%ls"), MM_LOG, GMMMatte ? TEXT("on") : TEXT("off"),
			(GMMMatte && !HookOk) ? TEXT(" (but the actors cannot be told apart: all black)") : TEXT(""));
		return 1;
	}
	return 0;
}

/*-----------------------------------------------------------------------------
	The matte behind the scenes (MOVIEMATTEBG).
-----------------------------------------------------------------------------*/

// Whether the draw about to be made goes into the background matte too
// (and how: GMMMatteCol).
UBOOL MM_DEVICE::MMMatteBgWant(INT Kind, DWORD PolyFlags)
{
	// (the first-person gun even after the world: some views draw it after
	// EndFlash; nothing else that comes after - the HUD - is in the matte)
	if ( !GMMBg[0].Now || (GMMWorldDone && Kind != 3) || GMMWireNow || GMMMatte || !MM_LAYERS_OK )
		return 0;
	if ( !MMMatteRule(Kind, PolyFlags) )
		return 0;
	if ( GMMBg[0].Transparent )
	{
		// Alpha cutout: how it covers (see the top)
		FLOAT Mode;
		if ( GMMMatteRuleNow >= -1 )
		{
			if ( PolyFlags & PF_Modulated )
				return 0;                       // darkens: no place in it
			if ( PolyFlags & PF_Translucent )
				Mode = 4.0f;                    // light: covers as much as it is bright
			else if ( PolyFlags & (PF_Highlighted
#ifdef PF_AlphaBlend
				| PF_AlphaBlend
#endif
				) )
				Mode = 0.0f;                    // by its own alpha
			else
				Mode = 3.0f;                    // solid
		}
		else
			Mode = 2.0f;                        // cut: a hold-out
		GMMFillCol = FPlane(0.0f, 0.0f, 0.0f, Mode);
	}
	return 1;
}

#ifndef MMD3D11

// After MMMatteBgWant said yes: whether the draw comes out as one flat
// colour in the layer (C): a colour or black in the white-on-black matte, a
// hold-out in the Alpha cutout. Not for "as drawn".
UBOOL UOpenGLRenderDevice::MMMatteBgFlat(FPlane& C)
{
	if ( GMMBg[0].Transparent )
	{
		if ( Abs(GMMFillCol.W - 2.0f) > 0.01f )
			return 0;
		C = FPlane(0.0f, 0.0f, 0.0f, 0.0f);
		return 1;
	}
	if ( GMMMatteCol.W <= 0.5f )
		return 0;
	C = FPlane(GMMMatteCol.X, GMMMatteCol.Y, GMMMatteCol.Z, 1.0f);
	return 1;
}

// Draws go into the background matte now, in the rule's colour.
void UOpenGLRenderDevice::MMMatteBgBegin(DWORD PolyFlags)
{
	// (what is see-through goes over what was collected: that goes in first)
	if ( PolyFlags & MMSeeThrough )
		MMBgFlushBatch(MM_BG_MATTE);
	MMBgBind(0);
	GMMMatteBgDrawing = 1;
	if ( GMMBg[0].Transparent )
		MMWireSet(0, GMMFillCol.W > 0.5f ? 4 : 0, 0);
	else
		MMWireSet(0, GMMMatteCol.W > 0.5f ? 3 : 0, 0);
}

void UOpenGLRenderDevice::MMMatteBgEnd()
{
	FlushDrawBuffers();
	GMMMatteBgDrawing = 0;
	MMWireSet(0, 0, 0);
	MMBgUnbind();
}

#endif
