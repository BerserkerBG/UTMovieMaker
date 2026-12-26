/*=============================================================================
	OpenGL_UBO.h: Structures used in GLSL uniforms.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

static_assert(!(sizeof(glm::mat4) & 15), "Bad uniform element struct size");
static_assert(!(sizeof(FPlane) & 15), "Bad uniform element struct size");

#define DECLARE_GL_BUFFER(index)                 \
	static constexpr GLint UniformIndex = index; \
	static GLuint Buffer;

//
// Template padding
//
template <class T> class TPad16 : public T
{
	BYTE _Pad[ 16 - sizeof(T)&15 ];

public:
	TPad16<T>()
	{}

	TPad16<T>( const T& Other)
		: T(Other)
	{}
};

//
// SetSceneNode parameters.
//
struct FGlobalRender_UBO
{
	DECLARE_GL_BUFFER(0);

	glm::mat4 ProjectionMatrix; // Transform 3D vertex to View Space
	glm::mat4 ModelViewMatrix;
	FPlane    TileVector;       // DrawTile transformation parameters
	FPlane    WorldCoordsOrigin;// VBO transform, viewer origin
	FPlane    WorldCoordsXAxis; // VBO transform, X axis
	FPlane    WorldCoordsYAxis; // VBO transform, Y axis
	FPlane    WorldCoordsZAxis; // VBO transform, Z axis
	FPlane    ColorCorrection;  // Transform fragment color using these parameters.
	FLOAT     LightMapFactor;   // Blend factor for lightmaps (2 if OneXBlending, 4 otherwise)
	FLOAT     Padding0[3];
	// MMOpenGL
	FPlane    GradeA;           // grade: exposure (stops), contrast, saturation, on
	FPlane    GradeB;           // grade: white balance R, G, B, -
	FPlane    GradeC;           // grade: -, -, vibrance, -
	FPlane    WireColor;        // flat colour override; w selects the mode (see the shader writer)
	FPlane    WireLook[8];      // what a wireframe's surfaces go by (MM_Wire.cpp)

	static const ANSICHAR* GLSL_Struct();
	static constexpr GLsizeiptr GLSL_Size();
	void BufferAll();
};

//
// Static BSP parameters.
//
struct FStaticBsp_UBO
{
	DECLARE_GL_BUFFER(1);

	struct FBufferData
	{
		FGL::FTexturePan WavyPan;
		GLfloat TimeSeconds;
		DWORD NeedsUpdate; // Doubles as padding

		FPlane                   ZoneAmbientPlane[64]; // Vector color, used in shader
		TPad16<FGL::FTexturePan> ZoneAutoPan[64];      // UV pan offset for surfaces with auto-pan flags
	} BufferData;

	FColor ZoneAmbientColor[64]; // Packed color, used for early testing
	INT NodeCount;
	INT VertexCount;

	static const ANSICHAR* GLSL_Struct();
	static constexpr GLsizeiptr GLSL_Size();
	void BufferAll();
};

//
// Texture parameters
// Note: this is a variable sized buffer.
//
struct FTextureParams_UBO
{
	DECLARE_GL_BUFFER(2);

	struct FElement
	{
		FLOAT              Scale;
		FLOAT              _unused[2];
		FLOAT              BindlessID;
	};
	static_assert( sizeof(FElement)==16, "FTextureParams_UBO::FElement must be 16 bytes");

	UBOOL            PendingUpdate;
	TArray<FElement> Elements;

	static const ANSICHAR* GLSL_Struct();
	void BufferSingleElement( INT ElementIndex);
	void BufferElements();
};

//
// Collects sets of inmutable scale values for Complex Surface drawing
//
struct FComplexSurfaceScale_UBO
{
	DECLARE_GL_BUFFER(3);

	typedef FGL::FcsTextureScale FElement;
	static_assert( sizeof(FElement)==16, "FComplexSurfaceScale_UBO::FElement must be 16 bytes");

	UBOOL            PendingUpdate;
	TArray<FElement> Elements;

	static const ANSICHAR* GLSL_Struct();
	static INT ArraySize();

	void BufferElements();
};

//
// Used to store lightmap parameters into a Buffer Texture
//
struct FLightMapParams_TBO
{
	FOpenGLBuffer Buffer;

	struct StaticData
	{
		FGL::FTextureUVPan Regular[65536];
		FGL::FTextureUVPan Atlased[65536];
	};
	static_assert( sizeof(StaticData)==2*1024*1024, "FLightMapParams_TBO::StaticData must be 2 megabytes");

	void* ClientBuffer;

	void Create();
	void Destroy();
};


/*-----------------------------------------------------------------------------
	FGlobalRender_UBO.
-----------------------------------------------------------------------------*/

