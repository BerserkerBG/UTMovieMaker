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

static INT CMAA2_GetShaderIndex( GLenum FramebufferFormat )
{
	INT i = INDEX_NONE;
	switch ( FramebufferFormat )
	{
	case GL_RGBA8:    i=0; break;
	case GL_RGB10_A2: i=1; break;
	case GL_RGBA16:   i=2; break;
	}
	return i;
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

	// Compile CMAA2 shaders
	if ( FOpenGLBase::SupportsImageCopy )
	{
		FOpenGLTexture C{};
		GL->SetComputeCMAA2_EdgeDetect(C, 0, 0);
		GL->SetComputeCMAA2_ResetCandidates(0);
		GL->SetComputeCMAA2_FinalizeIndirect(0, 0);
		if ( Compute.Programs.CMAA2_EdgeDetect && Compute.Programs.CMAA2_FinalizeIndirect && Compute.Programs.CMAA2_ResetCandidates )
		{
			FOpenGLTexture E{};     // Probe supported framebuffer formats next.
			C.Format = GL_RGBA8;    GL->SetComputeCMAA2_ProcessCandidates(C, E, 0, 0);
			C.Format = GL_RGB10_A2; GL->SetComputeCMAA2_ProcessCandidates(C, E, 0, 0);
			C.Format = GL_RGBA16;   GL->SetComputeCMAA2_ProcessCandidates(C, E, 0, 0);
		}
	}
}

