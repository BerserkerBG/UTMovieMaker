/*=============================================================================
	OpenGL_ShaderWriter.h
	
	GLSL shader writers.

	Texture Samplers:
	- Texture0
	- Texture1
	- Texture2
	- Texture3
	- Texture4

	Vertex shader Inputs:
	-  0: InVertex
	-  1: InColor0
	-  2: InColor1
	-  3: InTexCoords0
	-  4: InTexCoords1
	-  5: InTexCoords2
	-  6: InNormal
	-  7: InTextureLayers
	-  8: InLightInfo
	-  9: InVertexParam0 (Complex:InTexturePan)
	- 10: InVertexParam1 (Complex:ScaleUniformIndex)

	Fragment shader Inputs:
	- FragColor0
	- FragColor1
	- FragTexCoords0
	- FragTexCoords1
	- FragTexCoords2
	- FragTexCoords3
	- FragTexCoords4
	- FragZoneID
	- FragDistance

	Final outputs:
	- FinalColor

	// IMPORTANT: See if ARB_conservative_depth negatively impacts NoNearZ

	// TODO: Uniform should contain USize/1, VSize/1, ?, BindlessID
	// TODO: Each TexIndex comes with a Scale modifier to apply on top of the Uniform stuff

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/


#define TEX_0 FGL::Program::Texture0
#define TEX_1 FGL::Program::Texture1
#define TEX_2 FGL::Program::Texture2
#define TEX_3 FGL::Program::Texture3
#define TEX_4 FGL::Program::Texture4
#define TEX_ALL FGL::Program::TextureMask
#define COLOR_0 FGL::Program::Color0
#define COLOR_1 FGL::Program::Color1
#define COLOR_G FGL::Program::ColorGlobal
#define DISTANCE_FOG FGL::Program::DistanceFogMask

#define HAS_TEX_0 (Flags & TEX_0)
#define HAS_TEX_1 (Flags & TEX_1)
#define HAS_TEX_2 (Flags & TEX_2)
#define HAS_TEX_3 (Flags & TEX_3)
#define HAS_TEX_4 (Flags & TEX_4)
#define HAS_TEX_0_1_2 (Flags & (TEX_0|TEX_1|TEX_2))
#define HAS_TEX_ANY (Flags & TEX_ALL)
#define HAS_COLOR_0 (Flags & COLOR_0)
#define HAS_COLOR_1 (Flags & COLOR_1)
#define HAS_COLOR_G (Flags & COLOR_G)
#define HAS_COLOR_CORRECTION (Flags & FGL::Program::ColorCorrection)
#define HAS_ZONE_LIGHT (Flags & FGL::Program::ZoneLight)
#define HAS_VPARAM_0 (Flags & FGL::Program::VertexParam0)
#define HAS_ALPHA_TEST (Flags & FGL::Program::AlphaTest)
#define HAS_ALPHA_HACK (Flags & FGL::Program::AlphaHack)
#define HAS_NO_NEARZ (Flags & FGL::Program::NoNearZ)
#define HAS_DISTANCE_FOG (Flags & DISTANCE_FOG)

/* Detail texturing and distance fog need fragment Z */
#define USE_FRAG_DIST (Flags & (TEX_1|DISTANCE_FOG)) 

/*-----------------------------------------------------------------------------
	Writer helpers.
-----------------------------------------------------------------------------*/

//
// Scoped block
// Adds a newline at the end if a block of text was written
//
struct FScopedTextBlock
{
	FCharWriter& Writer;
	INT InitialSize;

	FScopedTextBlock() = delete;
	FScopedTextBlock(FCharWriter& InWriter)
		: Writer(InWriter)
		, InitialSize(InWriter.Data.Num())
	{}

	~FScopedTextBlock()
	{
		EndBlock();
	}

	void EndBlock()
	{
		if ( Writer.Data.Num() != InitialSize )
		{
			InitialSize = Writer.Data.Num();
			Writer << END_LINE;
		}
	}
};


/*-----------------------------------------------------------------------------
	GLSL writers.
-----------------------------------------------------------------------------*/

enum class EPipelineStage
{
	Vertex,
	Fragment,
	Compute,
};

//
// GLSL shader writer base class
//
class FShaderWriter
{
public:
	FProgramID Flags;
	FCharWriter Out;

	FShaderWriter()
	{}

	virtual ~FShaderWriter() {}

	void Create( FProgramID NewFlags)
	{
		Flags = NewFlags;

		Setup();

		FScopedTextBlock TextBlock(Out);
		WriteHeader(Out);   TextBlock.EndBlock();
		WriteInputs(Out);   TextBlock.EndBlock();
		WriteOutputs(Out);  TextBlock.EndBlock();
		WriteProgram(Out);  TextBlock.EndBlock();
	}

	static void WriteVersion( FCharWriter& Out, EPipelineStage Stage=EPipelineStage::Vertex);
	static const ANSICHAR* xyzw( INT Coord);

protected:
	virtual const ANSICHAR* ShaderName() {	return "Generic Shader"; }

	virtual void Setup() {}
	virtual void WriteHeader( FCharWriter& Out);
	virtual void WriteExtensions( FCharWriter& Out);
	virtual void WriteInputs( FCharWriter& Out)  {}
	virtual void WriteOutputs( FCharWriter& Out) {}
	virtual void WriteProgram( FCharWriter& Out) {}

	bool UseSingleClipPlane() const;
	virtual bool UseMultiSampling() const        { return false; }
	virtual bool UseLodBias() const              { return false; }
};


//
// GLSL vertex shader writer
//
class FVertexShaderWriter : public FShaderWriter
{
	bool UseTextureUVPan; // Texture UVs need to be scaled, Detail and Macro depend on Base

protected:
	const ANSICHAR* ShaderName() {	return "Vertex Shader [v2f]"; }

	void Setup();
	void WriteInputs( FCharWriter& Out);
	void WriteExtensions( FCharWriter& Out);
	void WriteOutputs( FCharWriter& Out);
	void WriteProgram( FCharWriter& Out);
};


//
// GLSL fragment shader writer
//
class FFragmentShaderWriter : public FShaderWriter
{
public:
	~FFragmentShaderWriter() {}

protected:
	const ANSICHAR* ShaderName() {	return "Fragment Shader"; }

	void Setup() {}
	void WriteExtensions( FCharWriter& Out);
	void WriteInputs( FCharWriter& Out);
	void WriteOutputs( FCharWriter& Out);
	void WriteProgram( FCharWriter& Out);

	bool UseLodBias() const                      { return true; }

	// Helpers
	void WriteBaseTexture( FCharWriter& Out);
	void WriteDetailTexture( FCharWriter& Out);
	void WriteMacroTexture( FCharWriter& Out);
	void WriteLightMap( FCharWriter& Out);
	void WriteFogMap( FCharWriter& Out);
	void WriteDistanceFog( FCharWriter& Out);
};


//
// Blit
//
class FShaderWriterBlit : public FShaderWriter
{
protected:
	FCharWriter CompositionWriter;

	bool UseMultiSampling() const override;

	const ANSICHAR* samplerType() const;
	const ANSICHAR* textureSize( const ANSICHAR* SamplerName);
};

class FVertexShaderWriterBlit : public FShaderWriterBlit
{
protected:
	const ANSICHAR* ShaderName() {  return "Vertex Shader [Blit]"; }

	void WriteInputs( FCharWriter& Out);
	void WriteOutputs( FCharWriter& Out);
	void WriteProgram( FCharWriter& Out);
};

