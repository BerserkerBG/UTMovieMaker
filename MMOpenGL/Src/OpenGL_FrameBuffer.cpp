/*=============================================================================
	OpenGL_FrameBuffer.cpp: OpenGL framebuffer handling.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

#include "OpenGL_TextureFormat.h"


/*-----------------------------------------------------------------------------
	Locals.
-----------------------------------------------------------------------------*/

static UBOOL LogNextError = 0;

static const GLenum BPC_to_InternalFormat[] =
{
	GL_RGBA8,
	GL_RGB10_A2,
	GL_RGBA16
};

static const BYTE BPC_to_TextureFormat[3] =
{
	TEXF_RGBA8_,
	TEXF_RGB10A2,
	TEXF_RGBA16
};

static_assert(ARRAY_COUNT(BPC_to_InternalFormat) == EFramebufferBpc::FB_BPC_MAX, "BPC/InternalFormat mismatch");
static_assert(ARRAY_COUNT(BPC_to_TextureFormat) == EFramebufferBpc::FB_BPC_MAX, "BPC/TextureFormat mismatch");


/*-----------------------------------------------------------------------------
	Utils.
-----------------------------------------------------------------------------*/

static bool CreateColorTexture
(
	INT Width,
	INT Height,
	const FTextureFormatInfo& Format,
	FOpenGLRenderTarget& RenderTarget,
	FOpenGLFBOAttachment_Texture& FBOTexture
)
{
	guard(CreateColorTexture);
	GL_DEV_CHECK(FBOTexture.RefCount == 0);
	GL_DEV_CHECK(FBOTexture.Texture.Texture == 0);

	FBOTexture.Texture = FOpenGLTexture();
	FBOTexture.Texture.Create(GL_TEXTURE_2D);

	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, FBOTexture.Texture.Texture);
	FOpenGLBase::SetTextureStorage(FBOTexture.Texture, Format, Width, Height, 1, 1);
	FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	FOpenGLBase::SetTextureFilters(FBOTexture.Texture, true);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, 0); //!!

	// If attachment validates the framebuffer, consider it a success
	RenderTarget.SetAttachment(GL_COLOR_ATTACHMENT0_EXT, &FBOTexture);
	if ( FOpenGLBase::glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT )
		return true;

	// If attachment does not validate the framebuffer, remove it and fail
	RenderTarget.SetAttachment(GL_COLOR_ATTACHMENT0_EXT, nullptr);
	return false;
	unguard;
}

static bool CreateColorRenderbuffer
(
	INT Width,
	INT Height,
	INT Samples,
	GLenum InternalFormat,
	FOpenGLRenderTarget& RenderTarget,
	FOpenGLFBOAttachment_RenderBuffer& FBORenderbuffer
)
{
	guard(CreateColorRenderbuffer);
	GL_DEV_CHECK(FBORenderbuffer.RefCount == 0);
	GL_DEV_CHECK(FBORenderbuffer.Renderbuffer == 0);

	FOpenGLBase::glGenRenderbuffers( 1, &FBORenderbuffer.Renderbuffer);
	FOpenGLBase::glBindRenderbuffer( GL_RENDERBUFFER_EXT, FBORenderbuffer.Renderbuffer);
	if ( Samples > 1 )
		FOpenGLBase::glRenderbufferStorageMultisample( GL_RENDERBUFFER_EXT, Samples, InternalFormat, Width, Height);
	else
		FOpenGLBase::glRenderbufferStorage( GL_RENDERBUFFER_EXT, InternalFormat, Width, Height);
	FOpenGLBase::glBindRenderbuffer( GL_RENDERBUFFER_EXT, 0);

	// If attachment validates the framebuffer, consider it a success
	RenderTarget.SetAttachment(GL_COLOR_ATTACHMENT0_EXT, &FBORenderbuffer);
	if ( FOpenGLBase::glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT )
		return true;

	// If attachment does not validate the framebuffer, remove it and fail
	RenderTarget.SetAttachment(GL_COLOR_ATTACHMENT0_EXT, nullptr);
	return false;
	unguard;
}

