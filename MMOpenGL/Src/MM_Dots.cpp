/*=============================================================================
	MM_Dots.cpp: dotted lines in the world (MOVIEDOTS), for a mod's camera
	paths and the like.

	Drawn as sprites each dot is an actor, and a line of a few thousand of
	them brings the game to its knees. Here a mod hands over the curves - only
	when they change - and the renderer spaces the dots along them and draws
	them all in one go, no texture and no actor needed. Each is a white disc
	that behaves as a ball in the world: walls and players in front hide it,
	and it sinks into a floor it lies on. Where dots overlap the picture does
	not get brighter, so they need no sorting. A dot too far away to see is
	kept two pixels wide: from afar the line stays a line.

	  MOVIEDOTS OWNER="<actor>"  a new drawing, without curves yet; it goes when
	                             that actor (as string(self) names it) does
	  MOVIEDOTS CURVE=<i> <a> <b> <c> <d>
	                             curve i (from 0), four vectors of three
	                             numbers: a + u (b + u (c + u d)), u 0 to 1
	  MOVIEDOTS NUM=<n>          how many of the curves are drawn
	  MOVIEDOTS STEP=<units>     from one dot to the next (10)
	  MOVIEDOTS SIZE=<units>     a dot's radius (3)
	  MOVIEDOTS GLOW=<0-1>       how much they show (1)
	  MOVIEDOTS NEAR=<units>     dots this close to the eye are left out, up to
	                             twice as far off they fade in (0); in a view
	                             narrower than 90 degrees as much further off
	  MOVIEDOTS SHOW=<0|1>       hidden for now, or shown (1)
	  MOVIEDOTS CLEAR            no drawing
	  MOVIEDOTS                  what there is

	Several settings may stand in one command. In demos and offline only. Not
	in a matte, wireframe or clean plate picture.

	The dots go on the finished world, before the weapon and the HUD. In a take they
	are on the screen, but not in its file (MM_Aside.cpp).
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Keep.h"

namespace MMDots
{
	enum { MAX_CURVES = 256, ROW = 1024, MAX_DOTS = ROW * 64, SAMPLES = 32 };

	static FVector Curve[MAX_CURVES][4];
	static INT     Num = 0;
	static AActor* Owner = nullptr;       // only looked at once it is found in its level's list
	static INT     OwnerAt = 0;           // its place there
	static UClass* OwnerClass = nullptr;  // and what it was: another level's actor may get its place in memory
	static FName   OwnerName = NAME_None;
	static FLOAT   Step = 10.0f, Size = 3.0f, Glow = 1.0f, Near = 0.0f;
	static UBOOL   Show = 1, Stale = 0;   // Stale: the dots are spaced anew
	static INT     Count = 0;             // dots there are

	// The view the world was drawn with.
	static UBOOL   View = 0;
	static FCoords Cam;
	static FLOAT   R = 0.0f, A = 0.0f;

	static GLuint Prog = 0, ProgPut = 0, Vao = 0, PosTex = 0, LayTex = 0, LayFbo = 0, DepTex = 0, DepFbo = 0;
	static INT    LayW = 0, LayH = 0;
	static GLint  UPos = -1, UDep = -1, UCO = -1, UCX = -1, UCY = -1, UCZ = -1, UPr = -1, UNF = -1, ULay = -1, UGlow = -1;
	static UBOOL  Failed = 0;

	// C* the camera (place, right, down, ahead); Pr: half the view's width and
	// height at a distance of 1, a pixel there, a dot's radius; NF: near and far
	// plane, the distance a dot is gone at and the one it is whole at.
	static const ANSICHAR* VS =
		"#version 330 core\n"
		"uniform sampler2D Pos;\n"
		"uniform vec4 CO, CX, CY, CZ, Pr, NF;\n"
		"out vec2 P;\n"
		"flat out vec3 D;\n"
		"void main()\n"
		"{\n"
		"    int i = gl_VertexID / 6, k = gl_VertexID % 6;\n"
		"    vec3 w = texelFetch(Pos, ivec2(i % 1024, i / 1024), 0).xyz - CO.xyz;\n"
		"    vec3 v = vec3(dot(w, CX.xyz), dot(w, CY.xyz), dot(w, CZ.xyz));\n"
		"    float Fade = NF.w > NF.z ? clamp((length(v) - NF.z) / (NF.w - NF.z), 0.0, 1.0) : 1.0;\n"
		"    P = vec2(0.0);\n"
		"    D = vec3(0.0);\n"
		"    gl_Position = vec4(2.0, 2.0, 0.0, 1.0);\n"
		"    if (v.z < 1.0 || Fade <= 0.0) return;\n"
		"    float r = max(Pr.w / v.z / Pr.z, 1.0);\n"
		"    vec2 q = vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0);\n"
		"    P = q * (r + 1.0);\n"
		"    D = vec3(r, v.z, Fade);\n"
		"    vec2 s = v.xy / v.z + P * Pr.z;\n"
		"    gl_Position = vec4(s.x / Pr.x, -s.y / Pr.y, 0.0, 1.0);\n"
		"}\n";
	// P: from the dot's middle, in pixels; D: its radius in pixels, its
	// distance, its share.
	static const ANSICHAR* FS =
		"#version 330 core\n"
		"in vec2 P;\n"
		"flat in vec3 D;\n"
		"layout(location = 0) out vec4 Out;\n"
		"uniform sampler2D Dep;\n"
		"uniform vec4 Pr, NF;\n"
		"void main()\n"
		"{\n"
		"    float d = length(P);\n"
		"    float c = clamp(D.x + 0.5 - d, 0.0, 1.0);\n"
		"    if (c <= 0.0) discard;\n"
		"    float z = texelFetch(Dep, ivec2(gl_FragCoord.xy), 0).r;\n"
		"    z = 2.0 * NF.y * NF.x / ((NF.y + NF.x) - (2.0 * z - 1.0) * (NF.y - NF.x));\n"
		"    float Front = D.y - Pr.w * sqrt(max(1.0 - d * d / (D.x * D.x), 0.0));\n"
		"    c *= clamp((z - Front) / (Pr.w * 0.2) + 0.5, 0.0, 1.0);\n"
		"    Out = vec4(c * D.z);\n"
		"}\n";
	static const ANSICHAR* VSPut =
		"#version 330 core\n"
		"void main()\n"
		"{\n"
		"    vec2 P = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"    gl_Position = vec4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";
	static const ANSICHAR* FSPut =
		"#version 330 core\n"
		"layout(location = 0) out vec4 Out;\n"
		"uniform sampler2D Lay;\n"
		"uniform float Glow;\n"
		"void main()\n"
		"{\n"
		"    float c = texelFetch(Lay, ivec2(gl_FragCoord.xy), 0).r * Glow;\n"
		"    if (c <= 0.0) discard;\n"
		"    Out = vec4(1.0, 1.0, 1.0, c);\n"
		"}\n";

	static GLuint Build(const ANSICHAR* V, const ANSICHAR* F)
	{
		const GLuint P = FOpenGLBase::glCreateProgram();
		const ANSICHAR* Src[2] = { V, F };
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
		ANSICHAR Log[1024] = "";
		FOpenGLBase::glGetProgramInfoLog(P, 1023, nullptr, Log);
		debugf(TEXT("MMOpenGL: the dots' shaders failed: %ls"), appFromAnsi(Log));
		FOpenGLBase::glDeleteProgram(P);
		return 0;
	}

	static UBOOL Setup()
	{
		if ( Prog )
			return 1;
		if ( Failed )
			return 0;
		Prog = Build(VS, FS);
		ProgPut = Build(VSPut, FSPut);
		if ( !Prog || !ProgPut )
		{
			Failed = 1;
			return 0;
		}
		UPos = FOpenGLBase::glGetUniformLocation(Prog, "Pos");
		UDep = FOpenGLBase::glGetUniformLocation(Prog, "Dep");
		UCO = FOpenGLBase::glGetUniformLocation(Prog, "CO");
		UCX = FOpenGLBase::glGetUniformLocation(Prog, "CX");
		UCY = FOpenGLBase::glGetUniformLocation(Prog, "CY");
		UCZ = FOpenGLBase::glGetUniformLocation(Prog, "CZ");
		UPr = FOpenGLBase::glGetUniformLocation(Prog, "Pr");
		UNF = FOpenGLBase::glGetUniformLocation(Prog, "NF");
		ULay = FOpenGLBase::glGetUniformLocation(ProgPut, "Lay");
		UGlow = FOpenGLBase::glGetUniformLocation(ProgPut, "Glow");
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		return 1;
	}

	static GLuint Texture(GLint Format, GLenum Fmt, GLenum Type, INT W, INT H)
	{
		GLuint T = 0;
		FOpenGLBase::glGenTextures(1, &T);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, T);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, Format, W, H, 0, Fmt, Type, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		return T;
	}

	static FVector At(INT i, FLOAT U)
	{
		const FVector* C = Curve[i];
		return C[0] + (C[1] + (C[2] + C[3] * U) * U) * U;
	}

	// The dots spaced along the curves, evenly by their length, half a step in
	// from each curve's ends; further apart where there would be too many.
	static void Space(TArray<FPlane>& Dots)
	{
		static FLOAT Len[MAX_CURVES][SAMPLES + 1];
		FLOAT All = 0.0f;
		for ( INT i = 0; i < Num; i++ )
		{
			FVector P = At(i, 0.0f);
			Len[i][0] = 0.0f;
			for ( INT s = 1; s <= SAMPLES; s++ )
			{
				const FVector Q = At(i, (FLOAT)s / SAMPLES);
				Len[i][s] = Len[i][s - 1] + (Q - P).Size();
				P = Q;
			}
			All += Len[i][SAMPLES];
		}
		const FLOAT Gap = Max(Max(Step, 0.25f), All / (MAX_DOTS - MAX_CURVES));
		Dots.EmptyNoRealloc();
		for ( INT i = 0; i < Num; i++ )
		{
			const FLOAT L = Len[i][SAMPLES];
			if ( !(L > 0.0f) || L > 1.0e7f )
				continue;
			const INT n = Max(1, (INT)(L / Gap));
			INT s = 1;
			for ( INT k = 0; k < n && Dots.Num() < MAX_DOTS; k++ )
			{
				const FLOAT D = (k + 0.5f) * L / n;
				while ( s < SAMPLES && Len[i][s] < D )
					s++;
				const FLOAT Part = Len[i][s] - Len[i][s - 1];
				Dots.AddItem(FPlane(At(i, (s - 1 + (Part > 0.0f ? (D - Len[i][s - 1]) / Part : 0.0f)) / SAMPLES), 1.0f));
			}
		}
		Count = Dots.Num();
	}

	static void Forget()
	{
		Num = Count = 0;
		Owner = nullptr;
	}

	static ULevel* LevelOf(UViewport* V)
	{
		return V && V->Actor ? V->Actor->XLevel : nullptr;
	}

	// The actor in the level being watched whose name ends Path.
	static void FindOwner(ULevel* L, const FString& Path)
	{
		const TCHAR* Name = *Path;
		for ( const TCHAR* C = Name; *C; C++ )
			if ( *C == '.' )
				Name = C + 1;
		Forget();
		for ( INT i = 0; L && !Owner && i < L->Actors.Num(); i++ )
			if ( L->Actors(i) && appStricmp(L->Actors(i)->GetName(), Name) == 0 )
			{
				Owner = L->Actors(i);
				OwnerAt = i;
				OwnerClass = Owner->GetClass();
				OwnerName = Owner->GetFName();
			}
	}

	// Whether it is still there.
	static UBOOL OwnerLives(ULevel* L)
	{
		if ( !L || !Owner )
			return 0;
		if ( OwnerAt >= L->Actors.Num() || L->Actors(OwnerAt) != Owner )
		{
			for ( OwnerAt = 0; OwnerAt < L->Actors.Num() && L->Actors(OwnerAt) != Owner; OwnerAt++ );
			if ( OwnerAt >= L->Actors.Num() )
				return 0;
		}
		return Owner->GetClass() == OwnerClass && Owner->GetFName() == OwnerName && !Owner->bDeleteMe;
	}
}

UBOOL UOpenGLRenderDevice::MMDotsExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	using namespace MMDots;
	if ( !ParseCommand(&Cmd, TEXT("MOVIEDOTS")) )
		return 0;
	MMWhere(Viewport);
	if ( GMMOnline || GetContextType() != CONTEXTTYPE_GL3 || Failed )
	{
		Ar.Log(TEXT("no dots here"));
		return 1;
	}
	FString Path;
	if ( ParseCommand(&Cmd, TEXT("CLEAR")) )
		Forget();
	else if ( Parse(Cmd, TEXT("OWNER="), Path) )
	{
		FindOwner(LevelOf(Viewport), Path);
		Step = 10.0f;
		Size = 3.0f;
		Glow = 1.0f;
		Near = 0.0f;
		Show = 1;
	}
	INT i = 0;
	FLOAT F = 0.0f;
	if ( Parse(Cmd, TEXT("CURVE="), i) )
	{
		if ( i < 0 || i >= MAX_CURVES )
		{
			Ar.Log(TEXT("dots: no such curve"));
			return 1;
		}
		const TCHAR* C = appStrfind(Cmd, TEXT("CURVE=")) + 6;
		while ( *C && *C != ' ' )
			C++;
		for ( INT k = 0; k < 12; k++ )
		{
			while ( *C == ' ' )
				C++;
			(&Curve[i][k / 3].X)[k % 3] = appAtof(C);
			while ( *C && *C != ' ' )
				C++;
		}
		Stale = 1;
		Ar.Log(TEXT("dots: curve"));
		return 1;
	}
	if ( Parse(Cmd, TEXT("NUM="), i) )
	{
		Num = Clamp<INT>(i, 0, MAX_CURVES);
		Stale = 1;
	}
	if ( Parse(Cmd, TEXT("STEP="), F) && F != Step )
	{
		Step = F;
		Stale = 1;
	}
	if ( Parse(Cmd, TEXT("SIZE="), F) ) Size = Clamp(F, 0.01f, 1000.0f);
	if ( Parse(Cmd, TEXT("GLOW="), F) ) Glow = Clamp(F, 0.0f, 1.0f);
	if ( Parse(Cmd, TEXT("NEAR="), F) ) Near = Clamp(F, 0.0f, 10000.0f);
	if ( Parse(Cmd, TEXT("SHOW="), i) ) Show = i != 0;
	Ar.Logf(TEXT("dots: %i curves, %i dots%ls"), Num, Count, Show ? TEXT("") : TEXT(" (hidden)"));
	return 1;
}

// SetSceneNode, the main view: its camera.
void UOpenGLRenderDevice::MMDotsNode(FSceneNode* Frame)
{
	using namespace MMDots;
	if ( !Num || GMMWorldDone || Frame->Parent )
		return;
	View = !Frame->Viewport->IsOrtho() && Frame->XB == 0 && Frame->YB == 0 && Frame->X == Viewport->SizeX && Frame->Y == Viewport->SizeY && m_RProjZ > 0.0f;
	Cam = Frame->Coords;
	R = m_RProjZ;
	A = m_Aspect;
}

// Will there be any?
UBOOL UOpenGLRenderDevice::MMDotsAny()
{
	return MMDots::Num && MMDots::View && MMDots::Show && MMDots::Glow > 0.0f;
}

// EndFlash: the dots on the finished world. (In a take the file has none of them:
// MM_Aside.cpp.)
void UOpenGLRenderDevice::MMDotsDraw()
{
	using namespace MMDots;
	const UBOOL Seen = View && GMMAside != 2;
	View = 0;
	const INT b = Offscreen.CurrentBuffer;
	if ( !Num || !Seen )
		return;
	if ( GMMOnline || !OwnerLives(LevelOf(Viewport)) )
	{
		Forget();
		return;
	}
	if ( !Show || Glow <= 0.0f || GMMMatte || GMMWireNow || GMMClean || b < 0 || b >= FOffscreen::Buffers || !Offscreen.RenderTarget[b].IsValid() || !Setup() )
		return;
	static TArray<FPlane> Dots;
	if ( Stale )
		Space(Dots);
	if ( !Count )
		return;
	FlushDrawBuffers();
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT W = Offscreen.Width * Scale, H = Offscreen.Height * Scale;
	const GLuint Scene = Offscreen.RenderTarget_MSAA[b].IsValid() ? Offscreen.RenderTarget_MSAA[b].FBO : Offscreen.RenderTarget[b].FBO;
	FMMKeep Keep(Vao);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	if ( !PosTex )
		PosTex = Texture(GL_RGBA32F, GL_RGBA, GL_FLOAT, ROW, MAX_DOTS / ROW);
	if ( Stale )
	{
		const INT Rows = (Count + ROW - 1) / ROW;
		if ( Dots.Num() < Rows * ROW )
			Dots.AddZeroed(Rows * ROW - Dots.Num());
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, PosTex);
		FOpenGLBase::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ROW, Rows, GL_RGBA, GL_FLOAT, &Dots(0));
		Stale = 0;
	}
	if ( !LayFbo || LayW != W || LayH != H )
	{
		if ( LayTex ) FOpenGLBase::glDeleteTextures(1, &LayTex);
		if ( DepTex ) FOpenGLBase::glDeleteTextures(1, &DepTex);
		LayTex = Texture(GL_R8, GL_RED, GL_UNSIGNED_BYTE, W, H);
		DepTex = Texture(MMDepthFormat(), GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, W, H);
		if ( !LayFbo ) FOpenGLBase::glGenFramebuffers(1, &LayFbo);
		if ( !DepFbo ) FOpenGLBase::glGenFramebuffers(1, &DepFbo);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, DepFbo);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, LayTex, 0);   // (for a complete one)
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, MMDepthSlot(), GL_TEXTURE_2D, DepTex, 0);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, LayFbo);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, LayTex, 0);
		LayW = W;
		LayH = H;
	}
	// the world's depth, to be read (with MSAA: resolved)
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Scene);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, DepFbo);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
	// how much of a dot each pixel has: the most of any
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, LayFbo);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
	FOpenGLBase::glEnable(GL_BLEND);
	FOpenGLBase::glBlendFunc(GL_ONE, GL_ONE);
	FOpenGLBase::glBlendEquation(GL_MAX);
	FOpenGLBase::glUseProgram(Prog);
	FOpenGLBase::glActiveTexture(GL_TEXTURE1);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, DepTex);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, PosTex);
	const FLOAT Gone = Near * Max(1.0f / R, 1.0f);
	FOpenGLBase::glUniform1i(UPos, 0);
	FOpenGLBase::glUniform1i(UDep, 1);
	FOpenGLBase::glUniform4f(UCO, Cam.Origin.X, Cam.Origin.Y, Cam.Origin.Z, 0.0f);
	FOpenGLBase::glUniform4f(UCX, Cam.XAxis.X, Cam.XAxis.Y, Cam.XAxis.Z, 0.0f);
	FOpenGLBase::glUniform4f(UCY, Cam.YAxis.X, Cam.YAxis.Y, Cam.YAxis.Z, 0.0f);
	FOpenGLBase::glUniform4f(UCZ, Cam.ZAxis.X, Cam.ZAxis.Y, Cam.ZAxis.Z, 0.0f);
	FOpenGLBase::glUniform4f(UPr, R, R * A, 2.0f * R / W, Size);
	FOpenGLBase::glUniform4f(UNF, zNear, zFar, Gone, Gone * 2.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, Count * 6);
	FOpenGLBase::glBlendEquation(GL_FUNC_ADD);
	// and on the world, white
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Scene);
	FOpenGLBase::glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	FOpenGLBase::glUseProgram(ProgPut);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, LayTex);
	FOpenGLBase::glUniform1i(ULay, 0);
	FOpenGLBase::glUniform1f(UGlow, Glow);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
}

void UOpenGLRenderDevice::MMDotsExit()
{
	using namespace MMDots;
	if ( Prog ) FOpenGLBase::glDeleteProgram(Prog);
	if ( ProgPut ) FOpenGLBase::glDeleteProgram(ProgPut);
	if ( Vao ) FOpenGLBase::glDeleteVertexArrays(1, &Vao);
	GLuint* Tex[3] = { &PosTex, &LayTex, &DepTex };
	for ( INT i = 0; i < 3; i++ )
	{
		if ( *Tex[i] ) FOpenGLBase::glDeleteTextures(1, Tex[i]);
		*Tex[i] = 0;
	}
	if ( LayFbo ) FOpenGLBase::glDeleteFramebuffers(1, &LayFbo);
	if ( DepFbo ) FOpenGLBase::glDeleteFramebuffers(1, &DepFbo);
	Prog = ProgPut = Vao = LayFbo = DepFbo = 0;
	LayW = LayH = 0;
	Failed = 0;
	Stale = 1;
}
