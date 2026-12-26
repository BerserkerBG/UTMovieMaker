/*=============================================================================
	MM_Keep.h: the GL state a full-screen pass touches, saved and put back.

	Made at the start of such a pass (bloom, custom shaders): blend, depth, stencil and cull off, colour written, Vao bound, texture units 0-7
	without samplers. Its end puts everything back as it was, so the
	renderer's own record of the state stays right.
=============================================================================*/
#pragma once

struct FMMKeep
{
	enum { UNITS = 8 };
	GLint Prog = 0, PrevVao = 0, DrawFb = 0, ReadFb = 0, Vp[4] = {}, Active = 0, Tex[UNITS] = {}, Smp[UNITS] = {};
	GLint Blend = 0, Depth = 0, Scissor = 0, Cull = 0, Stencil = 0, StencilMask = 0xFF, Mask[4] = {1, 1, 1, 1}, DepthMask = 1, BS = 0, BD = 0;
	explicit FMMKeep(GLuint Vao)
	{
		FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &Prog);
		FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &PrevVao);
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &DrawFb);
		FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &ReadFb);
		FOpenGLBase::glGetIntegerv(GL_VIEWPORT, Vp);
		FOpenGLBase::glGetIntegerv(GL_ACTIVE_TEXTURE, &Active);
		for ( INT u = 0; u < UNITS; u++ )
		{
			FOpenGLBase::glActiveTexture(GL_TEXTURE0 + u);
			FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &Tex[u]);
			FOpenGLBase::glGetIntegerv(GL_SAMPLER_BINDING, &Smp[u]);
		}
		FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
		FOpenGLBase::glGetIntegerv(GL_BLEND_SRC_RGB, &BS);
		FOpenGLBase::glGetIntegerv(GL_BLEND_DST_RGB, &BD);
		FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
		FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
		FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
		FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
		FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
		FOpenGLBase::glGetIntegerv(GL_STENCIL_TEST, &Stencil);
		FOpenGLBase::glGetIntegerv(GL_STENCIL_WRITEMASK, &StencilMask);
		FOpenGLBase::glDisable(GL_STENCIL_TEST);
		FOpenGLBase::glDisable(GL_BLEND);
		FOpenGLBase::glDisable(GL_DEPTH_TEST);
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
		FOpenGLBase::glDisable(GL_CULL_FACE);
		FOpenGLBase::glColorMask(1, 1, 1, 1);
		FOpenGLBase::glBindVertexArray(Vao);
		for ( INT u = 0; u < UNITS; u++ )
			FOpenGLBase::glBindSampler(u, 0);
	}
	~FMMKeep()
	{
		for ( INT u = 0; u < UNITS; u++ )
		{
			FOpenGLBase::glActiveTexture(GL_TEXTURE0 + u);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)Tex[u]);
			FOpenGLBase::glBindSampler(u, (GLuint)Smp[u]);
		}
		FOpenGLBase::glActiveTexture((GLenum)Active);
		FOpenGLBase::glUseProgram((GLuint)Prog);
		FOpenGLBase::glBindVertexArray((GLuint)PrevVao);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)DrawFb);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)ReadFb);
		FOpenGLBase::glViewport(Vp[0], Vp[1], Vp[2], Vp[3]);
		FOpenGLBase::glBlendFunc((GLenum)BS, (GLenum)BD);
		if ( Blend ) FOpenGLBase::glEnable(GL_BLEND); else FOpenGLBase::glDisable(GL_BLEND);
		if ( Depth ) FOpenGLBase::glEnable(GL_DEPTH_TEST);
		if ( Scissor ) FOpenGLBase::glEnable(GL_SCISSOR_TEST);
		if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
		FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
		FOpenGLBase::glDepthMask((GLboolean)DepthMask);
		FOpenGLBase::glStencilMask((GLuint)StencilMask);
		if ( Stencil ) FOpenGLBase::glEnable(GL_STENCIL_TEST); else FOpenGLBase::glDisable(GL_STENCIL_TEST);
	}
};