static void CreateDepthRenderbuffer
(
	INT Width,
	INT Height,
	INT Samples,
	FOpenGLFBOAttachment_RenderBuffer& FBORenderbuffer
)
{
	guard(CreateDepthRenderbuffer);
	GL_DEV_CHECK(FBORenderbuffer.RefCount == 0);
	GL_DEV_CHECK(FBORenderbuffer.Renderbuffer == 0);

	GLenum Format = MMDepthFormat();   // MMOpenGL: with a stencil

	FOpenGLBase::glGenRenderbuffers(1, &FBORenderbuffer.Renderbuffer);
	FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, FBORenderbuffer.Renderbuffer);
	if ( Samples > 1 )
		FOpenGLBase::glRenderbufferStorageMultisample(GL_RENDERBUFFER_EXT, Samples, Format, Width, Height);
	else
		FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER_EXT, Format, Width, Height);
	FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, 0);
	unguard;
}

static void CreateRenderTargets( FOpenGLRenderTarget* R, INT N )
{
	for ( INT i=0; i<N; i++)
		if ( !R[i].IsValid() )
			R[i].Create();
}

static void ClearRenderTargets( FOpenGLRenderTarget* R, INT N )
{
	for ( INT i=0; i<N; i++)
		if ( R[i].IsValid() )
			R[i].Destroy();
}

static void DestroyRenderTargets( FOpenGLRenderTarget* R, INT N )
{
	for ( INT i=0; i<N; i++)
		if ( R[i].IsValid() )
			R[i].Destroy();
}

static bool IsOffscreenTextureSizeSupported( GLint Width, GLint Height )
{
	return Width  <= Min( FOpenGLBase::MaxTextureSize, FOpenGLBase::MaxViewportWidth  )
	    && Height <= Min( FOpenGLBase::MaxTextureSize, FOpenGLBase::MaxViewportHeight );
}