void FOpenGLBase::ExitCompute()
{
	static constexpr INT Num = 7;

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
	Queries.
-----------------------------------------------------------------------------*/

bool FOpenGLBase::FCompute::SupportsCMAA2( GLenum FramebufferFormat )
{
	INT i = CMAA2_GetShaderIndex(FramebufferFormat);
	return (i >= 0) && (Programs.CMAA2_ProcessCandidates[i] != 0);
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

static void WriteCMAA2_ResetCandidates( FCharWriter& Out )
{
	FShaderWriter::WriteVersion(Out, EPipelineStage::Compute);
	WriteHeader(Out, "CMAA2 Reset Candidates List");

	Out << R"(
layout (local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

layout(std430, binding = 0) writeonly buffer qCandidates
{
    uint Num;
    uint Data[];
} Candidates;

void main()
{
    Candidates.Num = 0u;
}
)";
}

static void WriteCMAA2_EdgeDetect( FCharWriter& Out )
{
	FShaderWriter::WriteVersion(Out, EPipelineStage::Compute);
	WriteHeader(Out, "CMAA2 Edge Detect");

	Out << R"(
#extension GL_KHR_shader_subgroup_basic : enable
#extension GL_KHR_shader_subgroup_ballot : enable
#extension GL_KHR_shader_subgroup_arithmetic : enable

precision highp uimage2D;
precision highp float;

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

uniform sampler2D InTexture;

#define EdgeThreshold 0.10

// Using R32UI for compatibility reasons
// This means we must pack 4 pixels into a single DWORD to keep it memory effective
layout(r32ui, binding = 0) uniform writeonly uimage2D OutEdges;

layout(std430, binding = 1) buffer qCandidates
{
    uint Num;       // Atomic counter
    uint Data[];    // Packed ivec2 (16 bits X, 16 bits Y)
} Candidates;

// Shared Memory (we're turning 16x16 RGBA into a 8x8 R32, neighbors must be sampled too)
shared float SharedLuma[18][18]; // Row major order

// Used for address clamping
ivec2 SrcSizeMinusOne;
)";

	// RGBToLumaForEdges
	Out << FOpenGLBase::CMAA2_GLSL.RGBToLumaForEdges;

	Out << R"(
vec4 LoadSourceColor( ivec2 pixelPos )
{
    pixelPos = clamp(pixelPos, ivec2(0,0), SrcSizeMinusOne );
    return texelFetch(InTexture, pixelPos, 0);
}

uint GetEdges( int sx, int sy )
{
    float L = SharedLuma[sy][sx];

    return 0x1u * uint( abs(L - SharedLuma[sy][sx+1]) > EdgeThreshold)  // Right
         + 0x2u * uint( abs(L - SharedLuma[sy+1][sx]) > EdgeThreshold)  // Bottom (Top in GL!!)
         + 0x4u * uint( abs(L - SharedLuma[sy][sx-1]) > EdgeThreshold)  // Left
         + 0x8u * uint( abs(L - SharedLuma[sy-1][sx]) > EdgeThreshold); // Top (Bottom in GL!!)
}

uint PackEdges( uvec4 Edges )
{
    uint Result = (Edges.x      ) | 
                  (Edges.y <<  8) | 
                  (Edges.z << 16) | 
                  (Edges.w << 24);
    return Result;
}

void main()
{
    int lx = int(gl_LocalInvocationID.x);
    int ly = int(gl_LocalInvocationID.y);
    int ix = int(gl_GlobalInvocationID.x);
    int iy = int(gl_GlobalInvocationID.y);
    SrcSizeMinusOne = textureSize(InTexture, 0) - ivec2(1,1);

    // Every invocation covers:       2x2 RGBA pixels +    1 RGBA for border
    // Every workgroup outputs:       8x8 R32  pixels
    // Every workgroup must sample: 16x16 RGBA pixels + 16x4 RGBA for borders

    // Every workgroup must sample in blocks of 8x8
    // so we'll quantize the blocks first then load 2 per thread
    // 
    // The workgroup covers up to 16x16 color pixels, so up to 2x2 blocks will be loaded.
	// Then we have each invocation sample one color from each block.
	// And finally each invocation samples one unique border color.

    ivec2 BasePos = ivec2(gl_WorkGroupID.xy) * 16;
    int   ox, oy;
    vec4  Pix;

    // Coalesced loads of kernel in 8x8 blocks
    for ( int by=0 ; by<2 ; by++ )
    for ( int bx=0 ; bx<2 ; bx++ )
    {
        ox = lx + (bx * 8); // 0-7 (+ block offset)
        oy = ly + (by * 8); // 0-7 (+ block offset)
        Pix = LoadSourceColor( BasePos + ivec2(ox,oy) );
        SharedLuma[1+oy][1+ox] = RGBToLumaForEdges(Pix.xyz);
    }

    // Load all 16x4 side edges (64 threads used)
    {
        // TODO: use fp16
        float lx16 = float( int(gl_LocalInvocationIndex) & 15 );
        int   ly16 = int(gl_LocalInvocationIndex) / 16;
        vec4 iTBLR  = vec4( equal( ivec4(ly16), ivec4(0,1,2,3) ) );
        vec4 pTBLRx = vec4( lx16 , lx16 , -1.0 , 16.0 );
        vec4 pTBLRy = vec4( -1.0 , 16.0 , lx16 , lx16 );

        ox = int(dot(iTBLR, pTBLRx)); // Choose one of the possible X coordinates
        oy = int(dot(iTBLR, pTBLRy)); // Choose one of the possible Y coordinates
        Pix = LoadSourceColor( BasePos + ivec2(ox,oy) );
        SharedLuma[1+oy][1+ox] = RGBToLumaForEdges(Pix.xyz);
    }


    // Bounds check
	ivec2 OutPos  = ivec2(gl_GlobalInvocationID.xy);
    ivec2 OutSize = imageSize(OutEdges);
    if ( any(greaterThanEqual( OutPos , OutSize )) )
        return;

    memoryBarrierShared();
    barrier();

    uvec4 Edges;
    Edges.x = GetEdges( lx*2 + 1, ly*2 + 1 ); //0,0
    Edges.y = GetEdges( lx*2 + 2, ly*2 + 1 ); //1,0
    Edges.z = GetEdges( lx*2 + 1, ly*2 + 2 ); //0,1
    Edges.w = GetEdges( lx*2 + 2, ly*2 + 2 ); //1,1

    // Pack and store
    uint PackedEdges = PackEdges(Edges);
    imageStore(OutEdges, OutPos, uvec4(PackedEdges,0,0,0) );

    // Add to candidates list
#if defined(GL_KHR_shader_subgroup_ballot) && defined(GL_KHR_shader_subgroup_arithmetic)
    // New: single write - low contention
    uint PackedEdgesCount = subgroupAdd(uint(PackedEdges != 0u));
    if ( PackedEdgesCount != 0 )
    {
        uint iLocal = subgroupExclusiveAdd(uint(PackedEdges != 0u));
        uint iGlobal = 0;

        if ( subgroupElect() ) 
            iGlobal = atomicAdd(Candidates.Num, PackedEdgesCount);
        iGlobal = subgroupBroadcastFirst(iGlobal);

        if ( PackedEdges != 0 )
        {
            uint i = iGlobal + iLocal;
            Candidates.Data[i] = (uint(OutPos.y) << 16) | uint(OutPos.x);
        }
    }

#else
    // Legacy: multiple writes - high contention
    if ( PackedEdges != 0u )
    {
        uint i = atomicAdd(Candidates.Num, 1u);
        
        // Pack coordinates: lower 16 bits = X, upper 16 bits = Y
        // We store Pos/2 (the quad coord) to match Intel's kernel logic
        Candidates.Data[i] = (uint(OutPos.y) << 16) | uint(OutPos.x);
    }
#endif
}
)";
}

