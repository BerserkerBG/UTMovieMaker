/*=============================================================================
	OpenGL_Compute.cpp: OpenGL compute pipelines.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "OpenGL_ShaderWriter.h"

/*-----------------------------------------------------------------------------
	Globals.
-----------------------------------------------------------------------------*/

FOpenGLBase::FCompute FOpenGLBase::Compute{};

static FOpenGLUniform<FGL::uint32x2> PaletteTextureUpdateUniform;


/*-----------------------------------------------------------------------------
	Utils.
-----------------------------------------------------------------------------*/

template <std::size_t N>
void OverwriteChars( char* Dest, const char (&Src)[N] )
{
	for ( size_t i=0; i<N-1; i++ )
		Dest[i] = Src[i];
}

static void WriteHeader( FCharWriter& Out, const char* ShaderName )
{
	Out << "/*=============================================================================" END_LINE;
	Out << "    " << ShaderName <<                                                           END_LINE;
	Out << "    See OpenGL_Compute.cpp for more information"                                 END_LINE;
	Out << "=============================================================================*/" END_LINE;
	Out << END_LINE;
}

static bool CreateAndCompileShader( const ANSICHAR* Src, GLuint& OutShader, GLuint& OutProgram, bool bAllowFail )
{
	GLuint Shader = FOpenGLBase::CompileShader(GL_COMPUTE_SHADER, Src, bAllowFail);
	if ( Shader )
	{
		GLuint Program = FOpenGLBase::glCreateProgram();
		if ( Program )
		{
			FOpenGLBase::glAttachShader(Program, Shader);
			FOpenGLBase::glLinkProgram(Program);
			FOpenGLBase::glDetachShader(Program, Shader);

			GLint Result = 0;
			FOpenGLBase::glGetProgramiv(Program, GL_LINK_STATUS, &Result);
			if ( Result )
			{
				OutShader = Shader;
				OutProgram = Program;
				return true;
			}
			else
			{
				FOpenGLBase::glGetProgramiv(Program, GL_INFO_LOG_LENGTH, &Result);
				TArray<ANSICHAR> AnsiText(Result);
				FOpenGLBase::glGetProgramInfoLog(Program, Result, &Result, &AnsiText(0));
				debugf(NAME_Init, TEXT("OpenGLDrv: %s"), appFromAnsi(&AnsiText(0)) );
				FOpenGLBase::glDeleteProgram(Program);
			}
		}
		else
			FOpenGLBase::glDeleteShader(Shader);
	}
	return false;
}



/*-----------------------------------------------------------------------------
	Lifecycle.
-----------------------------------------------------------------------------*/

void FOpenGLBase::InitCompute()
{
	static bool AttemptedInit = false;
	if ( AttemptedInit )
		return;
	AttemptedInit = true;

	if ( !SupportsComputeShader )
		return;

	check(ActiveInstance);
	FOpenGLBase* GL = ActiveInstance;

	// Hack - find out a better way to do this (use Vulkan info?)
	bool bIntegratedGPU = FOpenGLBase::Vendor.InStr(TEXT("Broadcom")) != INDEX_NONE;

	// Compile asynchronous palettized texture update
	if ( !bIntegratedGPU && (UOpenGLRenderDevice::GetContextType() == CONTEXTTYPE_GL3) )
	{
		GL->SetComputePaletteTextureUpdate(0, 0, 0, 0, 0, false);
	}

}

void FOpenGLBase::ExitCompute()
{
	static constexpr INT Num = sizeof(Compute.Programs) / sizeof(GLuint);

	GLuint* Programs = (GLuint*)&Compute.Programs;
	GLuint* Shaders = (GLuint*)&Compute.Shaders;

	for ( INT i=0; i<Num; i++)
		if ( Programs[i] )
		{
			glDeleteProgram(Programs[i]);
			Programs[i] = 0;
		}

	for ( INT i=0; i<Num; i++)
		if ( Shaders[i] )
		{
			glDeleteShader(Shaders[i]);
			Shaders[i] = 0;
		}

	// Note: this function is called once at global GL destruction.
	// This means that binding tracking for GL_SHADER_STORAGE_BUFFER is unnecessary
	FOpenGLBase::DeleteBuffer(Compute.Buffers.PaletteTextureUpdate);
}


