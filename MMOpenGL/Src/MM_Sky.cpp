/*=============================================================================
	MM_Sky.cpp: the sky as a picture, or the level's own with another look, for a
	custom shader with a line //@sky (MM_Shaders.cpp, MMSkySet), Skybox
	Replacer.glsl for one.

	A PICTURE. A panorama in the equirectangular (latitude-longitude) layout - the
	usual one for HDRIs: the full circle across, straight up at the top,
	straight down at the bottom - is drawn behind everything, at infinity,
	as the camera looks: only where the camera turns does it move.

	  - Once a frame, before anything else of the frame is drawn (at its
	    first draw, MMSkyBefore), the image is drawn over the whole view with
	    no depth. Everything drawn after covers it, so it shows wherever the
	    level shows sky: through its fake-backdrop surfaces (which write
	    depth only), and wherever nothing at all is drawn.
	  - The level's own sky - the sky zone, drawn as a scene node of its own
	    whose zone is a SkyZoneInfo - is not drawn at all (MMSkyBefore, asked
	    by every draw function in OpenGL.cpp with the node it draws for), so
	    nothing of it covers the image.
	    Mirrors and warp zones are scene nodes too, but not in a sky zone:
	    they draw as ever.

	The image is read once, when another one is picked or the file is saved
	again: EXR (tinyexr: half, float, the usual compressions), Radiance HDR, PNG,
	JPG, TGA, BMP, PSD, GIF (stb_image), QOI. Formats with a high range
	(EXR, HDR) are kept as light, as they are; 8-bit pictures are taken as
	sRGB. Larger than the graphics card's texture limit, it is halved until
	it fits.

	THE LEVEL'S OWN SKY, with no picture or none that can be read. It is drawn as
	ever, and what it has drawn is tagged in the stencil (MMTagSky). When the first
	draw for another node comes, before anything covers it, the look below is laid on
	those pixels (MMSkyAdjust). Rotation turns the SkyZoneInfo, whose rotation the
	engine draws the sky with, from Lock until the world is done.

	THE LOOK, in light: Exposure (stops), Tint, Saturation, Contrast (around
	middle grey), then Highlight roll-off: 0 clips at white, 1 rolls what
	is brighter than half white smoothly towards white, keeping its hue
	(so a sun in an HDRI is a white disc with a soft edge, not a cyan or
	yellow blob). Then sRGB, as the world's own textures are drawn; the
	game's brightness and gamma, the grade and bloom come after, as they do
	for everything.

	An 8-bit picture has no light brighter than white: its sun and bright
	clouds were clipped or rolled off when it was made, so with the exposure
	turned down everything would darken alike and the sky go flat and grey
	rather than dark. So an 8-bit picture is taken as having been rolled off
	by the same curve, and the curve is undone before the exposure: what is
	near white comes back as light brighter than white (at the default
	roll-off up to about 60 times white), and stays bright where the rest
	goes dark. With the exposure at 0 the two cancel: the picture is
	drawn as it is. With roll-off 0 nothing is undone (and nothing rolled).
	The curve, above its threshold T = 1 - roll-off / 2, is
	y = T + (x - T) / (1 + (x - T) / (1 - T)), which has an exact inverse.

	Not in: the editor, wireframe frames (their own background), Alpha
	Matte frames (the sky is black there), and a net game, where an image in
	place of the sky could show what the level's own sky hides (MMSkyWanted, and
	MM_Shaders.cpp, which has none of it there). In the motion blur's fill the
	sky pixels have no draw of their own: the fill takes them as being at
	infinity, which they are.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Keep.h"

// (MM_SkyDecode.cpp: the readers, apart from the engine's allocator)
bool MMSkyDecode(const unsigned char* D, size_t N, int& W, int& H, float*& Floats, unsigned char*& Bytes, const char*& Kind, char* Err, int ErrLen);
void MMSkyFree(float* Floats, unsigned char* Bytes);

UBOOL GMMSkyOnNow = 0;  // the sky is replaced in this frame (MMSkyBefore)

namespace MMSky
{
	static GLuint Tex = 0, Prog = 0, Vao = 0;
	static INT    TexW = 0, TexH = 0;
	static UBOOL  bHigh = 0;          // the image has a high range (EXR, HDR)
	static UBOOL  bDrawn = 0;         // drawn this frame
	static UBOOL  bFailed = 0;        // the program would not build
	static UBOOL  bOn = 0;            // asked for (MMSkySet)
	static FMMSky Set;                // ... and how
	static FString Tried;             // the file last tried (not again until it changes)
	static SQWORD TriedStamp = 0;
	static INT    TriedSize = 0;
	static FString Status;            // what is wrong with it, or nothing
	static const FSceneNode* LastFrame = nullptr;   // the node MMSkyBefore last looked at (this frame)
	static UBOOL  LastSkip = 0;
	static UBOOL  bChecked = 0;       // GMMSkyOnNow and bAdjust worked out this frame
	static UBOOL  bAdjust = 0;        // the level's own sky gets another look in this frame
	static UBOOL  bInSky = 0;         // the draws now are the sky's
	// the sky zones that are turned, and how they were
	struct FTurned { AActor* Zone; INT Yaw; };
	static TArray<FTurned> Turned;
	static ULevel* TurnedIn = nullptr;
	static GLuint OwnProg = 0, OwnTex = 0, OwnFbo = 0;
	static INT    OwnW = 0, OwnH = 0;
	static GLint  OwnFormat = 0, OScene = -1, OK = -1, OTint = -1;
	static GLint  UExpand = -1, ULod = -1, USky = -1, UCX = -1, UCY = -1, UCZ = -1, UPr = -1, UV = -1, URot = -1, UK = -1, UTint = -1;

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"void main()\n"
		"{\n"
		"    vec2 P = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"    gl_Position = vec4(P * 2.0 - 1.0, 1.0, 1.0);\n"
		"}\n";

	// The look (K: exposure as a factor, contrast, saturation, roll-off; Tint), of c
	// in light. Expand 1: c was rolled off when it was made (see the top).
	#define MM_SKY_LOOK \
		"uniform vec4 K, Tint;\n" \
		"vec3 Look(vec3 c, float Expand)\n" \
		"{\n" \
		"    float T = 1.0 - 0.5 * K.w;\n" \
		"    float m = max(c.r, max(c.g, c.b));\n" \
		"    if (Expand > 0.5 && K.w > 0.0 && m > T)\n" \
		"    {\n" \
		"        float y = min(m, T + (1.0 - T) * 0.996) - T;\n" \
		"        c *= (T + y / (1.0 - y / (1.0 - T))) / m;\n" \
		"    }\n" \
		"    c *= K.x * Tint.rgb;\n" \
		"    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));\n" \
		"    c = max(mix(vec3(l), c, K.z), vec3(0.0));\n" \
		"    c = 0.18 * pow(c / 0.18, vec3(K.y));\n" \
		"    m = max(c.r, max(c.g, c.b));\n" \
		"    if (m > T && K.w > 0.0)\n" \
		"        c *= (T + (m - T) / (1.0 + (m - T) / (1.0 - T))) / m;\n" \
		"    c = clamp(c, 0.0, 1.0);\n" \
		"    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));\n" \
		"}\n"

	// The picture: the direction of each pixel (camera axes right, down, ahead in the
	// world; Pr: half the view's width at a distance of 1, and its height
	// over its width; V: the view on the target), turned by the rotation
	// (cos, sin), looked up in the panorama; then the look.
	static const ANSICHAR* FS =
		"#version 330 core\n"
		"uniform sampler2D Sky;\n"
		"uniform vec4 CX, CY, CZ, Pr, V, Rot;\n"
		"uniform float Lod, Expand;\n"
		"out vec4 Out;\n"
		MM_SKY_LOOK
		"void main()\n"
		"{\n"
		"    vec2 ndc = (gl_FragCoord.xy - V.xy) / V.zw * 2.0 - 1.0;\n"
		"    vec3 d = normalize(CX.xyz * (ndc.x * Pr.x) + CY.xyz * (-ndc.y * Pr.x * Pr.y) + CZ.xyz);\n"
		"    vec2 t = vec2(d.x * Rot.x + d.y * Rot.y, d.y * Rot.x - d.x * Rot.y);\n"
		"    vec2 uv = vec2(0.5 + atan(t.y, t.x) / 6.28318531, 0.5 + asin(clamp(d.z, -1.0, 1.0)) / 3.14159265);\n"
		"    Out = vec4(Look(max(textureLod(Sky, uv, Lod).rgb, vec3(0.0)), Expand), 1.0);\n"
		"}\n";

	// The level's own: what it has drawn, with the look.
	static const ANSICHAR* FSOwn =
		"#version 330 core\n"
		"uniform sampler2D Scene;\n"
		"out vec4 Out;\n"
		MM_SKY_LOOK
		"void main()\n"
		"{\n"
		"    vec4 c = texelFetch(Scene, ivec2(gl_FragCoord.xy), 0);\n"
		"    vec3 l = mix(c.rgb / 12.92, pow((c.rgb + 0.055) / 1.055, vec3(2.4)), step(0.04045, c.rgb));\n"
		"    Out = vec4(Look(l, 1.0), c.a);\n"
		"}\n";

	static GLuint Shader(GLenum Type, const ANSICHAR* Src)
	{
		GLuint S = FOpenGLBase::glCreateShader(Type);
		FOpenGLBase::glShaderSource(S, 1, &Src, nullptr);
		FOpenGLBase::glCompileShader(S);
		GLint Ok = 0;
		FOpenGLBase::glGetShaderiv(S, GL_COMPILE_STATUS, &Ok);
		if ( !Ok )
		{
			ANSICHAR Log[1024] = "";
			FOpenGLBase::glGetShaderInfoLog(S, 1023, nullptr, Log);
			debugf(TEXT("MMOpenGL: sky shader failed: %ls"), appFromAnsi(Log));
			FOpenGLBase::glDeleteShader(S);
			return 0;
		}
		return S;
	}

	static GLuint Program(const ANSICHAR* Src)
	{
		const GLuint V = Shader(GL_VERTEX_SHADER, VS), F = Shader(GL_FRAGMENT_SHADER, Src);
		if ( !V || !F )
			return 0;
		GLuint P = FOpenGLBase::glCreateProgram();
		FOpenGLBase::glAttachShader(P, V);
		FOpenGLBase::glAttachShader(P, F);
		FOpenGLBase::glLinkProgram(P);
		FOpenGLBase::glDeleteShader(V);
		FOpenGLBase::glDeleteShader(F);
		GLint Ok = 0;
		FOpenGLBase::glGetProgramiv(P, GL_LINK_STATUS, &Ok);
		if ( !Ok )
		{
			FOpenGLBase::glDeleteProgram(P);
			debugf(TEXT("MMOpenGL: sky program failed to link"));
			return 0;
		}
		return P;
	}

	static UBOOL Setup()
	{
		if ( Prog )
			return 1;
		if ( bFailed )
			return 0;
		bFailed = 1;
		const GLuint P = Program(FS);
		OwnProg = P ? Program(FSOwn) : 0;
		if ( !OwnProg )
			return 0;
		OScene = FOpenGLBase::glGetUniformLocation(OwnProg, "Scene");
		OK = FOpenGLBase::glGetUniformLocation(OwnProg, "K");
		OTint = FOpenGLBase::glGetUniformLocation(OwnProg, "Tint");
		USky = FOpenGLBase::glGetUniformLocation(P, "Sky");
		UCX = FOpenGLBase::glGetUniformLocation(P, "CX");
		UCY = FOpenGLBase::glGetUniformLocation(P, "CY");
		UCZ = FOpenGLBase::glGetUniformLocation(P, "CZ");
		UPr = FOpenGLBase::glGetUniformLocation(P, "Pr");
		UV = FOpenGLBase::glGetUniformLocation(P, "V");
		URot = FOpenGLBase::glGetUniformLocation(P, "Rot");
		UK = FOpenGLBase::glGetUniformLocation(P, "K");
		UTint = FOpenGLBase::glGetUniformLocation(P, "Tint");
		ULod = FOpenGLBase::glGetUniformLocation(P, "Lod");
		UExpand = FOpenGLBase::glGetUniformLocation(P, "Expand");
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		Prog = P;
		bFailed = 0;
		return 1;
	}

	static void Free()
	{
		if ( Tex )
			FOpenGLBase::glDeleteTextures(1, &Tex);
		Tex = 0;
		TexW = TexH = 0;
	}

	// Pixels (N channels: 4 floats, or 4 bytes) halved until W x H fits Max.
	template<class T> static void FitTo(TArray<T>& P, INT& W, INT& H, INT Max)
	{
		while ( (W > Max || H > Max) && W > 1 && H > 1 )
		{
			const INT NW = W / 2, NH = H / 2;
			TArray<T> Q;
			Q.Add(NW * NH * 4);
			for ( INT y = 0; y < NH; y++ )
				for ( INT x = 0; x < NW; x++ )
					for ( INT c = 0; c < 4; c++ )
					{
						const DOUBLE S = (DOUBLE)P(((2 * y) * W + 2 * x) * 4 + c) + (DOUBLE)P(((2 * y) * W + 2 * x + 1) * 4 + c)
							+ (DOUBLE)P(((2 * y + 1) * W + 2 * x) * 4 + c) + (DOUBLE)P(((2 * y + 1) * W + 2 * x + 1) * 4 + c);
						Q((y * NW + x) * 4 + c) = (T)(S * 0.25);
					}
			Exchange(P, Q);
			W = NW;
			H = NH;
		}
	}

	// The file read into Tex. False: Status says why.
	static UBOOL Load(const FString& Path)
	{
		Free();
		Status = TEXT("");
		TArray<BYTE> File;
		FString Kind;
		if ( GFileManager->FileSize(*Path) < 0 )
		{
			Status = TEXT("no such file");
			return 0;
		}
		if ( !appLoadFileToArray(File, *Path) || File.Num() < 16 )
		{
			Status = TEXT("could not read the file");
			return 0;
		}
		TArray<FLOAT> F;   // the pixels as light (high range), RGBA, the top row first
		TArray<BYTE> B;    // or as 8-bit sRGB
		INT W = 0, H = 0;
		{
			float* PF = nullptr;
			unsigned char* PB = nullptr;
			const char* K = "";
			char Err[512];
			int DW = 0, DH = 0;
			if ( !MMSkyDecode(&File(0), (size_t)File.Num(), DW, DH, PF, PB, K, Err, sizeof(Err)) )
			{
				Status = FString::Printf(TEXT("could not read it: %ls"), appFromAnsi(Err));
				return 0;
			}
			W = DW;
			H = DH;
			if ( PF && W > 0 && H > 0 )
			{
				F.Add(W * H * 4);
				appMemcpy(&F(0), PF, sizeof(FLOAT) * W * H * 4);
			}
			else if ( PB && W > 0 && H > 0 )
			{
				B.Add(W * H * 4);
				appMemcpy(&B(0), PB, W * H * 4);
			}
			MMSkyFree(PF, PB);
			Kind = appFromAnsi(K);
		}
		if ( W < 2 || H < 2 )
		{
			Status = TEXT("the picture is too small");
			return 0;
		}
		GLint Max = 4096;
		FOpenGLBase::glGetIntegerv(GL_MAX_TEXTURE_SIZE, &Max);
		Max = Clamp<GLint>(Max, 1024, 16384);
		const INT W0 = W, H0 = H;
		if ( F.Num() )
			FitTo(F, W, H, Max);
		else
			FitTo(B, W, H, Max);

		GLint Prev = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &Prev);
		FOpenGLBase::glGenTextures(1, &Tex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
		// (rows bottom first, as the texture counts them: the top row of the
		// picture is straight up; a row of 4 channels is always 4-aligned)
		const INT Row = W * 4;
		if ( F.Num() )
		{
			TArray<FLOAT> Up;
			Up.Add(W * H * 4);
			for ( INT y = 0; y < H; y++ )
				appMemcpy(&Up(y * Row), &F((H - 1 - y) * Row), Row * sizeof(FLOAT));
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, W, H, 0, GL_RGBA, GL_FLOAT, &Up(0));
		}
		else
		{
			TArray<BYTE> Up;
			Up.Add(W * H * 4);
			for ( INT y = 0; y < H; y++ )
				appMemcpy(&Up(y * Row), &B((H - 1 - y) * Row), Row);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, &Up(0));
		}
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glGenerateMipmap(GL_TEXTURE_2D);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)Prev);
		TexW = W;
		TexH = H;
		bHigh = F.Num() > 0;
		debugf(TEXT("MMOpenGL: sky image %ls: %ix%i %ls%ls"), *Path, W0, H0, *Kind, W != W0 ? *FString::Printf(TEXT(", made %ix%i to fit the graphics card"), W, H) : TEXT(""));
		return 1;
	}

	// The look asked for, to the program in use.
	static void Look(GLint UK2, GLint UTint2)
	{
		FOpenGLBase::glUniform4f(UK2, appPow(2.0f, Clamp(Set.Exposure, -16.0f, 16.0f)), Clamp(Set.Contrast, 0.1f, 4.0f), Clamp(Set.Saturation, 0.0f, 4.0f), Clamp(Set.Rolloff, 0.0f, 1.0f));
		FOpenGLBase::glUniform4f(UTint2, Set.Tint[0], Set.Tint[1], Set.Tint[2], 0.0f);
	}

	// Is there anything to it?
	static UBOOL Plain()
	{
		return Set.Exposure == 0.0f && Set.Contrast == 1.0f && Set.Saturation == 1.0f && Set.Tint[0] == 1.0f && Set.Tint[1] == 1.0f && Set.Tint[2] == 1.0f;
	}

	// The sky zones as they were.
	static void TurnBack(ULevel* L)
	{
		// (of another level by now: there is nothing left of them)
		for ( INT i = 0; i < Turned.Num() && L == TurnedIn; i++ )
			Turned(i).Zone->Rotation.Yaw = Turned(i).Yaw;
		Turned.EmptyNoRealloc();
		TurnedIn = nullptr;
	}

	static UClass* SkyClass()
	{
		static UClass* C = nullptr;
		if ( !C )
			C = FindObject<UClass>(ANY_PACKAGE, TEXT("SkyZoneInfo"));
		return C;
	}

	// Whether the scene node is the level's sky zone.
	static UBOOL IsSkyNode(FSceneNode* Frame)
	{
		if ( !Frame || !Frame->Parent || !Frame->Level || !Frame->Level->Model )
			return 0;
		UModel* M = Frame->Level->Model;
		if ( !SkyClass() || Frame->ZoneNumber <= 0 || Frame->ZoneNumber >= M->NumZones )
			return 0;
		AZoneInfo* Z = M->Zones[Frame->ZoneNumber].ZoneActor;
		return Z && Z->IsA(SkyClass());
	}
}

// The sky as the custom shaders ask for it (nullptr: as it is), once a frame.
void MMSkySet(const FMMSky* Now)
{
	MMSky::bOn = Now != nullptr;
	if ( Now )
		MMSky::Set = *Now;
}

const TCHAR* MMSkySay()
{
	return *MMSky::Status;
}

// The picture is let go of.
void MMSkyDrop()
{
	MMSky::bOn = 0;
	MMSky::Free();
	MMSky::Tried = TEXT("");
	MMSky::Status = TEXT("");
}

// Once a frame (Lock): not drawn yet. The level's own sky is turned.
void UOpenGLRenderDevice::MMSkyFrame()
{
	using namespace MMSky;
	MMSkyDone();
	bDrawn = 0;
	bChecked = 0;
	bAdjust = 0;
	bInSky = 0;
	LastFrame = nullptr;
	GMMSkyOnNow = 0;
	ULevel* L = Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr;
	if ( !bOn || Set.Rotation == 0.0f || !L || GMMOnline || GIsEditor || !SkyClass() || MMSkyWanted() )
		return;
	TurnedIn = L;
	for ( INT i = 0; i < L->Actors.Num(); i++ )
		if ( L->Actors(i) && L->Actors(i)->IsA(SkyClass()) )
		{
			FTurned& T = Turned(Turned.Add());
			T.Zone = L->Actors(i);
			T.Yaw = T.Zone->Rotation.Yaw;
			T.Zone->Rotation.Yaw -= appRound(Set.Rotation * 65536.0f / 360.0f);   // (the way a picture turns)
		}
}

// The world is drawn: the sky zones are as they were.
void UOpenGLRenderDevice::MMSkyDone()
{
	if ( MMSky::Turned.Num() )
		MMSky::TurnBack(Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr);
}

// Whether the sky is replaced now: asked for, the image loaded (read now if it is
// another one, or has been saved again), the OpenGL 3 path.
UBOOL UOpenGLRenderDevice::MMSkyWanted()
{
	using namespace MMSky;
	if ( !bOn || !Set.File.Len() || GMMOnline || GIsEditor || GetContextType() != CONTEXTTYPE_GL3 )
		return 0;
	if ( Tried != Set.File || TriedStamp != Set.Stamp || TriedSize != Set.Size )
	{
		Tried = Set.File;
		TriedStamp = Set.Stamp;
		TriedSize = Set.Size;
		if ( !Load(Set.File) )
			debugf(TEXT("MMOpenGL: sky image %ls: %ls"), *Set.File, *Status);
	}
	return Tex != 0;
}

// Every draw, first (OpenGL.cpp), with the scene node it draws for: true
// if it is left out - the sky is replaced and the node is the level's sky
// zone. The first draw of the frame for any other node draws the image
// first, behind it; or, with no image, the sky that has just been drawn gets its
// look. (Not at SetSceneNode: the engine does not always set
// the node again after Lock before it draws, nor for each node it draws.)
UBOOL UOpenGLRenderDevice::MMSkyBefore(const FSceneNode* Frame)
{
	using namespace MMSky;
	if ( !bOn || !Frame )
		return 0;
	if ( !bChecked )
	{
		bChecked = 1;
		const UBOOL bCan = !GMMWirePending && !GMMWireNow && !GMMMatte;
		GMMSkyOnNow = MMSkyWanted() && bCan;
		bAdjust = !GMMSkyOnNow && bCan && !Plain() && !GMMOnline && !GIsEditor && GetContextType() == CONTEXTTYPE_GL3;
	}
	if ( !GMMSkyOnNow && !bAdjust )
		return 0;
	if ( Frame != LastFrame )
	{
		LastFrame = Frame;
		LastSkip = IsSkyNode(const_cast<FSceneNode*>(Frame));
		if ( bAdjust && LastSkip != bInSky )
		{
			bInSky = LastSkip;
			if ( !bInSky )
				MMSkyAdjust();
			MMTagSky(bInSky);
		}
	}
	if ( bAdjust )
		return 0;
	if ( !LastSkip && !bDrawn )
	{
		bDrawn = 1;
		MMSkyDraw(const_cast<FSceneNode*>(Frame));
	}
	return LastSkip;
}

// The image over the whole view of the node's main view, as its camera
// sees it (its projection and viewport are set).
void UOpenGLRenderDevice::MMSkyDraw(FSceneNode* Frame)
{
	using namespace MMSky;
	if ( !Frame->Viewport || Frame->Viewport->IsOrtho() || !Setup() )
		return;
	FSceneNode* Top = Frame;
	while ( Top->Parent )
		Top = Top->Parent;
	FlushDrawBuffers();
	const FLOAT S = (FLOAT)Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const FLOAT VX = Frame->XB * S, VY = (Frame->Viewport->SizeY - Frame->Y - Frame->YB) * S, VW = Frame->X * S, VH = Frame->Y * S;
	if ( VW <= 0.0f || VH <= 0.0f )
		return;

	GLint Prog0 = 0, Vao0 = 0, Active = 0, Tex0 = 0, Smp0 = 0, Blend = 0, Depth = 0, DepthMask = 1, Cull = 0, Mask[4] = { 1, 1, 1, 1 };
	FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &Prog0);
	FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &Vao0);
	FOpenGLBase::glGetIntegerv(GL_ACTIVE_TEXTURE, &Active);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &Tex0);
	FOpenGLBase::glGetIntegerv(GL_SAMPLER_BINDING, &Smp0);
	FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
	FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
	FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
	FOpenGLBase::glDisable(GL_BLEND);
	FOpenGLBase::glDisable(GL_DEPTH_TEST);
	FOpenGLBase::glDisable(GL_CULL_FACE);
	FOpenGLBase::glDepthMask(GL_FALSE);
	FOpenGLBase::glColorMask(1, 1, 1, 1);
	FOpenGLBase::glBindSampler(0, 0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
	FOpenGLBase::glUseProgram(Prog);
	FOpenGLBase::glBindVertexArray(Vao);
	FOpenGLBase::glUniform1i(USky, 0);
	const FCoords& C = Top->Coords;
	FOpenGLBase::glUniform4f(UCX, C.XAxis.X, C.XAxis.Y, C.XAxis.Z, 0.0f);
	FOpenGLBase::glUniform4f(UCY, C.YAxis.X, C.YAxis.Y, C.YAxis.Z, 0.0f);
	FOpenGLBase::glUniform4f(UCZ, C.ZAxis.X, C.ZAxis.Y, C.ZAxis.Z, 0.0f);
	FOpenGLBase::glUniform4f(UPr, m_RProjZ, m_Aspect, 0.0f, 0.0f);
	FOpenGLBase::glUniform4f(UV, VX, VY, VW, VH);
	const FLOAT Turn = Set.Rotation * PI / 180.0f;
	FOpenGLBase::glUniform4f(URot, appCos(Turn), appSin(Turn), 0.0f, 0.0f);
	FOpenGLBase::glUniform1f(UExpand, bHigh ? 0.0f : 1.0f);
	Look(UK, UTint);
	// The level of detail: the image's texels (up and down, TexH over half a
	// turn) per pixel of the view at its middle - a big panorama seen small
	// is read from its smaller copies, without the sparkle of skipped texels.
	const FLOAT TexelsPerPixel = (2.0f * m_RProjZ / VW) * (FLOAT)TexH / PI;
	FOpenGLBase::glUniform1f(ULod, TexelsPerPixel > 1.0f ? appLoge(TexelsPerPixel) / appLoge(2.0f) : 0.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	FOpenGLBase::glUseProgram((GLuint)Prog0);
	FOpenGLBase::glBindVertexArray((GLuint)Vao0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)Tex0);
	FOpenGLBase::glBindSampler(0, (GLuint)Smp0);
	FOpenGLBase::glActiveTexture((GLenum)Active);
	if ( Blend ) FOpenGLBase::glEnable(GL_BLEND);
	if ( Depth ) FOpenGLBase::glEnable(GL_DEPTH_TEST);
	if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
	FOpenGLBase::glDepthMask((GLboolean)DepthMask);
	FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
}

// The look laid on what the level's own sky has drawn: the pixels tagged as the sky's.
void UOpenGLRenderDevice::MMSkyAdjust()
{
	using namespace MMSky;
	const INT b = Offscreen.CurrentBuffer;
	if ( b < 0 || b >= FOffscreen::Buffers || !Offscreen.RenderTarget[b].IsValid() || !Setup() )
		return;
	FlushDrawBuffers();
	const INT S = Max<INT>((INT)Offscreen.RenderTargetScale, 1), W = Offscreen.Width * S, H = Offscreen.Height * S;
	const GLuint Scene = Offscreen.RenderTarget_MSAA[b].IsValid() ? Offscreen.RenderTarget_MSAA[b].FBO : Offscreen.RenderTarget[b].FBO;
	const GLint Format = (GLint)Offscreen.ColorAttachment[b].Texture.Format;
	FMMKeep Keep(Vao);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	if ( !OwnFbo || OwnW != W || OwnH != H || OwnFormat != Format )
	{
		if ( OwnTex ) FOpenGLBase::glDeleteTextures(1, &OwnTex);
		if ( OwnFbo ) FOpenGLBase::glDeleteFramebuffers(1, &OwnFbo);
		FOpenGLBase::glGenTextures(1, &OwnTex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, OwnTex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, Format, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glGenFramebuffers(1, &OwnFbo);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, OwnFbo);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, OwnTex, 0);
		OwnW = W;
		OwnH = H;
		OwnFormat = Format;
	}
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Scene);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, OwnFbo);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Scene);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glDepthMask(GL_FALSE);
	FOpenGLBase::glEnable(GL_STENCIL_TEST);
	FOpenGLBase::glStencilFunc(GL_EQUAL, SKYTAG, SKYTAG);
	FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	FOpenGLBase::glUseProgram(OwnProg);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, OwnTex);
	FOpenGLBase::glUniform1i(OScene, 0);
	Look(OK, OTint);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	// (the tag is gone with it: a mirror may have the sky in it as well)
	FOpenGLBase::glDisable(GL_STENCIL_TEST);
	FOpenGLBase::glStencilMask(SKYTAG);
	FOpenGLBase::glClearStencil(0);
	FOpenGLBase::glClear(GL_STENCIL_BUFFER_BIT);
	FOpenGLBase::glStencilMask(0xFF);
}

// The renderer's textures go (another resolution, or its end): made again when
// next needed.
void UOpenGLRenderDevice::MMSkyExit()
{
	using namespace MMSky;
	MMSkyDrop();
	if ( Prog )
		FOpenGLBase::glDeleteProgram(Prog);
	if ( OwnProg )
		FOpenGLBase::glDeleteProgram(OwnProg);
	if ( OwnTex )
		FOpenGLBase::glDeleteTextures(1, &OwnTex);
	if ( OwnFbo )
		FOpenGLBase::glDeleteFramebuffers(1, &OwnFbo);
	if ( Vao )
		FOpenGLBase::glDeleteVertexArrays(1, &Vao);
	Prog = OwnProg = OwnTex = OwnFbo = Vao = 0;
	OwnW = OwnH = 0;
	bFailed = 0;
}