bool UOpenGLRenderDevice::UpdateMainFramebuffer()
{
	guard(UOpenGLRenderDevice::UpdateMainFramebuffer);

	// Should be an assertion, but fail gracefully instead.
	if ( !FOpenGLBase::SupportsFramebuffer )
		return false;

	// Validate BPC config
	FramebufferBpc = Clamp<BYTE>(FramebufferBpc, FB_BPC_8bit, FB_BPC_16bit);
	if ( (FramebufferBpc == FB_BPC_16bit) && !FOpenGLBase::SupportsFramebufferRGBA16  ) FramebufferBpc = FB_BPC_10bit;
	if ( (FramebufferBpc == FB_BPC_10bit) && !FOpenGLBase::SupportsFramebufferRGB10A2 ) FramebufferBpc = FB_BPC_8bit;

	// Validate AA config
	bool bSupported = true;
	if      ( AntiAliasingMode == AA_MSAA )       bSupported = !!FOpenGLBase::SupportsFramebufferMultisampling;
	else if ( AntiAliasingMode == AA_CMAA_Intel ) bSupported = !!FOpenGLBase::SupportsIntelCMAA;
	else if ( AntiAliasingMode == AA_CMAA2 )      bSupported = FOpenGLBase::Compute.SupportsCMAA2(BPC_to_InternalFormat[FramebufferBpc]);
	if ( !bSupported )
		AntiAliasingMode = AA_None;
	// MMOpenGL: supersampling is a setting of its own (SSAAFactor 2-4; 1 is
	// off), with any antialiasing mode: the scene is drawn that many times
	// bigger each way - multisampled with MSAA, filtered with CMAA2 - and
	// shrunk when shown. 3 and 4 on the GL3 path, whose blit averages them;
	// reduced if the texture would be too large.
	INT SSAAScale = (GetContextType() == CONTEXTTYPE_GL3) ? Clamp(SSAAFactor, 2, 4) : 2;
	while ( SSAAScale > 2 && !IsOffscreenTextureSizeSupported(RequestedFramebufferWidth * SSAAScale / 2, RequestedFramebufferHeight * SSAAScale / 2) )
		SSAAScale--;
	const bool bSSAAOn = (SSAAFactor >= 2) && IsOffscreenTextureSizeSupported(RequestedFramebufferWidth, RequestedFramebufferHeight);

	bool MSAA;               // MSAA requested
	INT  Samples;            // MSAA samples requested
	bool CMAA_Intel;         // CMAA via intel extension
	bool CMAA2;              // CMAA2 via compute shaders
	bool SSAA;               // SSAA 2x requested
	bool NeedSwapchain;      // Swapchain render target needed
	bool NeedOffscreen;      // Offscreen render target needed
	bool NeedOffscreenMSAA;  // Offscreen render target needed (MSAA)
	
	bool NeedScalingPresent = Viewport
		&& Viewport->PhysicalSizeX > 0 && Viewport->PhysicalSizeY > 0
		&& (Viewport->PhysicalSizeX != Viewport->SizeX || Viewport->PhysicalSizeY != Viewport->SizeY);

	NeedSwapchain     = false; // TODO: D3D12/Vulkan
	MSAA              = (AntiAliasingMode == AA_MSAA) && (NumAASamples > 1);
	Samples           = MSAA ? Min(NumAASamples, FOpenGLBase::MaxFramebufferSamples) : 1;
	CMAA_Intel        = (AntiAliasingMode == AA_CMAA_Intel);
	CMAA2             = (AntiAliasingMode == AA_CMAA2);
	SSAA              = bSSAAOn;
	NeedOffscreen     = CMAA_Intel || CMAA2 || SSAA || (ColorCorrectionMode == CC_UseFramebuffer) || NeedScalingPresent || MMPresentWanted();
	NeedOffscreenMSAA = MSAA && (NeedOffscreen || NeedSwapchain);

	ERenderTarget NewRenderTarget =
		NeedOffscreenMSAA ? RENDERTARGET_Offscreen_MSAA :
		NeedOffscreen     ? RENDERTARGET_Offscreen      :
		NeedSwapchain     ? RENDERTARGET_Swapchain      :
		                    RENDERTARGET_System         ;

	// Offscreen rendering will not be done at all
	if ( NewRenderTarget == RENDERTARGET_System || !MainFramebuffer_Required )
	{
		DestroyMainFramebuffer();
		return false;
	}

	// Destruction pass 1:
	// If the primary render target is being downgraded, destroy render targets
	// and attachments that are no longer relevant
	//
	// Note: this may destroy the depth attachments
	if ( NewRenderTarget < PrimaryRenderTarget )
	{
		if ( (NewRenderTarget < RENDERTARGET_Offscreen_MSAA) && Offscreen.IsMSAA() )
		{
			GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: destroying multisampled render targets (1)"));
			DestroyRenderTargets(Offscreen.RenderTarget_MSAA, Offscreen.Buffers);
		}
		if ( (NewRenderTarget < RENDERTARGET_Offscreen) && Offscreen.RenderTarget[0].IsValid() )
		{
			GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: destroying ofscreen render targets (1)"));
			DestroyRenderTargets(Offscreen.RenderTarget, Offscreen.Buffers);
		}
		if ( (NewRenderTarget < RENDERTARGET_Swapchain) && Offscreen.IsPresentingToSwapchain() )
		{
			GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: destroying swapchain render targets (1)"));
			DestroyRenderTargets(Offscreen.RenderTarget_Swapchain, Offscreen.Buffers);
		}
	}

	if ( Offscreen.IsCMAA2() && !CMAA2 )
	{
		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: clearing CMAA2 (1)"));
		CMAA2_Destroy(Offscreen);
	}

	INT   Width            = RequestedFramebufferWidth;
	INT   Height           = RequestedFramebufferHeight;
	INT   Scale            = SSAA ? SSAAScale : 1;
	bool  HasOffscreen     = Offscreen.RenderTarget[0].IsValid();
	bool  HasOffscreenMSAA = Offscreen.IsMSAA();
	bool  ResetAttachments          = (Offscreen.Width != Width) || (Offscreen.Height != Height) || (Offscreen.Bpc != FramebufferBpc) || (Offscreen.RenderTargetScale != Scale);
	bool  ResetAttachmentsMSAA      = ResetAttachments || (Offscreen.Samples != Samples);
	bool  ResetAttachmentsSwapchain = ResetAttachments;
	bool  ResetDepthBuffer          = ResetAttachments || ResetAttachmentsMSAA || ResetAttachmentsSwapchain || (NewRenderTarget != PrimaryRenderTarget);
	bool  ResetCMAA2                = CMAA2 && (ResetAttachments || !Offscreen.IsCMAA2());

	// Nothing needs to be reset
	if ( !ResetAttachments && !ResetAttachmentsMSAA && !ResetAttachmentsSwapchain && !ResetDepthBuffer && !ResetCMAA2 )
		return true;

	// Destruction pass 2:
	// If the render targets need to be reset due to changes in properties, 
	// then clear out attachments while keeping the FBO.
	//
	// Note: this may destroy the depth attachments
	if ( ResetAttachmentsMSAA && Offscreen.IsMSAA() )
	{
		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: clearing multisampled render targets (2)"));
		ClearRenderTargets(Offscreen.RenderTarget_MSAA, Offscreen.Buffers);
	}
	if ( ResetAttachments && Offscreen.RenderTarget[0].IsValid() )
	{
		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: clearing ofscreen render targets (2)"));
		ClearRenderTargets(Offscreen.RenderTarget, Offscreen.Buffers);
	}
	if ( ResetAttachmentsSwapchain && Offscreen.IsPresentingToSwapchain() )
	{
		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: clearing swapchain render targets (2)"));
		ClearRenderTargets(Offscreen.RenderTarget_Swapchain, Offscreen.Buffers);
	}
	if ( ResetDepthBuffer && Offscreen.DepthAttachment[0].IsValid() )
	{
		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: clearing ofscreen depth buffer (2)"));
		FOpenGLRenderTarget* RenderTargets = Offscreen.RenderTarget;
		for ( INT i=0; i<Offscreen.TotalBuffers; i++)
			if ( RenderTargets[i].IsValid() )
				RenderTargets[i].SetAttachment(MMDepthSlot(), nullptr);
		GL_DEV_CHECK(!Offscreen.DepthAttachment[0].IsValid());
	}
	if ( ResetCMAA2 && Offscreen.IsCMAA2() )
	{
		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: clearing CMAA2 (2)"));
		CMAA2_Destroy(Offscreen);
	}

	// Dangerous on Swapchain mode
	// TODO: Immediate swapchain FBO creation
	if ( FBO_Wait > 0 )
	{
		FBO_Wait--;
		LogNextError = 1;
		return false;
	}

	UBOOL LogError = LogNextError;
	LogNextError = 0;

	// Setup offscreen render target
	// Render target may exist in empty state, so check attachment instead
	if ( NeedOffscreen && !Offscreen.ColorAttachment[0].IsValid() )
	{
		CreateRenderTargets(Offscreen.RenderTarget, Offscreen.Buffers);

		// The idea behind more bits is to prevent quality loss after brightness/gamma correction.
		for ( INT i=0; i<Offscreen.Buffers; i++)
		{
			// TODO: NEED ABSTRACTION
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Offscreen.RenderTarget[i].FBO);

			const FTextureFormatInfo& Fmt = FTextureFormatInfo::Get(BPC_to_TextureFormat[FramebufferBpc]);
			if ( !CreateColorTexture(Width * Scale, Height * Scale, Fmt, Offscreen.RenderTarget[i], Offscreen.ColorAttachment[i]) )
			{
				// This should work, so keep trying on next frame
				if ( LogError )
					debugf(NAME_Init, TEXT("OpenGL: Failed to create Color Texture for offscreen framebuffer [mode=%i]"), NewRenderTarget);
			}
			GL_ERROR_ASSERT
		}
	}

	// Setup offscreen MSAA render target
	// Render target may exist in empty state, so check attachment instead
	if ( NeedOffscreenMSAA && !Offscreen.ColorAttachment_MSAA[0].IsValid() )
	{
		CreateRenderTargets(Offscreen.RenderTarget_MSAA, Offscreen.Buffers);

		for ( INT i=0; i<Offscreen.Buffers; i++)
		{
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Offscreen.RenderTarget_MSAA[i].FBO);

			GLenum InternalFormat = BPC_to_InternalFormat[FramebufferBpc];
			// MMOpenGL: at the scene's size - supersampled, Scale times bigger
			if ( !CreateColorRenderbuffer(Width * Scale, Height * Scale, Samples, InternalFormat, Offscreen.RenderTarget_MSAA[i], Offscreen.ColorAttachment_MSAA[i]) )
			{
				// This should work, so keep trying on next frame
				if ( LogError )
					debugf(NAME_Init, TEXT("OpenGL: Failed to create Color Renderbuffer for MSAA offscreen framebuffer [mode=%i]"), NewRenderTarget);
			}
			GL_ERROR_ASSERT
		}
	}

	// Create depth buffers if missing
	// Note: Some drivers fail to create a new FBO after resolution change, try again on next frame.
	if ( !Offscreen.DepthAttachment[0].IsValid() )
	{
		FOpenGLRenderTarget* PrimaryRenderTarget =
			(NewRenderTarget == RENDERTARGET_Offscreen_MSAA) ? Offscreen.RenderTarget_MSAA :
			(NewRenderTarget == RENDERTARGET_Swapchain)      ? Offscreen.RenderTarget_Swapchain : 
			                                                   Offscreen.RenderTarget;

		GL_DEV_debugf(NAME_DevGraphics, TEXT("OpenGL: creating offscreen depth buffer [mode=%i]"), NewRenderTarget);
		for ( INT i=0; i<Offscreen.Buffers; i++)
		{
			CreateDepthRenderbuffer(Width * Scale, Height * Scale, Samples, Offscreen.DepthAttachment[i]);

			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, PrimaryRenderTarget[i].FBO);
			PrimaryRenderTarget[i].SetAttachment(MMDepthSlot(), &Offscreen.DepthAttachment[i]);
			if ( FOpenGLBase::glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT )
			{
				if ( LogError )
					debugf(NAME_Init, TEXT("OpenGL: Failed to create framebuffer, offscreen framebuffer incomplete [mode=%i]"), NewRenderTarget);
				DestroyMainFramebuffer();
				return false;
			}
		}
		GL_ERROR_ASSERT
	}

	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
	Offscreen.Width   = Width;
	Offscreen.Height  = Height;
	Offscreen.Bpc     = FramebufferBpc;
	Offscreen.Samples = Samples;

	Offscreen.RenderTargetScale = Scale;

	RequestedFramebufferWidth            = Width;
	RequestedFramebufferHeight           = Height;

	PrimaryRenderTarget = NewRenderTarget;

	INT NumBpc = (FramebufferBpc == FB_BPC_16bit) ? 16 :
		         (FramebufferBpc == FB_BPC_10bit) ? 10 :
	                                                 8 ;

	if ( !HasOffscreen || ResetAttachments )
		debugf( NAME_Init, TEXT("OpenGL: %s main Framebuffer: %ix%i  Bpc=%i  AA=%s"),
			HasOffscreen ? TEXT("Resized") : TEXT("Created"),
			Width, Height, NumBpc,
			(Samples > 1) ? *FString::Printf(TEXT("true (%i)"),Samples) : TEXT("false"));

	// Do CMAA2 initilization
	if ( NeedOffscreen && CMAA2 && !Offscreen.IsCMAA2() )
		CMAA2_Init(Offscreen);
	GL_ERROR_ASSERT

	return true;

	unguard;
}

