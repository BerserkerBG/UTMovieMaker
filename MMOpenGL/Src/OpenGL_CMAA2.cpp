/*=============================================================================
	OpenGL_CMAA2.cpp: OpenGL CMAA2 boilerplate.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

#include "OpenGL_TextureFormat.h"

typedef UOpenGLRenderDevice::FOffscreen FOffscreen;

static void CreateColorTextures( FOffscreen& Offscreen );
static void DestroyColorTextures( FOffscreen& Offscreen );

static void CreateEdgesTextures( FOffscreen& Offscreen );
static void DestroyEdgesTextures( FOffscreen& Offscreen );

static void CreateCandidateBuffers( FOffscreen& Offscreen );
static void DestroyCandidateBuffers( FOffscreen& Offscreen );

static void CreateIndirectBuffers( FOffscreen& Offscreen );
static void DestroyIndirectBuffers( FOffscreen& Offscreen );

/*-----------------------------------------------------------------------------
	Utils.
-----------------------------------------------------------------------------*/

// MOVE TO FOPENGLBASE?
template <typename BUFFER_T, size_t N>
inline void DeleteAll( BUFFER_T (&Buffers)[N] )
{
	for ( size_t i=0; i<N; i++ )
		FOpenGLBase::Delete( Buffers[i] );
}

static const FTextureFormatInfo& GetFramebufferFormatInfo( FOffscreen& Offscreen )
{
	switch ( Offscreen.ColorAttachment[0].Texture.Format )
	{
	default:
	case GL_RGBA8:    return FTextureFormatInfo::Get(TEXF_RGBA8_);
	case GL_RGB10_A2: return FTextureFormatInfo::Get(TEXF_RGB10A2);
	case GL_RGBA16:   return FTextureFormatInfo::Get(TEXF_RGBA16);
	}
}


/*-----------------------------------------------------------------------------
	Locals.
-----------------------------------------------------------------------------*/

//
// Color Textures
//
static void CreateColorTextures( FOffscreen& Offscreen )
{
	if ( GL_DEV && Offscreen.CMAA2.Color[0].Texture )
		debugf(NAME_DevGraphics, TEXT("CMAA2 attempting to re-create color textures without prior destruction"));

	FOpenGLBase* GL = FOpenGLBase::ActiveInstance;
	GLsizei Width = Offscreen.Width;
	GLsizei Height = Offscreen.Height;
	const FTextureFormatInfo& Fmt = GetFramebufferFormatInfo( Offscreen );

	DestroyColorTextures( Offscreen );

	for ( INT i=0; i<Offscreen.Buffers; i++ )
	{
		FOpenGLTexture& Tex = Offscreen.CMAA2.Color[i];

		Tex.Create(GL_TEXTURE_2D);
		GL->TextureUnits.Bind(Tex);
		FOpenGLBase::SetTextureStorage(Tex, Fmt, Width, Height, 1, 1);
		FOpenGLBase::SetTextureFilters(Tex, false);
	}

	GL->TextureUnits.Unbind();
}

static void DestroyColorTextures( FOffscreen& Offscreen )
{
	for ( INT i=0; i<Offscreen.Buffers; i++ )
		if ( Offscreen.CMAA2.Color[i].Texture )
		{
			FOpenGLBase::glDeleteTextures(1, &Offscreen.CMAA2.Color[i].Texture);
			Offscreen.CMAA2.Color[i].Texture = 0;
		}
	appMemzero(Offscreen.CMAA2.Color, sizeof(Offscreen.CMAA2.Color));
}

