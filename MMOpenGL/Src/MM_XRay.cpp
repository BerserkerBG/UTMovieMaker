/*=============================================================================
	MM_XRay.cpp: UTMovieMaker's X-ray, through the level's geometry only.

	X-ray draws players (and what else it is set for) again over the
	finished world, from the HUD. Its script wiped the whole depth buffer
	first, so they showed through everything: walls, and any mesh in front
	of them as well. With these it is wiped only where the level's own
	surfaces (BSP) were drawn - known from the stencil tags the bloom
	sources use (MMBloomTag: 1 world), asked for by X-ray in the frames
	before - so meshes in front still hide what is behind them.

	  MOVIEXRAYZ        the depth of the level's surfaces wiped (to far);
	                    without the world's tags this frame (the first,
	                    another context) the whole depth: "xray z all"
	  MOVIEXRAYMASK 1   the draws that follow mark their pixels (stencil
	                    bit 0x80) and are drawn
	  MOVIEXRAYMASK 3   the same, nothing drawn (an outline-only body)
	  MOVIEXRAYMASK 2   the draws that follow only outside what was marked
	                    (the ghost outlines: a rim round each body)
	  MOVIEXRAYMASK 0   the marks cleared, stencil off

	Translucent effects write no depth: a sprite in front is still drawn
	over by X-ray.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

INT   GMMXRayFrames = 0;     // frames the world is still tagged for X-ray
UBOOL GMMXRayTagged = 0;     // this frame's world is tagged

namespace MMXRay
{
	static GLuint Prog = 0, Vao = 0;
	static UBOOL  Failed = 0;
	static GLint  ColourMask[4] = { 1, 1, 1, 1 };
	static UBOOL  bMasked = 0;    // colour writes off (MASK 3)
	static UBOOL  bStencil = 0;   // a MASK mode is on

	static GLuint Compile(GLenum Type, const ANSICHAR* Src)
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

	// A triangle over the whole viewport at the far plane.
	static UBOOL Ready()
	{
		if ( Prog )
			return 1;
		if ( Failed )
			return 0;
		const ANSICHAR* VS =
			"#version 330 core\n"
			"void main()\n"
			"{\n"
			"    vec2 P = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
			"    gl_Position = vec4(P * 2.0 - 1.0, 1.0, 1.0);\n"
			"}\n";
		const ANSICHAR* FS =
			"#version 330 core\n"
			"void main()\n"
			"{\n"
			"}\n";
		GLuint V = Compile(GL_VERTEX_SHADER, VS), F = Compile(GL_FRAGMENT_SHADER, FS);
		if ( !V || !F )
		{
			Failed = 1;
			return 0;
		}
		Prog = FOpenGLBase::glCreateProgram();
		FOpenGLBase::glAttachShader(Prog, V);
		FOpenGLBase::glAttachShader(Prog, F);
		FOpenGLBase::glLinkProgram(Prog);
		FOpenGLBase::glDeleteShader(V);
		FOpenGLBase::glDeleteShader(F);
		GLint Ok = 0;
		FOpenGLBase::glGetProgramiv(Prog, GL_LINK_STATUS, &Ok);
		if ( !Ok )
		{
			FOpenGLBase::glDeleteProgram(Prog);
			Prog = 0;
			Failed = 1;
			return 0;
		}
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		return 1;
	}
}

UBOOL UOpenGLRenderDevice::MMXRayExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	using namespace MMXRay;
	if ( ParseCommand(&Cmd, TEXT("MOVIEXRAYZ")) )
	{
		// asked for: the next frames' world is tagged
		GMMXRayFrames = 3;
		if ( !GMMXRayTagged || GetContextType() != CONTEXTTYPE_GL3 || !Ready() )
		{
			Ar.Log(TEXT("xray z all"));
			return 1;
		}
		FlushDrawBuffers();
		GLint OldProg = 0, OldVao = 0, Depth = 0, DepthMask = 1, DepthFunc = GL_LEQUAL, Blend = 0, Cull = 0, Scissor = 0, Stencil = 0;
		GLint Mask[4] = { 1, 1, 1, 1 };
		FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &OldProg);
		FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &OldVao);
		FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
		FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
		FOpenGLBase::glGetIntegerv(GL_DEPTH_FUNC, &DepthFunc);
		FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
		FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
		FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
		FOpenGLBase::glGetIntegerv(GL_STENCIL_TEST, &Stencil);
		FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
		FOpenGLBase::glColorMask(0, 0, 0, 0);
		FOpenGLBase::glEnable(GL_DEPTH_TEST);
		FOpenGLBase::glDepthFunc(GL_ALWAYS);
		FOpenGLBase::glDepthMask(GL_TRUE);
		FOpenGLBase::glDisable(GL_BLEND);
		FOpenGLBase::glDisable(GL_CULL_FACE);
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
		FOpenGLBase::glEnable(GL_STENCIL_TEST);
		FOpenGLBase::glStencilMask(0x00);
		FOpenGLBase::glStencilFunc(GL_EQUAL, 1, 0x03);   // the world's tag
		FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
		FOpenGLBase::glUseProgram(Prog);
		FOpenGLBase::glBindVertexArray(Vao);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
		FOpenGLBase::glUseProgram((GLuint)OldProg);
		FOpenGLBase::glBindVertexArray((GLuint)OldVao);
		FOpenGLBase::glStencilMask(0xFF);
		if ( !Stencil ) FOpenGLBase::glDisable(GL_STENCIL_TEST);
		if ( Scissor ) FOpenGLBase::glEnable(GL_SCISSOR_TEST);
		if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
		if ( Blend ) FOpenGLBase::glEnable(GL_BLEND);
		if ( !Depth ) FOpenGLBase::glDisable(GL_DEPTH_TEST);
		FOpenGLBase::glDepthFunc((GLenum)DepthFunc);
		FOpenGLBase::glDepthMask((GLboolean)DepthMask);
		FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
		Ar.Log(TEXT("xray z world"));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("MOVIEXRAYMASK")) )
	{
		const INT M = appAtoi(Cmd);
		FlushDrawBuffers();
		if ( bMasked )
		{
			FOpenGLBase::glColorMask(ColourMask[0], ColourMask[1], ColourMask[2], ColourMask[3]);
			bMasked = 0;
		}
		if ( M == 1 || M == 3 )
		{
			FOpenGLBase::glEnable(GL_STENCIL_TEST);
			FOpenGLBase::glStencilMask(0x80);
			FOpenGLBase::glStencilFunc(GL_ALWAYS, 0x80, 0x80);
			FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
			if ( M == 3 )
			{
				FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, ColourMask);
				FOpenGLBase::glColorMask(0, 0, 0, 0);
				bMasked = 1;
			}
			bStencil = 1;
		}
		else if ( M == 2 )
		{
			FOpenGLBase::glEnable(GL_STENCIL_TEST);
			FOpenGLBase::glStencilMask(0x00);
			FOpenGLBase::glStencilFunc(GL_NOTEQUAL, 0x80, 0x80);
			FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
			bStencil = 1;
		}
		else if ( bStencil )
		{
			GLint Scissor = 0;
			FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
			if ( Scissor ) FOpenGLBase::glDisable(GL_SCISSOR_TEST);
			FOpenGLBase::glStencilMask(0x80);
			FOpenGLBase::glClearStencil(0);
			FOpenGLBase::glClear(GL_STENCIL_BUFFER_BIT);
			if ( Scissor ) FOpenGLBase::glEnable(GL_SCISSOR_TEST);
			FOpenGLBase::glStencilMask(0xFF);
			FOpenGLBase::glDisable(GL_STENCIL_TEST);
			bStencil = 0;
		}
		Ar.Logf(TEXT("xray mask %i"), M);
		return 1;
	}
	return 0;
}