void UOpenGLRenderDevice::LockMainFramebuffer()
{
	guard(UOpenGLRenderDevice::LockMainFramebuffer);

	INT i = (Offscreen.CurrentBuffer + 1) % Offscreen.Buffers;
	Offscreen.CurrentBuffer = i;

	if ( Offscreen.RenderTarget_MSAA[i].IsValid() )
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Offscreen.RenderTarget_MSAA[i].FBO);
	else if ( Offscreen.RenderTarget[i].IsValid() )
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Offscreen.RenderTarget[i].FBO);
	else if ( Offscreen.RenderTarget_Swapchain[i].IsValid() )
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Offscreen.RenderTarget_Swapchain[i].FBO);
	else
		return;

	MainFramebuffer_Locked = 1;

	unguard;
}

void UOpenGLRenderDevice::DestroyMainFramebuffer()
{
	guard(UOpenGLRenderDevice::DestroyMainFramebuffer);
	GL_DEV_debugf(NAME_Init, TEXT("OpenGL: Destroying framebuffers [mode=%i]"), PrimaryRenderTarget);
	CMAA2_Destroy(Offscreen);
	PrimaryRenderTarget = RENDERTARGET_System;
	MainFramebuffer_Locked = 0;
	Offscreen.RenderTargetScale = 1;
	DestroyRenderTargets(Offscreen.RenderTarget, Offscreen.TotalBuffers);
	unguard;
}

