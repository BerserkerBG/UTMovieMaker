/*=============================================================================
	FOpenGLBuffer.h: High level OpenGL buffe object information.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

#ifndef _INC_GL_BUFFER
#define _INC_GL_BUFFER

//
// Buffer object base structure
//
struct FOpenGLBufferBase
{
	GLuint Buffer;

	~FOpenGLBufferBase();

	operator bool() const;
};

//
// Generic Buffer object
//
struct FOpenGLBuffer : public FOpenGLBufferBase
{
	GLsizeiptr Size;
	GLenum     Usage; // If mutable, expected usage during allocation
	GLbitfield Flags; // If inmutable, flags used to allocate storage
	void*      Mapped;

	bool Inmutable() const;
};

//
// Specialized Buffer object for dispatch indirect
//
struct FOpenGLBufferIndirect : public FOpenGLBufferBase
{
	static constexpr GLsizeiptr Size   = sizeof(GLuint) * 3; // 12 bytes
	static constexpr GLenum     Usage  = GL_DYNAMIC_COPY;    // Highly malleable, data always lives in the GPU
	static constexpr GLbitfield Flags  = 0;                  // Do not interact with system
	static constexpr void*      Mapped = nullptr;            // Never map
};


/*-----------------------------------------------------------------------------
	FOpenGLBufferBase.
-----------------------------------------------------------------------------*/

inline FOpenGLBufferBase::~FOpenGLBufferBase()
{
	if ( Buffer )
	{
		GWarn->Logf(NAME_DevGraphics, TEXT("FOpenGLBufferBase leaked buffer %i"), Buffer);
		Buffer = 0;
	}
}

inline FOpenGLBufferBase::operator bool() const
{
	return Buffer != 0;
}


/*-----------------------------------------------------------------------------
	FOpenGLBuffer.
-----------------------------------------------------------------------------*/

inline bool FOpenGLBuffer::Inmutable() const
{
	return Flags != 0;
}

#endif