/*-----------------------------------------------------------------------------
	Writers.
-----------------------------------------------------------------------------*/

static void WritePaletteTextureUpdate( FCharWriter& Out )
{
	FShaderWriter::WriteVersion(Out, EPipelineStage::Compute);
	WriteHeader(Out, "Palettized Texture Update");

	Out << R"(
precision highp image2D;

layout (local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0, rgba8) uniform writeonly image2D OutImage;
layout(std430, binding = 6) readonly buffer qTex{ uint Tex[]; };
layout(std430, binding = 7) readonly buffer qPal{ uint Pal[]; };
layout(location = 1) uniform uvec2 InParams;

void main()
{
	uint ix = gl_GlobalInvocationID.x;
	uint iy = gl_GlobalInvocationID.y;

	uvec2 Extent = uvec2(imageSize(OutImage));

	uint PaletteOffset = InParams.x;
	uint MaskedStorage = InParams.y;

	// Do not go out of bounds
	if ( ix >= Extent.x || iy >= Extent.y )
		return;

	vec4 UnpackedPixel = unpackUnorm4x8(Tex[(ix + iy * Extent.x) / 4u]) * 255.1;
	uint Pixels[4];
	Pixels[0] = uint(UnpackedPixel.x);
	Pixels[1] = uint(UnpackedPixel.y);
	Pixels[2] = uint(UnpackedPixel.z);
	Pixels[3] = uint(UnpackedPixel.w);

	uint iPixel = ix - (ix / 4u) * 4u;
	uint iLocalPaletteIndex = Pixels[iPixel];
	uint iGlobalPaletteIndex = PaletteOffset / 4u + iLocalPaletteIndex;

	vec4 Color = unpackUnorm4x8(Pal[iGlobalPaletteIndex]);
	if ( MaskedStorage != 0u )
		Color *= float(iLocalPaletteIndex > 0u);

	imageStore(OutImage, ivec2(ix, iy), Color);
}
)";
}



/*-----------------------------------------------------------------------------
	Implementations.
-----------------------------------------------------------------------------*/

void FOpenGLBase::SetComputePaletteTextureUpdate( GLuint Image, GLuint Layer, GLuint TexBuffer, GLuint PalBuffer, GLsizei PalOffset, bool Masked )
{
	guard(FOpenGLBase::SetComputePaletteTextureUpdate);

	bool bCompileOnly = (Image == 0);

	if ( !Compute.Programs.PaletteTextureUpdate )
	{
		// Write and compile shader
		FCharWriter Out;
		WritePaletteTextureUpdate(Out);
		if ( !CreateAndCompileShader(*Out, Compute.Shaders.PaletteTextureUpdate, Compute.Programs.PaletteTextureUpdate, bCompileOnly) )
			return;

		// Init uniform tracker
		PaletteTextureUpdateUniform.Location = 1;
		PaletteTextureUpdateUniform.Value = FGL::uint32x2(INDEX_NONE, INDEX_NONE);
	}

	if ( bCompileOnly )
		return;

	glBindImageTexture(0, Image, 0, GL_FALSE, Layer, GL_WRITE_ONLY, GL_RGBA8); // TODO: STATE CHECK
	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, TexBuffer);
	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, PalBuffer);
	glUseProgram(Compute.Programs.PaletteTextureUpdate);

	// TODO: Need DSA abstraction
	auto& Value = PaletteTextureUpdateUniform.Value;
	if ( (Value.Data[0] != PalOffset) || (Value.Data[1] != (GLuint)Masked) )
	{
		Value.Data[0] = PalOffset;
		Value.Data[1] = (GLuint)Masked;
		glUniform2ui(1, PalOffset, (GLuint)Masked);
	}

	unguard;
}