static void WriteCMAA2_FinalizeIndirect( FCharWriter& Out )
{
	FShaderWriter::WriteVersion(Out, EPipelineStage::Compute);
	WriteHeader(Out, "CMAA2 Finalize Indirect");

	Out << R"(
layout (local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

layout(std430, binding = 0) buffer qCandidates
{
    uint Num;
    uint Data[];
} Candidates;

layout(std430, binding = 1) buffer qIndirect
{
	uint X;
	uint Y;
	uint Z;
} Indirect;

void main()
{
	// Each group in the next pass will process 64 candidates
	Indirect.X = (Candidates.Num + 63u) / 64u;
	Indirect.Y = 1u;
	Indirect.Z = 1u;
}
)";
}

static void WriteCMAA2_ProcessCandidates( FCharWriter& Out, int OutFormatIndex )
{
	FShaderWriter::WriteVersion(Out, EPipelineStage::Compute);
	WriteHeader(Out, "CMAA2 Process Candidate");

	// Definitions
	Out << R"(
precision highp image2D;
precision highp sampler2D;
precision highp usampler2D;

layout (local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout (binding = 0) uniform sampler2D InTexture;
layout (binding = 1) uniform usampler2D InEdges;

layout (rgb10_a2, binding = 6) uniform writeonly image2D OutTexture; // AA Output

layout (std430, binding = 7) buffer qCandidates
{
    uint Num;
    uint Data[];
} Candidates;

#define c_maxLineLength 86
//static const uint c_maxLineLength = 86;
         
// there's a fallback for extreme cases (observed with this value set to 256 or below) in which case image will remain correct but performance will suffer
#define CMAA2_BLEND_ITEM_SLM_SIZE 768u
shared uint  g_groupSharedBlendItemCount;
shared uvec2 g_groupSharedBlendItems[ CMAA2_BLEND_ITEM_SLM_SIZE ];

#define MaxTraceLength 16

#define EDGE_RIGHT  0x1u
#define EDGE_BOTTOM 0x2u
#define EDGE_LEFT   0x4u
#define EDGE_TOP    0x8u

#define CMAA2_EXTRA_SHARPNESS 0

)";

	// LoadSourceColor
	Out << R"(
vec4 LoadSourceColor(ivec2 pixelPos)               { return texelFetch(InTexture, pixelPos, 0); }
vec4 LoadSourceColor(ivec2 pixelPos, ivec2 offset) { return texelFetch(InTexture, pixelPos + offset, 0); }
)";

	// ExtractEdge
	Out << R"(
