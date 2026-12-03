/*=============================================================================
	MM_Display.cpp: what MMOpenGL shows in the window.

	MOVIERES: the game renders at a fixed size into GMMResFBO (read by the
	capture) and the window shows that picture letterboxed.

	MOVIEDEPTHVIEW: at EndFlash the depth is read, mapped to grey with the
	depth map settings (MOVIEDEPTHSET) and drawn over the world; weapon, HUD
	and menus draw over it. For setting up depth maps by eye. It stalls on
	the GPU every frame.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "FOpenGL3.h"

#define GL3 ((FOpenGL3*)GL)

// Final blit, GL3 path: (re)create the MOVIERES buffer while a take runs.
// Returns whether the blit also draws into it.
UBOOL UOpenGLRenderDevice::MMResBlitPrepare()
{
	const UBOOL ResCapture = GMMResActive && MMCaptureOn();
	if ( ResCapture )
	{
		if ( !GMMResFBO || GMMResFboW != Viewport->SizeX || GMMResFboH != Viewport->SizeY )
		{
			if ( GMMResFBO )
			{
				FOpenGLBase::glDeleteFramebuffers(1, &GMMResFBO);
				FOpenGLBase::glDeleteTextures(1, &GMMResTex);
			}
			FOpenGLBase::glGenTextures(1, &GMMResTex);
			GLint PrevTex = 0;
			FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, GMMResTex);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, Viewport->SizeX, Viewport->SizeY, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
			FOpenGLBase::glGenFramebuffers(1, &GMMResFBO);
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, GMMResFBO);
			FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, GMMResTex, 0);
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
			GMMResFboW = Viewport->SizeX;
			GMMResFboH = Viewport->SizeY;
		}
	}
	return ResCapture;
}

// Clear the window to black and set a letterboxed viewport.
void UOpenGLRenderDevice::MMResBlitViewport()
{
	const INT PX = Viewport->PhysicalSizeX > 0 ? Viewport->PhysicalSizeX : Viewport->SizeX;
	const INT PY = Viewport->PhysicalSizeY > 0 ? Viewport->PhysicalSizeY : Viewport->SizeY;
	GL->SetViewport(0, 0, PX, PY);
	FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glClearColor(0.f, 0.f, 0.f, 1.f);
	FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
	const FLOAT S = Min((FLOAT)PX / Viewport->SizeX, (FLOAT)PY / Viewport->SizeY);
	const INT VW = Max(1, appRound(Viewport->SizeX * S)), VH = Max(1, appRound(Viewport->SizeY * S));
	GL->SetViewport((PX - VW) / 2, (PY - VH) / 2, VW, VH);
}

// Draw the blit once more into the MOVIERES buffer, at its own size.
void UOpenGLRenderDevice::MMResBlitCapture()
{
	if ( !GMMResFBO )
		return;
	GLint PrevVP[4];
	FOpenGLBase::glGetIntegerv(GL_VIEWPORT, PrevVP);
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, GMMResFBO);
	FOpenGLBase::glViewport(0, 0, GMMResFboW, GMMResFboH);
	FOpenGLBase::glDrawArrays(GL_TRIANGLE_FAN, 0, 3);
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, GMMPresentFBO);
	FOpenGLBase::glViewport(PrevVP[0], PrevVP[1], PrevVP[2], PrevVP[3]);
}

void UOpenGLRenderDevice::MMDepthView()
{
	if ( !GMMDepthViewNow || !Viewport || !m_pFillScreen )
		return;
	const INT SizeX = Viewport->SizeX, SizeY = Viewport->SizeY;
	if ( SizeX <= 0 || SizeY <= 0 )
		return;
	static float*   Z = nullptr;
	static uint16_t* Grey = nullptr;   // 16 bits: the gamma after it would show 8 bits' steps as bands
	static INT      BufW = 0, BufH = 0;
	static FOpenGLTexture Tex;
	static INT      TexW = 0, TexH = 0;
	if ( BufW != SizeX || BufH != SizeY )
	{
		Z = (float*)appRealloc(Z, (size_t)SizeX * SizeY * 4, TEXT("MMDepthView"));
		Grey = (uint16_t*)appRealloc(Grey, (size_t)SizeX * SizeY * 8, TEXT("MMDepthView"));
		BufW = SizeX;
		BufH = SizeY;
	}
	if ( !Z || !Grey )
		return;
	if ( !MMDepthReadNow(Z, SizeX, SizeY) )
		return;
	MMCap::DepthToRGBA16(Z, Grey, SizeX, SizeY, MMDepthParams(), Max(1, MMCap::Cores() - 1));
	if ( GMMWireNow )
		MMWireSet(0, 0, 0);   // filled, not lines

	if ( !Tex.Texture )
	{
		Tex = FOpenGLTexture();
		Tex.Create(GL_TEXTURE_2D);
		TexW = TexH = 0;
	}
	GL3->TextureUnits.SetActive(0);
	GL3->TextureUnits.Bind(Tex);
	GLint PrevUnpack = 0;
	FOpenGLBase::glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &PrevUnpack);
	FOpenGLBase::glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
	if ( TexW != SizeX || TexH != SizeY )
	{
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16, SizeX, SizeY, 0, GL_RGBA, GL_UNSIGNED_SHORT, Grey);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		TexW = SizeX;
		TexH = SizeY;
	}
	else
		FOpenGLBase::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SizeX, SizeY, GL_RGBA, GL_UNSIGNED_SHORT, Grey);
	FOpenGLBase::glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)PrevUnpack);
	(this->*m_pFillScreen)(&Tex, nullptr, PF_NoSmooth | PF_NoZReject);
	GMMDepthViewShown = 1;
	FlushDrawBuffers();
	// the fill wrote depth: clear it so the weapon and HUD still draw
	GLint DepthWrite = GL_TRUE, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthWrite);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	if ( Scissor )
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glDepthMask(GL_TRUE);
	FOpenGLBase::glClearDepthf(1.0f);
	FOpenGLBase::glClear(GL_DEPTH_BUFFER_BIT);
	FOpenGLBase::glDepthMask(DepthWrite ? GL_TRUE : GL_FALSE);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
}
