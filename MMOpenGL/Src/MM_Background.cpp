/*=============================================================================
	MM_Background.cpp: background layers drawn alongside the frame.

	Some passes are built from the frame that is being drawn anyway: every
	world draw is issued a second time, differently, into a layer of its
	own. The game draws the scene once, nothing shows on screen, and each
	layer always matches its frame exactly (like the depth map, which is
	read from the frame's own depth).

	  0 Matte  MOVIEMATTEBG 1 (MM_Matte.cpp): world black, kept actors in
	           flat colours or as drawn (alpha cutout).
	  1 Wire   MOVIEWIREBG 1 (MM_Wire.cpp): the world as lines.
	  2 Fill   MOVIEFILL 1 (MM_Fill.cpp): R32F id per pixel plus a depth
	           texture, for motion vectors. Not saved or read back.

	Layers are frame-sized including supersampling, with their own depth
	(ClearZ reaches them too). At the end of the frame they are downsampled
	and read back through PBOs (MMCaptureBg); MOVIESHOT ... MATTE / WIRE
	saves them with the frame. Grade, bloom and gamma do not apply.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

FMMBgLayer GMMBg[MM_BG_LAYERS];
INT GMMBgBound = -1;    // the layer draws go into now (-1: the frame)


// Once a frame (Lock): which layers this frame makes.
void MMBgFrame()
{
	for ( INT L = 0; L < MM_BG_LAYERS; L++ )
	{
		GMMBg[L].Now = GMMBg[L].On && MMCaptureOn() && !GIsEditor;
		GMMBg[L].Drawn = 0;
	}
	GMMBgBound = -1;
	MMFillFrame();
}

// Draws go into layer L now (made at the frame's size and cleared, the first
// time in a frame). False: it cannot be had (then nothing is changed).
UBOOL UOpenGLRenderDevice::MMBgBind(INT L)
{
	if ( L < 0 || L >= MM_BG_LAYERS || GetContextType() != CONTEXTTYPE_GL3 )
		return 0;
	FMMBgLayer& B = GMMBg[L];
	FlushDrawBuffers();
	GLint Main = 0;
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &Main);
	MMBgMain = (GLuint)Main;
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT W = (Offscreen.IsActive() ? Offscreen.Width : Viewport->SizeX) * Scale;
	const INT H = (Offscreen.IsActive() ? Offscreen.Height : Viewport->SizeY) * Scale;
	if ( W <= 0 || H <= 0 )
		return 0;
	if ( !B.Fbo || B.W != W || B.H != H )
	{
		if ( B.Fbo )
		{
			FOpenGLBase::glDeleteFramebuffers(1, &B.Fbo);
			FOpenGLBase::glDeleteTextures(1, &B.Tex);
			if ( B.Float )
				FOpenGLBase::glDeleteTextures(1, &B.Depth);
			else
				FOpenGLBase::glDeleteRenderbuffers(1, &B.Depth);
			if ( B.Aux )
				FOpenGLBase::glDeleteTextures(1, &B.Aux);
			B.Aux = 0;
		}
		GLint PrevTex = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGenTextures(1, &B.Tex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, B.Tex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, B.Float ? GL_R32F : GL_RGBA8, W, H, 0, B.Float ? GL_RED : GL_RGBA, B.Float ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, B.Float ? GL_NEAREST : GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, B.Float ? GL_NEAREST : GL_LINEAR);
		if ( B.Float )
		{
			// the depth as a texture too, to be read by the blur's fill
			FOpenGLBase::glGenTextures(1, &B.Depth);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, B.Depth);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, W, H, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			// and each mesh pixel's triangle and place in it (MM_Fill.cpp)
			FOpenGLBase::glGenTextures(1, &B.Aux);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, B.Aux);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, W, H, 0, GL_RGBA, GL_FLOAT, nullptr);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		}
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		if ( !B.Float )
		{
			FOpenGLBase::glGenRenderbuffers(1, &B.Depth);
			FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER, B.Depth);
			FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, W, H);
		}
		FOpenGLBase::glGenFramebuffers(1, &B.Fbo);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.Fbo);
		FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, B.Tex, 0);
		if ( B.Float )
		{
			FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, B.Depth, 0);
			FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT1_EXT, GL_TEXTURE_2D, B.Aux, 0);
		}
		else
			FOpenGLBase::glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER, B.Depth);
		if ( FOpenGLBase::glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT )
			debugf(TEXT("MMOpenGL: a picture behind the scenes could not be made (%ix%i)"), W, H);
		B.W = W;
		B.H = H;
	}
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.Fbo);
	if ( !B.Drawn )
	{
		// the frame's first: its background, nothing in front
		GLint Scissor = 0, DepthMask = 1;
		GLint Mask[4] = { 1, 1, 1, 1 };
		FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
		FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
		FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
		if ( Scissor )
			FOpenGLBase::glDisable(GL_SCISSOR_TEST);
		FOpenGLBase::glDepthMask(GL_TRUE);
		FOpenGLBase::glColorMask(1, 1, 1, 1);
		FOpenGLBase::glClearColor(B.Clear.X, B.Clear.Y, B.Clear.Z, B.Transparent ? 0.0f : 1.0f);
		FOpenGLBase::glClearDepthf(1.0f);
		// (Aux too: no triangle anywhere; draws then go to the first only)
		typedef void (APIENTRY *FDrawBuffersFn)(GLsizei, const GLenum*);
		static FDrawBuffersFn DrawBuffers = (FDrawBuffersFn)FOpenGLBase::GetGLProc("glDrawBuffers");
		const GLenum Both[2] = { GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT };
		if ( B.Aux && DrawBuffers )
			DrawBuffers(2, Both);
		FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		if ( B.Aux && DrawBuffers )
			DrawBuffers(1, Both);
		FOpenGLBase::glDepthMask(DepthMask ? GL_TRUE : GL_FALSE);
		FOpenGLBase::glColorMask(Mask[0] != 0, Mask[1] != 0, Mask[2] != 0, Mask[3] != 0);
		if ( Scissor )
			FOpenGLBase::glEnable(GL_SCISSOR_TEST);
		B.Drawn = 1;
	}
	GMMBgBound = L;
	return 1;
}

// Draws go into the frame again.
void UOpenGLRenderDevice::MMBgUnbind()
{
	if ( GMMBgBound < 0 )
		return;
	FlushDrawBuffers();
	GMMBgBound = -1;
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, MMBgMain);
}

// The frame's depth cleared (the first-person gun is drawn in front of
// everything so): the layers' too.
void UOpenGLRenderDevice::MMBgClearZ()
{
	// (after the world too: the first-person gun may come after EndFlash)
	MMBgFlushBatches();   // what the layers collected goes in before their depth is cleared
	GLint Main = -1;
	for ( INT L = 0; L < MM_BG_LAYERS; L++ )
	{
		FMMBgLayer& B = GMMBg[L];
		if ( !B.Now || !B.Drawn || !B.Fbo )
			continue;
		if ( Main < 0 )
			FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &Main);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.Fbo);
		FOpenGLBase::glClear(GL_DEPTH_BUFFER_BIT);
	}
	if ( Main >= 0 )
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)Main);
}

// The frame just made: each layer it made shrunk to the frame's size and
// read back (as the frame is, in MMCaptureFrame); one it did not make has
// none for this frame.
void UOpenGLRenderDevice::MMCaptureBg()
{
	if ( !Viewport )
		return;
	const INT SizeX = Viewport->SizeX, SizeY = Viewport->SizeY;
	for ( INT L = 0; L < MM_BG_LAYERS; L++ )
	{
		FMMBgLayer& B = GMMBg[L];
		if ( B.NoRead )
			continue;
		if ( !B.Now || !B.Drawn || !B.Fbo || SizeX <= 0 || SizeY <= 0 )
		{
			B.Last = -1;
			continue;
		}
		const INT i = B.Cur, Bytes = SizeX * SizeY * 4;
		GLint PrevRead = 0, PrevDraw = 0, PrevPack = 0, Scissor = 0;
		FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
		FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
		FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
		if ( Scissor )
			FOpenGLBase::glDisable(GL_SCISSOR_TEST);
		if ( !B.DownFbo || B.DW != SizeX || B.DH != SizeY )
		{
			if ( B.DownFbo )
			{
				FOpenGLBase::glDeleteFramebuffers(1, &B.DownFbo);
				FOpenGLBase::glDeleteTextures(1, &B.DownTex);
			}
			GLint PrevTex = 0;
			FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
			FOpenGLBase::glGenTextures(1, &B.DownTex);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, B.DownTex);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SizeX, SizeY, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
			FOpenGLBase::glGenFramebuffers(1, &B.DownFbo);
			FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.DownFbo);
			FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, B.DownTex, 0);
			B.DW = SizeX;
			B.DH = SizeY;
		}
		// shrunk (each pixel the average of its supersamples, near enough)
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, B.Fbo);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.DownFbo);
		FOpenGLBase::glBlitFramebuffer(0, 0, B.W, B.H, 0, 0, SizeX, SizeY, GL_COLOR_BUFFER_BIT,
			(B.W == SizeX && B.H == SizeY) ? GL_NEAREST : GL_LINEAR);
		// Alpha cutout: the picture's brightness, gamma and colour grade put
		// on, as the final blit puts them on the frame (MM_GpuBlur.cpp)
		if ( B.Transparent )
		{
			FPlane GA, GB, GC;
			MMGradeParams(GA, GB, GC);
			MMGpuLook(B, SizeX, SizeY, ColorCorrectionMode == CC_UseFramebuffer, GlobalRenderData.ColorCorrection, GA, GB, GC);
		}
		// read back (not while a take's motion blur adds the layers up on the
		// graphics card, from DownTex: see GMMReadSkip)
		if ( B.Fence[i] )
			FOpenGLBase::glDeleteSync(B.Fence[i]);
		B.Fence[i] = nullptr;
		B.Skipped[i] = GMMReadSkip && MMGpuBlurOn();
		if ( !B.Skipped[i] )
		{
			if ( !B.Pbo[0] )
				FOpenGLBase::glGenBuffers(2, B.Pbo);
			FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, B.DownFbo);
			FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, B.Pbo[i]);
			if ( B.Size[i] != Bytes )
			{
				FOpenGLBase::glBufferData(GL_PIXEL_PACK_BUFFER, Bytes, nullptr, GL_STREAM_READ);
				B.Size[i] = Bytes;
			}
			FOpenGLBase::glReadPixels(0, 0, SizeX, SizeY, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			B.Fence[i] = FOpenGLBase::glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		}
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
		if ( Scissor )
			FOpenGLBase::glEnable(GL_SCISSOR_TEST);
		B.PW[i] = SizeX;
		B.PH[i] = SizeY;
		B.Valid[i] = 1;
		B.Last = i;
		B.Cur = i ^ 1;
	}
}

// Layer L of the frame just drawn (the frame's size), or - if that frame
// had none - a picture of its background colour at FallW x FallH.
uint8_t* MMBgReadLast(INT L, INT& OutW, INT& OutH, INT FallW, INT FallH)
{
	FMMBgLayer& B = GMMBg[L];
	const INT i = B.Last;
	if ( i < 0 || !B.Valid[i] )
	{
		OutW = FallW;
		OutH = FallH;
		if ( OutW <= 0 || OutH <= 0 )
			return nullptr;
		uint8_t* P = MMCap::NewFrame((size_t)OutW * OutH * 4);
		if ( P )
		{
			const uint8_t C[4] = { (uint8_t)appRound(B.Clear.X * 255.f), (uint8_t)appRound(B.Clear.Y * 255.f), (uint8_t)appRound(B.Clear.Z * 255.f), (uint8_t)(B.Transparent ? 0 : 255) };
			for ( size_t k = 0; k < (size_t)OutW * OutH; k++ )
				memcpy(P + k * 4, C, 4);
		}
		return P;
	}
	if ( B.Fence[i] )
	{
		FOpenGLBase::glClientWaitSync(B.Fence[i], GL_SYNC_FLUSH_COMMANDS_BIT, (GLuint64)2000000000);
		FOpenGLBase::glDeleteSync(B.Fence[i]);
		B.Fence[i] = nullptr;
	}
	OutW = B.PW[i];
	OutH = B.PH[i];
	const size_t Bytes = (size_t)OutW * OutH * 4;
	uint8_t* Pixels = MMCap::NewFrame(Bytes);
	if ( !Pixels )
		return nullptr;
	GLint PrevPack = 0;
	if ( B.Skipped[i] )
	{
		// not read back with the frame: from the shrunk copy, now
		GLint PrevRead = 0;
		FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
		FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, B.DownFbo);
		FOpenGLBase::glReadPixels(0, 0, OutW, OutH, GL_RGBA, GL_UNSIGNED_BYTE, Pixels);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
		return Pixels;
	}
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, B.Pbo[i]);
	void* Data = FOpenGLBase::glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)Bytes, GL_MAP_READ_BIT);
	if ( Data )
	{
		memcpy(Pixels, Data, Bytes);
		FOpenGLBase::glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
	}
	else
		memset(Pixels, 0, Bytes);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
	return Pixels;
}

// A take begins or ends: no layer's picture left over.
void MMBgReset()
{
	for ( INT L = 0; L < MM_BG_LAYERS; L++ )
	{
		GMMBg[L].Valid[0] = GMMBg[L].Valid[1] = 0;
		GMMBg[L].Last = -1;
	}
}

/*-----------------------------------------------------------------------------
	Flat batches for the matte and wire layers.

	Most of what goes into those layers is one flat colour per draw: the
	map black in the matte, filled with the background colour (and offset
	back) in the wire layer; meshes black in the matte. Drawn as the stock
	draw, each would bind the layer and back again, flush the stock batch
	and upload the colour - twice per draw. These are collected instead
	(MMBgQueueFacet, MMBgQueueTris) and drawn per layer in one draw with a
	program of their own (MMBgFlushBatches): before the wire layer's lines,
	at a new scene node, ClearZ, the end of the world and the end of the
	frame. They are opaque and depth-tested, so the order they come in does
	not matter. Masked, see-through and textured ("as drawn") draws stay
	stock draws.
-----------------------------------------------------------------------------*/

