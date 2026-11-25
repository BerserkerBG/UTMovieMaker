/*=============================================================================
	OpenGLBase.cpp: OpenGL commons.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

#include "OpenGL_TextureFormat.h"

/*-----------------------------------------------------------------------------
	Utils.
-----------------------------------------------------------------------------*/

static INT ExtractLastNumber( FString& Str )
{
	TArrayExt<TCHAR>& Arr = (TArrayExt<TCHAR>&)Str.GetCharArray();

	INT NullTermPos = Arr.Num() - 1;
	if ( NullTermPos <= 0 )
		return 0;

	INT i = NullTermPos;
	for ( ; i-1 >= 0 && !appIsDigit(Arr(i-1)) ; i-- ); // Step after first digit
	for ( ; i-1 >= 0 && appIsDigit(Arr(i-1)) ; i-- ); // Step after first non-digit

	INT Result = appAtoi( &Arr(i) );
	Arr(i) = '\0';
	Arr.RemoveLastNoCheck(NullTermPos - i);
	return Result;
}


/*-----------------------------------------------------------------------------
	Globals.
-----------------------------------------------------------------------------*/

// Declare common procs
#define GLEntry(type, name) type FOpenGLBase::name = nullptr;
GL_ENTRYPOINTS_COMMON(GLEntry)
GL_ENTRYPOINTS_COMMON_OPTIONAL(GLEntry)
#undef GLEntry

// Declare common Extensions
#define GLExt(name,ext) UBOOL FOpenGLBase::Supports##name = 0;
GL_EXTENSIONS_COMMON(GLExt)
#undef GLExt

typedef FOpenGLBase::FQuirks FQuirks;

FOpenGLBase* FOpenGLBase::ActiveInstance        = nullptr;
TArray<FOpenGLBase*> FOpenGLBase::Instances;
GLint FOpenGLBase::MajorVersion                 = 0;
GLint FOpenGLBase::MinorVersion                 = 0;
GLint FOpenGLBase::MaxViewportWidth             = 0;
GLint FOpenGLBase::MaxViewportHeight            = 0;
GLint FOpenGLBase::MaxTextureSize               = 0;
GLint FOpenGLBase::MaxArrayTextureLayers        = 0;
GLint FOpenGLBase::MaxTextureImageUnits         = 0;
GLint FOpenGLBase::MaxAnisotropy                = 0;
GLint FOpenGLBase::MaxFramebufferSamples        = 0;
GLint FOpenGLBase::MaxUniformBlockSize          = 0;
GLint FOpenGLBase::MaxVertexUniformBlocks       = 0;
GLint FOpenGLBase::MaxFragmentUniformBlocks     = 0;
GLint FOpenGLBase::UniformBufferOffsetAlignment = 0;
GLint FOpenGLBase::MaxTextureBufferSize         = 0;
FString FOpenGLBase::Vendor;
FString FOpenGLBase::Renderer;
FString FOpenGLBase::Version;
TArray<FString> FOpenGLBase::Extensions;

FQuirks FOpenGLBase::Quirks                       {};

GLint FOpenGLBase::UsingAnisotropy              = 0;
UBOOL FOpenGLBase::UsingDervMapping             = 0;
UBOOL FOpenGLBase::UsingColorCorrection         = 0;
FPlane FOpenGLBase::ColorCorrection             = FPlane(0,0,0,0);
GLfloat FOpenGLBase::LODBias                    = 0.f;
GLfloat FOpenGLBase::CurrentLODBias             = 0.f;

void* FOpenGLBase::CurrentWindow                = nullptr;
void* FOpenGLBase::CurrentContext               = nullptr;

/*-----------------------------------------------------------------------------
	Internal Function declarations.
-----------------------------------------------------------------------------*/

//
// SetTextureStorage
//
static void (*InternalSetTextureStorage)            ( FOpenGLTexture&, const FTextureFormatInfo& ) = nullptr;
static void InternalSetTextureStorage_Mutable       ( FOpenGLTexture&, const FTextureFormatInfo& );
static void InternalSetTextureStorage_Inmutable     ( FOpenGLTexture&, const FTextureFormatInfo& );
static void InternalSetTextureStorage_Inmutable_DSA ( FOpenGLTexture&, const FTextureFormatInfo& );

//
// SetTextureData
//
static void (*InternalSetTextureData)             ( FOpenGLTexture&, const FTextureFormatInfo&, GLint, GLint, GLint, GLint, void* ) = nullptr;
static void (*InternalSetCompressedTextureData)   ( FOpenGLTexture&, const FTextureFormatInfo&, GLint, GLint, GLint, GLint, void*, GLsizei ) = nullptr;
static void InternalSetTextureData_Base           ( FOpenGLTexture&, const FTextureFormatInfo&, GLint, GLint, GLint, GLint, void* );
static void InternalSetTextureData_DSA            ( FOpenGLTexture&, const FTextureFormatInfo&, GLint, GLint, GLint, GLint, void* );
static void InternalSetCompressedTextureData_Base ( FOpenGLTexture&, const FTextureFormatInfo&, GLint, GLint, GLint, GLint, void*, GLsizei );
static void InternalSetCompressedTextureData_DSA  ( FOpenGLTexture&, const FTextureFormatInfo&, GLint, GLint, GLint, GLint, void*, GLsizei );

//
// SetTextureFilters
//
static void (*InternalSetTextureFilters)   ( FOpenGLTexture&, bool Nearest ) = nullptr;
static void InternalSetTextureFilters_Base ( FOpenGLTexture&, bool );
static void InternalSetTextureFilters_DSA  ( FOpenGLTexture&, bool );

/*-----------------------------------------------------------------------------
	OpenGL context binding tracker.
-----------------------------------------------------------------------------*/

struct FContextBindings
{
	GLuint ArrayBuffer    = 0;
	GLuint IndirectBuffer = 0;

	void NotifyBufferListDestroyed( const GLuint* Buffers, size_t BufferCount )
	{
		for ( size_t i=0; i<2; i++ )
		{
			GLuint& Buffer = (&ArrayBuffer)[i];
			if ( !Buffer )
				continue;

			for ( size_t b=0; b<BufferCount; b++ )
				if ( Buffer == Buffers[b] )
				{
					Buffer = 0;
					break;
				}
		}
	}
};
static FContextBindings* GBindings = nullptr;

void FOpenGLBase::SetCurrentInstance( FOpenGLBase* Instance )
{
	ActiveInstance = Instance;
	GBindings = Instance ? (FContextBindings*)Instance->ContextBindings : nullptr;
}

/*-----------------------------------------------------------------------------
	Compatibility.
-----------------------------------------------------------------------------*/

namespace FGLCompat
{
	static void APIENTRY glClearDepthf_COMPAT( GLfloat value )
	{
		FOpenGLBase::glClearDepth( (GLclampd)value );
	}

	static void APIENTRY glDepthRangef_COMPAT( GLfloat n, GLfloat f )
	{
		FOpenGLBase::glDepthRange( (GLdouble)n, (GLdouble)f);
	}

	static void APIENTRY glMultiDrawArrays_COMPAT( GLenum mode, const GLint *first, const GLsizei *count, GLsizei primcount )
	{
		for ( GLsizei i=0; i<primcount; i++)
			FOpenGLBase::glDrawArrays( mode, first[i], count[i]);
	}

	static void APIENTRY glMultiDrawElements_COMPAT( GLenum mode, const GLsizei *count, GLenum type, const void* const* indices, GLsizei primcount )
	{
		for ( GLsizei i=0; i<primcount; i++)
			FOpenGLBase::glDrawElements( mode, count[i], type, indices[i]);
	}

	static void Install()
	{
#define INSTALL_FUNC(func)                      \
 	do                                          \
	{                                           \
		if ( !FOpenGLBase::func )               \
			FOpenGLBase::func = &func##_COMPAT; \
	} while (0)
		INSTALL_FUNC(glClearDepthf);
		INSTALL_FUNC(glDepthRangef);
		INSTALL_FUNC(glMultiDrawArrays);
		INSTALL_FUNC(glMultiDrawElements);
#undef INSTALL_FUNC
	}
};

