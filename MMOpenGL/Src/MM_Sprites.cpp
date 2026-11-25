/*=============================================================================
	MM_Sprites.cpp: SpriteNoStack - translucent sprites over each other do
	not add up.

	The game draws a translucent sprite as a screen over what is there:
	D + s(1 - D). Two over each other are brighter than one, ten are white
	and clip - smoke along a rocket's trail seen end on, explosions on
	explosions. With SpriteNoStack, while the world is drawn (MMLockFrame to
	EndFlash) the translucent sprites and meshes of the main view go to a
	layer of their own instead, which keeps, per pixel, the brightest of
	them (blend equation MAX) and, in alpha, how near the nearest one is
	(1 - depth: SpriteDepth in the shaders). A second target, blended as
	the game blends (glBlendEquationi), stacks them all, so the composite
	can allow one sprite over another: at most the brightest one stacked
	on itself (MMBloomSpriteLayer). Without per-target blend equations the
	layer is the brightest alone. The layer shares the frame's depth
	buffer, so a sprite behind a wall is hidden as before. At EndFlash the
	layer goes onto the world once, as one sprite would - D + S(1 - D) -
	where the nearest sprite is not behind anything drawn after it (the
	layer's depth tested against the frame's).

	The world is not touched: its surfaces, translucent ones included
	(windows, water), skies and mirrors, modulated sprites, the weapon and
	the HUD are drawn as the game draws them.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

UBOOL GMMSpriteNow = 0;

namespace MMSprite
{
	static GLuint Fbo = 0, Color[2] = {};      // the layer (brightest, stacked): textures, or multisampled renderbuffers
	static GLuint ResFbo = 0, ResTex[2] = {};  // with multisampling, the layer resolved
	static INT    Targets = 1;                 // 2 with the stacked target
	typedef void (APIENTRY *FDrawBuffersFn)(GLsizei, const GLenum*);
	typedef void (APIENTRY *FBlendEquationiFn)(GLuint, GLenum);
	static FDrawBuffersFn    DrawBuffers = nullptr;
	static FBlendEquationiFn BlendEquationi = nullptr;
	static const GLenum      Att[2] = { GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT };
	static INT    W = 0, H = 0, Samples = 0;
	static GLuint Main = 0;                    // the frame's framebuffer the world is drawn into
	static UBOOL  bBound = 0, bDrawn = 0;

	static void Free()
	{
		if ( Fbo )    FOpenGLBase::glDeleteFramebuffers(1, &Fbo);
		if ( ResFbo ) FOpenGLBase::glDeleteFramebuffers(1, &ResFbo);
		for ( INT k = 0; k < 2; k++ )
		{
			if ( ResTex[k] )
				FOpenGLBase::glDeleteTextures(1, &ResTex[k]);
			if ( Color[k] )
			{
				if ( Samples > 1 )
					FOpenGLBase::glDeleteRenderbuffers(1, &Color[k]);
				else
					FOpenGLBase::glDeleteTextures(1, &Color[k]);
			}
			Color[k] = ResTex[k] = 0;
		}
		Fbo = ResFbo = 0;
		W = H = Samples = 0;
	}

	static GLuint MakeTex(INT TW, INT TH)
	{
		GLuint T = 0;
		FOpenGLBase::glGenTextures(1, &T);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, T);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, TW, TH, 0, GL_RGBA, GL_FLOAT, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, 0);
		return T;
	}
}

// End of Lock: on for the world about to be drawn, the layer made (at the
// frame's size, its depth buffer attached) and cleared.
void UOpenGLRenderDevice::MMSpriteBegin()
{
	using namespace MMSprite;
	GMMSpriteNow = 0;
	bBound = bDrawn = 0;
	if ( !SpriteNoStack || GIsEditor || GetContextType() != CONTEXTTYPE_GL3 || !Offscreen.IsActive() || GMMResActive
		|| MMPicturePure() || !FOpenGLBase::glBlendEquation || !FOpenGLBase::glBlendFuncSeparate )
		return;
	for ( INT L = 0; L < MM_BG_LAYERS; L++ )
		if ( GMMBg[L].On )
			return;
	const INT i = Offscreen.CurrentBuffer;
	const UBOOL bMsaa = Offscreen.RenderTarget_MSAA[i].IsValid();
	const GLuint Target = bMsaa ? Offscreen.RenderTarget_MSAA[i].FBO : Offscreen.RenderTarget[i].FBO;
	GLint Bound = 0;
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &Bound);
	if ( !Target || (GLuint)Bound != Target || !Offscreen.DepthAttachment[i].IsValid() )
		return;
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT NW = Offscreen.Width * Scale, NH = Offscreen.Height * Scale;
	const INT NS = bMsaa ? Max(Offscreen.Samples, 1) : 0;
	if ( NW <= 0 || NH <= 0 )
		return;
	FlushDrawBuffers();
	if ( !DrawBuffers )
	{
		DrawBuffers = (FDrawBuffersFn)FOpenGLBase::GetGLProc("glDrawBuffers");
		BlendEquationi = (FBlendEquationiFn)FOpenGLBase::GetGLProc("glBlendEquationi");
		if ( !BlendEquationi )
			BlendEquationi = (FBlendEquationiFn)FOpenGLBase::GetGLProc("glBlendEquationiARB");
	}
	const INT NT = (DrawBuffers && BlendEquationi) ? 2 : 1;
	if ( !Fbo || W != NW || H != NH || Samples != NS || Targets != NT )
	{
		Free();
		W = NW;
		H = NH;
		Samples = NS;
		Targets = NT;
		FOpenGLBase::glGenFramebuffers(1, &Fbo);
		if ( Samples > 1 )
			FOpenGLBase::glGenFramebuffers(1, &ResFbo);
		for ( INT k = 0; k < Targets; k++ )
		{
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Fbo);
			if ( Samples > 1 )
			{
				FOpenGLBase::glGenRenderbuffers(1, &Color[k]);
				FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, Color[k]);
				FOpenGLBase::glRenderbufferStorageMultisample(GL_RENDERBUFFER_EXT, Samples, GL_RGBA16F, W, H);
				FOpenGLBase::glFramebufferRenderbuffer(GL_FRAMEBUFFER_EXT, Att[k], GL_RENDERBUFFER_EXT, Color[k]);
				ResTex[k] = MakeTex(W, H);
				FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, ResFbo);
				FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, Att[k], GL_TEXTURE_2D, ResTex[k], 0);
			}
			else
			{
				Color[k] = MakeTex(W, H);
				FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, Att[k], GL_TEXTURE_2D, Color[k], 0);
			}
		}
		// draws (and the clear) go to both targets
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Fbo);
		if ( Targets > 1 )
			DrawBuffers(2, Att);
	}
	// this frame's depth buffer (the frame alternates between two)
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Fbo);
	FOpenGLBase::glFramebufferRenderbuffer(GL_FRAMEBUFFER_EXT, MMDepthSlot(), GL_RENDERBUFFER_EXT, Offscreen.DepthAttachment[i].Renderbuffer);
	if ( FOpenGLBase::glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT )
	{
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Target);
		Free();
		return;
	}
	GLint Mask[4] = { 1, 1, 1, 1 };
	GLint Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glColorMask(1, 1, 1, 1);
	FOpenGLBase::glClearColor(0.0f, 0.0f, 0.0f, 0.0f);   // (whatever clears next sets its own)
	FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
	FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Target);
	Main = Target;
	GMMSpriteNow = 1;
}

// Before each draw the renderer makes (ExecDraws_GLSL3): a translucent
// sprite or mesh of the main view into the layer, with the blend keeping
// the brightest; anything else (PolyFlags 0) into the frame, as the game's.
void UOpenGLRenderDevice::MMSpriteRoute(DWORD PolyFlags)
{
	using namespace MMSprite;
	const UBOOL bWant = GMMSpriteNow && (PolyFlags & PF_Translucent) && !(PolyFlags & PF_Modulated)
		&& !GMMWireChild && GMMBgBound < 0;
	if ( bWant == bBound )
		return;
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, bWant ? Fbo : Main);
	if ( bWant && Targets > 1 )
	{
		BlendEquationi(0, GL_MAX);
		BlendEquationi(1, GL_FUNC_ADD);
	}
	else
		FOpenGLBase::glBlendEquation(bWant ? GL_MAX : GL_FUNC_ADD);
	bBound = bWant;
	bDrawn |= bWant;
}

// EndFlash: the layer onto the world, as one sprite.
void UOpenGLRenderDevice::MMSpriteEnd()
{
	using namespace MMSprite;
	if ( !GMMSpriteNow )
		return;
	FlushDrawBuffers();
	MMSpriteRoute(0);
	GMMSpriteNow = 0;
	if ( !bDrawn )
		return;
	GLuint Tex[2] = { Color[0], Targets > 1 ? Color[1] : 0 };
	if ( Samples > 1 )
	{
		// resolved one target at a time (a blit reads one buffer)
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Fbo);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, ResFbo);
		for ( INT k = 0; k < Targets; k++ )
		{
			FOpenGLBase::glReadBuffer(Att[k]);
			if ( Targets > 1 )
				DrawBuffers(1, &Att[k]);
			FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
			Tex[k] = ResTex[k];
		}
		FOpenGLBase::glReadBuffer(Att[0]);
		if ( Targets > 1 )
			DrawBuffers(1, &Att[0]);
	}
	MMBloomSpriteLayer(Tex[0], Tex[1], W, H, Main);
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Main);
}