namespace MMBgBatch
{
	static const INT Stride = 7;   // a vertex: position (camera space), colour
	struct FBatch
	{
		TArray<float> V;
		FLOAT         Proj[16];
	};
	static FBatch Batches[2];    // layer 0 (matte), 1 (wire)
	static const INT MaxFloats = 6 * 1024 * 1024;
	static GLuint Prog = 0, Vao = 0, Vbo = 0;
	static GLint  ProjLoc = -1;
	static UBOOL  Failed = 0;
	typedef void (APIENTRY *FMatrix4fvFn)(GLint, GLsizei, GLboolean, const GLfloat*);
	static FMatrix4fvFn Matrix4fv = nullptr;

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"layout(location = 0) in vec3 InPos;\n"
		"layout(location = 1) in vec4 InCol;\n"
		"uniform mat4 Proj;\n"
		"flat out vec4 Col;\n"
		"void main()\n"
		"{\n"
		"    gl_Position = Proj * vec4(InPos, 1.0);\n"
		"    Col = InCol;\n"
		"}\n";
	static const ANSICHAR* FS =
		"#version 330 core\n"
		"flat in vec4 Col;\n"
		"layout(location = 0) out vec4 Out0;\n"
		"void main()\n"
		"{\n"
		"    Out0 = Col;\n"
		"}\n";

