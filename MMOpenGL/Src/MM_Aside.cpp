/*=============================================================================
	MM_Aside.cpp: what is on the screen while a take runs, but not in its file
	(MOVIEASIDE): a camera path in the world, the markers of its points, and what
	the mod that made them writes on the screen. And the game's windows, which are
	not part of the picture that is graded.

	  MOVIEASIDE 1               what is drawn from here on is aside, until
	  MOVIEASIDE 0
	  MOVIEASIDE SPRITES=<package>   and so are the sprites in the world that have a
	                             texture of this package
	  MOVIEASIDE IN=<0|1>        1: all of it is in the file after all, as anything else
	                             that is drawn (0)
	  MOVIEASIDE                 "aside: ...", for a mod that asks whether there
	                             is such a thing

	  MOVIEWINDOWS               what is drawn from here to the end of the frame is
	                             the game's windows, which the colour grade leaves
	                             alone (MM_Grade.cpp), in a demo or not
	  MOVIEWINDOWS ALL           the frame has nothing but those: the main menu, with
	                             no world behind it

	The path of MOVIEDOTS (MM_Dots.cpp) always is.

	With no take running none of this does anything: all is drawn as ever. In a
	take it is drawn as ever too, but what it changed is lifted off the picture
	again at once: a copy of the picture is taken before (Copy[0]) and after
	(Copy[1]), what differs is kept (Over), and the copy from before is put back. So
	everything that follows - motion blur, the take's file - has the picture without
	it. Once the picture has been taken for the file, Over is laid on it, and it goes
	to the window a second time (MMAsideShow). A frame of a take that the window does
	not show has none of it drawn.

	The sprites are in among everything else in the world: they are left out there
	and drawn at EndFlash, on the finished world, with its depth.

	THE WINDOWS. Only with a grade on: the picture is copied before them too, and what
	differs at its end is where they are (Tex[WINDOWS]). The final blit, which puts the
	grade on, passes those by. White in the picture is made one step less blue first, as
	a window's own white on it could not be told from it.

	PAUSED, which the game's console writes over a level that stands still (a take of
	a frozen moment), is not drawn at all in a take: the level says it is not paused
	while the HUD and the console draw (MMAsidePause).
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Keep.h"

INT   GMMAside = 0;
UBOOL GMMAsideWorld = 0;

namespace MMAside
{
	enum { BEFORE, AFTER, OVER, WINDOWS, PICS };

	static UBOOL  In = 0;                // nothing is kept out of the file (IN=1)
	static UBOOL  Any = 0;               // Over has something of this frame
	static UBOOL  Again = 0;             // the frame goes to the window a second time (MMAsideShow)
	static INT    Win = 0;               // the game's windows: 1 being drawn, 2 drawn, and Tex[WINDOWS] has where
	static UBOOL  WinAll = 0;            // and nothing else is on the screen
	static GLuint Tex[PICS] = {}, Fbo[PICS] = {}, Vao = 0, ProgPut = 0, ProgDiff = 0, ProgWhite = 0;
	static INT    W = 0, H = 0;
	static GLint  Format = 0;
	static UBOOL  Failed = 0;

	// ---- the sprites
	static FName  Package = NAME_None;
	struct FSprite { FSceneNode* Frame; UTexture* Tex; FLOAT X, Y, XL, YL, U, V, UL, VL, Z; FPlane Color, Fog; DWORD PolyFlags; };
	static TArray<FSprite> Sprites;
	struct FSeen { UTexture* Tex; FName Name; UBOOL Is; };
	static FSeen  Seen[256];

	// ---- the pause
	static ALevelInfo* PauseOf = nullptr;
	static FString     Pauser;

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"void main()\n"
		"{\n"
		"    vec2 P = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"    gl_Position = vec4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";
	// All of a picture (Part 0), or what there is of it (1).
	static const ANSICHAR* FSPut =
		"#version 330 core\n"
		"layout(location = 0) out vec4 Out;\n"
		"uniform sampler2D A;\n"
		"uniform float Part;\n"
		"void main()\n"
		"{\n"
		"    Out = texelFetch(A, ivec2(gl_FragCoord.xy), 0);\n"
		"    if (Part > 0.5 && Out.a < 0.5) discard;\n"
		"}\n";
	static const ANSICHAR* FSDiff =
		"#version 330 core\n"
		"layout(location = 0) out vec4 Out;\n"
		"uniform sampler2D A, B;\n"
		"void main()\n"
		"{\n"
		"    vec3 a = texelFetch(A, ivec2(gl_FragCoord.xy), 0).rgb, b = texelFetch(B, ivec2(gl_FragCoord.xy), 0).rgb;\n"
		"    if (a == b) discard;\n"
		"    Out = vec4(b, 1.0);\n"
		"}\n";

	static const ANSICHAR* FSWhite =
		"#version 330 core\n"
		"layout(location = 0) out vec4 Out;\n"
		"uniform sampler2D A;\n"
		"void main()\n"
		"{\n"
		"    if (texelFetch(A, ivec2(gl_FragCoord.xy), 0).rgb != vec3(1.0)) discard;\n"
		"    Out = vec4(1.0, 1.0, 254.0 / 255.0, 1.0);\n"
		"}\n";

	static GLuint Build(const ANSICHAR* F)
	{
		const GLuint P = FOpenGLBase::glCreateProgram();
		const ANSICHAR* Src[2] = { VS, F };
		for ( INT i = 0; i < 2; i++ )
		{
			const GLuint S = FOpenGLBase::glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
			FOpenGLBase::glShaderSource(S, 1, &Src[i], nullptr);
			FOpenGLBase::glCompileShader(S);
			FOpenGLBase::glAttachShader(P, S);
			FOpenGLBase::glDeleteShader(S);
		}
		FOpenGLBase::glLinkProgram(P);
		GLint Ok = 0;
		FOpenGLBase::glGetProgramiv(P, GL_LINK_STATUS, &Ok);
		if ( Ok )
			return P;
		FOpenGLBase::glDeleteProgram(P);
		return 0;
	}

	static void FreePics()
	{
		for ( INT i = 0; i < PICS; i++ )
		{
			if ( Tex[i] ) FOpenGLBase::glDeleteTextures(1, &Tex[i]);
			if ( Fbo[i] ) FOpenGLBase::glDeleteFramebuffers(1, &Fbo[i]);
			Tex[i] = Fbo[i] = 0;
		}
		W = H = 0;
	}

	// The programs, and the pictures at the size and in the format of the frame's.
	static UBOOL Setup(INT NewW, INT NewH, GLint NewFormat)
	{
		if ( Failed )
			return 0;
		if ( !ProgPut )
		{
			ProgPut = Build(FSPut);
			ProgDiff = Build(FSDiff);
			ProgWhite = Build(FSWhite);
			FOpenGLBase::glGenVertexArrays(1, &Vao);
			if ( !ProgPut || !ProgDiff || !ProgWhite )
			{
				Failed = 1;
				debugf(TEXT("MMOpenGL: nothing can be kept out of a take or a grade (the shaders failed)"));
				return 0;
			}
		}
		if ( Fbo[0] && W == NewW && H == NewH && Format == NewFormat )
			return 1;
		FreePics();
		GLint PrevTex = 0, PrevRead = 0, PrevDraw = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
		UBOOL Ok = 1;
		for ( INT i = 0; i < PICS; i++ )
		{
			FOpenGLBase::glGenTextures(1, &Tex[i]);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex[i]);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, NewFormat, NewW, NewH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
			FOpenGLBase::glGenFramebuffers(1, &Fbo[i]);
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Fbo[i]);
			FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, Tex[i], 0);
			Ok = Ok && FOpenGLBase::glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
		}
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
		if ( !Ok )
		{
			FreePics();
			Failed = 1;
			debugf(TEXT("MMOpenGL: nothing can be kept out of a take or a grade (no pictures of %ix%i)"), NewW, NewH);
			return 0;
		}
		W = NewW;
		H = NewH;
		Format = NewFormat;
		return 1;
	}

	// Picture From onto the framebuffer To (Part 1: only what there is of it).
	static void Put(GLuint From, GLuint To, FLOAT Part)
	{
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, To);
		FOpenGLBase::glViewport(0, 0, W, H);
		FOpenGLBase::glUseProgram(ProgPut);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, From);
		FOpenGLBase::glUniform1i(FOpenGLBase::glGetUniformLocation(ProgPut, "A"), 0);
		FOpenGLBase::glUniform1f(FOpenGLBase::glGetUniformLocation(ProgPut, "Part"), Part);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	}

	// Where Before and After differ, onto To, with what is new there.
	static void Differ(GLuint To, UBOOL Clear)
	{
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, To);
		FOpenGLBase::glViewport(0, 0, W, H);
		if ( Clear )
		{
			FOpenGLBase::glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
			FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
		}
		FOpenGLBase::glUseProgram(ProgDiff);
		FOpenGLBase::glActiveTexture(GL_TEXTURE1);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex[AFTER]);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex[BEFORE]);
		FOpenGLBase::glUniform1i(FOpenGLBase::glGetUniformLocation(ProgDiff, "A"), 0);
		FOpenGLBase::glUniform1i(FOpenGLBase::glGetUniformLocation(ProgDiff, "B"), 1);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	}

	// Is T of the package told of?
	static UBOOL Ours(UTexture* T)
	{
		FSeen& S = Seen[((size_t)T >> 6) & 255];
		if ( S.Tex != T || S.Name != T->GetFName() )
		{
			UObject* Top = T;
			while ( Top->GetOuter() )
				Top = Top->GetOuter();
			S.Tex = T;
			S.Name = T->GetFName();
			S.Is = Top->GetFName() == Package;
		}
		return S.Is;
	}
}

// Once a frame (Lock).
void MMAsideFrame()
{
	using namespace MMAside;
	GMMAside = 0;
	GMMAsideWorld = Package != NAME_None && MMCaptureOn() && !In;
	Any = 0;
	Win = 0;
	Sprites.EmptyNoRealloc();
	GMMShow = -1;
}

// The frame as it is now (with MSAA: resolved) into one of the pictures.
void UOpenGLRenderDevice::MMAsideCopy(INT To)
{
	using namespace MMAside;
	const INT b = Offscreen.CurrentBuffer;
	GLint PrevRead = 0, PrevDraw = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	if ( Scissor )
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Offscreen.RenderTarget_MSAA[b].IsValid() ? Offscreen.RenderTarget_MSAA[b].FBO : Offscreen.RenderTarget[b].FBO);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Fbo[To]);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
}

// What is drawn next is aside, up to MMAsideEnd. (GMMAside 1: it is drawn; 2: it is
// not, as the window does not show this frame; 0: no take, or it cannot be done, and
// all is drawn as ever.)
void UOpenGLRenderDevice::MMAsideBegin()
{
	using namespace MMAside;
	MMAsideEnd();
	MMWindowsEnd();
	const INT b = Offscreen.CurrentBuffer;
	if ( !MMCaptureOn() || In || GetContextType() != CONTEXTTYPE_GL3 || GIsEditor || b < 0 || b >= FOffscreen::Buffers
		|| !Offscreen.RenderTarget[b].IsValid() || !Offscreen.ColorAttachment[b].Texture.Texture )
		return;
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	if ( !Setup(Offscreen.Width * Scale, Offscreen.Height * Scale, (GLint)Offscreen.ColorAttachment[b].Texture.Format) )
		return;
	if ( !MMShowSoon() )
	{
		GMMAside = 2;
		return;
	}
	FlushDrawBuffers();
	MMAsideCopy(BEFORE);
	GMMAside = 1;
}

void UOpenGLRenderDevice::MMAsideEnd()
{
	using namespace MMAside;
	const INT Was = GMMAside;
	GMMAside = 0;
	if ( Was != 1 )
		return;
	FlushDrawBuffers();
	MMAsideCopy(AFTER);
	const INT b = Offscreen.CurrentBuffer;
	FMMKeep Keep(Vao);
	// what it has changed, to Over
	Differ(Fbo[OVER], !Any);
	Any = 1;
	// and the frame as it was
	Put(Tex[BEFORE], Offscreen.RenderTarget_MSAA[b].IsValid() ? Offscreen.RenderTarget_MSAA[b].FBO : Offscreen.RenderTarget[b].FBO, 0.0f);
}

// The game's windows are drawn from here on. Nothing to do without a grade on the picture.
void UOpenGLRenderDevice::MMWindowsBegin(UBOOL All)
{
	using namespace MMAside;
	const INT b = Offscreen.CurrentBuffer;
	if ( Win || GlobalRenderData.GradeA.W < 0.5f || ColorCorrectionMode != CC_UseFramebuffer || GetContextType() != CONTEXTTYPE_GL3 || GIsEditor
		|| b < 0 || b >= FOffscreen::Buffers || !Offscreen.RenderTarget[b].IsValid() || !Offscreen.ColorAttachment[b].Texture.Texture )
		return;
	MMAsideEnd();
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	if ( !Setup(Offscreen.Width * Scale, Offscreen.Height * Scale, (GLint)Offscreen.ColorAttachment[b].Texture.Format) )
		return;
	Win = 1;
	WinAll = All;
	if ( All )
		return;
	FlushDrawBuffers();
	MMAsideCopy(BEFORE);
	{
		FMMKeep Keep(Vao);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Offscreen.RenderTarget_MSAA[b].IsValid() ? Offscreen.RenderTarget_MSAA[b].FBO : Offscreen.RenderTarget[b].FBO);
		FOpenGLBase::glViewport(0, 0, W, H);
		FOpenGLBase::glUseProgram(ProgWhite);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex[BEFORE]);
		FOpenGLBase::glUniform1i(FOpenGLBase::glGetUniformLocation(ProgWhite, "A"), 0);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	MMAsideCopy(BEFORE);
}

// And they are drawn: where they are, for the final blit (MMWindowsMask).
void UOpenGLRenderDevice::MMWindowsEnd()
{
	using namespace MMAside;
	if ( Win != 1 )
		return;
	Win = 2;
	FlushDrawBuffers();
	if ( !WinAll )
		MMAsideCopy(AFTER);
	FMMKeep Keep(Vao);
	if ( !WinAll )
	{
		Differ(Fbo[WINDOWS], 1);
		return;
	}
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Fbo[WINDOWS]);
	FOpenGLBase::glClearColor(0.f, 0.f, 0.f, 1.f);
	FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
}

// A picture with an alpha of 1 where the game's windows are, or 0.
GLuint MMWindowsMask()
{
	return MMAside::Win == 2 ? MMAside::Tex[MMAside::WINDOWS] : 0;
}

// A sprite in the world (DrawTile): kept for EndFlash if it is one of those told of.
UBOOL UOpenGLRenderDevice::MMAsideSprite(FSceneNode* Frame, UTexture* Of, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z,
	const FPlane& Color, const FPlane& Fog, DWORD PolyFlags)
{
	using namespace MMAside;
	if ( !Of || !Ours(Of) )
		return 0;
	// (in a mirror it is left out)
	if ( !Frame->Parent && Sprites.Num() < 4096 )
	{
		FSprite& S = Sprites(Sprites.Add());
		S.Frame = Frame;
		S.Tex = Of;
		S.X = X; S.Y = Y; S.XL = XL; S.YL = YL;
		S.U = U; S.V = V; S.UL = UL; S.VL = VL;
		S.Z = Z;
		S.Color = Color;
		S.Fog = Fog;
		S.PolyFlags = PolyFlags;
	}
	return 1;
}

// EndFlash: the path and the sprites on the finished world.
void UOpenGLRenderDevice::MMAsideWorld()
{
	using namespace MMAside;
	if ( !MMCaptureOn() || In || (!Sprites.Num() && !MMDotsAny()) )
	{
		MMDotsDraw();
		return;
	}
	MMAsideBegin();
	GMMAsideWorld = 0;
	MMDotsDraw();
	for ( INT i = 0; i < Sprites.Num() && GMMAside != 2 && !GMMMatte && !GMMWireNow && !GMMClean; i++ )
	{
		FSprite& S = Sprites(i);
		FTextureInfo Info;
		S.Tex->Lock(Info, Viewport->CurrentTime, -1, this);
		DrawTile(S.Frame, Info, S.X, S.Y, S.XL, S.YL, S.U, S.V, S.UL, S.VL, nullptr, S.Z, S.Color, S.Fog, S.PolyFlags);
		S.Tex->Unlock(Info);
	}
	Sprites.EmptyNoRealloc();
	MMAsideEnd();
}

// The picture has been taken for the file: the frame once more to the window, with
// what is aside on it.
void UOpenGLRenderDevice::MMAsideShow()
{
	using namespace MMAside;
	if ( !Any || !m_pBlitFramebuffer )
		return;
	{
		FMMKeep Keep(Vao);
		Put(Tex[OVER], Offscreen.RenderTarget[Offscreen.CurrentBuffer].FBO, 1.0f);
	}
	Any = 0;
	Again = 1;
	(this->*m_pBlitFramebuffer)();
	Again = 0;
	GL->Unlock();
}

// Is there something for MMAsideShow? Is it at work?
UBOOL MMAsideAny()
{
	return MMAside::Any;
}
UBOOL MMAsideShowing()
{
	return MMAside::Again;
}

// In a take: the level says it is not paused (On, EndFlash) until the frame is done
// (Unlock).
void MMAsidePause(UViewport* Viewport, UBOOL On)
{
	using namespace MMAside;
	ALevelInfo* L = Viewport && Viewport->Actor ? Viewport->Actor->Level : nullptr;
	if ( PauseOf )
	{
		// (unless something has set it since)
		if ( L == PauseOf && !L->Pauser.Len() )
			L->Pauser = Pauser;
		PauseOf = nullptr;
	}
	if ( !On || !L || !L->Pauser.Len() || !MMTakeOn() )
		return;
	PauseOf = L;
	Pauser = L->Pauser;
	L->Pauser = TEXT("");
}

void UOpenGLRenderDevice::MMAsideExit()
{
	using namespace MMAside;
	FreePics();
	if ( ProgPut ) FOpenGLBase::glDeleteProgram(ProgPut);
	if ( ProgDiff ) FOpenGLBase::glDeleteProgram(ProgDiff);
	if ( ProgWhite ) FOpenGLBase::glDeleteProgram(ProgWhite);
	if ( Vao ) FOpenGLBase::glDeleteVertexArrays(1, &Vao);
	ProgPut = ProgDiff = ProgWhite = Vao = 0;
	Failed = 0;
	Any = 0;
	Win = 0;
}

UBOOL UOpenGLRenderDevice::MMAsideExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	using namespace MMAside;
	if ( ParseCommand(&Cmd, TEXT("MOVIEWINDOWS")) )
	{
		if ( LockCount > 0 )
			MMWindowsBegin(ParseCommand(&Cmd, TEXT("ALL")));
		return 1;
	}
	if ( !ParseCommand(&Cmd, TEXT("MOVIEASIDE")) )
		return 0;
	while ( *Cmd == ' ' )
		Cmd++;
	TCHAR Name[NAME_SIZE] = TEXT("");
	INT All = 0;
	if ( Parse(Cmd, TEXT("SPRITES="), Name, ARRAY_COUNT(Name)) )
	{
		Package = Name[0] ? FName(Name) : FName(NAME_None);
		appMemzero(Seen, sizeof(Seen));
	}
	else if ( Parse(Cmd, TEXT("IN="), All) )
		In = All != 0;
	else if ( *Cmd == '1' )
		MMAsideBegin();
	else if ( *Cmd == '0' )
		MMAsideEnd();
	Ar.Logf(TEXT("aside: %ls"), GMMAside ? TEXT("on") : TEXT("off"));
	return 1;
}