//
// Edges Textures
//
static void CreateEdgesTextures( FOffscreen& Offscreen )
{
	if ( GL_DEV && Offscreen.CMAA2.Edges[0].Texture )
		debugf(NAME_DevGraphics, TEXT("CMAA2 attempting to re-create edges textures without prior destruction"));

	FOpenGLBase* GL = FOpenGLBase::ActiveInstance;
	GLsizei Width  = (Offscreen.Width  + 1) / 2;
	GLsizei Height = (Offscreen.Height + 1) / 2;
	const FTextureFormatInfo& Fmt = FTextureFormatInfo::Get(TEXF_R32_UI);

	DestroyEdgesTextures( Offscreen );

	for ( INT i=0; i<Offscreen.Buffers; i++ )
	{
		FOpenGLTexture& Tex = Offscreen.CMAA2.Edges[i];

		Tex.Create(GL_TEXTURE_2D);
		GL->TextureUnits.Bind(Tex);
		FOpenGLBase::SetTextureStorage(Tex, Fmt, Width, Height, 1, 1);
		FOpenGLBase::glTexParameteri(Tex.Target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(Tex.Target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	}

	GL->TextureUnits.Unbind();
}

static void DestroyEdgesTextures( FOffscreen& Offscreen )
{
	for ( INT i=0; i<Offscreen.Buffers; i++ )
		if ( Offscreen.CMAA2.Edges[i].Texture )
		{
			FOpenGLBase::glDeleteTextures(1, &Offscreen.CMAA2.Edges[i].Texture);
			Offscreen.CMAA2.Edges[i].Texture = 0;
		}
	appMemzero(Offscreen.CMAA2.Edges, sizeof(Offscreen.CMAA2.Edges));
}

//
// Candidates Buffer
//
static void CreateCandidateBuffers( FOffscreen& Offscreen )
{
	if ( GL_DEV && Offscreen.CMAA2.Candidates[0].Buffer )
		debugf(NAME_DevGraphics, TEXT("CMAA2 attempting to re-create candidate buffers without prior destruction"));

	DestroyCandidateBuffers( Offscreen );

	FOpenGLBase* GL = FOpenGLBase::ActiveInstance;
	GLsizeiptr Size = sizeof(GLuint) * (1 + ((Offscreen.Width+1) / 2) * ((Offscreen.Height+1) / 2));

	for ( INT i=0; i<Offscreen.Buffers; i++ )
	{
		FOpenGLBase::CreateMutable(Offscreen.CMAA2.Candidates[i], Size, nullptr, GL_DYNAMIC_DRAW);

		// No efficient native sub-buffer reset, use a compute shader
		GL->SetComputeCMAA2_ResetCandidates(Offscreen.CMAA2.Candidates[i].Buffer);
		GL_DEV_CHECK(FOpenGLBase::Compute.Programs.CMAA2_ResetCandidates);
		FOpenGLBase::glDispatchCompute(1, 1, 1);
	}
}

static void DestroyCandidateBuffers( FOffscreen& Offscreen )
{
	DeleteAll( Offscreen.CMAA2.Candidates );
}

//
// Indirect Buffer
//
static void CreateIndirectBuffers( FOffscreen& Offscreen )
{
	if ( GL_DEV && Offscreen.CMAA2.Indirect[0].Buffer )
		debugf(NAME_DevGraphics, TEXT("CMAA2 attempting to re-create indirect buffers without prior destruction"));

	DestroyIndirectBuffers(Offscreen);

	for ( INT i=0; i<Offscreen.Buffers; i++ )
		FOpenGLBase::Create( Offscreen.CMAA2.Indirect[i] );
}

static void DestroyIndirectBuffers(FOffscreen& Offscreen)
{
	DeleteAll( Offscreen.CMAA2.Indirect );
}


/*-----------------------------------------------------------------------------
	UOpenGLRenderDevice.
-----------------------------------------------------------------------------*/

bool UOpenGLRenderDevice::CMAA2_Init( FOffscreen& InOffscreen )
{
	CMAA2_Destroy( InOffscreen );

	CreateColorTextures( InOffscreen );
	CreateEdgesTextures( InOffscreen );
	CreateCandidateBuffers( InOffscreen );
	CreateIndirectBuffers( InOffscreen );

	return true;
}

void UOpenGLRenderDevice::CMAA2_Run( FOffscreen& InOffscreen )
{
	const INT                    i          = InOffscreen.CurrentBuffer;
	const FOpenGLTexture&        Color      = InOffscreen.ColorAttachment[i].Texture;
	const FOpenGLTexture&        Color2     = InOffscreen.CMAA2.Color[i];
	const FOpenGLTexture&        Edges      = InOffscreen.CMAA2.Edges[i];
	const FOpenGLBuffer&         Candidates = InOffscreen.CMAA2.Candidates[i];
	const FOpenGLBufferIndirect& Indirect   = InOffscreen.CMAA2.Indirect[i];

	GL_DEV_CHECK(Color.Texture != 0);
	GL_DEV_CHECK(Color2.Texture != 0);
	GL_DEV_CHECK(Edges.Texture != 0);
	GL_DEV_CHECK(Color.USize == Color2.USize);
	GL_DEV_CHECK(Color.VSize == Color2.VSize);
	GL_DEV_CHECK((Color.USize + 1) / 2 == Edges.USize);
	GL_DEV_CHECK((Color.VSize + 1) / 2 == Edges.VSize);

	GL_DEV_CHECK(FOpenGLBase::ActiveInstance);
	FOpenGLBase* GL = FOpenGLBase::ActiveInstance;

	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);

	// Backup the framebuffer so we can blend shapes into it without memory contentions.
	FOpenGLBase::glCopyImageSubData(Color.Texture, GL_TEXTURE_2D,  // srcName, srcTarget
	                                0, 0, 0, 0,                    // srcLevel, srcX, srcY, srcZ
	                                Color2.Texture, GL_TEXTURE_2D, // dstName, dstTarget
	                                0, 0, 0, 0,                    // dstLevel, dstX, dstY, dstZ
	                                Color.USize, Color.VSize, 1);  // width, height, depth
	

	// Reset candidates
	GL->SetComputeCMAA2_ResetCandidates( Candidates.Buffer );
	FOpenGLBase::glDispatchCompute(1, 1, 1);

	// We do not care about the Edges texture's current contents
	FOpenGLBase::glInvalidateTexImage(Edges.Texture, 0);

	// Run edge detect on Color to allow the copy to Color2 to run concurrently.
	// 8x8 invocations processing 16x16 colors, outputting 8x8 edges
	FOpenGLBase::glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
	GL->SetComputeCMAA2_EdgeDetect(Color, Edges.Texture, Candidates.Buffer);
	const GLuint Workgroups_X = Align(Edges.USize, 8) / 8;
	const GLuint Workgroups_Y = Align(Edges.VSize, 8) / 8;
	const GLuint Workgroups_Z = 1;
	FOpenGLBase::glDispatchCompute(Workgroups_X, Workgroups_Y, Workgroups_Z);

	// Set the indirect dispatch buffer
	// 1 invocation
	FOpenGLBase::glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
	GL->SetComputeCMAA2_FinalizeIndirect(Candidates.Buffer, Indirect.Buffer);
	FOpenGLBase::glDispatchCompute(1, 1, 1);

	// Process candidates using the above indirect parameter
	// 64 invocations per wave processing one candidate each
	FOpenGLBase::glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
	GL->SetComputeCMAA2_ProcessCandidates(Color2, Edges, Candidates.Buffer, Color.Texture);
	FOpenGLBase::glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, Indirect.Buffer);
	FOpenGLBase::glDispatchComputeIndirect(0);
	FOpenGLBase::glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, 0);

	// Wait for writes to framebuffer attachments to complete before blitting
	FOpenGLBase::glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

	// Unbind Texture units (currently at unit 1)
	GL->TextureUnits.Unbind();
	GL->TextureUnits.SetActiveNoCheck(0);
	GL->TextureUnits.Unbind();

	// Unbind program (disables GLSL shader in ARB mode)
	FOpenGLBase::glUseProgram(0);
}