	static GLuint Shader(GLenum Type, const ANSICHAR* Src)
	{
		GLuint S = FOpenGLBase::glCreateShader(Type);
		FOpenGLBase::glShaderSource(S, 1, &Src, nullptr);
		FOpenGLBase::glCompileShader(S);
		GLint Ok = 0;
		FOpenGLBase::glGetShaderiv(S, GL_COMPILE_STATUS, &Ok);
		if ( !Ok )
		{
			FOpenGLBase::glDeleteShader(S);
			return 0;
		}
		return S;
	}

	static UBOOL Setup()
	{
		if ( Prog )
			return 1;
		if ( Failed )
			return 0;
		Failed = 1;
		Matrix4fv = (FMatrix4fvFn)FOpenGLBase::GetGLProc("glUniformMatrix4fv");
		if ( !Matrix4fv )
			return 0;
		const GLuint V = Shader(GL_VERTEX_SHADER, VS), F = Shader(GL_FRAGMENT_SHADER, FS);
		if ( !V || !F )
			return 0;
		GLuint P = FOpenGLBase::glCreateProgram();
		FOpenGLBase::glAttachShader(P, V);
		FOpenGLBase::glAttachShader(P, F);
		FOpenGLBase::glLinkProgram(P);
		FOpenGLBase::glDeleteShader(V);
		FOpenGLBase::glDeleteShader(F);
		GLint Ok = 0;
		FOpenGLBase::glGetProgramiv(P, GL_LINK_STATUS, &Ok);
		if ( !Ok )
		{
			FOpenGLBase::glDeleteProgram(P);
			debugf(TEXT("MMOpenGL: the layers' batch program failed to link; layers drawn draw by draw"));
			return 0;
		}
		ProjLoc = FOpenGLBase::glGetUniformLocation(P, "Proj");
		GLint PrevVao = 0, PrevBuf = 0;
		FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &PrevVao);
		FOpenGLBase::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &PrevBuf);
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		FOpenGLBase::glGenBuffers(1, &Vbo);
		FOpenGLBase::glBindVertexArray(Vao);
		FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, Vbo);
		FOpenGLBase::glEnableVertexAttribArray(0);
		FOpenGLBase::glEnableVertexAttribArray(1);
		FOpenGLBase::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, Stride * sizeof(float), (void*)0);
		FOpenGLBase::glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, Stride * sizeof(float), (void*)(3 * sizeof(float)));
		FOpenGLBase::glBindVertexArray((GLuint)PrevVao);
		FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, (GLuint)PrevBuf);
		Prog = P;
		Failed = 0;
		return 1;
	}

	static inline void Put(float*& V, const FVector& P, const FPlane& C)
	{
		V[0] = P.X; V[1] = P.Y; V[2] = P.Z;
		V[3] = C.X; V[4] = C.Y; V[5] = C.Z; V[6] = C.W;
		V += Stride;
	}
}