uint ExtractEdge( uint PackedEdge, int x, int y )
{
    return (PackedEdge >> (8 * (x + y * 2))) & 0xFFu;
}
)";

	// LoadEdge
	Out << R"(
uint LoadEdge( ivec2 PixelPos )
{
    uint PackedEdge = texelFetch(InEdges, PixelPos / 2, 0).x;
    return ExtractEdge( PackedEdge, PixelPos.x & 1, PixelPos.y & 1 );
}
uint LoadEdge(ivec2 PixelPos, ivec2 Offset) { return LoadEdge(PixelPos + Offset); }
)";


	Out << FOpenGLBase::CMAA2_GLSL.UnpackEdgesFlt;
	Out << FOpenGLBase::CMAA2_GLSL.CollectBlendZs;
	Out << FOpenGLBase::CMAA2_GLSL.ProcessBlendZs;
    Out << FOpenGLBase::CMAA2_GLSL.DetectZsHorizontal;
	Out << FOpenGLBase::CMAA2_GLSL.FindZLineLengths;
	Out << FOpenGLBase::CMAA2_GLSL.ComputeSimpleShapeBlendValues;
	Out << FOpenGLBase::CMAA2_GLSL.DetectComplexShapes;
	Out << FOpenGLBase::CMAA2_GLSL.BlendSimpleShape;

	Out << R"(
void ProcessPixel( ivec2 p, uint EdgeC, uvec4 EdgeLRTB )
{
//    if (EdgeC != 0u)
    {
        vec4 edges       = UnpackEdgesFlt( EdgeC      );
        vec4 edgesLeft   = UnpackEdgesFlt( EdgeLRTB.x );
        vec4 edgesRight  = UnpackEdgesFlt( EdgeLRTB.y );
        vec4 edgesBottom = UnpackEdgesFlt( EdgeLRTB.w );
        vec4 edgesTop    = UnpackEdgesFlt( EdgeLRTB.z );
        imageStore(OutTexture, p, BlendSimpleShape(p, edges, edgesLeft, edgesRight, edgesBottom, edgesTop));

        DetectComplexShapes(p, edges, edgesLeft, edgesRight, edgesBottom, edgesTop);
	}
}