//
// Simple Framebuffer resolve operation
//
void UOpenGLRenderDevice::CopyFramebuffer( GLuint Source, GLuint Target, GLint Width, GLint Height, bool InvalidateSrc )
{
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Source);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Target);
	FOpenGLBase::glBlitFramebuffer(0, 0, Width, Height, 0, 0, Width, Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

	// Invalidate contents if possible
	if ( InvalidateSrc && FOpenGLBase::glInvalidateFramebuffer )
	{
		GLenum Attachments[] = { GL_COLOR_ATTACHMENT0 };
		FOpenGLBase::glInvalidateFramebuffer(GL_READ_FRAMEBUFFER_EXT, ARRAY_COUNT(Attachments), Attachments);
	}
}

//
// Framebuffer blit
// There are no pending draws at this stage
//
void UOpenGLRenderDevice::BlitMainFramebuffer()
{
	guard(UOpenGLRenderDevice::BlitMainFramebuffer);

	// Reset viewport to 100% scale (needed for SSAA resolve)
	if ( Offscreen.RenderTargetScale > 1 )
	{
		GLsizei s = Offscreen.RenderTargetScale;
		GL->SetViewport(GL->ViewportInfo.X / s, GL->ViewportInfo.Y / s, GL->ViewportInfo.XL / s, GL->ViewportInfo.YL / s);
	}

	INT i = Offscreen.CurrentBuffer;

	// Handle Intel CMAA
	bool IntelCMAA = (AntiAliasingMode == AA_CMAA_Intel) && FOpenGLBase::SupportsIntelCMAA && (PrimaryRenderTarget == ERenderTarget::RENDERTARGET_Offscreen);
	if ( IntelCMAA )
	{
		bool Is64BitTarget = (Offscreen.ColorAttachment[i].Texture.Format == GL_RGBA16);

		bool IncompatibleTarget = Is64BitTarget && FOpenGLBase::Quirks.IntelCMAA_Broken16Bit;
		if ( !IncompatibleTarget )
		{
			FOpenGLBase::glApplyFramebufferAttachmentCMAAINTEL();
			if ( FOpenGLBase::Quirks.IntelCMAA_ErrorSpam )
			{
				FOpenGLBase::glGetError();
				FOpenGLBase::glGetError();
				FOpenGLBase::glGetError();
			}
		}
	}

	// Invalidate contents of FBO depth before unbinding it
	bool InvalidateDepth = FOpenGLBase::SupportsDataInvalidation && Offscreen.RenderTarget[i].HasAttachment(MMDepthSlot());
	if ( InvalidateDepth )
	{
		GLenum Attachments[] = { MMDepthSlot() };
		FOpenGLBase::glInvalidateFramebuffer( GL_FRAMEBUFFER_EXT, ARRAY_COUNT(Attachments), Attachments);
	}

	// Handle CMAA2
	bool CMAA2 = Offscreen.CMAA2.Edges[i].Texture; // Not ideal
	if ( CMAA2 )
		CMAA2_Run(Offscreen);

	// Handle MSAA - includes invalidation of MSAA color buffer
	bool MSAA = Offscreen.RenderTarget_MSAA[i].IsValid();
	if ( MSAA )
		CopyFramebuffer(Offscreen.RenderTarget_MSAA[i].FBO, Offscreen.RenderTarget[i].FBO, Offscreen.Width * Offscreen.RenderTargetScale, Offscreen.Height * Offscreen.RenderTargetScale, true);

	// Defer to render path
	if ( Offscreen.RenderTarget[i].IsValid() && m_pBlitFramebuffer )
	{
		(this->*m_pBlitFramebuffer)();
		return;
	}

	// Render the texture into main screen
	if ( Offscreen.RenderTarget[i].IsValid() )
	{
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, GMMPresentFBO);

		// Our physical window dimensions might differ from our internal
		// resolution, so update the viewport for the present pass.
		if ( Viewport->PhysicalSizeX > 0 && Viewport->PhysicalSizeY > 0 &&
			(Viewport->PhysicalSizeX != Viewport->SizeX || Viewport->PhysicalSizeY != Viewport->SizeY) )
		{
			GL->SetViewport(0, 0, Viewport->PhysicalSizeX, Viewport->PhysicalSizeY);
		}

		// Temporarily enable color correction if needed.
		INT OldShaderColorCorrection = m_ShaderColorCorrection;
		m_ShaderColorCorrection = (ColorCorrectionMode == CC_UseFramebuffer);
		if ( m_pFillScreen )
			(this->*m_pFillScreen)(&Offscreen.ColorAttachment[i].Texture, nullptr, PF_NoSmooth | PF_NoZReject);
		FOpenGLBase::glFlush();
		m_ShaderColorCorrection = OldShaderColorCorrection;

		// Invalidate contents of FBO texture attachment.
		if ( FOpenGLBase::SupportsDataInvalidation )
			FOpenGLBase::glInvalidateTexImage(Offscreen.ColorAttachment[i].Texture.Texture, 0);
	}

	MainFramebuffer_Locked = 0;
	unguard;
}