// Whether the draw about to be made into layer L (0 matte, 1 wire) can be
// collected: opaque, unmasked, no clip planes, nothing in the way of the
// batch program. A batch made with another projection is drawn first.
UBOOL UOpenGLRenderDevice::MMBgQueueOk(INT L, DWORD PolyFlags)
{
	using namespace MMBgBatch;
	const DWORD Skip = PF_Masked | PF_Translucent | PF_Modulated | PF_Highlighted
#ifdef PF_AlphaBlend
		| PF_AlphaBlend
#endif
		;
	if ( L < 0 || L > 1 || (PolyFlags & Skip) || NumClipPlanes != 0 || (GUglyHackFlags & HACKFLAGS_NoNearZ)
		|| GetContextType() != CONTEXTTYPE_GL3 || MMDevFlag(L"MMGL_BGNOBATCH") || !Setup() )
		return 0;
	FBatch& B = Batches[L];
	if ( B.V.Num() && (B.V.Num() > MaxFloats || appMemcmp(B.Proj, &GlobalRenderData.ProjectionMatrix[0][0], sizeof(B.Proj)) != 0) )
		MMBgFlushBatch(L);
	if ( !B.V.Num() )
		appMemcpy(B.Proj, &GlobalRenderData.ProjectionMatrix[0][0], sizeof(B.Proj));
	return 1;
}