class FFragmentShaderWriterBlit : public FShaderWriterBlit
{
protected:
	const ANSICHAR* ShaderName() {  return "Fragment Shader [Blit]"; }

	void WriteInputs( FCharWriter& Out);
	void WriteOutputs( FCharWriter& Out);
	void WriteProgram( FCharWriter& Out);

	bool UseSSAA() const;
	INT  SSAAFactorOf() const;
};


/*-----------------------------------------------------------------------------
	GLSL globals.
-----------------------------------------------------------------------------*/

inline void FShaderWriter::WriteVersion( FCharWriter& Out, EPipelineStage Stage)
{
	const ANSICHAR* VersionString = "";
	switch (UOpenGLRenderDevice::GetContextType())
	{
	case (CONTEXTTYPE_GL3):
		VersionString = (Stage == EPipelineStage::Compute) ? "430 core" : "330 core";
		break;
	default:
		VersionString = (Stage == EPipelineStage::Compute) ? "430 compatibility" : "error";
		break;
	}
	Out << "#version " << VersionString << END_LINE;
	Out << END_LINE;
}

static const char* xyzw_array[4] = { "x", "y", "z", "w" };
inline const ANSICHAR* FShaderWriter::xyzw( INT Coord)
{
	return xyzw_array[Coord];
}


/*-----------------------------------------------------------------------------
	GLSL traits.
-----------------------------------------------------------------------------*/

//
// Single non-batched uniform clip plane
//
inline bool FShaderWriter::UseSingleClipPlane() const
{
	return	FOpenGLBase::SupportsClipCullDistance 
		&&	UOpenGLRenderDevice::GetContextType() == CONTEXTTYPE_GL3
		&&	FGL::VertexProgram::UsesClipPlane(Flags.GetVertexType());
}


/*-----------------------------------------------------------------------------
	GLSL utils.
-----------------------------------------------------------------------------*/

static const ANSICHAR* GLSL_FUNC_MAX3 = 
R"(// Returns maximum of first 3 components
float max3( vec3 v )
{
    return max(max(v.x, v.y), v.z);
}
float max3( vec4 v )
{
    return max(max(v.x, v.y), v.z);
}
)";


static const ANSICHAR* GLSL_FUNC_SQUARE_F =
R"(// Returns square of argument
float square_f( float f )
{
    return f*f;
}
)";

static const ANSICHAR* GLSL_FUNC_TEXTURE_MULTISAMPLE =
R"(// Performs texture multisampling operation
vec4 textureMultisample( sampler2DMS Sampler, ivec2 Coords )
{
    vec4 color = vec4(0.0);
    for ( int i=0; i<SampleCount; i++)
        color += texelFetch(Sampler, Coords, i);
    color /= float(SampleCount);
    return color;
}
)";

static const ANSICHAR* GLSL_FUNC_TEXELFETCH_AVG4 =
R"(// Performs texel fetching and averaging of 4 pixels
vec4 texelFetchAvg4( sampler2D Sampler, ivec2 Coords )
{
    vec4 color = texelFetchOffset(Sampler, Coords, 0, ivec2(0,0))
               + texelFetchOffset(Sampler, Coords, 0, ivec2(0,1))
               + texelFetchOffset(Sampler, Coords, 0, ivec2(1,1))
               + texelFetchOffset(Sampler, Coords, 0, ivec2(1,0));
    color *= 0.25;
    return color;
}
)";


/*-----------------------------------------------------------------------------
	GLSL shader writer.
-----------------------------------------------------------------------------*/

inline void FShaderWriter::WriteExtensions( FCharWriter& Out)
{
}

inline void FShaderWriter::WriteHeader( FCharWriter& Out)
{
	check(FOpenGLBase::ActiveInstance->RenDev);

	WriteVersion(Out);

	Out << "/*=============================================================================" END_LINE
	       "        " << ShaderName() <<                                                     END_LINE
	       "    Dynamically generated shader for OpenGLDrv."                                 END_LINE
	       "    See OpenGL_ShaderWriter.h for more information"                              END_LINE
		                                                                                     END_LINE
	       "    This shader was generated with the following features:"                      END_LINE;
	for ( INT i=0; i<8; i++)
		if ( Flags & (1 << i) )
			Out << "    * Texture" << i <<                                                   END_LINE;
	if ( HAS_COLOR_0 )
		Out <<     "    * Primary Color"                                                     END_LINE;
	if ( HAS_COLOR_1 )
		Out <<     "    * Secondary Color"                                                   END_LINE;
	if ( HAS_COLOR_G )
		Out <<     "    * Global Color"                                                      END_LINE;
	if ( HAS_ALPHA_TEST )
		Out <<     "    * Alpha Test"                                                        END_LINE;
	if ( HAS_ALPHA_HACK )
		Out <<     "    * Translucent to premultiplied alpha hack"                           END_LINE;
	if ( HAS_NO_NEARZ )
		Out <<     "    * Near Z hack"                                                       END_LINE;
	Out << "=============================================================================*/" END_LINE;
	Out << END_LINE;
	{
		FScopedTextBlock TextBlock(Out);
		WriteExtensions(Out);
	}


	// Definitions
	Out << "#define DETAILMAX " << FOpenGLBase::ActiveInstance->RenDev->DetailMax << END_LINE;
	Out << "#define TEXINFOMAX " << UOpenGLRenderDevice::TexturePool.UniformQueue.Size() << END_LINE;
	Out << "#define CSSCALEMAX " << FComplexSurfaceScale_UBO::ArraySize() << END_LINE;
	Out << END_LINE;

	// Uniforms
	if ( HAS_ALPHA_TEST )
		Out << "uniform float AlphaTest;"        END_LINE;
	if ( HAS_COLOR_G )
		Out << "uniform vec4 ColorGlobal;"       END_LINE;
	if ( UseSingleClipPlane() )
		Out << "uniform vec4 ClipPlane;"         END_LINE;
	if ( UseMultiSampling() )
		Out << "uniform int SampleCount;"        END_LINE;
	if ( UseLodBias() )
		Out << "uniform float LodBias;"          END_LINE;
	if ( HAS_DISTANCE_FOG )
		Out << "uniform vec4 DistanceFogColor;"  END_LINE
		       "uniform vec4 DistanceFogParams;" END_LINE;

	Out << END_LINE;

	// Uniform blocks
	Out << FGlobalRender_UBO::GLSL_Struct();
	Out << FStaticBsp_UBO::GLSL_Struct();
	Out << FTextureParams_UBO::GLSL_Struct();
	Out << FComplexSurfaceScale_UBO::GLSL_Struct();
}


/*-----------------------------------------------------------------------------
	GLSL vertex shader writer.
-----------------------------------------------------------------------------*/

inline void FVertexShaderWriter::Setup()
{
	UseTextureUVPan = false;

	switch ( Flags.GetVertexType() )
	{
	case FGL::VertexProgram::Identity: // Pass coordinates without transformations
		return;
	case FGL::VertexProgram::ComplexSurfaceVBO:
	case FGL::VertexProgram::ComplexSurface:
		UseTextureUVPan   = true;
	default:
		break;
	}
}

inline void FVertexShaderWriter::WriteExtensions( FCharWriter& Out)
{
	FShaderWriter::WriteExtensions(Out);

}