/*-----------------------------------------------------------------------------
	FOpenGLBase.
-----------------------------------------------------------------------------*/

bool FOpenGLBase::SupportsFramebufferRGBA8   = false;
bool FOpenGLBase::SupportsFramebufferRGB10A2 = false;
bool FOpenGLBase::SupportsFramebufferRGBA16  = false;

void FOpenGLBase::InitFramebufferCaps()
{
	static bool AttemptedInit = false;
	if ( AttemptedInit )
		return;
	AttemptedInit = true;

	if ( !SupportsFramebuffer )
		return;

	static constexpr size_t C = ARRAY_COUNT(BPC_to_TextureFormat);
	bool* BPC_to_Caps[C] =
	{
		&SupportsFramebufferRGBA8,
		&SupportsFramebufferRGB10A2,
		&SupportsFramebufferRGBA16
	};

	FOpenGLRenderTarget          RenderTarget;
	FOpenGLFBOAttachment_Texture ColorAttachments[C];

	CreateRenderTargets(&RenderTarget, 1);
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, RenderTarget.FBO);

	for ( GLint i=0; i<C; i++ )
	{
		const FTextureFormatInfo& Fmt = FTextureFormatInfo::Get( BPC_to_TextureFormat[i] );
		if ( !Fmt.Supported )
			continue;

		*BPC_to_Caps[i] = CreateColorTexture(2, 2, Fmt, RenderTarget, ColorAttachments[i]);
	}

	DestroyRenderTargets(&RenderTarget, 1);
	GL_DEV_CHECK(ColorAttachments[0].Texture.Texture == 0);
	GL_DEV_CHECK(ColorAttachments[1].Texture.Texture == 0);
	GL_DEV_CHECK(ColorAttachments[2].Texture.Texture == 0);

	if ( !SupportsFramebufferRGBA8 && !SupportsFramebufferRGB10A2 && !SupportsFramebufferRGBA16 )
		SupportsFramebuffer = 0; // Should never happen
}