namespace FGLDirectStateAccess
{
	static PFNGLBINDBUFFERPROC    glBindBuffer_ORIGINAL    = nullptr;
	static PFNGLDELETEBUFFERSPROC glDeleteBuffers_ORIGINAL = nullptr;

	static inline void InternalBindArrayBuffer_DSA( GLuint buffer)
	{
		if ( GBindings->ArrayBuffer != buffer )
		{
			GBindings->ArrayBuffer = buffer;
			glBindBuffer_ORIGINAL(GL_ARRAY_BUFFER, buffer);
		}
	}

	//
	// Bindings tracking for GL_ARRAY_BUFFER (emulation will use this target)
	//
	static void APIENTRY glBindBuffer_DSA( GLenum target, GLuint buffer )
	{
		if ( target == GL_ARRAY_BUFFER )
		{
			if ( GBindings->ArrayBuffer == buffer )
				return;
			GBindings->ArrayBuffer = buffer;
		}
		else if ( target == GL_DISPATCH_INDIRECT_BUFFER )
		{
			if ( GBindings->IndirectBuffer == buffer )
				return;
			GBindings->IndirectBuffer = buffer;
		}
		glBindBuffer_ORIGINAL(target, buffer);
	}

	static void APIENTRY glDeleteBuffers_DSA( GLsizei n, const GLuint* buffers )
	{
		GBindings->NotifyBufferListDestroyed(buffers, n);
		glDeleteBuffers_ORIGINAL(n, buffers);
	}

	//
	// DSA emulation
	//
	static void APIENTRY glCreateBuffers_DSA( GLsizei n, GLuint *buffers )
	{
		GL_DEV_CHECK(n > 0);
		FOpenGLBase::glGenBuffers(n, buffers);
		for ( GLsizei i=0; i<n; i++)
			glBindBuffer_ORIGINAL(GL_ARRAY_BUFFER, buffers[i]);
		GBindings->ArrayBuffer = buffers[n-1];
	}

	static void APIENTRY glNamedBufferData_DSA( GLuint buffer, GLsizeiptr size, const void *data, GLenum usage )
	{
		InternalBindArrayBuffer_DSA(buffer);
		FOpenGLBase::glBufferData(GL_ARRAY_BUFFER, size, data, usage);
	}

	static void APIENTRY glNamedBufferSubData_DSA( GLuint buffer, GLintptr offset, GLsizeiptr size, const void *data )
	{
		InternalBindArrayBuffer_DSA(buffer);
		FOpenGLBase::glBufferSubData(GL_ARRAY_BUFFER, offset, size, data);
	}

	static void* APIENTRY glMapNamedBufferRange_DSA( GLuint buffer, GLintptr offset, GLsizeiptr length, GLbitfield access )
	{
		InternalBindArrayBuffer_DSA(buffer);
		return FOpenGLBase::glMapBufferRange(GL_ARRAY_BUFFER, offset, length, access);
	}

	static GLboolean APIENTRY glUnmapNamedBuffer_DSA( GLuint buffer )
	{
		InternalBindArrayBuffer_DSA(buffer);
		return FOpenGLBase::glUnmapBuffer(GL_ARRAY_BUFFER);
	}

	static void Install()
	{
		glBindBuffer_ORIGINAL    = FOpenGLBase::glBindBuffer;
		glDeleteBuffers_ORIGINAL = FOpenGLBase::glDeleteBuffers;
		FOpenGLBase::glBindBuffer    = &glBindBuffer_DSA;
		FOpenGLBase::glDeleteBuffers = &glDeleteBuffers_DSA;

		// No need for DSA emulation, only track bindings
		if ( FOpenGLBase::SupportsDirectStateAccess )
			return;

		FOpenGLBase::glCreateBuffers       = &glCreateBuffers_DSA;
		FOpenGLBase::glNamedBufferData     = &glNamedBufferData_DSA;
		FOpenGLBase::glNamedBufferSubData  = &glNamedBufferSubData_DSA;
		FOpenGLBase::glMapNamedBufferRange = &glMapNamedBufferRange_DSA;
		FOpenGLBase::glUnmapNamedBuffer    = &glUnmapNamedBuffer_DSA;
	}
};


//
// Small OpenGL validation layer
// todo: move to own cpp file
//
namespace FGLValidation
{
	static PFNGLACTIVETEXTUREPROC           glActiveTexture_ORIGINAL           = nullptr;
	static PFNGLBINDTEXTUREPROC             glBindTexture_ORIGINAL             = nullptr;
	static PFNGLTEXSUBIMAGE3DPROC           glTexSubImage3D_ORIGINAL           = nullptr;
	static PFNGLTEXTURESUBIMAGE3DPROC       glTextureSubImage3D_ORIGINAL       = nullptr;
	static PFNGLCHECKFRAMEBUFFERSTATUSPROC  glCheckFramebufferStatus_ORIGINAL  = nullptr;
	static PFNGLBUFFERSTORAGEPROC           glBufferStorage_ORIGINAL           = nullptr;
	static PFNGLNAMEDBUFFERSTORAGEPROC      glNamedBufferStorage_ORIGINAL      = nullptr;
	static PFNGLDISPATCHCOMPUTEINDIRECTPROC glDispatchComputeIndirect_ORIGINAL = nullptr;

	static GLenum ActiveTextureUnit = GL_TEXTURE0;

#define CASE_RETURN(casestring) case casestring: return TEXT(#casestring)
	static const TCHAR* ErrorToString_Framebuffer( GLenum Error )
	{
		switch (Error)
		{
			// No error
			CASE_RETURN(GL_FRAMEBUFFER_COMPLETE);
			// is returned if the specified framebuffer is the default read or draw framebuffer, but the default framebuffer does not exist.
			CASE_RETURN(GL_FRAMEBUFFER_UNDEFINED);
			// is returned if any of the framebuffer attachment points are framebuffer incomplete.
			CASE_RETURN(GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT);
			// is returned if the framebuffer does not have at least one image attached to it.
			CASE_RETURN(GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT);
			// is returned if the value of GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE is GL_NONE for any color attachment point(s) named by GL_DRAW_BUFFERi.
			CASE_RETURN(GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER);
			// is returned if GL_READ_BUFFER is not GL_NONE and the value of GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE is GL_NONE for the color attachment point named by GL_READ_BUFFER.
			CASE_RETURN(GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER);
			// is returned if the combination of internal formats of the attached images violates an implementation-dependent set of restrictions.
			CASE_RETURN(GL_FRAMEBUFFER_UNSUPPORTED);
			// is returned
			// - if the value of GL_RENDERBUFFER_SAMPLES is not the same for all attached renderbuffers
			// - if the value of GL_TEXTURE_SAMPLES is the not same for all attached textures
			// - if the attached images are a mix of renderbuffers and textures, the value of GL_RENDERBUFFER_SAMPLES does not match the value of GL_TEXTURE_SAMPLES.
			// is also returned
			// - if the value of GL_TEXTURE_FIXED_SAMPLE_LOCATIONS is not the same for all attached textures
			// - if the attached images are a mix of renderbuffers and textures, the value of GL_TEXTURE_FIXED_SAMPLE_LOCATIONS is not GL_TRUE for all attached textures.
			CASE_RETURN(GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE);
			// is returned if any framebuffer attachment is layered, and any populated attachment is not layered, or if all populated color attachments are not from textures of the same target. 
			CASE_RETURN(GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS);
		default:
			return TEXT("UNKNOWN");
		}
	}