// A BSP surface into layer L's batch in colour C, as the stock path splits it.
void UOpenGLRenderDevice::MMBgQueueFacet(INT L, FSurfaceFacet& Facet, const FPlane& C)
{
	using namespace MMBgBatch;
	FBatch& B = Batches[L];
	for ( FSavedPoly* Poly = Facet.Polys; Poly; Poly = Poly->Next )
	{
		const INT N = Poly->NumPts;
		if ( N < 3 )
			continue;
		float* V = &B.V(B.V.Add((N - 2) * 3 * Stride));
		for ( INT v = 2; v < N; v++ )
		{
			Put(V, Poly->Pts[0]->Point, C);
			Put(V, Poly->Pts[v - 1]->Point, C);
			Put(V, Poly->Pts[v]->Point, C);
		}
	}
}

// A triangle list into layer L's batch in colour C, outcoded and back-facing
// triangles left out as the stock path does.
void UOpenGLRenderDevice::MMBgQueueTris(INT L, const FSceneNode* Frame, const FTransTexture* Pts, INT NumPts, DWORD PolyFlags, const FPlane& C)
{
	using namespace MMBgBatch;
	if ( !Frame || !Pts || NumPts < 3 )
		return;
	FBatch& B = Batches[L];
	const UBOOL Mirror = Frame->Mirror == -1.f;
	for ( INT t = 0; t + 2 < NumPts; t += 3 )
	{
		const FTransTexture* T[3] = { Pts + t, Pts + t + 1, Pts + t + 2 };
		if ( T[0]->Flags & T[1]->Flags & T[2]->Flags )
			continue;
		if ( Mirror )
			Exchange(T[0], T[2]);
		if ( FTriple(T[0]->Point, T[1]->Point, T[2]->Point) <= 0.0f )
		{
			if ( !(PolyFlags & PF_TwoSided) )
				continue;
			Exchange(T[2], T[0]);
		}
		float* V = &B.V(B.V.Add(3 * Stride));
		for ( INT j = 0; j < 3; j++ )
			Put(V, T[j]->Point, C);
	}
}