inline const ANSICHAR* FGlobalRender_UBO::GLSL_Struct()
{
	return
R"(layout(std140) uniform GlobalRender
{
    mat4 ProjectionMatrix;
    mat4 ModelViewMatrix;
    vec4 TileVector;
    vec3 WorldCoordsOrigin;
    vec3 WorldCoordsXAxis;
    vec3 WorldCoordsYAxis;
    vec3 WorldCoordsZAxis;
    vec4 ColorCorrection;
    float LightMapFactor;
    vec4 GradeA;
    vec4 GradeB;
    vec4 GradeC;
    vec4 WireColor;
    vec4 WireLook[8];
};
)";
}

inline constexpr GLsizeiptr FGlobalRender_UBO::GLSL_Size()
{
	return sizeof(FGlobalRender_UBO);
}

inline void FGlobalRender_UBO::BufferAll()
{
	FOpenGLBase::glNamedBufferSubData(Buffer, 0, sizeof(FGlobalRender_UBO), this);
}

/*-----------------------------------------------------------------------------
	FStaticBsp_UBO.
-----------------------------------------------------------------------------*/

inline const ANSICHAR* FStaticBsp_UBO::GLSL_Struct()
{
	return
R"(layout(std140) uniform StaticBsp
{
    vec3 WavyTime;
    vec4 ZoneAmbientPlane[64];
    vec2 ZoneAutoPan[64];
};
)";
}

inline constexpr GLsizeiptr FStaticBsp_UBO::GLSL_Size()
{
	return sizeof(FBufferData);
}

inline void FStaticBsp_UBO::BufferAll()
{
	static constexpr GLintptr   Offset = 0;
	static constexpr GLsizeiptr Size   = sizeof(FStaticBsp_UBO::FBufferData);
	FOpenGLBase::glNamedBufferSubData(Buffer, Offset, Size, &BufferData);
}


/*-----------------------------------------------------------------------------
	FTextureParams_UBO.
-----------------------------------------------------------------------------*/

inline const ANSICHAR* FTextureParams_UBO::GLSL_Struct()
{
	return 
R"(layout(std140) uniform TextureParams
{
    vec4 TexInfo[TEXINFOMAX];
};
)";
}

inline void FTextureParams_UBO::BufferSingleElement( INT ElementIndex)
{
	if ( Elements.IsValidIndex(ElementIndex) )
	{
		const GLintptr   Offset = sizeof(FElement) * ElementIndex;
		const GLsizeiptr Size   = sizeof(FElement);
		FOpenGLBase::glNamedBufferSubData(Buffer, Offset, Size, &Elements(ElementIndex));
	}
}

inline void FTextureParams_UBO::BufferElements()
{
	PendingUpdate = 0;

	const GLintptr   Offset = 0;
	const GLsizeiptr Size   = sizeof(FElement) * Elements.Num();
	FOpenGLBase::glNamedBufferSubData(Buffer, Offset, Size, &Elements(0));
}


/*-----------------------------------------------------------------------------
	FComplexSurfaceScale_UBO.
-----------------------------------------------------------------------------*/

inline const ANSICHAR* FComplexSurfaceScale_UBO::GLSL_Struct()
{
	return 
R"(layout(std140) uniform ComplexSurfaceScale
{
    vec4 csScale[CSSCALEMAX];
};
)";
}

inline INT FComplexSurfaceScale_UBO::ArraySize()
{
	return Min<INT>( 256, Min(FOpenGLBase::MaxUniformBlockSize, 65536) / sizeof(FComplexSurfaceScale_UBO::FElement));
}

inline void FComplexSurfaceScale_UBO::BufferElements()
{
	PendingUpdate = 0;

	const GLsizeiptr Size = sizeof(FComplexSurfaceScale_UBO::FElement) * Elements.Num();
	FOpenGLBase::glNamedBufferSubData(Buffer, 0, Size, &Elements(0));
}