/*-----------------------------------------------------------------------------
	FOpenGLFBOAttachment_RenderBuffer.
-----------------------------------------------------------------------------*/

void FOpenGLFBOAttachment_RenderBuffer::Attach( GLenum Slot )
{
	GL_DEV_CHECK(Renderbuffer != 0);
	FOpenGLBase::glFramebufferRenderbuffer( GL_FRAMEBUFFER_EXT, Slot, GL_RENDERBUFFER_EXT, Renderbuffer);
}

void FOpenGLFBOAttachment_RenderBuffer::Detach( GLenum Slot )
{
	GL_DEV_CHECK(Renderbuffer != 0);
	FOpenGLBase::glFramebufferRenderbuffer( GL_FRAMEBUFFER_EXT, Slot, GL_RENDERBUFFER_EXT, 0);
}

bool FOpenGLFBOAttachment_RenderBuffer::IsValid()
{
	return Renderbuffer != 0;
}

void FOpenGLFBOAttachment_RenderBuffer::Destroy()
{
	if ( Renderbuffer != 0 )
	{
		FOpenGLBase::glDeleteRenderbuffers( 1, &Renderbuffer);
		Renderbuffer = 0;
	}
}


/*-----------------------------------------------------------------------------
	FOpenGLFBOAttachment_Texture.
-----------------------------------------------------------------------------*/