inline void FVertexShaderWriter::WriteInputs( FCharWriter& Out)
{
	DWORD VertexType = Flags.GetVertexType();

	Out << "// Inputs, generated by FVertexShaderWriter::WriteInputs" END_LINE;
	if ( HAS_TEX_0 )  Out << "uniform sampler2DArray Texture0;" END_LINE;
	if ( HAS_TEX_1 )  Out << "uniform sampler2DArray Texture1;" END_LINE;
	if ( HAS_TEX_2 )  Out << "uniform sampler2DArray Texture2;" END_LINE;
	if ( HAS_TEX_3 )  Out << "uniform sampler2DArray Texture3;" END_LINE;
	if ( HAS_TEX_4 )  Out << "uniform sampler2DArray Texture4;" END_LINE;
	if ( VertexType == FGL::VertexProgram::ComplexSurfaceVBO )
	{
		Out << "uniform samplerBuffer Texture8;" END_LINE;
	}

	Out <<         "layout (location=0) in vec3 InVertex;"          END_LINE;
	if ( HAS_COLOR_0 ) Out <<     "layout (location=1) in vec4 InColor0;"   END_LINE;
	if ( HAS_COLOR_1 ) Out <<     "layout (location=2) in vec4 InColor1;"   END_LINE;

	if ( VertexType == FGL::VertexProgram::ComplexSurface )
	{
		Out <<     "layout (location=3) in vec2 InTexCoords0;"      END_LINE;
		if ( HAS_TEX_3 ) Out << "layout (location=4) in vec2 InTexCoords1;" END_LINE; // Light
		if ( HAS_TEX_4 ) Out << "layout (location=5) in vec2 InTexCoords2;" END_LINE; // Fog
	}
	else if ( VertexType == FGL::VertexProgram::ComplexSurfaceVBO )
	{
		Out << "layout (location=3) in vec2 InTexCoords0;"          END_LINE;
		Out << "layout (location=4) in vec4 InTexCoords1;"          END_LINE;
		Out << "layout (location=5) in vec3 InTexCoords2;"          END_LINE;
	}
	else
	{
		if ( HAS_TEX_0 ) Out << "layout (location=3) in vec2 InTexCoords0;" END_LINE;
		if ( HAS_TEX_1 ) Out << "layout (location=4) in vec2 InTexCoords1;" END_LINE;
		if ( HAS_TEX_2 ) Out << "layout (location=5) in vec2 InTexCoords2;" END_LINE;
	}
	//Out << "layout (location=6) in vec3 InNormal;" END_LINE;

	if ( Flags & (FGL::Program::TextureUnlitMask)  )
		Out << "layout (location=7) in uvec4 InTextureLayers;"       END_LINE;

	if ( Flags & (FGL::Program::TextureLightMask) )
		Out <<     "layout (location=8) in uvec4 InLightInfo;"      END_LINE;

	if ( HAS_VPARAM_0 )
	{
		DWORD VertexType = Flags.GetVertexType();
		if ( (VertexType == FGL::VertexProgram::ComplexSurface) || (VertexType == FGL::VertexProgram::ComplexSurfaceVBO) )
			Out << "layout (location=9) in vec2 InTexturePan;"      END_LINE;
	}

	if ( UseTextureUVPan )
		Out << "layout (location=10) in uvec2 InUniformIndex;"      END_LINE;
}

inline void FVertexShaderWriter::WriteOutputs( FCharWriter& Out)
{
	Out << "// Outputs, generated by FVertexShaderWriter::WriteOutputs" END_LINE;

	if ( HAS_COLOR_0 )    Out << "out vec4 FragColor0;" END_LINE;
	if ( HAS_COLOR_1 )    Out << "out vec4 FragColor1;" END_LINE;
	if ( HAS_TEX_0 )      Out << "centroid out vec3 FragTexCoords0;" END_LINE;
	if ( HAS_TEX_1 )      Out << "out vec3 FragTexCoords1;" END_LINE;
	if ( HAS_TEX_2 )      Out << "out vec3 FragTexCoords2;" END_LINE;
	if ( HAS_TEX_3 )      Out << "out vec3 FragTexCoords3;" END_LINE;
	if ( HAS_TEX_4 )      Out << "out vec3 FragTexCoords4;" END_LINE;
	if ( HAS_ZONE_LIGHT ) Out << "flat out int FragZoneID;" END_LINE;
	if ( USE_FRAG_DIST )  Out << "out float FragDistance;" END_LINE;
}