	static void HandlePreviousError()
	{
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("Unhandled GL error: %s"), ErrorText);
	}

	static void APIENTRY glActiveTexture_VALIDATION( GLenum TextureUnit )
	{
		HandlePreviousError();
		GL_DEV_CHECK(TextureUnit >= GL_TEXTURE0 && TextureUnit <= GL_TEXTURE31);
		GLint Unit = TextureUnit - GL_TEXTURE0;
		if ( Unit >= FOpenGLBase::MaxTextureImageUnits )
			debugf(NAME_DevGraphics, TEXT("glActiveTexture(GL_TEXTURE%i) error: Context supports up to %i TIU's"), Unit, FOpenGLBase::MaxTextureImageUnits);
		glActiveTexture_ORIGINAL(TextureUnit);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glActiveTexture(GL_TEXTURE%i) error: %s"), Unit, ErrorText);
		ActiveTextureUnit = Unit;
	}

	static void APIENTRY glBindTexture_VALIDATION( GLenum Target, GLuint Texture )
	{
		HandlePreviousError();
		GL_DEV_CHECK(Target != 0);
		glBindTexture_ORIGINAL(Target, Texture);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glBindTexture(%s,%i) [Unit=%i] error: %s"), FOpenGLBase::GetTextureTargetString(Target), Texture, ActiveTextureUnit, ErrorText);
	}

	static void APIENTRY glTexSubImage3D_VALIDATION( GLenum Target, GLint Level, GLint XOffset, GLint YOffset, GLint ZOffset, GLsizei Width, GLsizei Height, GLsizei Depth, GLenum Format, GLenum Type, const void *Pixels )
	{
		HandlePreviousError();
		GL_DEV_CHECK(Target != 0);
		GL_DEV_CHECK(Level >= 0);
		GL_DEV_CHECK(Width > 0);
		GL_DEV_CHECK(Height > 0);
		GL_DEV_CHECK(Depth > 0);
		GL_DEV_CHECK(Pixels != 0);
		glTexSubImage3D_ORIGINAL(Target, Level, XOffset, YOffset, ZOffset, Width, Height, Depth, Format, Type, Pixels);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glTexSubImage3D(%s,%i,...) [Unit=%i] error: %s"), FOpenGLBase::GetTextureTargetString(Target), Level, ActiveTextureUnit, ErrorText);
	}

	static void APIENTRY glTextureSubImage3D_VALIDATION( GLuint Texture, GLint Level, GLint XOffset, GLint YOffset, GLint ZOffset, GLsizei Width, GLsizei Height, GLsizei Depth, GLenum Format, GLenum Type, const void *Pixels )
	{
		HandlePreviousError();
		GL_DEV_CHECK(Texture != 0);
		GL_DEV_CHECK(Level >= 0);
		GL_DEV_CHECK(Width > 0);
		GL_DEV_CHECK(Height > 0);
		GL_DEV_CHECK(Depth > 0);
		GL_DEV_CHECK(Pixels != 0);
		glTextureSubImage3D_ORIGINAL(Texture, Level, XOffset, YOffset, ZOffset, Width, Height, Depth, Format, Type, Pixels);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glTextureSubImage3D(%i,%i,...) [Unit=%i] error: %s"), Texture, Level, ActiveTextureUnit, ErrorText);
	}

	static GLenum APIENTRY glCheckFramebufferStatus_VALIDATION( GLenum Target )
	{
		HandlePreviousError();
		if ( (Target != GL_DRAW_FRAMEBUFFER) && (Target != GL_READ_FRAMEBUFFER) && (Target != GL_FRAMEBUFFER) )
		{
			debugf(NAME_DevGraphics, TEXT("glCheckFramebufferStatus(%i) error: Invalid Target parameter"), Target);
			return 0;
		}
		GLenum Result = glCheckFramebufferStatus_ORIGINAL(Target);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glCheckFramebufferStatus(%i) error: %s"), Target, ErrorText);
		if ( Result != GL_FRAMEBUFFER_COMPLETE )
			debugf(NAME_DevGraphics, TEXT("glCheckFramebufferStatus(%i) error: %s"), Target, ErrorToString_Framebuffer(Result));
		return Result;
	}

	static void APIENTRY glBufferStorage_VALIDATION( GLenum Target, GLsizeiptr Size, const void *Data, GLbitfield Flags )
	{
		HandlePreviousError();
		GL_DEV_CHECK(Size > 0);
		glBufferStorage_ORIGINAL(Target, Size, Data, Flags);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glBufferStorage(%i, %i, Data, Flags) error: %s"), Target, (INT)Size, ErrorText);
	}

	static void APIENTRY glNamedBufferStorage_VALIDATION( GLuint Buffer, GLsizeiptr Size, const void *Data, GLbitfield Flags )
	{
		HandlePreviousError();
		GL_DEV_CHECK(Buffer != 0);
		GL_DEV_CHECK(Size > 0);
		glNamedBufferStorage_ORIGINAL(Buffer, Size, Data, Flags);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glNamedBufferStorage(%i, %i, Data, Flags) error: %s"), Buffer, (INT)Size, ErrorText);
	}

	static void APIENTRY glDispatchComputeIndirect_VALIDATION( GLintptr indirect )
	{
		HandlePreviousError();
		if ( GBindings->IndirectBuffer == 0 )
		{
			debugf(NAME_DevGraphics, TEXT("glDispatchComputeIndirect(%i) error: GL_DISPATCH_INDIRECT_BUFFER not bound"), (int)indirect);
			return;
		}
		glDispatchComputeIndirect_ORIGINAL(indirect);
		const TCHAR* ErrorText = FOpenGLBase::GetGLError();
		if ( ErrorText )
			debugf(NAME_DevGraphics, TEXT("glDispatchComputeIndirect(%i) error: %s"), (int)indirect, ErrorText);
	}

	static void Install()
	{
		if ( GL_DEV == 0 )
			return;

#define INSTALL_FUNC(func)                          \
	do                                              \
	{                                               \
		func##_ORIGINAL = FOpenGLBase::func;        \
		if ( func##_ORIGINAL )                      \
			FOpenGLBase::func = &func##_VALIDATION; \
	} while (0)

		INSTALL_FUNC(glActiveTexture);
		INSTALL_FUNC(glBindTexture);
		INSTALL_FUNC(glTexSubImage3D);
		INSTALL_FUNC(glTextureSubImage3D);
		INSTALL_FUNC(glCheckFramebufferStatus);
		INSTALL_FUNC(glBufferStorage);
		INSTALL_FUNC(glNamedBufferStorage);
		INSTALL_FUNC(glDispatchComputeIndirect);
#undef INSTALL_FUNC

	}
};


/*-----------------------------------------------------------------------------
	Utils.
-----------------------------------------------------------------------------*/

static FString Feature( UBOOL Supported, const TCHAR* Feature, FString FeatureList=FString() )
{
	if ( Supported )
	{
		if ( FeatureList.Len() == 0 )
			return FString::Printf(TEXT("%s"), Feature);
		else
			return FString::Printf(TEXT("%s, %s"), Feature, *FeatureList);
	}
	return FeatureList;
}

static FString FeatureInt( INT Value, const TCHAR* Feature, FString FeatureList=FString() )
{
	if ( Value > 0 )
	{
		if ( FeatureList.Len() == 0 )
			return FString::Printf(TEXT("%s=%i"), Feature, Value);
		else
			return FString::Printf(TEXT("%s=%i, %s"), Feature, Value, *FeatureList);
	}
	return FeatureList;
}


/*-----------------------------------------------------------------------------
	Initialization.
-----------------------------------------------------------------------------*/