// Layer L's batch drawn (the wire layer's offset back, as its stock fills are).
void UOpenGLRenderDevice::MMBgFlushBatch(INT L)
{
	using namespace MMBgBatch;
	FBatch& B = Batches[L];
	if ( !B.V.Num() )
		return;
	if ( GMMBgBound >= 0 || !Prog || !GMMBg[L].Now || !MMBgBind(L) )
	{
		if ( GMMBgBound == L )
			MMBgUnbind();
		B.V.EmptyNoRealloc();
		return;
	}
	GLint OldProg = 0, OldVao = 0, OldBuf = 0, Blend = 0, Depth = 0, DepthMask = 1, Cull = 0, Mask[4] = { 1, 1, 1, 1 };
	FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &OldProg);
	FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &OldVao);
	FOpenGLBase::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &OldBuf);
	FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
	FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
	FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
	FOpenGLBase::glDisable(GL_BLEND);
	FOpenGLBase::glDisable(GL_CULL_FACE);
	FOpenGLBase::glEnable(GL_DEPTH_TEST);
	FOpenGLBase::glDepthMask(GL_TRUE);
	FOpenGLBase::glColorMask(1, 1, 1, 1);
	if ( FOpenGLBase::glPolygonMode )
		FOpenGLBase::glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	if ( L == MM_BG_WIRE )
	{
		FOpenGLBase::glPolygonOffset(1.0f, 2.0f);
		FOpenGLBase::glEnable(GL_POLYGON_OFFSET_FILL);
	}
	else
		FOpenGLBase::glDisable(GL_POLYGON_OFFSET_FILL);
	FOpenGLBase::glUseProgram(Prog);
	Matrix4fv(ProjLoc, 1, GL_FALSE, B.Proj);
	FOpenGLBase::glBindVertexArray(Vao);
	FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, Vbo);
	FOpenGLBase::glBufferData(GL_ARRAY_BUFFER, B.V.Num() * sizeof(float), &B.V(0), GL_STREAM_DRAW);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, B.V.Num() / Stride);
	FOpenGLBase::glUseProgram((GLuint)OldProg);
	FOpenGLBase::glBindVertexArray((GLuint)OldVao);
	FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, (GLuint)OldBuf);
	if ( Blend ) FOpenGLBase::glEnable(GL_BLEND);
	if ( !Depth ) FOpenGLBase::glDisable(GL_DEPTH_TEST);
	if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
	FOpenGLBase::glDepthMask((GLboolean)DepthMask);
	FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
	MMWireStateBack();   // polygon mode and offset as MMWireSet last left them
	MMBgUnbind();
	B.V.EmptyNoRealloc();
}

// Every layer's batch drawn (the matte's, the wire's, the fill's). At the
// end of the frame (bEnd) a matte or wire layer that got nothing at all is
// still cleared, so the frame has one.
void UOpenGLRenderDevice::MMBgFlushBatches(UBOOL bEnd)
{
	MMBgFlushBatch(MM_BG_MATTE);
	MMBgFlushBatch(MM_BG_WIRE);
	MMFillFlush();
	if ( bEnd && GMMBgBound < 0 )
		for ( INT L = MM_BG_MATTE; L <= MM_BG_WIRE; L++ )
			if ( GMMBg[L].Now && !GMMBg[L].Drawn && MMBgBind(L) )
				MMBgUnbind();
}