inline void FVertexShaderWriter::WriteProgram( FCharWriter& Out)
{
	Out << "// Program, generated by FVertexShaderWriter::WriteProgram" END_LINE;

	Out <<         "void main()"                        END_LINE
	               "{"                                  END_LINE;


	Out <<         "    // Transform to view space."    END_LINE;
	DWORD VertexType = Flags.GetVertexType();
	if ( VertexType == FGL::VertexProgram::Identity )
	{
		Out <<     "    gl_Position = vec4(InVertex, 1.0);"        END_LINE;
	}
	else if ( VertexType == FGL::VertexProgram::Tile )
	{
		Out <<     "    vec4 InVertex2 = vec4(InVertex * TileVector.xyz, 1.0);" END_LINE
		           "    InVertex2.xy *= mix(InVertex2.z, 1.0, TileVector.w);" END_LINE
		           "    gl_Position = ProjectionMatrix * InVertex2;" END_LINE;
	}
	else if ( VertexType == FGL::VertexProgram::ComplexSurfaceVBO )
	{
//		Out <<     "    vec3 T0 = InVertex - WorldCoordsOrigin;" END_LINE
//		           "    vec3 InVertex2 = vec3( dot(T0,WorldCoordsXAxis), dot(T0,WorldCoordsYAxis), dot(T0,WorldCoordsZAxis) );" END_LINE
//		           "    gl_Position = ProjectionMatrix * vec4(InVertex2, 1.0);" END_LINE;

		// ALT MODE USES TRANSFORMED POINTS
		Out <<     "    gl_Position = ProjectionMatrix * vec4(InVertex, 1.0);" END_LINE;
		if ( UseSingleClipPlane() )
			Out << "    gl_ClipDistance[0] = dot(InVertex.xyz, ClipPlane.xyz) - ClipPlane.w;" END_LINE;
	}
	else
	{
		Out <<     "    gl_Position = ProjectionMatrix * vec4(InVertex, 1.0);" END_LINE;
		if ( UseSingleClipPlane() )
			Out << "    gl_ClipDistance[0] = dot(InVertex.xyz, ClipPlane.xyz) - ClipPlane.w;" END_LINE;
	}
	Out << END_LINE;

	{
		FScopedTextBlock ColorBlock(Out);
		if ( HAS_COLOR_0 ) Out << "    FragColor0 = InColor0;"         END_LINE;
		if ( HAS_COLOR_1 ) Out << "    FragColor1 = InColor1;"         END_LINE;
	}

	if ( (VertexType == FGL::VertexProgram::ComplexSurface) || (VertexType == FGL::VertexProgram::ComplexSurfaceVBO) )
	{
		FScopedTextBlock CoordScaleBlock(Out);
		static_assert(1 & FGL::Program::TextureUnlitMask, "Ensure Texture programs start on the first bit!");
		BYTE CoordBits = Flags & FGL::Program::TextureUnlitMask;
		if ( CoordBits )
		{
			Out     << "    // Get texture UV coordinate scales for BSP surfaces"             END_LINE;
			Out     << "    vec4 Scales = csScale[InUniformIndex.x];"                         END_LINE;
			//vec2 CoordScaleN = vec2(textureSize(TextureN, 0).xy) * Scales.XN;
			for ( INT i=0; i<3; i++)
				if ( CoordBits & (1 << i) )
					Out << "    vec2 CoordScale" << i << " = vec2(textureSize(Texture" << i << ", 0).xy) * Scales." << xyzw(i) << ";" END_LINE;
		}
	}

	if ( VertexType == FGL::VertexProgram::ComplexSurface )
	{
		if ( HAS_TEX_0_1_2 )    Out << "    vec2 BaseCoords = InTexCoords0;" END_LINE;
		if ( HAS_TEX_0 )
		{
			if ( HAS_VPARAM_0 ) Out << "    FragTexCoords0.xy = (BaseCoords - InTexturePan) / CoordScale0;" END_LINE;
			else                Out << "    FragTexCoords0.xy = BaseCoords / CoordScale0;" END_LINE;
		}
		if ( HAS_TEX_1 )        Out << "    FragTexCoords1.xy = BaseCoords / CoordScale1;" END_LINE;
		if ( HAS_TEX_2 )        Out << "    FragTexCoords2.xy = BaseCoords / CoordScale2;" END_LINE;
		if ( HAS_TEX_3 )        Out << "    FragTexCoords3.xy = InTexCoords1;"  END_LINE;
		if ( HAS_TEX_4 )        Out << "    FragTexCoords4.xy = InTexCoords2;"  END_LINE;
	}
	else if ( VertexType == FGL::VertexProgram::ComplexSurfaceVBO )
	{	// UNUSED, KEPT FOR FUTURE MODIFICATIONS
/*		if ( Flags & (FGL::Program::Texture0|FGL::Program::Texture1|FGL::Program::Texture2) )
		{
			Out << "    vec2 BaseCoords = InTexCoords0;"    END_LINE;
			Out << "    vec2 WavyPan    = WavyTime.xy * InTexCoords2.z;" END_LINE;
			Out << "    vec2 AutoUVPan  = ZoneAutoPan[InZoneLight.x] * InTexCoords2.xy;" END_LINE;
			if ( HAS_TEX_0 )
				Out << "    FragTexCoords0.xy = (BaseCoords + InTexturePan + WavyPan + AutoUVPan) / (Scales.x * textureSize(Texture0, 0).xy);" END_LINE;
			if ( HAS_TEX_1 )
				Out << "    FragTexCoords1.xy = BaseCoords / (Scales.y * textureSize(Texture1, 0).xy);" END_LINE;
			if ( HAS_TEX_2 )
				Out << "    FragTexCoords2.xy = BaseCoords / (Scales.z * textureSize(Texture2, 0).xy);" END_LINE;
		}
		if ( HAS_TEX_3 )
			Out << "    FragTexCoords3 = mix(InTexCoords1.xy, InTexCoords1.zw, float(InZoneLight.y));" END_LINE;
		if ( HAS_TEX_4 )
			Out << "    FragTexCoords4 = mix(InTexCoords1.xy, InTexCoords1.zw, float(InZoneLight.z));" END_LINE;*/

		// Alt mode will sample from a buffer texture
		Out << "    vec2 BaseCoords = InTexCoords0;" END_LINE;

		if ( HAS_TEX_3 ) Out << "    vec4 LightMapData = texelFetch(Texture8, int(InUniformIndex.y + 65536u * (InLightInfo.w & 1u)));" END_LINE;
		if ( HAS_TEX_4 ) Out << "    vec4 FogMapData = texelFetch(Texture8, int(InUniformIndex.y + 65536u * (InLightInfo.w / 2u)));" END_LINE;
		Out <<                  "" END_LINE;
		if ( HAS_TEX_0 ) Out << "    FragTexCoords0.xy = (BaseCoords - InTexturePan) / CoordScale0;" END_LINE;
		if ( HAS_TEX_1 ) Out << "    FragTexCoords1.xy = (BaseCoords) / CoordScale1;" END_LINE;
		if ( HAS_TEX_2 ) Out << "    FragTexCoords2.xy = (BaseCoords) / CoordScale2;" END_LINE;
		if ( HAS_TEX_3 ) Out << "    FragTexCoords3.xy = (BaseCoords - LightMapData.xy + LightMapData.zw * 0.5) / (LightMapData.zw * vec2(textureSize(Texture3, 0).xy));" END_LINE;
		if ( HAS_TEX_4 ) Out << "    FragTexCoords4.xy = (BaseCoords - FogMapData.xy + FogMapData.zw * 0.5) / (FogMapData.zw * vec2(textureSize(Texture4, 0).xy));" END_LINE;
	}
	else if ( VertexType == FGL::VertexProgram::Tile )
	{
		if ( HAS_TEX_0 ) Out << "    FragTexCoords0.xy = (InTexCoords0) / vec2(textureSize(Texture0, 0).xy);" END_LINE;
	}
	else
	{
		// TODO: Pass TextureIndex for array layer!
		if ( HAS_TEX_0 ) Out << "    FragTexCoords0 = vec3(InTexCoords0, 0.0);" END_LINE;
	}

	if ( HAS_TEX_0 ) Out << "    FragTexCoords0.z = float(InTextureLayers.x);" END_LINE;
	if ( HAS_TEX_1 ) Out << "    FragTexCoords1.z = float(InTextureLayers.y);" END_LINE;
	if ( HAS_TEX_2 ) Out << "    FragTexCoords2.z = float(InTextureLayers.z);" END_LINE;
	if ( HAS_TEX_3 ) Out << "    FragTexCoords3.z = float(InLightInfo.y);"  END_LINE;
	if ( HAS_TEX_4 ) Out << "    FragTexCoords4.z = float(InLightInfo.z);"  END_LINE;

	if ( USE_FRAG_DIST )  Out << "    FragDistance = gl_Position.z;"                    END_LINE;
	if ( HAS_ZONE_LIGHT ) Out << "    FragZoneID = int(clamp(InLightInfo.x, 0u, 64u));" END_LINE;

	Out <<         "}"                                  END_LINE;
	Out << END_LINE;
}


/*-----------------------------------------------------------------------------
	GLSL fragment shader writer.
-----------------------------------------------------------------------------*/

inline void FFragmentShaderWriter::WriteExtensions(FCharWriter& Out)
{
	FShaderWriter::WriteExtensions(Out);

	if ( FOpenGLBase::SupportsShaderGroupVote )
		Out << "#extension GL_ARB_shader_group_vote : require" END_LINE;
}