void main() 
{
    // Initialize the blend item counter to 0 and synchronize
    if ( gl_LocalInvocationID.x == 0u )
        g_groupSharedBlendItemCount = 0u;
    barrier();

    uint i = gl_GlobalInvocationID.x;
    if ( i < Candidates.Num )
    {
        // Unpack 2x2 Quad coordinate
        uint PackedXY = Candidates.Data[i];
        ivec2 QuadPos = ivec2(PackedXY & 0xFFFFu, PackedXY >> 16);

        // Preload all edges used for simple shape processing
        uint PackedEdges;

        // Load 2x2 Quad edges (center) - take all 4
        PackedEdges = texelFetch(InEdges, QuadPos, 0).x;
        uint EdgesTL  = ( PackedEdges       )  &  0xFFu;
        uint EdgesTR  = ( PackedEdges >>  8 )  &  0xFFu;
        uint EdgesBL  = ( PackedEdges >> 16 )  &  0xFFu;
        uint EdgesBR  = ( PackedEdges >> 24 );

        // Load 2x2 Quad edges (left) - take the 2 to the right
        PackedEdges = texelFetch(InEdges, QuadPos + ivec2(-1, 0), 0).x;
        uint EdgesTLL = ( PackedEdges >>  8 )  &  0xFFu;
        uint EdgesBLL = ( PackedEdges >> 24 );

        // Load 2x2 Quad edges (right) - take the 2 to the left
        PackedEdges = texelFetch(InEdges, QuadPos + ivec2(+1, 0), 0).x;
        uint EdgesTRR = ( PackedEdges       )  &  0xFFu;
        uint EdgesBRR = ( PackedEdges >> 16 )  &  0xFFu;

        // Load 2x2 Quad edges (top) - take the 2 to the bottom
        PackedEdges = texelFetch(InEdges, QuadPos + ivec2( 0,-1), 0).x;
        uint EdgesTTL = ( PackedEdges >> 16 )  &  0xFFu;
        uint EdgesTTR = ( PackedEdges >> 24 );

        // Load 2x2 Quad edges (bottom) - take the 2 to the top
        PackedEdges = texelFetch(InEdges, QuadPos + ivec2( 0,+1), 0).x;
        uint EdgesBBL = ( PackedEdges       )  &  0xFFu;
        uint EdgesBBR = ( PackedEdges >>  8 )  &  0xFFu;

        // Queue pixels for work using a compacted array
        uvec2 BasePos = uvec2(QuadPos * 2);
        uint q = 0u;
        uvec3 qData0[4]; // PosX   , PosY   , EdgesC
        uvec4 qData1[4]; // EdgesL , EdgesR , EdgesT , EdgesB
        if ( EdgesTL != 0u )
        {
            qData0[q  ] = uvec3( BasePos + uvec2(0u,0u) , EdgesTL );
            qData1[q++] = uvec4( EdgesTLL , EdgesTR  , EdgesTTL , EdgesBL  );
        }
        if ( EdgesTR != 0u )
        {
            qData0[q  ] = uvec3( BasePos + uvec2(1u,0u) , EdgesTR );
            qData1[q++] = uvec4( EdgesTL  , EdgesTRR , EdgesTTR , EdgesBR  );
        }
        if ( EdgesBL != 0u )
        {
            qData0[q  ] = uvec3( BasePos + uvec2(0u,1u) , EdgesBL );
            qData1[q++] = uvec4( EdgesBLL , EdgesBR  , EdgesTL  , EdgesBBL );
        }
        if ( EdgesBR != 0u )
        {
            qData0[q  ] = uvec3( BasePos + uvec2(1u,1u) , EdgesBR );
            qData1[q++] = uvec4( EdgesBL  , EdgesBRR , EdgesTR  , EdgesBBR );
        }

        // Process all queued pixels
        for ( i=0u ; i<q ; i++ )
            ProcessPixel(ivec2(qData0[i].xy), qData0[i].z, qData1[i] );
    }

	barrier();

	ProcessBlendZs();
}
)";

	// Ugly but works
	if ( OutFormatIndex != 1 ) // rgb10_a2
	{
		char* Str = strstr(&Out.Data(0), "rgb10_a2");
		GL_DEV_CHECK(Str);
		if ( OutFormatIndex == 2 )
			OverwriteChars(Str, "rgba16  "); // Add 2 spaces to overwrite the entire "rgb10_a2" part
		if ( OutFormatIndex == 0 )
			OverwriteChars(Str, "rgba8   "); // Add 3 spaces to overwrite the entire "rgb10_a2" part
	}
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

void FOpenGLBase::SetComputeCMAA2_ResetCandidates( GLuint CandidatesBuffer )
{
	guard(FOpenGLBase::SetComputeCMAA2_ResetCandidates);

	bool bCompileOnly = (CandidatesBuffer == 0);

	if ( !Compute.Programs.CMAA2_ResetCandidates )
	{
		// Write and compile shader
		FCharWriter Out;
		WriteCMAA2_ResetCandidates(Out);
		if ( !CreateAndCompileShader(*Out, Compute.Shaders.CMAA2_ResetCandidates, Compute.Programs.CMAA2_ResetCandidates, bCompileOnly) )
			return;
	}

	if ( bCompileOnly )
		return;

	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, CandidatesBuffer);
	glUseProgram(Compute.Programs.CMAA2_ResetCandidates);

	unguard;
}