void FOpenGLFBOAttachment_Texture::Attach( GLenum Slot )
{
	GL_DEV_CHECK(Texture.Texture != 0);

	// Only supports TEXTURE_2D
	switch (Texture.Target)
	{
	case GL_TEXTURE_2D:
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, Slot, Texture.Target, Texture.Texture, 0);
		break;
	default:
		break;
	};
}

void FOpenGLFBOAttachment_Texture::Detach( GLenum Slot )
{
	GL_DEV_CHECK(Texture.Texture != 0);

	// Only supports TEXTURE_2D
	switch (Texture.Target)
	{
	case GL_TEXTURE_2D:
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, Slot, Texture.Target, 0, 0);
		break;
	default:
		break;
	};
}

bool FOpenGLFBOAttachment_Texture::IsValid()
{
	return Texture.Texture != 0;
}

void FOpenGLFBOAttachment_Texture::Destroy()
{
	if ( Texture.Texture != 0 )
	{
		FOpenGLBase::glDeleteTextures( 1, &Texture.Texture);
		Texture.Texture = 0;
	}
}


/*-----------------------------------------------------------------------------
	FOpenGLRenderTarget.
-----------------------------------------------------------------------------*/

void FOpenGLRenderTarget::SetAttachment( GLenum Slot, FOpenGLFBOAttachment* Attachment )
{
	guard(FOpenGLRenderTarget::SetAttachment);
	GL_DEV_CHECK(FBO != 0);

	FOpenGLFBOAttachment** ExistingAttachment;
	FOpenGLFBOAttachment*  Attach = nullptr;
	FOpenGLFBOAttachment*  Detach = nullptr;

	// Map manipulation
	if ( !Attachment )
	{
		ExistingAttachment = Attachments.Find(Slot);
		if ( ExistingAttachment )
		{
			GL_DEV_CHECK(ExistingAttachment[0]);
			Detach = ExistingAttachment[0];
			Attachments.Remove(Slot);
		}
	}
	else
	{
		ExistingAttachment = &Attachments.FindOrSet(Slot, nullptr);
		if ( ExistingAttachment[0] != Attachment )
		{
			Attach = Attachment;
			Detach = ExistingAttachment[0];
			ExistingAttachment[0] = Attachment;
		}
	}

	// FBO manipulation
	if ( Detach )
	{
		Detach->Detach(Slot);
		Detach->Unreference();
	}
	if ( Attach )
	{
		Attach->Attach(Slot);
		Attach->Reference();
	}
	unguard;
}

void FOpenGLRenderTarget::Clear()
{
	GL_DEV_CHECK(FBO != 0);
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, FBO);

	for ( TMapExt<DWORD,FOpenGLFBOAttachment*>::TIterator It(Attachments); It; ++It)
	{
		GL_DEV_CHECK(It.Value() != nullptr);
		It.Value()->Detach(It.Key());
		It.Value()->Unreference();
	}
	Attachments.Empty();

	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
	FOpenGLBase::glDeleteFramebuffers(1, &FBO);
	FBO = 0;
}

inline void FOpenGLRenderTarget::Destroy()
{
	if ( !FBO )
		return;

	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, FBO);

	for ( TMapExt<DWORD,FOpenGLFBOAttachment*>::TIterator It(Attachments); It; ++It)
	{
		GL_DEV_CHECK(It.Value() != nullptr);
		It.Value()->Unreference();
	}
	Attachments.Empty();

	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
	FOpenGLBase::glDeleteFramebuffers(1, &FBO);
	FBO = 0;
}