inline void FFragmentShaderWriter::WriteInputs( FCharWriter& Out)
{
	Out << "// Inputs, generated by FFragmentShaderWriter::WriteInputs" END_LINE;

	if ( HAS_TEX_0 )      Out << "uniform sampler2DArray Texture0;" END_LINE;
	if ( HAS_TEX_1 )      Out << "uniform sampler2DArray Texture1;" END_LINE;
	if ( HAS_TEX_2 )      Out << "uniform sampler2DArray Texture2;" END_LINE;
	if ( HAS_TEX_3 )      Out << "uniform sampler2DArray Texture3;" END_LINE;
	if ( HAS_TEX_4 )      Out << "uniform sampler2DArray Texture4;" END_LINE;

	if ( HAS_COLOR_0 )    Out << "in vec4 FragColor0;" END_LINE;
	if ( HAS_COLOR_1 )    Out << "in vec4 FragColor1;" END_LINE;
	if ( HAS_TEX_0 )      Out << "centroid in vec3 FragTexCoords0;" END_LINE;
	if ( HAS_TEX_1 )      Out << "in vec3 FragTexCoords1;" END_LINE;
	if ( HAS_TEX_2 )      Out << "in vec3 FragTexCoords2;" END_LINE;
	if ( HAS_TEX_3 )      Out << "in vec3 FragTexCoords3;" END_LINE;
	if ( HAS_TEX_4 )      Out << "in vec3 FragTexCoords4;" END_LINE;
	if ( HAS_ZONE_LIGHT ) Out << "flat in int FragZoneID;" END_LINE;
	if ( USE_FRAG_DIST )  Out << "in float FragDistance;" END_LINE;

	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteOutputs( FCharWriter& Out)
{
	Out << "// Outputs, generated by FFragmentShaderWriter::WriteOutputs" END_LINE;
	Out << "layout (location=0) out vec4 FinalColor;"     END_LINE;
	// MMOpenGL: SpriteNoStack - the draw's colour again, for the layer's
	// second target (MM_Sprites.cpp)
	if ( Flags & FGL::Program::SpriteDepth )
		Out << "layout (location=1) out vec4 SpriteSum;"  END_LINE;

	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteProgram( FCharWriter& Out)
{
	// Hide class Flags
	FProgramID Flags = this->Flags;

	if ( HAS_ALPHA_HACK || HAS_COLOR_CORRECTION )
		Out << GLSL_FUNC_MAX3;
	if ( HAS_COLOR_CORRECTION )
		Out << GLSL_FUNC_SQUARE_F;

	FCharWriter OutBaseTexture;
	FCharWriter OutDetailTexture;
	FCharWriter OutMacroTexture;
	FCharWriter OutLightMap;
	FCharWriter OutFogMap;
	FCharWriter OutDistanceFog;

	WriteBaseTexture(OutDetailTexture);
	WriteDetailTexture(OutDetailTexture);
	WriteMacroTexture(OutMacroTexture);
	WriteLightMap(OutLightMap);
	WriteFogMap(OutFogMap);
	WriteDistanceFog(OutDistanceFog);


	Out << "// Program, generated by FFragmentShaderWriter::WriteProgram" END_LINE;

	Out <<         "void main()"                                        END_LINE
	               "{"                                                  END_LINE;

	Out << *OutBaseTexture << *OutDetailTexture << *OutMacroTexture << *OutLightMap << *OutFogMap << *OutDistanceFog;

	// Translucent to Alpha GUI hack
	constexpr DWORD AlphaHackFlagsRequire = TEX_0|COLOR_0|FGL::Program::AlphaHack;
	constexpr DWORD AlphaHackFlagsDiscard = TEX_1|TEX_2|TEX_3|TEX_4|COLOR_1;
	if ( ((Flags & AlphaHackFlagsRequire) == AlphaHackFlagsRequire) && !(Flags & AlphaHackFlagsDiscard))
	{
		Out << "    // Alpha hack"                                                           END_LINE
		       "    vec4 Color;"                                                             END_LINE
		       "    Color.w   = min( max3(BaseColor) * 1.25, 1.0) * max3(FragColor0);"       END_LINE
		       "    Color.xyz = (pow(BaseColor.xyz, vec3(1.3,1.3,1.3)) * 1.3) * FragColor0.xyz;" END_LINE;
	}
	// Multi-pass special cases, using a different base color
	else if ( !HAS_TEX_0 )
	{
		if ( !HAS_TEX_ANY && HAS_COLOR_0 )
		{
			Flags &= ~COLOR_0;
			Out << "    // Plain color"            END_LINE
			       "    vec4 Color = FragColor0;"  END_LINE;
		}
		else if ( HAS_TEX_ANY == TEX_4 )
		{
			Flags &= ~TEX_4;
			Out << "    // Alpha blended fog map" END_LINE
			       "    vec4 Color = FogColor;"   END_LINE;

			if ( HAS_DISTANCE_FOG )
				Out << "    Color = mix(Color, DistanceFogColor, FogColor2.a);" END_LINE;
		}
		else if ( !HAS_TEX_ANY && HAS_DISTANCE_FOG )
		{
			Flags &= ~DISTANCE_FOG;
			Out << "    // Alpha blended distance fog"  END_LINE
			       "    vec4 Color = FogColor2;"   END_LINE;
		}
	}
	// Textured draws
	else
	{
		GL_DEV_CHECK(HAS_TEX_0); // Note: Tex 1,2,3 have alpha set to 1.0
		Out << "    vec4 Color = BaseColor";
		if ( HAS_TEX_1 )   Out << " * DetailColor";
		if ( HAS_TEX_2 )   Out << " * MacroColor";
		if ( HAS_TEX_3 )   Out << " * LightColor";
		if ( HAS_COLOR_0 ) Out << " * FragColor0";
		if ( HAS_COLOR_G ) Out << " * ColorGlobal";
		Out << ";" END_LINE;

		if ( HAS_TEX_4 )        Out << "    Color.rgb = (Color * (1.0 - FogColor.w) + FogColor).rgb; // Vertex fog" END_LINE;
		if ( HAS_COLOR_1 )      Out << "    Color.rgb = (Color * (1.0 - FragColor1.w) + FragColor1).rgb; // Vertex fog" END_LINE;
		if ( HAS_DISTANCE_FOG )	Out << "    Color.rgb = mix(Color, DistanceFogColor, FogColor2.a).rgb; // Distance fog" END_LINE;
	}
	Out << END_LINE;

	if ( HAS_COLOR_CORRECTION )
	{
		if ( FOpenGLBase::GetShaderBrightness() > 1.0f )
		{
			// Obtains a multiplier required to offset value according to the following
			// formula: ((1 - (2 * value - 1)^2) * 0.25)
			// It has the shape of a parabola with roots in 0,1 and maximum at f(x=0.5)=0.25
			Out << "    // Apply brightness adjustment without saturating colors" END_LINE
			       "    float CCValue = max(max3(Color), 0.001);"                 END_LINE
			       "    float CC = (1.0 - square_f(2.0 * CCValue - 1.0)) * 0.25  * (ColorCorrection.w - 1.0);" END_LINE;
			if ( Flags & FGL::Program::ColorCorrectionAlpha )
				Out << "    CC *= Color.w;"                             END_LINE;
			Out << "    Color.rgb = clamp( Color * ((CCValue+CC) / CCValue), 0.0, 1.0).rgb;" END_LINE;
		}
		else if ( FOpenGLBase::GetShaderBrightness() < 1.0f )
		{
			Out << "    // Downscale brightness"                          END_LINE
			       "    Color.rgb *= ColorCorrection.w;"                  END_LINE;
		}
		Out <<     "    Color.rgb = pow(Color.rgb, ColorCorrection.rgb);" END_LINE;
		Out << END_LINE;
	}

	Out <<     "    FinalColor = Color;" END_LINE;
	// MMOpenGL: SpriteNoStack (MM_Sprites.cpp) - alpha as how near the draw is
	if ( Flags & FGL::Program::SpriteDepth )
	{
		Out << "    SpriteSum = vec4(FinalColor.rgb, 1.0);" END_LINE;
		Out << "    FinalColor.a = 1.0 - gl_FragCoord.z;" END_LINE;
	}
	// MMOpenGL: flat colour override (wire lines, hidden-line fill,
	// matte). WireColor.w: 1 colour, 2 colour with alpha 0 (cutout holdout),
	// 3 drawn colour with alpha 1, 4 drawn colour with alpha = max(rgb), which
	// matches the game's screen-like blend (MM_Matte.cpp); 5 colour where the
	// draw covers the pixel - by alpha (y 1) or brightness (y 2) - else
	// nothing: HUD shapes in the fill layer (MM_Fill.cpp).
	// 6 and up: a wireframe's lines and surfaces (MM_Wire.cpp, FMMWire) - 6 by which
	// way it faces, worked out from where this pixel and the ones beside it are; 7 the
	// colour; 8 lit from one side; 9 with the light of the level, which goes far beyond
	// white and is eased into it; 10 as drawn, times the colour. All of them fade with the distance.
	const ANSICHAR* const LevelLight = HAS_TEX_3 ? "LightColor.rgb" : HAS_COLOR_0 ? "2.0 * FragColor0.rgb" : "vec3(1.0)";
	Out <<     "    if ( WireColor.w > 5.5 )" END_LINE
	           "    {" END_LINE
	           "        float Far = 1.0 / gl_FragCoord.w;" END_LINE
	           "        vec3 Look = WireColor.rgb;" END_LINE
	           "        if ( WireColor.w < 6.5 || abs(WireColor.w - 8.0) < 0.5 )" END_LINE
	           "        {" END_LINE
	           "            vec2 Ray = (gl_FragCoord.xy * WireLook[0].xy + WireLook[0].zw - vec2(ProjectionMatrix[2][0], ProjectionMatrix[2][1])) / vec2(ProjectionMatrix[0][0], ProjectionMatrix[1][1]);" END_LINE
	           "            vec3 At = vec3(Ray, 1.0) * Far;" END_LINE
	           "            vec3 N = normalize(cross(dFdx(At), dFdy(At)));" END_LINE
	           "            N = dot(N, At) > 0.0 ? -N : N;" END_LINE
	           "            N = N.x * WireLook[1].xyz + N.y * WireLook[2].xyz + N.z * WireLook[3].xyz;" END_LINE
	           "            if ( WireColor.w < 6.5 )" END_LINE
	           "            {" END_LINE
	           "                float Edge = 0.02 + 0.28 * WireLook[1].w;" END_LINE
	           "                Look = mix(Look, WireLook[4].rgb, smoothstep(0.7 - Edge, 0.7 + Edge, N.z));" END_LINE
	           "                Look = mix(Look, WireLook[5].rgb, smoothstep(0.7 - Edge, 0.7 + Edge, -N.z));" END_LINE
	           "            }" END_LINE
	           "            else" END_LINE
	           "                Look *= 1.0 - WireLook[6].w * (0.5 - 0.5 * dot(N, WireLook[6].xyz));" END_LINE
	           "        }" END_LINE
	           "        else if ( WireColor.w > 9.5 )" END_LINE
	           "            Look *= FinalColor.rgb;" END_LINE
	           "        else if ( WireColor.w > 8.5 )" END_LINE
	           "            Look *= mix(vec3(1.0), 1.0 - exp(-(" << LevelLight << ")), WireLook[6].w);" END_LINE
	           "        FinalColor = vec4(mix(Look, WireLook[7].rgb, clamp(Far * WireLook[7].w, 0.0, 1.0)), 1.0);" END_LINE
	           "    }" END_LINE
	           "    else if ( WireColor.w > 4.5 )" END_LINE
	           "    {" END_LINE
	           "        float Cover = WireColor.y > 1.5 ? max(FinalColor.r, max(FinalColor.g, FinalColor.b)) : FinalColor.a;" END_LINE
	           "        if ( Cover < 0.25 )" END_LINE
	           "            discard;" END_LINE
	           "        FinalColor = vec4(WireColor.x, 0.0, 0.0, 1.0);" END_LINE
	           "    }" END_LINE
	           "    else if ( WireColor.w > 2.5 )" END_LINE
	           "        FinalColor.a = WireColor.w > 3.5 ? clamp(max(FinalColor.r, max(FinalColor.g, FinalColor.b)), 0.0, 1.0) : 1.0;" END_LINE
	           "    else if ( WireColor.w > 0.5 )" END_LINE
	           "    {" END_LINE
	           "        FinalColor.rgb = WireColor.rgb;" END_LINE
	           "        if ( WireColor.w > 1.5 )" END_LINE
	           "            FinalColor.a = 0.0;" END_LINE
	           "    }" END_LINE;

	if ( HAS_NO_NEARZ )
	{
		Out <<
R"(
    // Adjust Depth for weapon rendering, used to prevent drawing weapons on top of the HUD
    gl_FragDepth = max(gl_FragCoord.z , 0.6) - max( (0.6 - gl_FragCoord.z) / 6.0, 0.0);

)";
	}
	Out <<         "}" END_LINE END_LINE;
}

inline void FFragmentShaderWriter::WriteBaseTexture(FCharWriter& Out)
{
	if ( !HAS_TEX_0 )
		return;

	Out <<     "    // Base Texture" END_LINE;
	if ( Flags & FGL::Program::Crisp )
	{
		// MMOpenGL: HUD lock, crisp - each texel a flat square, smoothed
		// over one screen pixel at its edges (sharp bilinear)
		Out << "    vec2 CrispSize = vec2(textureSize(Texture0, 0).xy);" END_LINE
		       "    vec2 CrispPx = FragTexCoords0.xy * CrispSize;" END_LINE
		       "    vec2 CrispSeam = floor(CrispPx + 0.5);" END_LINE
		       "    CrispPx = CrispSeam + clamp((CrispPx - CrispSeam) / max(fwidth(CrispPx), vec2(1e-5)), -0.5, 0.5);" END_LINE
		       "    vec4 BaseColor = texture(Texture0, vec3(CrispPx / CrispSize, FragTexCoords0.z), LodBias);" END_LINE;
	}
	else if ( Flags & FGL::Program::TextEdge )
	{
		// MMOpenGL: HUD lock, text - the bilinear alpha read as the letter's
		// outline: the edge where it crosses 0.5, anti-aliased over one
		// screen pixel. A stroke one texel thin never reaches 0.5 between
		// texels and would break up, so the cover is at least the alpha
		// sampled sharp-bilinear (each texel a flat square, as Crisp): every
		// texel of the letter shows. Colour un-premultiplied and
		// premultiplied again by the new cover (the draw blends as
		// PF_Highlighted)
		Out << "    vec4 BaseColor = texture(Texture0, FragTexCoords0, LodBias);" END_LINE
		       "    float EdgeA = BaseColor.a;" END_LINE
		       "    float EdgeW = max(fwidth(EdgeA), 1e-4) * 0.5;" END_LINE
		       "    float EdgeCover = smoothstep(0.5 - EdgeW, 0.5 + EdgeW, EdgeA);" END_LINE
		       "    vec2 TexelSize = vec2(textureSize(Texture0, 0).xy);" END_LINE
		       "    vec2 TexelPx = FragTexCoords0.xy * TexelSize;" END_LINE
		       "    vec2 TexelSeam = floor(TexelPx + 0.5);" END_LINE
		       "    TexelPx = TexelSeam + clamp((TexelPx - TexelSeam) / max(fwidth(TexelPx), vec2(1e-5)), -0.5, 0.5);" END_LINE
		       "    vec4 TexelColor = texture(Texture0, vec3(TexelPx / TexelSize, FragTexCoords0.z), LodBias);" END_LINE
		       "    if ( TexelColor.a > EdgeCover )" END_LINE
		       "    {" END_LINE
		       "        EdgeCover = TexelColor.a;" END_LINE
		       "        EdgeA = TexelColor.a;" END_LINE
		       "        BaseColor.rgb = TexelColor.rgb;" END_LINE
		       "    }" END_LINE
		       "    BaseColor.rgb = clamp(BaseColor.rgb / max(EdgeA, 1e-3), 0.0, 1.0) * EdgeCover;" END_LINE
		       "    BaseColor.a = EdgeCover;" END_LINE;
	}
	else
		Out << "    vec4 BaseColor = texture(Texture0, FragTexCoords0, LodBias);" END_LINE;

	if ( Flags & FGL::Program::AlphaTest )
	{
		if ( Flags & FGL::Program::DervMapped )
		{
			// TODO: DERV MAP
		}

		// MMOpenGL: a negative AlphaTest drops what is darker than it (an
		// additive draw's dim parts, in bloom's tagging draw: MM_Bloom.cpp)
		Out << "    if ( AlphaTest < 0.0 ? max(BaseColor.x, max(BaseColor.y, BaseColor.z)) < -AlphaTest : BaseColor.w < AlphaTest )" END_LINE;
		Out << "        discard;" END_LINE;
	}

	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteDetailTexture( FCharWriter& Out)
{
	if ( !HAS_TEX_1 )
		return;

	const char* IND = "    ";

	Out << IND << "vec4 DetailColor = vec4(1.0);" END_LINE;
	if ( FOpenGLBase::SupportsShaderGroupVote )
	{
		Out << IND << "if ( anyInvocationARB(FragDistance < 380.0) )" END_LINE;
		Out << IND << "{" END_LINE;
		IND = "        ";
	}

	Out << IND << "// DetailTexture (amplify by 1/512 for better neutral modulation)" END_LINE;
	Out << IND << "float DetailFade = min(FragDistance * 0.002631578947, 1.0); // Divide by 380" END_LINE;
	Out << IND << "DetailColor = mix(texture(Texture1, FragTexCoords1, LodBias)*2.0039, vec4(1,1,1,1), DetailFade); // Layer 1" END_LINE;
	Out << END_LINE;
	if ( FOpenGLBase::ActiveInstance->RenDev->DetailMax <= 1 )
		goto END;

	Out << IND << "vec3 DetailCoords2 = FragTexCoords1 * vec3(4.223,4.223,1.0);" END_LINE;
	Out << IND << "DetailFade = min(DetailFade*4.223, 1.0);" END_LINE;
	Out << IND << "DetailColor *= mix(texture(Texture1, DetailCoords2, LodBias)*2.0039, vec4(1,1,1,1), DetailFade); // Layer 2" END_LINE;
	Out << END_LINE;
	if ( FOpenGLBase::ActiveInstance->RenDev->DetailMax <= 2 )
		goto END;

	Out << IND << "vec3 DetailCoords3 = DetailCoords2 * vec3(4.223,4.223,1.0);" END_LINE;
	Out << IND << "DetailFade = min(DetailFade*4.223, 1.0);" END_LINE;
	Out << IND << "DetailColor *= mix(texture(Texture1, DetailCoords3, LodBias)*2.0039, vec4(1,1,1,1), DetailFade); // Layer 3" END_LINE;
	Out << END_LINE;

	END:
	if ( FOpenGLBase::SupportsShaderGroupVote )
	{
		Out << IND << "DetailColor.a = 1.0;" END_LINE;
		IND = "    ";
		Out << IND << "}" END_LINE;
	}

	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteMacroTexture(FCharWriter& Out)
{
	if ( !HAS_TEX_2 )
		return;

	Out << "    // MacroTexture"                                               END_LINE
	       "    vec4 MacroColor = texture(Texture2, FragTexCoords2, LodBias);" END_LINE
	       "    MacroColor.a = 1.0;"                                           END_LINE;
	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteLightMap( FCharWriter& Out)
{
	if ( !HAS_TEX_3 )
		return;

	Out << "    // LightMap"                                          END_LINE
	       "    vec4 LightColor = texture(Texture3, FragTexCoords3)";
	if ( HAS_ZONE_LIGHT )
		Out << "+ ZoneAmbientPlane[FragZoneID]";
	Out << ";" END_LINE;

	Out << "    LightColor = min(LightColor,0.5) * LightMapFactor;"   END_LINE
	    << "    LightColor.a = 1.0;"                                  END_LINE;
	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteFogMap(FCharWriter& Out)
{
	if ( !HAS_TEX_4 )
		return;

	Out << "    // FogMap"                                                END_LINE
	       "    vec4 FogColor = texture(Texture4, FragTexCoords4) * 2.0;" END_LINE;
	Out << END_LINE;
}

inline void FFragmentShaderWriter::WriteDistanceFog(FCharWriter& Out)
{
	if ( !HAS_DISTANCE_FOG )
		return;

	auto DistanceFogType = Flags.GetDistanceFogType();
	if ( DistanceFogType == FGL::DistanceFogType::Linear )
	{
		Out << "    // Linear Fog"                                                                 END_LINE
		       "    float FogFactor = (DistanceFogParams.z - FragDistance) * DistanceFogParams.w;" END_LINE;
	}
	else if ( DistanceFogType == FGL::DistanceFogType::Exponential )
	{
		Out << "    // Exponential Fog"                                          END_LINE
		       "    float FogFactor = exp(-DistanceFogParams.x * FragDistance);" END_LINE;
	}
	else if ( DistanceFogType == FGL::DistanceFogType::Exponential2 )
	{
		Out << "    // Exponential2 Fog"                                                   END_LINE
		       "    float FogFactor = exp(-pow(DistanceFogParams.x * FragDistance, 2.0));" END_LINE;
	}
	Out <<     "    vec4 FogColor2 = DistanceFogColor * clamp(1.0-FogFactor, 0.0, 1.0);" END_LINE;
	Out << END_LINE;
}

/*-----------------------------------------------------------------------------
	GLSL shader writer utils - framebuffer blit and resolve.
-----------------------------------------------------------------------------*/

inline bool FShaderWriterBlit::UseMultiSampling() const
{
	return false; // Not decided
}

inline const ANSICHAR* FShaderWriterBlit::samplerType() const
{
	return UseMultiSampling() ? "sampler2DMS" : "sampler2D";
}

inline const ANSICHAR* FShaderWriterBlit::textureSize( const ANSICHAR* SamplerName)
{
	// textureSize(sampler, lod) for sampler2D
	// textureSize(sampler)      for sampler2DMS
	CompositionWriter.Reset();
	CompositionWriter << "textureSize(" << SamplerName;
	if ( !UseMultiSampling() )\
		CompositionWriter << ", 0";
	CompositionWriter << ")";
	return *CompositionWriter;
}


/*-----------------------------------------------------------------------------
	GLSL vertex shader writer - framebuffer blit and resolve.
-----------------------------------------------------------------------------*/

inline void FVertexShaderWriterBlit::WriteInputs( FCharWriter& Out)
{
	bool bHasInputs = !!HAS_TEX_0;
	if ( !bHasInputs )
		return;

	Out << "// Inputs, generated by FVertexShaderWriterBlit::WriteInputs"    END_LINE;
	Out << "uniform " << samplerType() << " Texture0;"                       END_LINE;
	Out << "layout (location=3) in vec2 InTexCoords0;"                       END_LINE;
}

inline void FVertexShaderWriterBlit::WriteOutputs( FCharWriter& Out)
{
	bool bHasOutputs = !!HAS_TEX_0;
	if ( !bHasOutputs )
		return;

	Out << "    // Outputs, generated by FVertexShaderWriterBlit::WriteOutputs"    END_LINE;
	Out << "    out vec2 FragTexCoords0;"                                          END_LINE;
}

inline void FVertexShaderWriterBlit::WriteProgram( FCharWriter& Out)
{
	Out <<     "// Program, generated by FVertexShaderWriterBlit::WriteProgram"    END_LINE;
	Out <<     "void main()"                                                       END_LINE;
	Out <<     "{"                                                                 END_LINE;
	Out <<     "    // Generate X,Y coords (using GL_TRIANGLE_FAN order)"          END_LINE
	           "    const vec2 XY[3] = vec2[]("                                    END_LINE
	           "       vec2(-1, -1),"                                              END_LINE
	           "       vec2(+3, -1),"                                              END_LINE
	           "       vec2(-1, +3));"                                             END_LINE;
	Out <<     ""                                                                  END_LINE;
	Out <<     "    gl_Position = vec4(XY[gl_VertexID], 0.0, 1.0);"                END_LINE;
	if ( HAS_TEX_0 )
	{
		Out << "    FragTexCoords0 = (gl_Position.xy + vec2(1.0)) * 0.5 * vec2(" << textureSize("Texture0") << ".xy);" END_LINE;
		Out << "    FragTexCoords0 -= vec2(0.1, 0.1); // Eliminate rounding uncertainty" END_LINE;
	}
	Out <<     "}"                                                                 END_LINE;
	Out << END_LINE;
}


/*-----------------------------------------------------------------------------
	GLSL fragment shader writer - framebuffer blit and resolve.
-----------------------------------------------------------------------------*/

inline void FFragmentShaderWriterBlit::WriteInputs( FCharWriter& Out)
{
	bool bHasInputs = !!HAS_TEX_0;
	if ( !bHasInputs )
		return;

	const char* samplerType = UseMultiSampling() ? "sampler2DMS" : "sampler2D"; 

	Out << "// Inputs, generated by FFragmentShaderWriterBlit::WriteInputs"    END_LINE;
	Out << "uniform " << samplerType << " Texture0;"                           END_LINE;
	if ( HAS_TEX_1 )
		Out << "uniform sampler2D Texture1;"                                   END_LINE; // MMOpenGL: the game's windows
	Out << "in vec2 FragTexCoords0;"                                           END_LINE;
}

inline void FFragmentShaderWriterBlit::WriteOutputs( FCharWriter& Out)
{
	Out << "// Outputs, generated by FFragmentShaderWriterBlit::WriteOutputs"    END_LINE;
	Out << "layout (location=0) out vec4 FinalColor;"                            END_LINE;
}

inline void FFragmentShaderWriterBlit::WriteProgram( FCharWriter& Out)
{
	Out << GLSL_FUNC_MAX3;
	Out << GLSL_FUNC_SQUARE_F;
	if ( HAS_TEX_0 && UseMultiSampling() )
		Out << GLSL_FUNC_TEXTURE_MULTISAMPLE;
	if ( HAS_TEX_0 && UseSSAA() )
	{
		// MMOpenGL: SSAA factor N (2-4; the blit's AlphaTest/AlphaHack
		// flags mean 3/4): average each N x N block
		const INT N = SSAAFactorOf();
		Out << "// Averages the N x N texels of a picture pixel (MMOpenGL: SSAA)" END_LINE;
		Out << "vec4 texelFetchAvg4( sampler2D Sampler, ivec2 Coords )" END_LINE;
		Out << "{" END_LINE;
		Out << "    ivec2 Base = (Coords / " << N << ") * " << N << ";" END_LINE;
		Out << "    vec4 color = vec4(0.0);" END_LINE;
		Out << "    for ( int y = 0; y < " << N << "; y++ )" END_LINE;
		Out << "        for ( int x = 0; x < " << N << "; x++ )" END_LINE;
		Out << "            color += texelFetch(Sampler, Base + ivec2(x, y), 0);" END_LINE;
		Out << "    return color / " << (INT)(N * N) << ".0;" END_LINE;
		Out << "}" END_LINE;
	}

	Out <<     "// Program, generated by FFragmentShaderWriterBlit::WriteProgram"     END_LINE;
	Out <<     "void main()"                                                          END_LINE;
	Out <<     "{"                                                                    END_LINE;

	// This is a textured blit
	if ( HAS_TEX_0 )
	{
		Out << "    // Base Texture"                                                  END_LINE;
		Out << "    ivec2 Coords = ivec2(FragTexCoords0);"                            END_LINE;
		if ( UseSSAA() )
			Out << "    vec4 Color = texelFetchAvg4(Texture0, Coords);"               END_LINE;
		else if ( UseMultiSampling() )
			Out << "    vec4 Color = textureMultisample(Texture0, Coords);"           END_LINE;
		else
			Out << "    vec4 Color = texelFetch(Texture0, Coords, 0);"                END_LINE;
		Out <<     END_LINE;
	}
	// This is a color flash
	else if ( HAS_COLOR_G )
	{
		Out << "    // Flat color"                                                    END_LINE
		       "    vec4 Color = ColorGlobal;"                                        END_LINE;
	}

	if ( HAS_COLOR_CORRECTION )
	{
		Out << "    // Apply color correction"                                        END_LINE;
		if ( FOpenGLBase::GetShaderBrightness() > 1.0f )
		{
			// Obtains a multiplier required to offset value according to the following
			// formula: ((1 - (2 * value - 1)^2) * 0.25)
			// It has the shape of a parabola with roots in 0,1 and maximum at f(x=0.5)=0.25
			Out << "    float CCValue = max(max3(Color), 0.001);"                         END_LINE;
			Out << "    float CC = (1.0 - square_f(2.0 * CCValue - 1.0)) * 0.25  * (ColorCorrection.w - 1.0);" END_LINE;
			Out << "    Color.rgb = clamp(Color * ((CCValue+CC) / CCValue), 0.0, 1.0).rgb;" END_LINE;
		}
		else if ( FOpenGLBase::GetShaderBrightness() < 1.0f )
		{
			Out << "    Color.rgb *= ColorCorrection.w;"                                  END_LINE;
		}
		Out << "    Color.rgb = pow(Color.rgb, ColorCorrection.rgb);"            END_LINE;

		// MMOpenGL: colour grade (MM_Grade.cpp), in linear light,
		// after brightness and gamma. Not where the game's windows are.
		if ( HAS_TEX_1 )
			Out << "    if ( GradeA.w > 0.5 && texelFetch(Texture1, Coords, 0).a < 0.5 )" END_LINE;
		else
			Out << "    if ( GradeA.w > 0.5 )"                                        END_LINE;
		Out << "    {"                                                                END_LINE;
		Out << "        const vec3 Luma = vec3(0.2126, 0.7152, 0.0722);"             END_LINE;
		Out << "        vec3 L = pow(clamp(Color.rgb, 0.0, 1.0), vec3(2.2));"         END_LINE;
		Out << "        L *= exp2(GradeA.x) * GradeB.rgb;"                            END_LINE;
		Out << "        L = 0.18 * pow(max(L, vec3(0.0)) / 0.18, vec3(GradeA.y));"     END_LINE;
		Out << "        float Y = dot(L, Luma);"                                       END_LINE;
		Out << "        float Sat = max(max3(L) - min(L.r, min(L.g, L.b)), 0.0) / max(max3(L), 1e-5);" END_LINE;
		Out << "        float S = GradeA.z * (1.0 + GradeC.z * (1.0 - clamp(Sat, 0.0, 1.0)));" END_LINE;
		Out << "        L = max(vec3(Y) + (L - vec3(Y)) * S, vec3(0.0));"             END_LINE;
		Out << "        Color.rgb = pow(clamp(L, 0.0, 1.0), vec3(1.0 / 2.2));"        END_LINE;
		Out << "    }"                                                                END_LINE;
	}

	Out <<     "    FinalColor   = Color;"                                        END_LINE;
	Out <<     "}"                                                                    END_LINE;
	Out <<     END_LINE;

}

inline bool FFragmentShaderWriterBlit::UseSSAA() const
{
	return !!(Flags & FGL::Program::BlitSSAA);
}

inline INT FFragmentShaderWriterBlit::SSAAFactorOf() const
{
	return (Flags & FGL::Program::AlphaHack) ? 4 : ((Flags & FGL::Program::AlphaTest) ? 3 : 2);
}