bool FOpenGLBase::InitProcs( bool Force )
{
	static bool AttemptedInit = false;
	static bool InitializeSuccess = false;
	if ( AttemptedInit && !Force )
		return InitializeSuccess;
	AttemptedInit = true;

	// Load procs
	#define GLEntry(type,name) name = (type)GetGLProc(#name);
#if _WIN32
	GL_ENTRYPOINTS_DLL_WGL(GLEntry)
	GL_ENTRYPOINTS_WGL(GLEntry)
#endif
	GL_ENTRYPOINTS_COMMON(GLEntry)
	GL_ENTRYPOINTS_COMMON_OPTIONAL(GLEntry)
	#undef GLEntry

	// Add workarounds for missing procs (GL version too low)
	if ( !glActiveTexture )                glActiveTexture = glActiveTextureARB;
	if ( !glCompressedTexImage2D )         *(void**)&glCompressedTexImage2D = GetGLProc("glCompressedTexImage2DARB");
	if ( !glCompressedTexSubImage2D )      *(void**)&glCompressedTexSubImage2D = GetGLProc("glCompressedTexSubImage2DARB");
	if ( !glMultiDrawArrays )              glMultiDrawArrays = glMultiDrawArraysEXT;
	if ( !glMultiDrawElements )            glMultiDrawElements = glMultiDrawElementsEXT;
	if ( !glBindBuffer )
	{
		*(void**)&glGenBuffers = GetGLProc("glGenBuffersARB");
		*(void**)&glDeleteBuffers = GetGLProc("glDeleteBuffersARB");
		*(void**)&glBindBuffer = GetGLProc("glBindBufferARB");
		*(void**)&glBufferData = GetGLProc("glBufferDataARB");
		*(void**)&glBufferSubData = GetGLProc("glBufferSubDataARB");
		*(void**)&glMapBuffer = GetGLProc("glMapBufferARB");
		*(void**)&glUnmapBuffer = GetGLProc("glUnmapBufferARB");
	}
	if ( !glClipControl )                  *(void**)&glClipControl = GetGLProc("glClipControlEXT"); //GLES
	if ( !glBindVertexArray )
	{
		*(void**)&glIsVertexArray = GetGLProc("glIsVertexArrayAPPLE"); // GL_APPLE_vertex_array_object
		*(void**)&glGenVertexArrays = GetGLProc("glGenVertexArraysAPPLE");
		*(void**)&glDeleteVertexArrays = GetGLProc("glDeleteVertexArraysAPPLE");
		*(void**)&glBindVertexArray = GetGLProc("glBindVertexArrayAPPLE");
	}
	if ( !glFlushMappedBufferRange )      *(void**)&glFlushMappedBufferRange = GetGLProc("glFlushMappedBufferRangeAPPLE"); // GL_APPLE_flush_buffer_range
	if ( !glBindImageTexture )            *(void**)&glBindImageTexture = GetGLProc("glBindImageTextureEXT"); // GL_EXT_shader_image_load_store
	if ( !glMemoryBarrier )               *(void**)&glMemoryBarrier = GetGLProc("glMemoryBarrierEXT"); // GL_EXT_shader_image_load_store
	if ( !glTexBuffer )                   *(void**)&glTexBuffer = GetGLProc("glTexBufferOES"); // GL_OES_texture_buffer
	if ( !glTexBuffer )                   *(void**)&glTexBuffer = GetGLProc("glTexBufferEXT"); // GL_EXT_texture_buffer

	FGLCompat::Install();
	FGLDirectStateAccess::Install();

	// Additional diagnostics
	FGLValidation::Install();

	// Verify procs
	bool Success = true;
	#define GLEntry(type,name) \
	if ( name == nullptr ) \
	{ \
		debugf( NAME_Init, LocalizeErrorTCHAR("MissingFunc"), appFromAnsi(#name), 0); \
		Success = false; \
	}
	GL_ENTRYPOINTS_COMMON(GLEntry)
	#undef GLEntry


	InitializeSuccess = Success;
	return Success;
}

void FOpenGLBase::InitCapabilities( bool Force )
{
	static bool Initialized = false;
	if ( Initialized && !Force )
		return;

	// Get OpenGL version as reported by the context
	glGetIntegerv(GL_MAJOR_VERSION, &MajorVersion);
	glGetIntegerv(GL_MINOR_VERSION, &MinorVersion);
	if ( !MajorVersion )
		glGetError(); // GL < 3.0, absorb error

	// Enumerate all extensions
	Extensions.Empty();
	GLint NumExtensions = 0;
	glGetIntegerv(GL_NUM_EXTENSIONS, &NumExtensions);
	if ( NumExtensions > 0 )
	{
		// GL >= 3.0 extensions parser
		// Get extensions one by one
		PFNGLGETSTRINGIPROC glGetStringi = (PFNGLGETSTRINGIPROC)GetGLProc("glGetStringi");
		if ( glGetStringi == nullptr )
			appErrorf( TEXT("Cannot get glGetStringi proc") );
		for ( INT i=0; i<NumExtensions; i++)
			Extensions.AddItem( (const char*)glGetStringi( GL_EXTENSIONS, i) ); /* FString( const ANSICHAR* AnsiIn); */
	}
	else
	{
		// GL < 3.0 extensions parser
		// Absorb error from previous glGetIntegerv (if any)
		glGetError();

		// Get extensions in a single string
		const char* GLExt = (const char*)glGetString(GL_EXTENSIONS);
		if ( GLExt )
		{
			FString ExtensionsString(GLExt); /* FString( const ANSICHAR* AnsiIn); */
			FString Left, Right;
			const FString SplitToken = TEXT(" ");
			while ( ExtensionsString.Len() > 0 )
			{
				FString* NewExtension;
				// NOTE: UT-v469 uses a stringified split token
				// const TCHAR* - variant needed there
				if ( !ExtensionsString.Split( *SplitToken, &Left, &Right) )
					NewExtension = &ExtensionsString;
				else
				{
					NewExtension = &Left;
					ExchangeArray( ExtensionsString.GetCharArray(), Right.GetCharArray()); // Higor: move Right ==> ExtensionsString
				}
				INT Index = Extensions.AddZeroed();
				ExchangeArray( Extensions(Index).GetCharArray(), NewExtension->GetCharArray()); // Higor: move NewExtension ==> Extensions(Index), empty NewExtension
			}
		}
	}

	// Evaluate necessary extensions
	#define GLExt(name,ext) Supports##name = SupportsExtension(ext);
	GL_EXTENSIONS_COMMON(GLExt)
	#undef GLExt

	// Get driver strings
	if ( !Initialized )
	{
		Vendor   = (const ANSICHAR*)glGetString(GL_VENDOR);
		Renderer = (const ANSICHAR*)glGetString(GL_RENDERER);
		Version  = (const ANSICHAR*)glGetString(GL_VERSION);
		debugf( NAME_Init, TEXT("GL_VENDOR     : %s"), *Vendor);
		debugf( NAME_Init, TEXT("GL_RENDERER   : %s"), *Renderer);
		debugf( NAME_Init, TEXT("GL_VERSION    : %s"), *Version);
	}

	// Ugly way of detecting the GL ES renderers
	bool IsGLES = Version.InStr(TEXT("OpenGL ES")) != INDEX_NONE;
	bool IsGLES3 = Version.InStr(TEXT("OpenGL ES 3")) != INDEX_NONE;

	//
	// Evaluate what functionality needs to be manually enabled
	//
	/* GLSL based render paths inherently support LOD bias */
	if ( !SupportsLODBias ) SupportsLODBias = MajorVersion >= 3;
	/* GLES does not advertise ARB_vertex_buffer_object */
	if ( !SupportsVBO ) SupportsVBO = (glBindBuffer != nullptr);
	/* GLES does not advertise ARB_uniform_buffer_object */
	if ( !SupportsUBO ) SupportsUBO = (glBindBufferRange != nullptr); 
	/* GLES does not advertise ARB_vertex_array_object, GL may advertise APPLE_vertex_array_object */
	if ( !SupportsVAO ) SupportsVAO = (glBindVertexArray != nullptr);
	/* GLES does not advertise ARB_sampler_objects */
	if ( !SupportsSamplerObjects ) SupportsSamplerObjects = (glBindSampler != nullptr);
	/* GLES does not advertise ARB_framebuffer_object */
	if ( !SupportsFramebuffer ) SupportsFramebuffer = (glBindFramebuffer != nullptr);
	/* GLES does not advertise EXT_framebuffer_blit */
	if ( !SupportsFramebufferBlit ) SupportsFramebufferBlit = (glBlitFramebuffer != nullptr);
	/* GLES does not advertise ARB_framebuffer_multisample */
	if ( !SupportsFramebufferMultisampling ) SupportsFramebufferMultisampling = (glRenderbufferStorageMultisample != nullptr);
	/* GL 4.6 Core extension */
	if ( !SupportsAnisotropy ) SupportsAnisotropy = !!SupportsExtension(TEXT("GL_ARB_texture_filter_anisotropic"));
	/* GLES does not advertise ARB_texture_storage */
	if ( !SupportsTextureStorage ) SupportsTextureStorage = (glTexStorage2D) && (glTexStorage3D); 
	/* GLES does not advertise ARB_texture_storage_multisample */
	if ( !SupportsTextureStorageMultisample ) SupportsTextureStorageMultisample = (glTexStorage2DMultisample) && (glTexStorage3DMultisample); 
	/* GLES uses a per-component limited swizzle, not advertised since ES 3.0 */
	if ( !SupportsTextureSwizzle ) SupportsTextureSwizzle = IsGLES3 || SupportsExtension(TEXT("GL_EXT_texture_swizzle")); 
	/* GLES does not advertise ARB_invalidate_subdata */
	if ( !SupportsDataInvalidation ) SupportsDataInvalidation = (glInvalidateFramebuffer && glInvalidateTexImage); 
	/* GLES uses GL_OES_image_copy */
	if ( !SupportsImageCopy ) SupportsImageCopy = (glCopyImageSubData != nullptr);
	/* GLES (research this!) */
	if ( !SupportsClipControl ) SupportsClipControl = (glClipControl != nullptr);
	/* GLES uses GL_OES_texture_buffer, GL may advertise GL_EXT_texture_buffer_object (do not check proc, RPI4 has bug)*/
	if ( !SupportsTBO ) SupportsTBO = SupportsExtension(TEXT("GL_OES_texture_buffer")) || SupportsExtension(TEXT("GL_EXT_texture_buffer"));
	/* GLES does not advertise ARB_compute_shader */
	if ( !SupportsComputeShader ) SupportsComputeShader = (glDispatchCompute != nullptr);
	/* GLES does not advertise ARB_shader_image_load_store */
	if ( !SupportsImageLoadStore ) SupportsImageLoadStore = (glBindImageTexture != nullptr);
	/* GL Core 3.0 and higher does not advertise gl_ClipDistance */
	if ( !SupportsClipCullDistance ) SupportsClipCullDistance = !IsGLES && (MajorVersion >= 3);

	//
	// Quirks
	//
	bool Intel = (Vendor == TEXT("Intel"));
	bool ATI   = (Vendor == TEXT("ATI Technologies Inc."));

	if ( Intel )
	{
		FString Str = Version;

		INT VersionNumber[4];
		VersionNumber[3] = ExtractLastNumber(Str);
		VersionNumber[2] = ExtractLastNumber(Str);
		VersionNumber[1] = ExtractLastNumber(Str);
		VersionNumber[0] = ExtractLastNumber(Str);

		// https://github.com/IGCIT/Intel-GPU-Community-Issue-Tracker-IGCIT/issues/877
		// Fixed in 32.0.101.8626
		if ( VersionNumber[0] < 32 || VersionNumber[3] < 8626 )
		{
			debugf(NAME_Init, TEXT("OpenGL: Limiting GL_INTEL_framebuffer_CMAA due to Intel driver bug, update to version 32.0.101.8626 or higher to solve"));
			Quirks.IntelCMAA_Broken16Bit = true;
			Quirks.IntelCMAA_ErrorSpam = true;
		}

		if ( IsGLES )
		{
			if ( SupportsClipCullDistance )
			{
				debugf(NAME_Init, TEXT("OpenGL: Disabling GL_EXT_clip_cull_distance due to Intel driver bug"));
				SupportsClipCullDistance = false;
			}
			if ( SupportsPersistentMapping )
			{
				debugf(NAME_Init, TEXT("OpenGL: Disabling GL_EXT_buffer_storage due to Intel driver bug"));
				SupportsPersistentMapping = false;
			}
		}
	}

	if ( ATI && IsGLES3 )
	{
		if ( SupportsClipCullDistance )
		{
			debugf(NAME_Init, TEXT("OpenGL: Disabling GL_EXT_clip_cull_distance due to AMD driver bug"));
			SupportsClipCullDistance = false;
		}
	}

	GLint ViewportDims[2];
	glGetIntegerv( GL_MAX_VIEWPORT_DIMS                    , ViewportDims);
	MaxViewportWidth  = ViewportDims[0];
	MaxViewportHeight = ViewportDims[1];
	glGetIntegerv( GL_MAX_TEXTURE_SIZE                     , &MaxTextureSize);
	glGetIntegerv( GL_MAX_ARRAY_TEXTURE_LAYERS             , &MaxArrayTextureLayers);
	glGetIntegerv( GL_MAX_TEXTURE_IMAGE_UNITS_ARB          , &MaxTextureImageUnits);
	if ( SupportsAnisotropy )
		glGetIntegerv( GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT   , &MaxAnisotropy);
	if ( SupportsFramebufferMultisampling )
		glGetIntegerv( GL_MAX_SAMPLES_EXT                  , &MaxFramebufferSamples);
	if ( SupportsUBO )
	{
		// Note: UNIFORM_BLOCKS is guaranteed to be at least 12
		glGetIntegerv( GL_MAX_UNIFORM_BLOCK_SIZE           , &MaxUniformBlockSize);
		glGetIntegerv( GL_MAX_VERTEX_UNIFORM_BLOCKS        , &MaxVertexUniformBlocks);
		glGetIntegerv( GL_MAX_FRAGMENT_UNIFORM_BLOCKS      , &MaxFragmentUniformBlocks);
		glGetIntegerv( GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT  , &UniformBufferOffsetAlignment);
	}
	if ( SupportsTBO )
		glGetIntegerv( GL_MAX_TEXTURE_BUFFER_SIZE          , &MaxTextureBufferSize);

	// Pre-populate texture format lists (with compression enabled, may be changed by the renderer)
	FTextureFormatInfo::Init( true );

	if ( MaxTextureSize != 0 )
	{
		if ( !Initialized )
		{
			debugf( NAME_Init, TEXT("OpenGL: Texture capabilities: [%s]"),
				*	FeatureInt(MaxTextureSize,TEXT("MaxSize"),
					FeatureInt(MaxArrayTextureLayers,TEXT("MaxLayers"),
					FeatureInt(MaxAnisotropy,TEXT("MaxAnisotropy"),
					Feature(SupportsDataInvalidation,TEXT("Invalidation"),
					Feature(SupportsTextureStorage,TEXT("Inmutable Storage"),
					Feature(SupportsTextureSwizzle,TEXT("Swizzle")))
				)))));

			if ( SupportsFramebuffer )
			debugf( NAME_Init, TEXT("OpenGL: Framebuffer capabilities: [%s]"),
				*	Feature(SupportsFramebufferBlit,TEXT("Blit"),
					Feature(SupportsFramebufferMultisampling,TEXT("Multisample"),
					Feature(SupportsDataInvalidation,TEXT("Invalidation"))
				)));

			if ( SupportsUBO)
				debugf( NAME_Init, TEXT("OpenGL: Uniform capabilities: [BlockSize=%i] [Vert=%i] [Frag=%i] [Align=%i]"),
				MaxUniformBlockSize, MaxVertexUniformBlocks, MaxFragmentUniformBlocks, UniformBufferOffsetAlignment);

			if ( SupportsComputeShader )
				debugf( NAME_Init, TEXT("OpenGL: Compute Shader"));

			Initialized = true;
		}
	}
	else
		Initialized = false;
	// Call glGetError in case we have a missing instruction?
}

void FOpenGLBase::InitInterfaces()
{
	// Select Texture Storage Mode
	InternalSetTextureStorage = SupportsDirectStateAccess ? InternalSetTextureStorage_Inmutable_DSA :
	                            SupportsTextureStorage    ? InternalSetTextureStorage_Inmutable     :
	                                                        InternalSetTextureStorage_Mutable;

	// Select Texture Data modes
	InternalSetTextureData = SupportsDirectStateAccess ? InternalSetTextureData_DSA :
	                                                     InternalSetTextureData_Base;
	InternalSetCompressedTextureData = SupportsDirectStateAccess ? InternalSetCompressedTextureData_DSA :
	                                                               InternalSetCompressedTextureData_Base;

	// Select Texture Filters Mode
	InternalSetTextureFilters = SupportsDirectStateAccess ? InternalSetTextureFilters_DSA :
	                                                        InternalSetTextureFilters_Base;
}

static void APIENTRY InternalDebugCallback
(
	GLenum source,
	GLenum type,
	GLuint id,
	GLenum severity,
	GLsizei length,
	const GLchar* message,
	const void* userParam
)
{
	FString Msg(message);
	debugf(NAME_DevGraphics, *Msg);
}

void FOpenGLBase::InstallDebugCallback()
{
	if ( !FOpenGLBase::glDebugMessageCallback )
	{
		debugf(NAME_Init, TEXT("Unable to install OpenGL debug callback"));
		return;
	}

	FOpenGLBase::glEnable(GL_DEBUG_OUTPUT);
	FOpenGLBase::glDebugMessageCallback(&InternalDebugCallback, nullptr);
	debugf(NAME_Init, TEXT("Installed OpenGL debug callback"));
}

FOpenGLBase::FOpenGLBase( void* InWindow )
{
	Window = InWindow;
	Context = CreateContext(InWindow);
	if ( !Context )
		appFailAssert("Unable to create new OpenGL context", __FILE__, __LINE__);
	ContextBindings = (void*)new FContextBindings;

	Instances.AddItem(this);
	SetCurrentInstance(this);

	// If this is a debug context, install the debug callback
	GLint ContextFlags = 0;
	glGetIntegerv(GL_CONTEXT_FLAGS, &ContextFlags);
	glGetError(); // Gallium glon12 reports an error here
	if ( ContextFlags & GL_CONTEXT_FLAG_DEBUG_BIT )
	{
		debugf(NAME_Init, TEXT("Created a debug OpenGL context"));
		InstallDebugCallback();
	}
}

FOpenGLBase::~FOpenGLBase()
{
	if ( Context )
	{
		glFinish();
		DeleteContext(Context);
		Context = nullptr;
	}

	if ( ContextBindings )
	{
		delete ((FContextBindings*)ContextBindings);
		ContextBindings = nullptr;
	}

#if WIN32
	HDC DC = GetDC((HWND)Window);
	if ( DC )
		ReleaseDC((HWND)Window, DC);
#endif

	if ( ActiveInstance == this )
		SetCurrentInstance(nullptr);
	Instances.RemoveItem(this);
}


/*-----------------------------------------------------------------------------
	State Control.
-----------------------------------------------------------------------------*/

void FOpenGLBase::SetColorCorrection( FLOAT Brightness )
{
	UsingColorCorrection = 1;

	FLOAT Gamma = 1.05f - Brightness * 0.25f; // Higor: emulate gammaramp look
	ColorCorrection = FPlane( Gamma, Gamma, Gamma, Brightness);
}

void FOpenGLBase::SetColorCorrection( FLOAT Brightness, FLOAT GammaOffsetRed, FLOAT GammaOffsetBlue, FLOAT GammaOffsetGreen )
{
	if ( (Brightness == 1.0f) && (GammaOffsetRed == 0.f) && (GammaOffsetBlue == 0.f) && (GammaOffsetGreen == 0.f) )
		UsingColorCorrection = 0;
	else
		UsingColorCorrection = 1;

	FLOAT GammaRed = (GammaOffsetRed + 2.0f) > 0.f ? 1 / (GammaOffsetRed + 1.0f) : 1.f;
	FLOAT GammaGreen = (GammaOffsetGreen + 2.0f) > 0.f ? 1 / (GammaOffsetGreen + 1.0f) : 1.f;
	FLOAT GammaBlue = (GammaOffsetBlue + 2.0f) > 0.f ? 1 / (GammaOffsetBlue + 1.0f) : 1.f;
	ColorCorrection = FPlane( GammaRed, GammaGreen, GammaBlue, Brightness);
}


// MMOpenGL: gamma curve only, as the Vulkan and D3D11 renderers do
// by default (GammaMode=Vulkan): brightness moves the curve instead of
// scaling the picture.
// Lift: the brightness the OpenGL mode adds to the middle tones (1: none).
void FOpenGLBase::SetColorCorrectionPow( FLOAT InvRed, FLOAT InvGreen, FLOAT InvBlue, FLOAT Lift )
{
	UsingColorCorrection = (InvRed != 1.0f) || (InvGreen != 1.0f) || (InvBlue != 1.0f) || (Lift != 1.0f);
	ColorCorrection = FPlane( InvRed, InvGreen, InvBlue, Lift);
}


/*-----------------------------------------------------------------------------
	Generic abstraction layer
-----------------------------------------------------------------------------*/

//
// Texture storage allocator
// NOTE: Does not validate levels!
//
void FOpenGLBase::SetTextureStorage( FOpenGLTexture& Texture, const FTextureFormatInfo& Format, GLsizei Width, GLsizei Height, GLsizei Depth, GLsizei Levels )
{
	// This render device treats all Texture storage as inmutable
	if ( Texture.Allocated )
		return;

	Texture.USize  = (GLushort)Width;
	Texture.VSize  = (GLushort)Height;
	Texture.WSize  = (GLushort)Max(Depth,1);
	Texture.Format = Format.InternalFormat;
	Texture.Compressed = Format.Compressed;
	Texture.BaseLevel = 0;
	Texture.MaxLevel  = Levels-1;
	InternalSetTextureStorage(Texture, Format);
	Texture.Allocated = true;
}

//
// Upload Texture data
//
void FOpenGLBase::SetTextureData( FOpenGLTexture& Texture, const FTextureFormatInfo& Format, GLint Level, GLint Width, GLint Height, GLint Layer, void* TextureData, GLsizei TextureBytes )
{
	if ( Format.Compressed )
		InternalSetCompressedTextureData(Texture, Format, Level, Width, Height, Layer, TextureData, TextureBytes);
	else
		InternalSetTextureData(Texture, Format, Level, Width, Height, Layer, TextureData);
}

//
// Apply standard texture filters
//
void FOpenGLBase::SetTextureFilters( FOpenGLTexture& Texture, bool Nearest )
{
	Texture.MagNearest = Nearest;
	InternalSetTextureFilters(Texture, Nearest);
}

//
// Mipmap autogeneration
//
bool FOpenGLBase::GenerateTextureMipmaps( FOpenGLTexture& Texture )
{
	if ( glGenerateMipmap )
		glGenerateMipmap(Texture.Target);
	else
		return false;
	return true;
}

#define CASE(t) case t: return TEXT(#t)

const TCHAR* FOpenGLBase::GetTextureTargetString( GLenum Target )
{
	switch (Target)
	{
		CASE(GL_TEXTURE_1D);
		CASE(GL_TEXTURE_2D);
		CASE(GL_TEXTURE_3D);
		CASE(GL_TEXTURE_2D_ARRAY);
	}
	return TEXT("UNKNOWN");
}


//
// Generic OpenGL buffer
//
bool FOpenGLBase::CreateMutable(FOpenGLBuffer& Buffer, GLsizeiptr InSize, const void* InData, GLenum InUsage )
{
	GL_DEV_CHECK(!Buffer.Buffer);
	if ( !Buffer.Buffer )
	{
		CreateBuffer(Buffer.Buffer, InSize, InData, InUsage);
		Buffer.Size = InSize;
		Buffer.Usage = InUsage;
		if ( Buffer.Buffer )
			return true;
	}

	return false;
}

bool FOpenGLBase::CreateInmutable(FOpenGLBuffer& Buffer, GLsizeiptr InSize, const void* InData, GLbitfield InFlags )
{
	GL_DEV_CHECK(!Buffer.Buffer);
	GL_DEV_CHECK(SupportsPersistentMapping);
	if ( !Buffer.Buffer )
	{
		CreateInmutableBuffer(Buffer.Buffer, InSize, InData, InFlags);
		Buffer.Size = InSize;
		Buffer.Flags = InFlags;
		if ( Buffer.Buffer )
			return true;
	}
	return false;
}

bool FOpenGLBase::Delete( FOpenGLBuffer& Buffer )
{
	if ( Buffer.Buffer )
	{
		// TODO: Check mapped?
		DeleteBuffer(Buffer.Buffer);
		return true;
	}
	return false;
}

//
// Indirect dispatch container
//
bool FOpenGLBase::Create( FOpenGLBufferIndirect& Indirect )
{
	GL_DEV_CHECK(SupportsComputeShader);
	GL_DEV_CHECK(!Indirect.Buffer);
	if ( !Indirect.Buffer )
	{
		CreateBuffer( Indirect.Buffer, Indirect.Size, nullptr, Indirect.Usage );
		if ( Indirect.Buffer )
			return true;
	}
	return false;
}

bool FOpenGLBase::Delete( FOpenGLBufferIndirect& Indirect )
{
	if ( Indirect.Buffer )
	{
		DeleteBuffer( Indirect.Buffer );
		return true;
	}
	return false;
}


//
// Shader compiler
//
GLuint FOpenGLBase::CompileShader( GLenum Target, const ANSICHAR* Source, bool bAllowFail )
{
	guard(FOpenGLBase::CompileShader);

	GLuint NewShader = glCreateShader(Target);
	glShaderSource(NewShader, 1, &Source, nullptr);
	glCompileShader(NewShader);

	GLint Result;
	glGetShaderiv(NewShader, GL_COMPILE_STATUS, &Result);
	if ( !Result )
	{
		glGetShaderiv(NewShader, GL_INFO_LOG_LENGTH, &Result);
		TArray<ANSICHAR> AnsiText(Result);
		glGetShaderInfoLog(NewShader, Result, &Result, &AnsiText(0));
		glDeleteShader(NewShader);
		NewShader = 0;

		FString Reason(AnsiText.GetData() ? &AnsiText(0) : "Unknown error");
		if ( Reason.InStr(TEXT("Supported versions are:")) >= 0 )
			Reason += TEXT("\n")
			          TEXT("If you're using Mesa3D graphics driver, you may need to manually enable a higher OpenGL feature level.\n")
			          TEXT("To do so, try setting the following environment variable: MESA_GL_VERSION_OVERRIDE=4.5\n");

		FString Error = FString::Printf(TEXT("Unable to compile shader: %s\n%s"), *Reason, appFromAnsi(Source));
		if ( bAllowFail )
			debugf(NAME_DevGraphics, *Error);
		else
			appErrorf(*Error);
	}

	return NewShader;
	unguard;
}


const TCHAR* FOpenGLBase::GetGLError()
{
	static TCHAR UnknownError[64];

	GLenum Error = FOpenGLBase::glGetError();
	if ( Error != GL_NO_ERROR )
	{
		switch (Error)
		{
			case GL_INVALID_ENUM:                  return TEXT("GL_INVALID_ENUM");
			case GL_INVALID_VALUE:                 return TEXT("GL_INVALID_VALUE");
			case GL_INVALID_OPERATION:             return TEXT("GL_INVALID_OPERATION");
			case GL_STACK_OVERFLOW:                return TEXT("GL_STACK_OVERFLOW");
			case GL_STACK_UNDERFLOW:               return TEXT("GL_STACK_UNDERFLOW");
			case GL_OUT_OF_MEMORY:                 return TEXT("GL_OUT_OF_MEMORY");
			case GL_INVALID_FRAMEBUFFER_OPERATION: return TEXT("GL_INVALID_FRAMEBUFFER_OPERATION");
			default:
				appSprintf(UnknownError, TEXT("UNKNOWN 0x%08X"), Error);
				return UnknownError;
		}
	}
	return nullptr;
}

INT FOpenGLBase::FlushGLErrors()
{
	INT ErrorCount = 0;

	const TCHAR* Error;
	while ( (Error=GetGLError()) != nullptr )
	{
		ErrorCount++;
		if ( ErrorCount >= 100 )
			appErrorf(TEXT("glGetError infinite loop: %s"), Error);
	}
	return ErrorCount;
}


/*-----------------------------------------------------------------------------
	OpenGLBase Interface
-----------------------------------------------------------------------------*/

/*static GLenum GetTextureBindingParameter( GLenum Target)
{
	switch ( Target )
	{
	case GL_TEXTURE_2D:
		return GL_TEXTURE_BINDING_2D;
	case GL_TEXTURE_3D:
		return GL_TEXTURE_BINDING_3D;
	case GL_TEXTURE_2D_ARRAY:
		return GL_TEXTURE_BINDING_2D_ARRAY;
	default:
		return 0;
	}
}*/

void FOpenGLBase::Reset()
{
	guard(FOpenGLBase::Reset);

	// Set default state
	glEnable(GL_DEPTH_TEST);
	glDepthMask(GL_TRUE);
	glDepthFunc(GL_LEQUAL);
	glPolygonOffset(-1.0f, -1.0f);
	glBlendFunc(GL_ONE, GL_ZERO);
	glDisable(GL_BLEND);

	// Verify Texture bindings and reset texture unit.
	TextureUnits.UnbindAll();

	// Reset viewport parameters.
	ViewportInfo = FViewportInfo{0,0,0,0};

	// One time setup.
	InitFramebufferCaps();
	InitCompute();

	unguard;
}

void FOpenGLBase::DestroyObjects( bool bDestroyGlobals )
{
	guard(FOpenGLBase::DestroyObjects);

	if ( bDestroyGlobals )
		ExitCompute();

	unguard;
}


//
// Viewport size handling
//
void FOpenGLBase::SetViewport( GLint NewX, GLint NewY, GLsizei NewXL, GLsizei NewYL )
{
	if ( ViewportInfo.ForceSet || ViewportInfo.X != NewX || ViewportInfo.Y != NewY || ViewportInfo.XL != NewXL || ViewportInfo.YL != NewYL )
	{
		ViewportInfo.X  = NewX;
		ViewportInfo.Y  = NewY;
		ViewportInfo.XL = NewXL;
		ViewportInfo.YL = NewYL;
		glViewport( NewX, NewY, NewXL, NewYL);
		ViewportInfo.ForceSet = 0;
	}
}

void FOpenGLBase::BindBufferBase( GLenum Target, GLuint Index, GLuint Buffer )
{
	GL_DEV_CHECK(Index < ARRAY_COUNT(IndexedBufferTargets));
	if ( IndexedBufferTargets[Index] != Buffer )
	{
		IndexedBufferTargets[Index] = Buffer;
		glBindBufferBase(Target, Index, Buffer);
	}
}

/*-----------------------------------------------------------------------------
	Internal Texture Storage implementations.
-----------------------------------------------------------------------------*/

static void InternalSetTextureStorage_Mutable( FOpenGLTexture& Texture, const FTextureFormatInfo& Format )
{
	GLsizei USize = Texture.USize;
	GLsizei VSize = Texture.VSize;
	GLsizei WSize = Texture.WSize;
	for ( GLuint Level=0; Level<=Texture.MaxLevel; Level++)
	{
		USize = Max<GLsizei>(USize, 1);
		VSize = Max<GLsizei>(VSize, 1);
		WSize = Max<GLsizei>(WSize, 1);
		switch ( Texture.Target )
		{
		case (GL_TEXTURE_2D):
			if ( Format.Compressed )
				FOpenGLBase::glCompressedTexImage2D(Texture.Target, Level, Format.InternalFormat, USize, VSize, 0, Format.GetTextureBytes(USize,VSize), nullptr);
			else
				FOpenGLBase::glTexImage2D(Texture.Target, Level, Format.InternalFormat, USize, VSize, 0, Format.SourceFormat, Format.Type, nullptr);
			break;
		case (GL_TEXTURE_3D):
		case (GL_TEXTURE_2D_ARRAY):
			if ( Format.Compressed )
				FOpenGLBase::glCompressedTexImage3D(Texture.Target, Level, Format.InternalFormat, USize, VSize, WSize, 0, Format.GetTextureBytes(USize,VSize), nullptr);
			else
				FOpenGLBase::glTexImage3D(Texture.Target, Level, Format.InternalFormat, USize, VSize, WSize, 0, Format.SourceFormat, Format.Type, nullptr);
			break;
		default:
			return;
		}
		USize >>= 1;
		VSize >>= 1;
		if ( Texture.Target != GL_TEXTURE_2D_ARRAY )
			WSize >>= 1;
	}
	FOpenGLBase::glTexParameteri(Texture.Target, GL_TEXTURE_BASE_LEVEL, 0);
	FOpenGLBase::glTexParameteri(Texture.Target, GL_TEXTURE_MAX_LEVEL , Texture.MaxLevel); //AMD drivers require this
}

static void InternalSetTextureStorage_Inmutable( FOpenGLTexture& Texture, const FTextureFormatInfo& Format )
{
	switch ( Texture.Target )
	{
	case (GL_TEXTURE_2D):
	case (GL_TEXTURE_CUBE_MAP):
		FOpenGLBase::glTexStorage2D(Texture.Target, Texture.MaxLevel+1, Format.InternalFormat, Texture.USize, Texture.VSize);
		break;
	case (GL_TEXTURE_3D):
	case (GL_TEXTURE_2D_ARRAY):
		FOpenGLBase::glTexStorage3D(Texture.Target, Texture.MaxLevel+1, Format.InternalFormat, Texture.USize, Texture.VSize, Texture.WSize);
		break;
	default:
		return;
	}
	FOpenGLBase::glTexParameteri(Texture.Target, GL_TEXTURE_BASE_LEVEL, 0);
	FOpenGLBase::glTexParameteri(Texture.Target, GL_TEXTURE_MAX_LEVEL , Texture.MaxLevel); //AMD drivers require this
	Texture.InmutableFormat = true;
}

static void InternalSetTextureStorage_Inmutable_DSA( FOpenGLTexture& Texture, const FTextureFormatInfo& Format )
{
	switch ( Texture.Target )
	{
	case (GL_TEXTURE_2D):
	case (GL_TEXTURE_CUBE_MAP):
		FOpenGLBase::glTextureStorage2D(Texture.Texture, Texture.MaxLevel+1, Format.InternalFormat, Texture.USize, Texture.VSize);
		break;
	case (GL_TEXTURE_3D):
	case (GL_TEXTURE_2D_ARRAY):
		FOpenGLBase::glTextureStorage3D(Texture.Texture, Texture.MaxLevel+1, Format.InternalFormat, Texture.USize, Texture.VSize, Texture.WSize);
		break;
	default:
		return;
	}
	FOpenGLBase::glTextureParameteri(Texture.Texture, GL_TEXTURE_BASE_LEVEL, 0);
	FOpenGLBase::glTextureParameteri(Texture.Texture, GL_TEXTURE_MAX_LEVEL , Texture.MaxLevel); //AMD drivers require this
	Texture.InmutableFormat = true;
}

/*-----------------------------------------------------------------------------
	Internal Texture Data implementations.
-----------------------------------------------------------------------------*/

static void InternalSetTextureData_Base( FOpenGLTexture& Texture, const FTextureFormatInfo& Format, GLint Level, GLint Width, GLint Height, GLint Layer, void* TextureData )
{
	if ( Texture.Target == GL_TEXTURE_2D_ARRAY )
		FOpenGLBase::glTexSubImage3D(Texture.Target, Level, 0, 0, Layer, Width, Height, 1, Format.SourceFormat, Format.Type, TextureData);
	else
		FOpenGLBase::glTexSubImage2D(Texture.Target, Level, 0, 0, Width, Height, Format.SourceFormat, Format.Type, TextureData);
}

static void InternalSetTextureData_DSA( FOpenGLTexture& Texture, const FTextureFormatInfo& Format, GLint Level, GLint Width, GLint Height, GLint Layer, void* TextureData )
{
	if ( Texture.Target == GL_TEXTURE_2D_ARRAY )
		FOpenGLBase::glTextureSubImage3D(Texture.Texture, Level, 0, 0, Layer, Width, Height, 1, Format.SourceFormat, Format.Type, TextureData);
	else
		FOpenGLBase::glTextureSubImage2D(Texture.Texture, Level, 0, 0, Width, Height, Format.SourceFormat, Format.Type, TextureData);
}

static void InternalSetCompressedTextureData_Base( FOpenGLTexture& Texture, const FTextureFormatInfo& Format, GLint Level, GLint Width, GLint Height, GLint Layer, void* TextureData, GLsizei TextureBytes )
{
	if ( Texture.Target == GL_TEXTURE_2D_ARRAY )
		FOpenGLBase::glCompressedTexSubImage3D(Texture.Target, Level, 0, 0, Layer, Width, Height, 1, Format.InternalFormat, TextureBytes, TextureData);
	else
		FOpenGLBase::glCompressedTexSubImage2D(Texture.Target, Level, 0, 0, Width, Height, Format.InternalFormat, TextureBytes, TextureData);
}

static void InternalSetCompressedTextureData_DSA( FOpenGLTexture& Texture, const FTextureFormatInfo& Format, GLint Level, GLint Width, GLint Height, GLint Layer, void* TextureData, GLsizei TextureBytes )
{
	if ( Texture.Target == GL_TEXTURE_2D_ARRAY )
		FOpenGLBase::glCompressedTextureSubImage3D(Texture.Texture, Level, 0, 0, Layer, Width, Height, 1, Format.InternalFormat, TextureBytes, TextureData);
	else
		FOpenGLBase::glCompressedTextureSubImage2D(Texture.Texture, Level, 0, 0, Width, Height, Format.InternalFormat, TextureBytes, TextureData);
}


/*-----------------------------------------------------------------------------
	Internal Texture Filter implementations.
-----------------------------------------------------------------------------*/

static void InternalSetTextureFilters_Base( FOpenGLTexture& Texture, bool Nearest )
{
	const bool UseTrilinear = true;
	FOpenGLBase::glTexParameteri(Texture.Target, GL_TEXTURE_MIN_FILTER, FGL::GetMinificationFilter(Nearest, UseTrilinear));
	FOpenGLBase::glTexParameteri(Texture.Target, GL_TEXTURE_MAG_FILTER, FGL::GetMagnificationFilter(Nearest));
	if ( FOpenGLBase::GetAnisotropy() )
	{
		FLOAT Anisotropy = Nearest ? 1.0f : (FLOAT)FOpenGLBase::GetAnisotropy();
		FOpenGLBase::glTexParameterf(Texture.Target, GL_TEXTURE_MAX_ANISOTROPY_EXT, Anisotropy);
	}
}

static void InternalSetTextureFilters_DSA( FOpenGLTexture& Texture, bool Nearest )
{
	const bool UseTrilinear = true;
	FOpenGLBase::glTextureParameteri(Texture.Texture, GL_TEXTURE_MIN_FILTER, FGL::GetMinificationFilter(Nearest, UseTrilinear));
	FOpenGLBase::glTextureParameteri(Texture.Texture, GL_TEXTURE_MAG_FILTER, FGL::GetMagnificationFilter(Nearest));
	if ( FOpenGLBase::GetAnisotropy() )
	{
		FLOAT Anisotropy = Nearest ? 1.0f : (FLOAT)FOpenGLBase::GetAnisotropy();
		FOpenGLBase::glTextureParameterf(Texture.Texture, GL_TEXTURE_MAX_ANISOTROPY_EXT, Anisotropy);
	}
}