void FOpenGLBase::SetComputeCMAA2_EdgeDetect( const FOpenGLTexture& InputTexture, GLuint OutputImage, GLuint CandidatesBuffer )
{
	guard(FOpenGLBase::SetComputeCMAA2_EdgeDetect);

	bool bCompileOnly = (InputTexture.Texture == 0);

	if ( !Compute.Programs.CMAA2_EdgeDetect )
	{
		// Write and compile shader
		FCharWriter Out;
		WriteCMAA2_EdgeDetect(Out);
		if ( !CreateAndCompileShader(*Out, Compute.Shaders.CMAA2_EdgeDetect, Compute.Programs.CMAA2_EdgeDetect, bCompileOnly) )
			return;

		// Init uniform tracker
		PaletteTextureUpdateUniform.Location = 1;
		PaletteTextureUpdateUniform.Value = FGL::uint32x2(INDEX_NONE, INDEX_NONE);
	}

	if ( bCompileOnly )
		return;

	TextureUnits.SetActive(0);
	TextureUnits.Bind(InputTexture);

	glBindImageTexture(0, OutputImage, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32UI); // TODO: STATE CHECK
	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, CandidatesBuffer);
	glUseProgram(Compute.Programs.CMAA2_EdgeDetect);

	unguard;
}

void FOpenGLBase::SetComputeCMAA2_FinalizeIndirect( GLuint CandidatesBuffer, GLuint IndirectBuffer )
{
	guard(FOpenGLBase::SetComputeCMAA2_FinalizeIndirect);

	bool bCompileOnly = (CandidatesBuffer == 0);

	if ( !Compute.Programs.CMAA2_FinalizeIndirect )
	{
		// Write and compile shader
		FCharWriter Out;
		WriteCMAA2_FinalizeIndirect(Out);
		if ( !CreateAndCompileShader(*Out, Compute.Shaders.CMAA2_FinalizeIndirect, Compute.Programs.CMAA2_FinalizeIndirect, bCompileOnly) )
			return;
	}

	if ( bCompileOnly )
		return;

	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, CandidatesBuffer);
	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, IndirectBuffer);
	glUseProgram(Compute.Programs.CMAA2_FinalizeIndirect);

	unguard;
}

void FOpenGLBase::SetComputeCMAA2_ProcessCandidates( const FOpenGLTexture& InputColor, const FOpenGLTexture& InputEdges, GLuint CandidatesBuffer, GLuint OutputColorImage )
{
	guard(FOpenGLBase::SetComputeCMAA2_ProcessCandidates);

	bool bCompileOnly = (InputColor.Texture == 0);

	// Output image layout is format dependent.
	// Create one shader per supported framebuffer format
	INT i = CMAA2_GetShaderIndex(InputColor.Format);
	if ( i == INDEX_NONE )
		return; // !!

	if ( !Compute.Programs.CMAA2_ProcessCandidates[i] )
	{
		// Write and compile shader
		FCharWriter Out;
		WriteCMAA2_ProcessCandidates(Out, i);
		if ( !CreateAndCompileShader(*Out, Compute.Shaders.CMAA2_ProcessCandidates[i], Compute.Programs.CMAA2_ProcessCandidates[i], bCompileOnly) )
			return;
	}

	if ( bCompileOnly )
		return;

	TextureUnits.SetActive(0);
	TextureUnits.Bind(InputColor);
	TextureUnits.SetActiveNoCheck(1);
	TextureUnits.Bind(InputEdges);

	glBindImageTexture(6, OutputColorImage, 0, GL_FALSE, 0, GL_WRITE_ONLY, InputColor.Format); // TODO: STATE CHECK
	BindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, CandidatesBuffer);
	glUseProgram(Compute.Programs.CMAA2_ProcessCandidates[i]);

	unguard;
}