void UOpenGLRenderDevice::CMAA2_Destroy( FOffscreen& InOffscreen )
{
	DestroyIndirectBuffers( InOffscreen );
	DestroyCandidateBuffers( InOffscreen );
	DestroyEdgesTextures( InOffscreen );
	DestroyColorTextures( InOffscreen );
}


/*-----------------------------------------------------------------------------
	GLSL.
-----------------------------------------------------------------------------*/

const char* FOpenGLBase::FCMAA2_GLSL::RGBToLumaForEdges = R"(
// color -> log luma-for-edges conversion
float RGBToLumaForEdges( vec3 linearRGB )
{
#if 0
    // this matches Miniengine luma path
    float Luma = dot( linearRGB, vec3(0.212671, 0.715160, 0.072169) );
    return log2(1 + Luma * 15) / 4;
#else
    // this is what original FXAA (and consequently CMAA2) use by default - these coefficients correspond to Rec. 601 and those should be
    // used on gamma-compressed components (see https://en.wikipedia.org/wiki/Luma_(video)#Rec._601_luma_versus_Rec._709_luma_coefficients), 
    float luma = dot( sqrt( linearRGB.rgb ), vec3( 0.299, 0.587, 0.114 ) );  // http://en.wikipedia.org/wiki/CCIR_601
    // using sqrt luma for now but log luma like in miniengine provides a nicer curve on the low-end
    return luma;
#endif
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::UnpackEdgesFlt = R"(
vec4 UnpackEdgesFlt( uint value )
{
    vec4 ret;
    ret.x = float((value & 0x01u) != 0u);
    ret.y = float((value & 0x02u) != 0u);
    ret.z = float((value & 0x04u) != 0u);
    ret.w = float((value & 0x08u) != 0u);
    return ret;
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::CollectBlendZs = R"(
bool CollectBlendZs( ivec2 screenPos, bool horizontal, bool invertedZShape, float shapeQualityScore, float lineLengthLeft, float lineLengthRight, vec2 stepRight )
{
    const float c_symmetryCorrectionOffset = 0.22;
    float leftOdd = c_symmetryCorrectionOffset * mod(lineLengthLeft, 2.0);
    float rightOdd = c_symmetryCorrectionOffset * mod(lineLengthRight, 2.0);

#if CMAA2_EXTRA_SHARPNESS
    float c_dampeningEffect = 0.11;
#else
    float c_dampeningEffect = 0.15;
#endif
    float dampenEffect = clamp( float(lineLengthLeft + lineLengthRight - shapeQualityScore) * c_dampeningEffect, 0.0, 1.0 );

    float loopFrom = -floor( ( lineLengthLeft  + 1.0 ) / 2.0 ) + 1.0;
    float loopTo   =  floor( ( lineLengthRight + 1.0 ) / 2.0 );
    
    uint blendItemCount = uint(loopTo - loopFrom + 1.0);
    uint itemIndex = atomicAdd( g_groupSharedBlendItemCount, blendItemCount );

    // safety
    if( (itemIndex+blendItemCount) > CMAA2_BLEND_ITEM_SLM_SIZE )
        return false;

    float totalLength = (loopTo - loopFrom) + 1.0 - leftOdd - rightOdd;
    float lerpStep = 1.0 / totalLength;

    float lerpFromK = (0.5 - leftOdd - loopFrom) * lerpStep;

    uint itemHeader     = uint(screenPos.x << 18) /*| (msaaSampleIndex << 14)*/ | uint(screenPos.y);
    uint itemValStatic  = (uint(horizontal) << 31) | (uint(invertedZShape) << 30);

    for( float i = loopFrom; i <= loopTo; i+=1.0 )
    {
        float lerpVal = lerpStep * i + lerpFromK;

        float secondPart = float(i > 0.0);
        float srcOffset = 1.0 - secondPart * 2.0;

        float lerpK = (lerpStep * i + lerpFromK) * srcOffset + secondPart;
        lerpK = clamp(lerpK * dampenEffect, 0.0, 1.0);

        uvec2 encodedItem;
        encodedItem.x = itemHeader;
        encodedItem.y = itemValStatic | ((uint(i+256.0) /*& 0x3FF*/) << 20) | ( (uint(srcOffset+256.0) /*& 0x3FF*/ ) << 10 ) | uint( lerpK * 1023.0 + 0.5 );
        g_groupSharedBlendItems[itemIndex++] = encodedItem;
    }
    return true;
}
)";


const char* FOpenGLBase::FCMAA2_GLSL::ProcessBlendZs = R"(
void ProcessBlendZs()
{
    const uint groupThreadCount = gl_WorkGroupSize.x;
    uint groupThreadID = gl_LocalInvocationID.x;

    uint totalItemCount = min(CMAA2_BLEND_ITEM_SLM_SIZE, g_groupSharedBlendItemCount );

    // spread items into waves
    uint loops = (totalItemCount+(groupThreadCount-1u)-groupThreadID)/groupThreadCount;

    for( uint loop=0u; loop<loops; loop++ )
    {
        uint    index           = loop * groupThreadCount + groupThreadID;

        uvec2   itemVal         = g_groupSharedBlendItems[index];

        uvec2   startingPos     = uvec2( (itemVal.x >> 18) /*& 0x3FFFu*/, itemVal.x & 0x3FFFu );

        bool  itemHorizontal  = ((itemVal.y >> 31) & 1u) != 0u;
        bool  itemInvertedZ   = ((itemVal.y >> 30) & 1u) != 0u;
        float itemStepIndex   = float((itemVal.y >> 20) & 0x3FFu) - 256.0;
        float itemSrcOffset   = float((itemVal.y >> 10) & 0x3FFu) - 256.0;
        float itemLerpK       = float(itemVal.y & 0x3FFu) / 1023.0;

        ivec2 itemStepRight    = itemHorizontal ? ivec2( 1, 0 ) : ivec2( 0,-1 );
        ivec2 itemBlendDir     = itemHorizontal ? ivec2( 0,-1 ) : ivec2(-1, 0 );
        if( itemInvertedZ )
            itemBlendDir = -itemBlendDir;

        ivec2 itemPixelPos    = ivec2(startingPos) + itemStepRight * int(itemStepIndex);

        vec4 colorCenter    = LoadSourceColor( itemPixelPos );
        vec4 colorFrom      = LoadSourceColor( itemPixelPos + itemBlendDir * int(itemSrcOffset) );
        vec4 outputColor    = mix( colorCenter, colorFrom, itemLerpK );

        imageStore(OutTexture, ivec2(itemPixelPos), outputColor);

        //StoreColorSample( itemPixelPos.xy, outputColor, true, 0 );
    }
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::DetectZsHorizontal = R"(
void DetectZsHorizontal( vec4 edges, vec4 edgesM1P0, vec4 edgesP1P0, vec4 edgesP2P0, out float invertedZScore, out float normalZScore )
{
    // Inverted Z case:
    //   __
    //  X|
    // --
    {
        invertedZScore  = edges.r * edges.g *                edgesP1P0.a;
        invertedZScore  *= 2.0 + (edgesM1P0.g + edgesP2P0.a) - (edges.a + edgesP1P0.g) - 0.7 * (edgesP2P0.g + edgesM1P0.a + edges.b + edgesP1P0.r);
    }

    // Normal Z case:
    // __
    //  X|
    //   --
    {
        normalZScore    = edges.r * edges.a *                edgesP1P0.g;
        normalZScore    *= 2.0 + (edgesM1P0.a + edgesP2P0.g) - (edges.g + edgesP1P0.a) - 0.7 * (edgesP2P0.a + edgesM1P0.g + edges.b + edgesP1P0.r);
    }
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::FindZLineLengths = R"(
void FindZLineLengths( out float lineLengthLeft, out float lineLengthRight, ivec2 screenPos, bool horizontal, bool invertedZShape, const vec2 stepRight)
{
    /////////////////////////////////////////////////////////////////////////////////////////////////////////
    // TODO: a cleaner and faster way to get to these - a precalculated array indexing maybe?
    uint maskLeft, bitsContinueLeft, maskRight, bitsContinueRight;
    {
        // Horizontal (vertical is the same, just rotated 90- counter-clockwise)
        // Inverted Z case:              // Normal Z case:
        //   __                          // __
        //  X|                           //  X|
        // --                            //   --
        uint maskTraceLeft, maskTraceRight;

        if( horizontal )
        {
            maskTraceLeft = 0x08u; // tracing top edge
            maskTraceRight = 0x02u; // tracing bottom edge
        }
        else
        {
            maskTraceLeft = 0x04u; // tracing left edge
            maskTraceRight = 0x01u; // tracing right edge
        }
        if( invertedZShape )
        {
            uint temp = maskTraceLeft;
            maskTraceLeft = maskTraceRight;
            maskTraceRight = temp;
        }
        maskLeft = maskTraceLeft;
        bitsContinueLeft = maskTraceLeft;
        maskRight = maskTraceRight;
        bitsContinueRight = maskTraceRight;
    }
    /////////////////////////////////////////////////////////////////////////////////////////////////////////

    bool continueLeft = true;
    bool continueRight = true;
    lineLengthLeft = 1.0;
    lineLengthRight = 1.0;

    while ( true )
    {
        uint edgeLeft  = LoadEdge( screenPos, ivec2(-stepRight *   lineLengthLeft)         );
        uint edgeRight = LoadEdge( screenPos, ivec2( stepRight * ( lineLengthRight + 1.0) ));

        // stop on encountering 'stopping' edge (as defined by masks)
        continueLeft   = continueLeft  && ( (edgeLeft & maskLeft)   != 0u );
        continueRight  = continueRight && ( (edgeRight & maskRight) != 0u );

        lineLengthLeft  += float(continueLeft);
        lineLengthRight += float(continueRight);

        float maxLR = max( lineLengthRight, lineLengthLeft );

        // both stopped? cause the search end by setting maxLR to max length.
        if( !continueLeft && !continueRight )
            maxLR = float(c_maxLineLength);

        // either the longer one is ahead of the smaller (already stopped) one by more than a factor of x, or both
        // are stopped - end the search.
#if CMAA2_EXTRA_SHARPNESS
        if( maxLR >= min( float(c_maxLineLength), (1.20 * min( lineLengthRight, lineLengthLeft ) - 0.20) ) )
#else
        if( maxLR >= min( float(c_maxLineLength), (1.25 * min( lineLengthRight, lineLengthLeft ) - 0.25) ) )
#endif
            break;
    }
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::ComputeSimpleShapeBlendValues = R"(
vec4 ComputeSimpleShapeBlendValues( vec4 edges, vec4 edgesLeft, vec4 edgesRight, vec4 edgesTop, vec4 edgesBottom, const bool dontTestShapeValidity )
{
    // a 3x3 kernel for higher quality handling of L-based shapes (still rather basic and conservative)
    float fromRight   = edges.r;
    float fromBelow   = edges.g;
    float fromLeft    = edges.b;
    float fromAbove   = edges.a;

    // Higor: fonts in Unreal are not anti-aliased, this causes too much blurring so always treat as extra sharp
#if CMAA2_EXTRA_SHARPNESS || 1
    float blurCoeff = 0.07;
#else
    float blurCoeff = 0.10;
#endif

    float numberOfEdges = dot( edges, vec4( 1, 1, 1, 1 ) );
    float numberOfEdgesAllAround = dot(edgesLeft.bga + edgesRight.rga + edgesTop.rba + edgesBottom.rgb, vec3( 1, 1, 1 ) );

    // skip if already tested for before calling this function
    if( !dontTestShapeValidity )
    {
        // No blur for straight edge
        if( numberOfEdges == 1.0 )
            blurCoeff = 0.0;

        // L-like step shape ( only blur if it's a corner, not if it's two parallel edges)
        if( numberOfEdges == 2.0 )
            blurCoeff *= ( ( float(1.0) - fromBelow * fromAbove ) * ( float(1.0) - fromRight * fromLeft ) );
    }

    // L-like step shape
    if( numberOfEdges == 2.0 )
    {
        blurCoeff *= 0.75;

        float k = 0.9;
        fromRight += k * (edges.g * edgesTop.r    * (1.0-edgesLeft.g)   + edges.a * edgesBottom.r  * (1.0-edgesLeft.a)  );
        fromBelow += k * (edges.b * edgesRight.g  * (1.0-edgesTop.b)    + edges.r * edgesLeft.g    * (1.0-edgesTop.r)   );
        fromLeft  += k * (edges.a * edgesBottom.b * (1.0-edgesRight.a)  + edges.g * edgesTop.b     * (1.0-edgesRight.g) );
        fromAbove += k * (edges.r * edgesLeft.a   * (1.0-edgesBottom.r) + edges.b * edgesRight.a   * (1.0-edgesBottom.b));
    }

    // if( numberOfEdges == 3.0 )
    //     blurCoeff *= 0.95;

    // Dampen the blurring effect when lots of neighbouring edges - additionally preserves text and texture detail
#if CMAA2_EXTRA_SHARPNESS
    blurCoeff *= clamp( 1.15 - numberOfEdgesAllAround / 8.0,  0.0, 1.0 );
#else
    blurCoeff *= clamp( 1.30 - numberOfEdgesAllAround / 10.0, 0.0, 1.0 );
#endif

    return vec4( fromLeft, fromAbove, fromRight, fromBelow ) * blurCoeff;
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::DetectComplexShapes = R"(
void DetectComplexShapes(ivec2 coord, vec4 edges, vec4 edgesLeft, vec4 edgesRight, vec4 edgesBottom, vec4 edgesTop)
{
    float invertedZScore = 0.0;
    float normalZScore = 0.0;
    float maxScore = 0.0;
    bool horizontal = true;
    bool invertedZ = false;
    // float shapeQualityScore;    // 0 - best quality, 1 - some edges missing but ok, 2 & 3 - dubious but better than nothing

    /////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // horizontal
    {
        vec4 edgesM1P0 = edgesLeft;
        vec4 edgesP1P0 = edgesRight;
        vec4 edgesP2P0 = UnpackEdgesFlt( LoadEdge(coord, ivec2(  2, 0 )) );

        DetectZsHorizontal( edges, edgesM1P0, edgesP1P0, edgesP2P0, invertedZScore, normalZScore );
        maxScore = max( invertedZScore, normalZScore );

        if( maxScore > 0.0 )
            invertedZ = invertedZScore > normalZScore;
    }
    /////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    /////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // vertical
    {
        // Reuse the same code for vertical (used for horizontal above), but rotate input data 90 degrees counter-clockwise, so that:
        // left     becomes     bottom
        // top      becomes     left
        // right    becomes     top
        // bottom   becomes     right

        // we also have to rotate edges, thus .argb
        vec4 edgesM1P0 = edgesBottom;
        vec4 edgesP1P0 = edgesTop;
        vec4 edgesP2P0 =  UnpackEdgesFlt( LoadEdge(coord, ivec2( 0, -2 )) );

        DetectZsHorizontal( edges.argb, edgesM1P0.argb, edgesP1P0.argb, edgesP2P0.argb, invertedZScore, normalZScore );
        float vertScore = max( invertedZScore, normalZScore );

        if( vertScore > maxScore )
        {
            maxScore = vertScore;
            horizontal = false;
            invertedZ = invertedZScore > normalZScore;
        }
    }
    /////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    if( maxScore > 0.0 )
    {
#if CMAA2_EXTRA_SHARPNESS
        float shapeQualityScore = round( clamp(4.0 - maxScore, 0.0, 3.0) );    // 0 - best quality, 1 - some edges missing but ok, 2 & 3 - dubious but better than nothing
#else
        float shapeQualityScore = floor( clamp(4.0 - maxScore, 0.0, 3.0) );    // 0 - best quality, 1 - some edges missing but ok, 2 & 3 - dubious but better than nothing
#endif

        vec2 stepRight = ( horizontal ) ? ( vec2( 1, 0 ) ) : ( vec2( 0,-1 ) );
        float lineLengthLeft, lineLengthRight;
        FindZLineLengths( lineLengthLeft, lineLengthRight, coord, horizontal, invertedZ, stepRight);

        lineLengthLeft  -= shapeQualityScore;
        lineLengthRight -= shapeQualityScore;
        if( ( lineLengthLeft + lineLengthRight ) >= (5.0) )
            CollectBlendZs( coord, horizontal, invertedZ, shapeQualityScore, lineLengthLeft, lineLengthRight, stepRight );
    }
}
)";

const char* FOpenGLBase::FCMAA2_GLSL::BlendSimpleShape = R"(
vec4 BlendSimpleShape(ivec2 coord, vec4 edges, vec4 edgesLeft, vec4 edgesRight, vec4 edgesBottom, vec4 edgesTop)
{
	vec4 blendVal = ComputeSimpleShapeBlendValues(edges, edgesLeft, edgesRight, edgesTop, edgesBottom, true);

	float fourWeightSum = dot(blendVal, vec4(1));
	float centerWeight = 1.0 - fourWeightSum;

	vec3 outColor = LoadSourceColor(coord, ivec2(0, 0)).rgb * centerWeight;

	vec3 pixel;

	//left
	pixel = LoadSourceColor(coord, ivec2(-1, 0)).rgb;
	outColor.rgb += max(blendVal.x, 0.0) * pixel;

	//above
	pixel = LoadSourceColor(coord, ivec2(0, -1)).rgb;
	outColor.rgb += max(blendVal.y, 0.0) * pixel;

	//right
	pixel = LoadSourceColor(coord, ivec2(1, 0)).rgb;
	outColor.rgb += max(blendVal.z, 0.0) * pixel;

	//below
	pixel = LoadSourceColor(coord, ivec2(0, 1)).rgb;
	outColor.rgb += max(blendVal.w, 0.0) * pixel;

	return vec4(outColor.rgb, 1); // TODO/HIGOR: Try not being alpha-destructive
}
)";
