/*=============================================================================
	MM_GpuBlur.cpp: motion blur accumulated on the GPU.

	A blurred frame is the weighted average of many sub-frames (MOVIEACCUM,
	then MOVIESHOT). Each pass keeps an RGBA32F sum on the GPU; each
	sub-frame is added in one draw, and only the resolved frame is read
	back. The maths matches the CPU path (MM_Capture.cpp): linearise (Mix
	Light: gamma 2.2), bright-trail boost by the brightest channel,
	per-channel average, then the trail end (clip, keep hue, roll back),
	using the same lookup tables uploaded as a small texture.

	MMGpuBlurTake copies the frame at its end (from MMCaptureFrame) so it is
	still there when the take asks for it on the next tick. Matte and wire
	layers are added from their downsampled copies.

	Fill (MM_Fill.cpp): each sub-frame is smeared along its per-pixel
	motion over its share of the shutter. Velocity per pixel from the fill
	layer's depth, actor ids and both cameras (FSVel), max velocity per tile
	and neighbourhood (FSTile, FSNbr), then the reconstruction filter of
	McGuire et al., "A reconstruction filter for plausible motion blur"
	(2012) (FSFill), in linear light like any sub-frame.

	GL3 path; otherwise the CPU path is used.

	Video colours (MMGpuYuv...): a picture for a 4:2:0 video format is
	turned into NV12 here (BT.709, limited range, as the writer's own
	conversion makes it) before it is read back: 1.5 bytes a pixel cross
	to the processor instead of 4, and the writer has nothing to convert.
	Luma per pixel; chroma for each 2x2 block, [1 2 1] across (sited on
	the left column, as H.264 and its successors assume) and the two rows
	averaged.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

namespace MMGpuBlur
{
	struct FSum
	{
		TCHAR  Pass[64];
		GLuint Tex, Fbo;
		INT    W, H, N;
		FLOAT  WSum;
		UBOOL  Alpha;   // its alpha added up too (Alpha cutout)
	};
	static FSum   Sums[MM_MAX_PASSES];
	static INT    NumSums = 0;
	static GLuint ProgAdd = 0, ProgAvg = 0, Vao = 0, TabTex = 0;
	static GLint  AddSrc = -1, AddTab = -1, AddK = -1, AddC = -1;
	static GLint  AvgSum = -1, AvgTab = -1, AvgK = -1;
	static GLuint LastTex = 0, LastFbo = 0, OutTex = 0, OutFbo = 0;
	static INT    LastW = 0, LastH = 0, OutW = 0, OutH = 0;
	static UBOOL  LastValid = 0, Failed = 0, Ready = 0;

	// the fill
	static const INT Tile = 32;     // the most a picture is smeared (half its smear, in pixels)
	static GLuint ProgVel = 0, ProgTile = 0, ProgNbr = 0, ProgFill = 0, ActTex = 0, CornTex = 0;
	static GLuint VelTex = 0, VelFbo = 0, TileTex = 0, TileFbo = 0, NbrTex = 0, NbrFbo = 0;
	static INT    VelW = 0, VelH = 0, TileW = 0, TileH = 0;
	static UBOOL  FillOn = 0, FillFailed = 0;
	static FLOAT  FillHalf = 0.0f;
	static GLint  VAux = -1, VCorn = -1, VHudA = -1, VHudB = -1;

	// How much each pass's pictures move (MMGpuFillMotion): the blocks'
	// strongest motion read back without waiting - asked for with one
	// picture, taken up with the next one of the pass, by which time the
	// graphics card is long done with it.
	struct FMotionRead
	{
		TCHAR  Key[64];
		GLuint Pbo;
		GLsync Fence;
		INT    N, Cap;        // blocks asked for; the buffer's room (blocks)
		FLOAT  Last;          // what the picture before had (-1: nothing yet)
		FLOAT  Gap, LastGap;  // the GAP= the picture asked for came with; the one Last came with
	};
	static FMotionRead Reads[MM_MAX_PASSES];
	static INT NumReads = 0;
	static GLint  VLay = -1, VDep = -1, VAct = -1, VCO = -1, VCX = -1, VCY = -1, VCZ = -1, VPO = -1, VPX = -1, VPY = -1, VPZ = -1, VCV = -1, VPV = -1, VPr = -1, VSz = -1, VNF = -1;
	static GLint  TVel = -1, TK = -1, NTile = -1, NK = -1;
	static GLint  FSrc = -1, FTab = -1, FVel = -1, FNbr = -1, FK = -1, FSz = -1;

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"void main()\n"
		"{\n"
		"    vec2 P = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"    gl_Position = vec4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";

	// Add: the picture (or a colour, C.w 1) as light, times its weight and
	// its bright-trail boost (Tab: r ToLinear, g Boost, by the 0-255 value).
	// K: x the weight, y 1 if the boost is on, z 1: its alpha added up too
	// (Alpha cutout - the colours are premultiplied, light and cover kept
	// apart: the picture's own way), w the colour's alpha.
	static const ANSICHAR* FSAdd =
		"#version 330 core\n"
		"uniform sampler2D Src;\n"
		"uniform sampler2D Tab;\n"
		"uniform vec4 K;\n"
		"uniform vec4 C;\n"
		"out vec4 Out;\n"
		"int Idx(float v) { return clamp(int(v * 255.0 + 0.5), 0, 255); }\n"
		"void main()\n"
		"{\n"
		"    vec4 s = C.w > 0.5 ? vec4(C.rgb, K.w) : texelFetch(Src, ivec2(gl_FragCoord.xy), 0);\n"
		"    vec3 c = s.rgb;\n"
		"    ivec3 i = ivec3(Idx(c.r), Idx(c.g), Idx(c.b));\n"
		"    vec3 L = vec3(texelFetch(Tab, ivec2(i.r, 0), 0).r, texelFetch(Tab, ivec2(i.g, 0), 0).r, texelFetch(Tab, ivec2(i.b, 0), 0).r);\n"
		"    float F = K.x;\n"
		"    if (K.y > 0.5)\n"
		"        F *= texelFetch(Tab, ivec2(max(i.r, max(i.g, i.b)), 0), 0).g;\n"
		"    Out = vec4(L * F, K.z > 0.5 ? s.a * K.x : 0.0);\n"
		"}\n";

	// Average: the sum times 1 / the weights (K.x), the trails' end (K.y:
	// 0 none, 1 keep colour, 2 roll back - Tab: b the boosted light Y,
	// rising, r ToLinear), back from light (K.z the gamma, 1 or 2.2).
	static const ANSICHAR* FSAvg =
		"#version 330 core\n"
		"uniform sampler2D Sum;\n"
		"uniform sampler2D Tab;\n"
		"uniform vec4 K;\n"
		"out vec4 Out;\n"
		"float Unboost(float y)\n"
		"{\n"
		"    if (y >= texelFetch(Tab, ivec2(255, 0), 0).b) return 1.0;\n"
		"    int Lo = 0, Hi = 255;\n"
		"    for (int s = 0; s < 9 && Hi - Lo > 1; s++)\n"
		"    {\n"
		"        int Mid = (Lo + Hi) / 2;\n"
		"        if (texelFetch(Tab, ivec2(Mid, 0), 0).b <= y) Lo = Mid; else Hi = Mid;\n"
		"    }\n"
		"    float YL = texelFetch(Tab, ivec2(Lo, 0), 0).b, YH = texelFetch(Tab, ivec2(Hi, 0), 0).b;\n"
		"    float D = YH - YL;\n"
		"    float t = D > 0.0 ? (y - YL) / D : 0.0;\n"
		"    float LL = texelFetch(Tab, ivec2(Lo, 0), 0).r, LH = texelFetch(Tab, ivec2(Hi, 0), 0).r;\n"
		"    return LL + (LH - LL) * t;\n"
		"}\n"
		"void main()\n"
		"{\n"
		"    vec4 SA = texelFetch(Sum, ivec2(gl_FragCoord.xy), 0);\n"
		"    vec3 V = SA.rgb * K.x;\n"
		"    if (K.y > 0.5)\n"
		"    {\n"
		"        float M = max(V.r, max(V.g, V.b));\n"
		"        float S = 1.0;\n"
		"        if (K.y < 1.5 && M > 1.0) S = 1.0 / M;\n"
		"        else if (K.y > 1.5 && M > 0.0) S = Unboost(M) / M;\n"
		"        V *= S;\n"
		"    }\n"
		"    V = clamp(V, 0.0, 1.0);\n"
		"    Out = vec4(pow(V, vec3(1.0 / K.z)), K.w > 0.5 ? clamp(SA.a * K.x, 0.0, 1.0) : 1.0);\n"
		"}\n";

	// The motion of each pixel of the picture (W x H) since the pass's last
	// picture, in its pixels; z its distance; w its kind. Lay / Dep: the
	// motion layer (supersampled, S.xy layer pixels to a picture pixel);
	// Act: the actors' moves back, three texels each (rows of a turn and
	// shift); C* / P*: the camera now and then (origin, axes); CV / PV
	// their views on the layer; Pr: R, A now, R, A then. A mesh pixel with
	// its triangle in Aux (number + 1, place in it, code) whose corners are
	// in Corn (three texels a triangle, 1024 triangles a row; NF.z: there
	// are NF.z of them) goes back to the same place on that triangle as it
	// was: its animation followed. HudA / HudB: the frame before and after
	// the weapon and HUD went on (layer-sized); where they differ by more
	// than NF.w (> 0) the pixel stays put on the screen.
	static const ANSICHAR* FSVel =
		"#version 330 core\n"
		"uniform sampler2D Lay;\n"
		"uniform sampler2D Dep;\n"
		"uniform sampler2D Act;\n"
		"uniform sampler2D Aux;\n"
		"uniform sampler2D Corn;\n"
		"uniform sampler2D HudA;\n"
		"uniform sampler2D HudB;\n"
		"uniform vec4 CO, CX, CY, CZ, PO, PX, PY, PZ, CV, PV, Pr, S, NF;\n"
		"out vec4 Out;\n"
		"void main()\n"
		"{\n"
		"    ivec2 o = ivec2(gl_FragCoord.xy);\n"
		"    ivec2 l = clamp(ivec2((vec2(o) + 0.5) * S.xy), ivec2(0), ivec2(S.zw) - 1);\n"
		"    int Code = int(texelFetch(Lay, l, 0).r + 0.5);\n"
		"    float D = texelFetch(Dep, l, 0).r;\n"
		"    int Kind = Code & 7;\n"
		"    if (NF.w > 0.0)\n"
		"    {\n"
		"        vec3 h = abs(texelFetch(HudA, l, 0).rgb - texelFetch(HudB, l, 0).rgb);\n"
		"        if (max(h.r, max(h.g, h.b)) > NF.w) Kind = 3;\n"
		"    }\n"
		"    if (Kind == 3) { Out = vec4(0.0, 0.0, 1.0, 3.0); return; }\n"
		"    vec2 p = vec2(l) + 0.5;\n"
		"    vec2 ndc = (p - CV.xy) / CV.zw * 2.0 - 1.0;\n"
		"    vec3 Dir = CX.xyz * (ndc.x * Pr.x) + CY.xyz * (-ndc.y * Pr.y * Pr.x) + CZ.xyz;\n"
		"    vec3 Q;\n"
		"    float Z;\n"
		"    if (Kind == 0 || Kind == 4 || D >= 1.0)\n"
		"    {\n"
		"        Q = vec3(dot(Dir, PX.xyz), dot(Dir, PY.xyz), dot(Dir, PZ.xyz));\n"
		"        Z = 1.0e6;\n"
		"    }\n"
		"    else\n"
		"    {\n"
		"        float n = NF.x, f = NF.y;\n"
		"        Z = 2.0 * f * n / ((f + n) - (2.0 * D - 1.0) * (f - n));\n"
		"        vec3 P = CO.xyz + Dir * Z;\n"
		"        if (Kind == 2)\n"
		"        {\n"
		"            bool Done = false;\n"
		"            if (NF.z > 0.5)\n"
		"            {\n"
		"                vec4 T = texelFetch(Aux, l, 0);\n"
		"                int t = int(T.x + 0.5) - 1;\n"
		"                if (t >= 0 && float(t) < NF.z && abs(T.w - float(Code)) < 0.5)\n"
		"                {\n"
		"                    ivec2 b = ivec2((t % 1024) * 3, t / 1024);\n"
		"                    vec4 A0 = texelFetch(Corn, b, 0), A1 = texelFetch(Corn, b + ivec2(1, 0), 0), A2 = texelFetch(Corn, b + ivec2(2, 0), 0);\n"
		"                    if (A0.w > 0.5)\n"
		"                    {\n"
		"                        P = A0.xyz * (1.0 - T.y - T.z) + A1.xyz * T.y + A2.xyz * T.z;\n"
		"                        Done = true;\n"
		"                    }\n"
		"                }\n"
		"            }\n"
		"            if (!Done)\n"
		"            {\n"
		"                int id = Code >> 3;\n"
		"                vec4 R0 = texelFetch(Act, ivec2(0, id), 0), R1 = texelFetch(Act, ivec2(1, id), 0), R2 = texelFetch(Act, ivec2(2, id), 0);\n"
		"                P = vec3(dot(R0.xyz, P) + R0.w, dot(R1.xyz, P) + R1.w, dot(R2.xyz, P) + R2.w);\n"
		"            }\n"
		"        }\n"
		"        vec3 d = P - PO.xyz;\n"
		"        Q = vec3(dot(d, PX.xyz), dot(d, PY.xyz), dot(d, PZ.xyz));\n"
		"    }\n"
		"    if (Q.z < 0.01) { Out = vec4(0.0, 0.0, Z, float(Kind)); return; }\n"
		"    vec2 ndc2 = vec2(Q.x / (Pr.z * Q.z), -Q.y / (Pr.w * Pr.z * Q.z));\n"
		"    vec2 p2 = PV.xy + (ndc2 + 1.0) * 0.5 * PV.zw;\n"
		"    Out = vec4((p - p2) / S.xy, Z, float(Kind));\n"
		"}\n";

	// The strongest motion in each block of Tile x Tile pixels (K.x: the
	// share, halved; K.y the block; K.zw the picture's size); z: the block's
	// strongest motion since the last picture, as it is (for MMGpuFillMotion).
	static const ANSICHAR* FSTile =
		"#version 330 core\n"
		"uniform sampler2D Vel;\n"
		"uniform vec4 K;\n"
		"out vec4 Out;\n"
		"void main()\n"
		"{\n"
		"    int T = int(K.y);\n"
		"    ivec2 b = ivec2(gl_FragCoord.xy) * T;\n"
		"    ivec2 e = min(b + T, ivec2(K.zw));\n"
		"    vec2 Best = vec2(0.0);\n"
		"    float BL = 0.0, RL = 0.0;\n"
		"    for (int y = b.y; y < e.y; y++)\n"
		"        for (int x = b.x; x < e.x; x++)\n"
		"        {\n"
		"            vec2 r = texelFetch(Vel, ivec2(x, y), 0).xy;\n"
		"            vec2 v = r * K.x;\n"
		"            float L = dot(v, v);\n"
		"            if (L > BL) { BL = L; Best = v; }\n"
		"            RL = max(RL, dot(r, r));\n"
		"        }\n"
		"    float L = sqrt(BL);\n"
		"    if (L > K.y) Best *= K.y / L;\n"
		"    Out = vec4(Best, sqrt(RL), 0.0);\n"
		"}\n";

	// The strongest of a block and its eight neighbours (K.xy the blocks).
	static const ANSICHAR* FSNbr =
		"#version 330 core\n"
		"uniform sampler2D Tiles;\n"
		"uniform vec4 K;\n"
		"out vec4 Out;\n"
		"void main()\n"
		"{\n"
		"    ivec2 t = ivec2(gl_FragCoord.xy);\n"
		"    vec2 Best = vec2(0.0);\n"
		"    float BL = 0.0;\n"
		"    for (int y = -1; y <= 1; y++)\n"
		"        for (int x = -1; x <= 1; x++)\n"
		"        {\n"
		"            ivec2 q = t + ivec2(x, y);\n"
		"            if (q.x < 0 || q.y < 0 || q.x >= int(K.x) || q.y >= int(K.y)) continue;\n"
		"            vec2 v = texelFetch(Tiles, q, 0).xy;\n"
		"            float L = dot(v, v);\n"
		"            if (L > BL) { BL = L; Best = v; }\n"
		"        }\n"
		"    Out = vec4(Best, 0.0, 0.0);\n"
		"}\n";

	// The picture smeared and added (as Add): K.x the weight, K.y 1 with
	// the bright trails, K.z the share halved, K.w the block; Sz the size.
	static const ANSICHAR* FSFill =
		"#version 330 core\n"
		"uniform sampler2D Src;\n"
		"uniform sampler2D Tab;\n"
		"uniform sampler2D Vel;\n"
		"uniform sampler2D Nbr;\n"
		"uniform vec4 K;\n"
		"uniform vec4 Sz;   // the size; z 1: alpha added up too; w places looked at for each pixel of motion, by two\n"
		"out vec4 Out;\n"
		"int Idx(float v) { return clamp(int(v * 255.0 + 0.5), 0, 255); }\n"
		"vec3 Light(ivec2 q)\n"
		"{\n"
		"    vec3 c = texelFetch(Src, q, 0).rgb;\n"
		"    ivec3 i = ivec3(Idx(c.r), Idx(c.g), Idx(c.b));\n"
		"    vec3 L = vec3(texelFetch(Tab, ivec2(i.r, 0), 0).r, texelFetch(Tab, ivec2(i.g, 0), 0).r, texelFetch(Tab, ivec2(i.b, 0), 0).r);\n"
		"    if (K.y > 0.5)\n"
		"        L *= texelFetch(Tab, ivec2(max(i.r, max(i.g, i.b)), 0), 0).g;\n"
		"    return L;\n"
		"}\n"
		"vec2 Lim(vec2 v) { float L = length(v); return L > K.w ? v * (K.w / L) : v; }\n"
		"float Cone(float d, float L) { return clamp(1.0 - d / L, 0.0, 1.0); }\n"
		"float Cyl(float d, float L) { return 1.0 - smoothstep(0.95 * L, 1.05 * L, d); }\n"
		"void main()\n"
		"{\n"
		"    ivec2 X = ivec2(gl_FragCoord.xy);\n"
		"    ivec2 Size = ivec2(Sz.xy);\n"
		"    vec2 vn = texelFetch(Nbr, X / int(K.w), 0).xy;\n"
		"    float ln = length(vn);\n"
		"    vec3 cX = Light(X);\n"
		"    float aX = Sz.z > 0.5 ? texelFetch(Src, X, 0).a : 0.0;\n"
		"    if (ln < 0.5) { Out = vec4(cX * K.x, aX * K.x); return; }\n"
		"    vec4 VX = texelFetch(Vel, X, 0);\n"
		"    float lx = max(length(Lim(VX.xy * K.z)), 0.5);\n"
		"    int S = clamp(int(ceil(ln * Sz.w)) + 1, 3, int(Sz.w) * int(K.w) + 1);\n"
		"    if ((S & 1) == 0) S++;\n"
		"    float W = 0.5 * Sz.w / lx;\n"
		"    vec3 Sum = cX * W;\n"
		"    float SumA = aX * W;\n"
		"    vec2 Aside = Sz.w > 2.5 ? vec2(-vn.y, vn.x) * (0.35 / ln) : vec2(0.0);\n"   // (no line slips through between two pixels that touch at a corner)
		"    for (int i = 0; i < S; i++)\n"
		"    {\n"
		"        if (i == S / 2) continue;\n"
		"        float t = -1.0 + 2.0 * (float(i) + 0.5) / float(S);\n"
		"        vec2 off = vn * t;\n"
		"        ivec2 Y = clamp(ivec2(floor(gl_FragCoord.xy + off + ((i & 1) == 0 ? Aside : -Aside))), ivec2(0), Size - 1);\n"
		"        vec4 VY = texelFetch(Vel, Y, 0);\n"
		"        float ly = max(length(Lim(VY.xy * K.z)), 0.5);\n"
		"        float d = length(off);\n"
		"        float Ext = max(4.0, 0.02 * min(VX.z, VY.z));\n"
		"        float f = clamp(1.0 - (VY.z - VX.z) / Ext, 0.0, 1.0);\n"
		"        float b = clamp(1.0 - (VX.z - VY.z) / Ext, 0.0, 1.0);\n"
		"        float w = f * Cone(d, ly) + b * Cone(d, lx) + Cyl(d, ly) * Cyl(d, lx) * 2.0;\n"
		"        Sum += Light(Y) * w;\n"
		"        if (Sz.z > 0.5) SumA += texelFetch(Src, Y, 0).a * w;\n"
		"        W += w;\n"
		"    }\n"
		"    Out = vec4(Sum / W * K.x, SumA / W * K.x);\n"
		"}\n";

	static GLuint Compile(GLenum Type, const ANSICHAR* Src)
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
			debugf(TEXT("MMOpenGL: motion blur shader failed: %ls"), appFromAnsi(Log));
			FOpenGLBase::glDeleteShader(S);
			return 0;
		}
		return S;
	}

	static GLuint Link(const ANSICHAR* Frag)
	{
		GLuint V = Compile(GL_VERTEX_SHADER, VS), F = Compile(GL_FRAGMENT_SHADER, Frag);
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
			ANSICHAR Log[1024] = "";
			FOpenGLBase::glGetProgramInfoLog(P, 1023, nullptr, Log);
			debugf(TEXT("MMOpenGL: motion blur program failed: %ls"), appFromAnsi(Log));
			FOpenGLBase::glDeleteProgram(P);
			return 0;
		}
		return P;
	}

	static void MakeTarget(GLuint& Tex, GLuint& Fbo, INT W, INT H, GLenum Fmt, GLenum Type)
	{
		GLint PrevTex = 0, PrevFb = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevFb);
		if ( Tex )
			FOpenGLBase::glDeleteTextures(1, &Tex);
		if ( Fbo )
			FOpenGLBase::glDeleteFramebuffers(1, &Fbo);
		FOpenGLBase::glGenTextures(1, &Tex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, Fmt, W, H, 0, GL_RGBA, Type, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glGenFramebuffers(1, &Fbo);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Fbo);
		FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, Tex, 0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevFb);
	}

	static UBOOL Setup()
	{
		if ( Ready )
			return 1;
		if ( Failed || !FOpenGLBase::glCreateShader || !FOpenGLBase::glGenVertexArrays )
			return 0;
		ProgAdd = Link(FSAdd);
		ProgAvg = Link(FSAvg);
		if ( !ProgAdd || !ProgAvg )
		{
			Failed = 1;
			debugf(TEXT("MMOpenGL: motion blur on the graphics card not available - the processor adds the pictures up"));
			return 0;
		}
		AddSrc = FOpenGLBase::glGetUniformLocation(ProgAdd, "Src");
		AddTab = FOpenGLBase::glGetUniformLocation(ProgAdd, "Tab");
		AddK = FOpenGLBase::glGetUniformLocation(ProgAdd, "K");
		AddC = FOpenGLBase::glGetUniformLocation(ProgAdd, "C");
		AvgSum = FOpenGLBase::glGetUniformLocation(ProgAvg, "Sum");
		AvgTab = FOpenGLBase::glGetUniformLocation(ProgAvg, "Tab");
		AvgK = FOpenGLBase::glGetUniformLocation(ProgAvg, "K");
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		GLint PrevTex = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGenTextures(1, &TabTex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, TabTex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 256, 1, 0, GL_RGBA, GL_FLOAT, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		Ready = 1;
		return 1;
	}

	// Everything touched, as it was, put back after.
	static const INT Units = 7;   // texture units the passes use (and FState keeps)
	struct FState
	{
		GLint Prog = 0, PrevVao = 0, DrawFb = 0, ReadFb = 0, Vp[4] = {}, Active = 0, Tex[Units] = {}, Smp[Units] = {};
		GLint Blend = 0, Depth = 0, Scissor = 0, Cull = 0, Mask[4] = { 1, 1, 1, 1 }, DepthMask = 1;
		GLint BlendSrc = 0, BlendDst = 0, BlendSrcA = 0, BlendDstA = 0, BlendEq = 0, PackBuf = 0;
		FState()
		{
			FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &Prog);
			FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &PrevVao);
			FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &DrawFb);
			FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &ReadFb);
			FOpenGLBase::glGetIntegerv(GL_VIEWPORT, Vp);
			FOpenGLBase::glGetIntegerv(GL_ACTIVE_TEXTURE, &Active);
			for ( INT u = 0; u < Units; u++ )
			{
				FOpenGLBase::glActiveTexture(GL_TEXTURE0 + u);
				FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &Tex[u]);
				FOpenGLBase::glGetIntegerv(GL_SAMPLER_BINDING, &Smp[u]);
			}
			FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
			FOpenGLBase::glGetIntegerv(GL_BLEND_SRC_RGB, &BlendSrc);
			FOpenGLBase::glGetIntegerv(GL_BLEND_DST_RGB, &BlendDst);
			FOpenGLBase::glGetIntegerv(GL_BLEND_SRC_ALPHA, &BlendSrcA);
			FOpenGLBase::glGetIntegerv(GL_BLEND_DST_ALPHA, &BlendDstA);
			FOpenGLBase::glGetIntegerv(GL_BLEND_EQUATION_RGB, &BlendEq);
			FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
			FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
			FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
			FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
			FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
			FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PackBuf);
			FOpenGLBase::glDisable(GL_DEPTH_TEST);
			FOpenGLBase::glDisable(GL_SCISSOR_TEST);
			FOpenGLBase::glDisable(GL_CULL_FACE);
			FOpenGLBase::glColorMask(1, 1, 1, 1);
			FOpenGLBase::glBindVertexArray(Vao);
			for ( INT u = 0; u < Units; u++ )
				FOpenGLBase::glBindSampler(u, 0);
		}
		~FState()
		{
			for ( INT u = 0; u < Units; u++ )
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
			FOpenGLBase::glBlendFunc((GLenum)BlendSrc, (GLenum)BlendDst);
			if ( Blend ) FOpenGLBase::glEnable(GL_BLEND); else FOpenGLBase::glDisable(GL_BLEND);
			if ( Depth ) FOpenGLBase::glEnable(GL_DEPTH_TEST);
			if ( Scissor ) FOpenGLBase::glEnable(GL_SCISSOR_TEST);
			if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
			FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
			FOpenGLBase::glDepthMask((GLboolean)DepthMask);
			FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PackBuf);
		}
	};

	static FSum* Find(const TCHAR* Pass, UBOOL bMake)
	{
		for ( INT s = 0; s < NumSums; s++ )
			if ( appStricmp(Sums[s].Pass, Pass) == 0 )
				return &Sums[s];
		if ( !bMake || NumSums >= MM_MAX_PASSES )
			return nullptr;
		FSum& S = Sums[NumSums++];
		appMemzero(&S, sizeof(S));
		appStrncpy(S.Pass, Pass, 64);
		return &S;
	}

	static UBOOL FillSetup()
	{
		if ( ProgFill )
			return 1;
		if ( FillFailed || !Setup() )
			return 0;
		ProgVel = Link(FSVel);
		ProgTile = Link(FSTile);
		ProgNbr = Link(FSNbr);
		ProgFill = Link(FSFill);
		if ( !ProgVel || !ProgTile || !ProgNbr || !ProgFill )
		{
			FillFailed = 1;
			ProgFill = 0;
			debugf(TEXT("MMOpenGL: the motion blur's fill is not available on this graphics card"));
			return 0;
		}
		#define U(P, V, N) V = FOpenGLBase::glGetUniformLocation(P, N)
		U(ProgVel, VLay, "Lay"); U(ProgVel, VDep, "Dep"); U(ProgVel, VAct, "Act"); U(ProgVel, VAux, "Aux"); U(ProgVel, VCorn, "Corn"); U(ProgVel, VHudA, "HudA"); U(ProgVel, VHudB, "HudB");
		U(ProgVel, VCO, "CO"); U(ProgVel, VCX, "CX"); U(ProgVel, VCY, "CY"); U(ProgVel, VCZ, "CZ");
		U(ProgVel, VPO, "PO"); U(ProgVel, VPX, "PX"); U(ProgVel, VPY, "PY"); U(ProgVel, VPZ, "PZ");
		U(ProgVel, VCV, "CV"); U(ProgVel, VPV, "PV"); U(ProgVel, VPr, "Pr"); U(ProgVel, VSz, "S"); U(ProgVel, VNF, "NF");
		U(ProgTile, TVel, "Vel"); U(ProgTile, TK, "K");
		U(ProgNbr, NTile, "Tiles"); U(ProgNbr, NK, "K");
		U(ProgFill, FSrc, "Src"); U(ProgFill, FTab, "Tab"); U(ProgFill, FVel, "Vel"); U(ProgFill, FNbr, "Nbr"); U(ProgFill, FK, "K"); U(ProgFill, FSz, "Sz");
		#undef U
		GLint PrevTex = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGenTextures(1, &ActTex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, ActTex);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glGenTextures(1, &CornTex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, CornTex);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		return 1;
	}

	static void Bind(INT Unit, GLuint Tex)
	{
		FOpenGLBase::glActiveTexture(GL_TEXTURE0 + Unit);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
	}

	static void Vec(GLint Loc, const FVector& V, FLOAT W = 0.0f)
	{
		FOpenGLBase::glUniform4f(Loc, V.X, V.Y, V.Z, W);
	}

	// (test: MMGL_FILLCHECK=1, see MM_Fill.cpp)
	static INT FillCheck = -1;
	struct FCheckPic { TCHAR Key[64]; TArray<BYTE> P; INT W, H; };
	static FCheckPic CheckPics[8];
	static INT NumCheckPics = 0;
	static void CheckFill(const TCHAR* Key, INT W, INT H)
	{
		if ( FillCheck < 0 )
			FillCheck = MMDevFlag(L"MMGL_FILLCHECK");
		if ( FillCheck <= 0 || !LastValid || LastW != W || LastH != H )
			return;
		FCheckPic* C = nullptr;
		for ( INT i = 0; i < NumCheckPics; i++ )
			if ( appStricmp(CheckPics[i].Key, Key) == 0 )
				C = &CheckPics[i];
		if ( !C && NumCheckPics < 8 )
		{
			C = &CheckPics[NumCheckPics++];
			appStrncpy(C->Key, Key, 64);
			C->W = C->H = 0;
		}
		if ( !C )
			return;
		TArray<BYTE> Now;
		Now.Add(W * H * 4);
		TArray<FLOAT> V;
		V.Add(W * H * 4);
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, LastFbo);
		FOpenGLBase::glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, &Now(0));
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, VelFbo);
		FOpenGLBase::glReadPixels(0, 0, W, H, GL_RGBA, GL_FLOAT, &V(0));
		if ( C->W == W && C->H == H )
		{
			DOUBLE Plain = 0.0, Moved = 0.0, Most = 0.0, Mean = 0.0, APlain = 0.0, AMoved = 0.0;
			INT Kinds[5] = {};
			for ( INT y = 0; y < H; y++ )
				for ( INT x = 0; x < W; x++ )
				{
					const INT k = (y * W + x) * 4;
					const FLOAT vx = V(k), vy = V(k + 1);
					Kinds[Clamp((INT)(V(k + 3) + 0.5f), 0, 4)]++;
					const DOUBLE L = appSqrt(vx * vx + vy * vy);
					Mean += L;
					Most = Max(Most, L);
					const INT px = Clamp(appRound(x - vx), 0, W - 1), py = Clamp(appRound(y - vy), 0, H - 1);
					const INT q = (py * W + px) * 4;
					const UBOOL bActor = (INT)(V(k + 3) + 0.5f) == 2;
					for ( INT c = 0; c < 3; c++ )
					{
						const INT dp = Abs((INT)Now(k + c) - (INT)C->P(k + c)), dm = Abs((INT)Now(k + c) - (INT)C->P(q + c));
						Plain += dp;
						Moved += dm;
						if ( bActor )
						{
							APlain += dp;
							AMoved += dm;
						}
					}
				}
			const DOUBLE N = (DOUBLE)W * H;
			const DOUBLE NA = Max(Kinds[2], 1) * 3.0;
			debugf(TEXT("MMFILLCHECK %ls: from the last picture %.3f, moved back by the motion %.3f (of 255); motion mean %.2f most %.1f px; kinds none %i map %i actor %i still %i sky %i; actors alone %.3f, moved back %.3f"),
				Key, Plain / (N * 3), Moved / (N * 3), Mean / N, Most, Kinds[0], Kinds[1], Kinds[2], Kinds[3], Kinds[4], APlain / NA, AMoved / NA);
		}
		C->P = Now;
		C->W = W;
		C->H = H;
	}

	static void UploadTables(const float* ToLinear, const float* Boost, const float* Y)
	{
		float T[256 * 4];
		for ( INT k = 0; k < 256; k++ )
		{
			T[k * 4 + 0] = ToLinear[k];
			T[k * 4 + 1] = Boost ? Boost[k] : 1.0f;
			T[k * 4 + 2] = Y ? Y[k] : ToLinear[k];
			T[k * 4 + 3] = 0.0f;
		}
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, TabTex);
		FOpenGLBase::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_FLOAT, T);
	}
}

namespace MMGpuBlur
{
	// K: x the picture's height, y 0 luma or 1 chroma, z its width.
	static const ANSICHAR* FSYuv =
		"#version 330 core\n"
		"uniform sampler2D Src;\n"
		"uniform vec4 K;\n"
		"out uvec4 Out;\n"
		"const vec3 L = vec3(0.2126, 0.7152, 0.0722);\n"
		"vec3 At(int X, int Y) { return texelFetch(Src, ivec2(clamp(X, 0, int(K.z) - 1), Y), 0).rgb; }\n"
		"void main()\n"
		"{\n"
		"    ivec2 P = ivec2(gl_FragCoord.xy);\n"
		"    int Top = int(K.x) - 1;\n"
		"    if (K.y < 0.5)\n"
		"    {\n"
		"        Out = uvec4(uint(16.0 + 219.0 * dot(At(P.x, Top - P.y), L) + 0.5), 0u, 0u, 0u);\n"
		"        return;\n"
		"    }\n"
		"    int X = P.x * 2, Y = Top - P.y * 2;\n"
		"    vec3 C = (At(X - 1, Y) + 2.0 * At(X, Y) + At(X + 1, Y)\n"
		"            + At(X - 1, Y - 1) + 2.0 * At(X, Y - 1) + At(X + 1, Y - 1)) * 0.125;\n"
		"    float Lu = dot(C, L);\n"
		"    Out = uvec4(uint(clamp(128.0 + 224.0 * (C.b - Lu) / 1.8556 + 0.5, 0.0, 255.0)),\n"
		"                uint(clamp(128.0 + 224.0 * (C.r - Lu) / 1.5748 + 0.5, 0.0, 255.0)), 0u, 0u);\n"
		"}\n";

	static GLuint ProgYuv = 0, YTex = 0, YFbo = 0, UvTex = 0, UvFbo = 0, CopyTex = 0, CopyFbo = 0;
	static INT    YW = 0, YH = 0, CopyW = 0, CopyH = 0;
	static GLint  YSrc = -1, YK = -1;
	static UBOOL  YuvFailed = 0;

	static void MakeIntTarget(GLuint& Tex, GLuint& Fbo, INT W, INT H, GLenum Fmt, GLenum Layout)
	{
		GLint PrevTex = 0, PrevFb = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevFb);
		if ( Tex )
			FOpenGLBase::glDeleteTextures(1, &Tex);
		if ( Fbo )
			FOpenGLBase::glDeleteFramebuffers(1, &Fbo);
		FOpenGLBase::glGenTextures(1, &Tex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, Fmt, W, H, 0, Layout, GL_UNSIGNED_BYTE, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glGenFramebuffers(1, &Fbo);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Fbo);
		FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, Tex, 0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevFb);
	}

	static UBOOL YuvSetup()
	{
		if ( ProgYuv )
			return 1;
		if ( YuvFailed || !Setup() || !FOpenGLBase::glPixelStorei )
			return 0;
		ProgYuv = Link(FSYuv);
		if ( !ProgYuv )
		{
			YuvFailed = 1;
			debugf(TEXT("MMOpenGL: video colours on the graphics card not available - the processor converts them"));
			return 0;
		}
		YSrc = FOpenGLBase::glGetUniformLocation(ProgYuv, "Src");
		YK = FOpenGLBase::glGetUniformLocation(ProgYuv, "K");
		return 1;
	}

	// SrcTex (RGBA8, W x H, rows bottom-up) as NV12 (EW x EH, even) into
	// Out: an offset into the pack buffer bound, or memory with none bound.
	static void YuvFrom(GLuint SrcTex, INT W, INT H, INT EW, INT EH, uint8_t* Out)
	{
		FState Keep;
		if ( !YTex || YW != EW || YH != EH )
		{
			MakeIntTarget(YTex, YFbo, EW, EH, GL_R8UI, GL_RED_INTEGER);
			MakeIntTarget(UvTex, UvFbo, EW / 2, EH / 2, GL_RG8UI, GL_RG_INTEGER);
			YW = EW;
			YH = EH;
		}
		GLint Align = 4;
		FOpenGLBase::glGetIntegerv(GL_PACK_ALIGNMENT, &Align);
		FOpenGLBase::glPixelStorei(GL_PACK_ALIGNMENT, 1);
		FOpenGLBase::glDisable(GL_BLEND);
		FOpenGLBase::glUseProgram(ProgYuv);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, SrcTex);
		FOpenGLBase::glUniform1i(YSrc, 0);
		for ( INT Part = 0; Part < 2; Part++ )
		{
			const INT PW = Part ? EW / 2 : EW, PH = Part ? EH / 2 : EH;
			FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Part ? UvFbo : YFbo);
			FOpenGLBase::glViewport(0, 0, PW, PH);
			FOpenGLBase::glUniform4f(YK, (FLOAT)H, (FLOAT)Part, (FLOAT)W, 0.0f);
			FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
			FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Part ? UvFbo : YFbo);
			// (an offset into the pack buffer is passed as a pointer)
			FOpenGLBase::glReadPixels(0, 0, PW, PH, Part ? GL_RG_INTEGER : GL_RED_INTEGER, GL_UNSIGNED_BYTE,
				(void*)((uintptr_t)Out + (Part ? (size_t)EW * EH : 0)));
		}
		FOpenGLBase::glPixelStorei(GL_PACK_ALIGNMENT, Align);
	}
}

using namespace MMGpuBlur;

// Whether pictures can be turned into NV12 here (OpenGL 3.3, the program made).
UBOOL MMGpuYuvOn()
{
	return YuvSetup();
}

// The bytes of a W x H picture as NV12 (the odd last column and row left out).
INT MMGpuYuvBytes(INT W, INT H)
{
	return (W & ~1) * (H & ~1) * 3 / 2;
}

// The frame MMGpuBlurTake kept, as NV12 into the pack buffer bound (Out
// null: at its start) or into Out.
UBOOL MMGpuYuvReadLast(INT W, INT H, uint8_t* Out)
{
	if ( !YuvSetup() || !LastValid || !LastTex || LastW != W || LastH != H || W < 2 || H < 2 )
		return 0;
	YuvFrom(LastTex, W, H, W & ~1, H & ~1, Out);
	return 1;
}

// The same from framebuffer SrcFbo (W x H), copied to a picture of its own first.
UBOOL MMGpuYuvReadFbo(GLuint SrcFbo, INT W, INT H, uint8_t* Out)
{
	if ( !YuvSetup() || W < 2 || H < 2 )
		return 0;
	GLint PrevRead = 0, PrevDraw = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	if ( !CopyTex || CopyW != W || CopyH != H )
	{
		MakeTarget(CopyTex, CopyFbo, W, H, GL_RGBA8, GL_UNSIGNED_BYTE);
		CopyW = W;
		CopyH = H;
	}
	if ( Scissor )
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, SrcFbo);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, CopyFbo);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	YuvFrom(CopyTex, W, H, W & ~1, H & ~1, Out);
	return 1;
}

// Whether blur is added up on the graphics card (OpenGL 3.3 and the
// programs made).
UBOOL MMGpuBlurOn()
{
	return Setup();
}

// The frame just made, from SrcFbo (W x H, the frame's size), kept for the
// take's next MOVIEACCUM / MOVIESHOT.
void MMGpuBlurTake(GLuint SrcFbo, INT W, INT H)
{
	if ( !Setup() || W <= 0 || H <= 0 )
		return;
	GLint PrevRead = 0, PrevDraw = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	if ( !LastTex || LastW != W || LastH != H )
	{
		MakeTarget(LastTex, LastFbo, W, H, GL_RGBA8, GL_UNSIGNED_BYTE);
		LastW = W;
		LastH = H;
	}
	if ( Scissor )
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, SrcFbo);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, LastFbo);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	LastValid = 1;
}

// The frame MMGpuBlurTake kept, read back now into Out (W x H, RGBA, rows
// bottom-up, as a read-back frame is): for a frame not read back as it was
// made (GMMReadSkip).
UBOOL MMGpuBlurReadLast(uint8_t* Out, INT W, INT H)
{
	if ( !LastValid || !LastFbo || LastW != W || LastH != H )
		return 0;
	GLint PrevRead = 0, PrevPack = 0;
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &PrevPack);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, LastFbo);
	FOpenGLBase::glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, Out);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)PrevPack);
	return 1;
}

// The motion of the frame just made (W x H, as the frame kept by
// MMGpuBlurTake) worked out, for the fill of the adds that follow until
// MMGpuFillOff (see MM_Fill.cpp).
struct FMMFillCam
{
	FVector O, X, Y, Z;
	FLOAT   R, A;
	FLOAT   V[4];
	UBOOL   Ok;
};
namespace MMGpuBlur
{
	// The motion read: the last one taken up (it is a picture old), and
	// this picture's blocks asked for (under FState: the pack buffer and
	// read target are put back).
	static void ReadMotion(const TCHAR* Key)
	{
		FMotionRead* R = nullptr;
		for ( INT i = 0; i < NumReads; i++ )
			if ( appStricmp(Reads[i].Key, Key) == 0 )
				R = &Reads[i];
		if ( !R )
		{
			if ( NumReads >= MM_MAX_PASSES )
				return;
			R = &Reads[NumReads++];
			appMemzero(R, sizeof(*R));
			appStrncpy(R->Key, Key, 64);
			R->Last = -1.0f;
		}
		if ( R->Fence && R->Pbo && R->N > 0 )
		{
			FOpenGLBase::glClientWaitSync(R->Fence, GL_SYNC_FLUSH_COMMANDS_BIT, (GLuint64)1000000000);
			FOpenGLBase::glDeleteSync(R->Fence);
			R->Fence = 0;
			FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, R->Pbo);
			const float* P = (const float*)FOpenGLBase::glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)R->N * 4 * sizeof(float), GL_MAP_READ_BIT);
			if ( P )
			{
				// the strongest, leaving out the top half percent
				static TArray<FLOAT> L;
				L.Empty(R->N);
				for ( INT b = 0; b < R->N; b++ )
					L.AddItem(P[b * 4 + 2]);
				FOpenGLBase::glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
				const INT Skip = R->N / 200;
				FLOAT Best = 0.0f;
				for ( INT k = 0; k <= Skip; k++ )
				{
					INT m = -1;
					for ( INT b = 0; b < L.Num(); b++ )
						if ( m < 0 || L(b) > L(m) )
							m = b;
					if ( m < 0 )
						break;
					Best = L(m);
					L(m) = -1.0f;
				}
				R->Last = Best;
				R->LastGap = R->Gap;
			}
		}
		const INT N = TileW * TileH;
		if ( N <= 0 )
			return;
		if ( !R->Pbo )
			FOpenGLBase::glGenBuffers(1, &R->Pbo);
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, R->Pbo);
		if ( R->Cap < N )
		{
			FOpenGLBase::glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)N * 4 * sizeof(float), nullptr, GL_STREAM_READ);
			R->Cap = N;
		}
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, TileFbo);
		FOpenGLBase::glReadPixels(0, 0, TileW, TileH, GL_RGBA, GL_FLOAT, nullptr);
		R->Fence = FOpenGLBase::glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		R->N = N;
		if ( MMDevFlag(L"MMGL_MOTIONLOG") )
		{
			static TArray<FLOAT> T;
			T.Empty(N * 4);
			T.Add(N * 4);
			FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
			FOpenGLBase::glReadPixels(0, 0, TileW, TileH, GL_RGBA, GL_FLOAT, &T(0));
			FLOAT Mx = 0.0f;
			for ( INT b = 0; b < N; b++ )
				Mx = Max(Mx, T(b * 4 + 2));
			debugf(TEXT("MMMOTION %ls now max %.2f gap %.4f; reported %.2f gap %.4f"), Key, Mx, GMMFillGap, R->Last, R->LastGap);
		}
		R->Gap = GMMFillGap;
	}
}

UBOOL MMGpuFillResolve(const TCHAR* Key, GLuint LayTex, GLuint LayDepth, GLuint LayAux, INT LW, INT LH, const FMMFillCam& Cur, const FMMFillCam& Prev,
	const float* Rows, INT NumRows, const float* Corners, INT NumTris, GLuint HudA, GLuint HudB, FLOAT HudT, INT W, INT H, FLOAT Ratio)
{
	FillOn = 0;
	if ( !FillSetup() || W <= 0 || H <= 0 || LW <= 0 || LH <= 0 || NumRows <= 0 )
		return 0;
	FState Keep;
	if ( !VelTex || VelW != W || VelH != H )
	{
		MakeTarget(VelTex, VelFbo, W, H, GL_RGBA32F, GL_FLOAT);
		TileW = (W + Tile - 1) / Tile;
		TileH = (H + Tile - 1) / Tile;
		MakeTarget(TileTex, TileFbo, TileW, TileH, GL_RGBA32F, GL_FLOAT);
		MakeTarget(NbrTex, NbrFbo, TileW, TileH, GL_RGBA32F, GL_FLOAT);
		VelW = W;
		VelH = H;
	}
	FOpenGLBase::glDisable(GL_BLEND);
	// the actors' moves
	Bind(2, ActTex);
	FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 3, NumRows, 0, GL_RGBA, GL_FLOAT, Rows);
	// the mesh triangles' corners in the pass's last picture
	if ( !LayAux )
		NumTris = 0;
	if ( NumTris > 0 )
	{
		Bind(4, CornTex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 1024 * 3, (NumTris + 1023) / 1024, 0, GL_RGBA, GL_FLOAT, Corners);
		Bind(3, LayAux);
	}
	if ( !HudA || !HudB )
		HudT = 0.0f;
	if ( HudT > 0.0f )
	{
		Bind(5, HudA);
		Bind(6, HudB);
	}
	// each pixel's motion
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, VelFbo);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glUseProgram(ProgVel);
	Bind(0, LayTex);
	Bind(1, LayDepth);
	FOpenGLBase::glUniform1i(VLay, 0);
	FOpenGLBase::glUniform1i(VDep, 1);
	FOpenGLBase::glUniform1i(VAct, 2);
	FOpenGLBase::glUniform1i(VAux, 3);
	FOpenGLBase::glUniform1i(VCorn, 4);
	FOpenGLBase::glUniform1i(VHudA, 5);
	FOpenGLBase::glUniform1i(VHudB, 6);
	Vec(VCO, Cur.O); Vec(VCX, Cur.X); Vec(VCY, Cur.Y); Vec(VCZ, Cur.Z);
	Vec(VPO, Prev.O); Vec(VPX, Prev.X); Vec(VPY, Prev.Y); Vec(VPZ, Prev.Z);
	FOpenGLBase::glUniform4f(VCV, Cur.V[0], Cur.V[1], Cur.V[2], Cur.V[3]);
	FOpenGLBase::glUniform4f(VPV, Prev.V[0], Prev.V[1], Prev.V[2], Prev.V[3]);
	FOpenGLBase::glUniform4f(VPr, Cur.R, Cur.A, Prev.R, Prev.A);
	FOpenGLBase::glUniform4f(VSz, (FLOAT)LW / W, (FLOAT)LH / H, (FLOAT)LW, (FLOAT)LH);
	FOpenGLBase::glUniform4f(VNF, zNear, zFar, (FLOAT)NumTris, HudT);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	// the strongest in each block, and near it
	FillHalf = 0.5f * Ratio;
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, TileFbo);
	FOpenGLBase::glViewport(0, 0, TileW, TileH);
	FOpenGLBase::glUseProgram(ProgTile);
	Bind(0, VelTex);
	FOpenGLBase::glUniform1i(TVel, 0);
	FOpenGLBase::glUniform4f(TK, FillHalf, (FLOAT)Tile, (FLOAT)W, (FLOAT)H);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, NbrFbo);
	FOpenGLBase::glUseProgram(ProgNbr);
	Bind(0, TileTex);
	FOpenGLBase::glUniform1i(NTile, 0);
	FOpenGLBase::glUniform4f(NK, (FLOAT)TileW, (FLOAT)TileH, 0.0f, 0.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	CheckFill(Key, W, H);
	ReadMotion(Key);
	FillOn = 1;
	return 1;
}

// How far a recent picture of the pass with the fill moved, since the one
// before it, in the picture's pixels (with the GAP= it was added with: the
// time between the two, as the caller counts it) - the strongest motion on the screen,
// leaving out the strongest half percent of its blocks (a speck, a spark) -
// or -1 when that is not known (yet).
FLOAT MMGpuFillMotion(const TCHAR* Key, FLOAT* Gap)
{
	using namespace MMGpuBlur;
	for ( INT i = 0; i < NumReads; i++ )
		if ( appStricmp(Reads[i].Key, Key) == 0 )
		{
			if ( Gap )
				*Gap = Reads[i].LastGap;
			return Reads[i].Last;
		}
	return -1.0f;
}

// A take begins or ends: nothing kept.
void MMGpuFillMotionReset()
{
	using namespace MMGpuBlur;
	for ( INT i = 0; i < NumReads; i++ )
	{
		if ( Reads[i].Fence )
			FOpenGLBase::glDeleteSync(Reads[i].Fence);
		if ( Reads[i].Pbo )
			FOpenGLBase::glDeleteBuffers(1, &Reads[i].Pbo);
	}
	NumReads = 0;
}

void MMGpuFillOff()
{
	FillOn = 0;
}

// Alpha cutout (MM_Background.cpp): the layer's shrunk picture (B.DownTex, W
// x H, premultiplied) given the frame's own look - brightness and gamma as
// the final blit puts them on (bCC: ColorCorrectionMode "Postprocessed"; in
// the other modes the draws had them already), then the colour grade -
// worked on the colours, not on how much they cover.
namespace MMGpuBlur
{
	static GLuint ProgLook = 0;
	static GLint  LSrc = -1, LCC = -1, LGA = -1, LGB = -1, LGC = -1, LK = -1;
	static const ANSICHAR* FSLook =
		"#version 330 core\n"
		"uniform sampler2D Src;\n"
		"uniform vec4 CC, GA, GB, GC, K;\n"
		"out vec4 Out;\n"
		"float max3(vec3 v) { return max(v.r, max(v.g, v.b)); }\n"
		"void main()\n"
		"{\n"
		"    vec4 s = texelFetch(Src, ivec2(gl_FragCoord.xy), 0);\n"
		"    float a = s.a;\n"
		"    vec3 c = a > 0.002 ? clamp(s.rgb / a, 0.0, 1.0) : s.rgb;   // (no cover: light added, as it is)\n"
		"    if (K.x > 0.5)\n"
		"    {\n"
		"        if (CC.w > 1.0)\n"
		"        {\n"
		"            float v = max(max3(c), 0.001);\n"
		"            float e = (1.0 - (2.0 * v - 1.0) * (2.0 * v - 1.0)) * 0.25 * (CC.w - 1.0);\n"
		"            c = clamp(c * ((v + e) / v), 0.0, 1.0);\n"
		"        }\n"
		"        else if (CC.w < 1.0)\n"
		"            c *= CC.w;\n"
		"        c = pow(max(c, vec3(0.0)), CC.rgb);\n"
		"    }\n"
		"    if (GA.w > 0.5)\n"
		"    {\n"
		"        const vec3 Luma = vec3(0.2126, 0.7152, 0.0722);\n"
		"        vec3 L = pow(clamp(c, 0.0, 1.0), vec3(2.2));\n"
		"        L *= exp2(GA.x) * GB.rgb;\n"
		"        L = 0.18 * pow(max(L, vec3(0.0)) / 0.18, vec3(GA.y));\n"
		"        float Y = dot(L, Luma);\n"
		"        float Sat = max(max3(L) - min(L.r, min(L.g, L.b)), 0.0) / max(max3(L), 1e-5);\n"
		"        float S = GA.z * (1.0 + GC.z * (1.0 - clamp(Sat, 0.0, 1.0)));\n"
		"        L = max(vec3(Y) + (L - vec3(Y)) * S, vec3(0.0));\n"
		"        c = pow(clamp(L, 0.0, 1.0), vec3(1.0 / 2.2));\n"
		"    }\n"
		"    Out = vec4(a > 0.002 ? c * a : c, a);\n"
		"}\n";
}

void MMGpuLook(FMMBgLayer& B, INT W, INT H, UBOOL bCC, const FPlane& CC, const FPlane& GA, const FPlane& GB, const FPlane& GC)
{
	if ( !Setup() || !B.DownTex || W <= 0 || H <= 0 )
		return;
	if ( !bCC && GA.W < 0.5f )
		return;   // nothing to put on
	if ( !ProgLook )
	{
		ProgLook = Link(FSLook);
		if ( !ProgLook )
			return;
		LSrc = FOpenGLBase::glGetUniformLocation(ProgLook, "Src");
		LCC = FOpenGLBase::glGetUniformLocation(ProgLook, "CC");
		LGA = FOpenGLBase::glGetUniformLocation(ProgLook, "GA");
		LGB = FOpenGLBase::glGetUniformLocation(ProgLook, "GB");
		LGC = FOpenGLBase::glGetUniformLocation(ProgLook, "GC");
		LK = FOpenGLBase::glGetUniformLocation(ProgLook, "K");
	}
	FState Keep;
	static INT LookW = 0, LookH = 0;
	if ( !B.LookTex || LookW != W || LookH != H )
	{
		MakeTarget(B.LookTex, B.LookFbo, W, H, GL_RGBA8, GL_UNSIGNED_BYTE);
		LookW = W;
		LookH = H;
	}
	FOpenGLBase::glDisable(GL_BLEND);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.LookFbo);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glUseProgram(ProgLook);
	Bind(0, B.DownTex);
	FOpenGLBase::glUniform1i(LSrc, 0);
	FOpenGLBase::glUniform4f(LCC, CC.X, CC.Y, CC.Z, FOpenGLBase::GetShaderBrightness());
	FOpenGLBase::glUniform4f(LGA, GA.X, GA.Y, GA.Z, GA.W);
	FOpenGLBase::glUniform4f(LGB, GB.X, GB.Y, GB.Z, GB.W);
	FOpenGLBase::glUniform4f(LGC, GC.X, GC.Y, GC.Z, GC.W);
	FOpenGLBase::glUniform4f(LK, bCC ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, B.LookFbo);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, B.DownFbo);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

// The pictures of Pass added up so far (0: none).
INT MMGpuBlurCount(const TCHAR* Pass)
{
	FSum* S = Find(Pass, 0);
	return S ? S->N : 0;
}

// A picture added to Pass's sum: the frame just made (SrcTex 0), or SrcTex
// (W x H), or - with bConst - the colour Col all over.
UBOOL MMGpuBlurAdd(const TCHAR* Pass, GLuint SrcTex, INT W, INT H, UBOOL bConst, const FPlane& Col, FLOAT Weight,
	const float* ToLinear, const float* Boost, UBOOL bAlpha)
{
	if ( !Setup() )
		return 0;
	if ( !SrcTex && !bConst )
	{
		if ( !LastValid )
			return 0;
		SrcTex = LastTex;
		W = LastW;
		H = LastH;
	}
	FSum* S = Find(Pass, 1);
	if ( !S || W <= 0 || H <= 0 )
		return 0;
	FState Keep;
	if ( !S->Tex || S->W != W || S->H != H )
	{
		MakeTarget(S->Tex, S->Fbo, W, H, GL_RGBA32F, GL_FLOAT);
		S->W = W;
		S->H = H;
		S->N = 0;
		S->WSum = 0.0f;
	}
	FOpenGLBase::glActiveTexture(GL_TEXTURE1);
	UploadTables(ToLinear, Boost, nullptr);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, S->Fbo);
	FOpenGLBase::glViewport(0, 0, W, H);
	if ( S->N == 0 )
	{
		FOpenGLBase::glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
		S->WSum = 0.0f;
	}
	Weight = Clamp(Weight, 0.0f, 1000.0f);
	if ( FillOn && !bConst && W == VelW && H == VelH )
	{
		// smeared along its motion (the fill, see MM_Fill.cpp)
		FOpenGLBase::glUseProgram(ProgFill);
		Bind(0, SrcTex);
		Bind(2, VelTex);
		Bind(3, NbrTex);
		FOpenGLBase::glUniform1i(FSrc, 0);
		FOpenGLBase::glUniform1i(FTab, 1);
		FOpenGLBase::glUniform1i(FVel, 2);
		FOpenGLBase::glUniform1i(FNbr, 3);
		FOpenGLBase::glUniform4f(FK, Weight, Boost ? 1.0f : 0.0f, FillHalf, (FLOAT)Tile);
		FOpenGLBase::glUniform4f(FSz, (FLOAT)W, (FLOAT)H, bAlpha ? 1.0f : 0.0f, GMMWire ? 4.0f : 2.0f);   // (a wireframe's lines are one pixel wide: none is stepped over)
	}
	else
	{
		FOpenGLBase::glUseProgram(ProgAdd);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, bConst ? TabTex : SrcTex);
		FOpenGLBase::glUniform1i(AddSrc, 0);
		FOpenGLBase::glUniform1i(AddTab, 1);
		FOpenGLBase::glUniform4f(AddK, Weight, Boost ? 1.0f : 0.0f, bAlpha ? 1.0f : 0.0f, Col.W);
		FOpenGLBase::glUniform4f(AddC, Col.X, Col.Y, Col.Z, bConst ? 1.0f : 0.0f);
	}
	FOpenGLBase::glEnable(GL_BLEND);
	FOpenGLBase::glBlendFunc(GL_ONE, GL_ONE);   // (the renderer never changes the blend equation: adding)
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	S->N++;
	S->WSum += Weight;
	S->Alpha = bAlpha;
	return 1;
}

// Pass's sum averaged and read back as RGBA (W x H, the frame's way up),
// and emptied for the next frame. Mode: the trails' end (0 none, 1 keep
// colour, 2 roll back); Gamma 2.2 (as light) or 1 (as a picture).
uint8_t* MMGpuBlurResolve(const TCHAR* Pass, INT& OutW2, INT& OutH2, FLOAT Gamma, INT Mode,
	const float* ToLinear, const float* Boost, const float* Y, UBOOL bYuv)
{
	FSum* S = Find(Pass, 0);
	if ( !S || !S->N || !Setup() )
		return nullptr;
	FState Keep;
	const INT W = S->W, H = S->H;
	if ( !OutTex || OutW != W || OutH != H )
	{
		MakeTarget(OutTex, OutFbo, W, H, GL_RGBA8, GL_UNSIGNED_BYTE);
		OutW = W;
		OutH = H;
	}
	FOpenGLBase::glActiveTexture(GL_TEXTURE1);
	UploadTables(ToLinear, Boost, Y);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, OutFbo);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glDisable(GL_BLEND);
	FOpenGLBase::glUseProgram(ProgAvg);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, S->Tex);
	FOpenGLBase::glUniform1i(AvgSum, 0);
	FOpenGLBase::glUniform1i(AvgTab, 1);
	FOpenGLBase::glUniform4f(AvgK, 1.0f / (S->WSum > 0.0f ? S->WSum : 1.0f), (FLOAT)Mode, Gamma, S->Alpha ? 1.0f : 0.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	// (NV12 asked for and not to be had: nothing, rather than the wrong kind)
	uint8_t* Pixels = (bYuv && (W < 2 || H < 2 || !YuvSetup())) ? nullptr
		: MMCap::NewFrame(bYuv ? (size_t)MMGpuYuvBytes(W, H) : (size_t)W * H * 4);
	if ( Pixels )
	{
		FOpenGLBase::glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		if ( bYuv )
			YuvFrom(OutTex, W, H, W & ~1, H & ~1, Pixels);
		else
		{
			FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, OutFbo);
			FOpenGLBase::glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, Pixels);
		}
	}
	S->N = 0;
	S->WSum = 0.0f;
	OutW2 = W;
	OutH2 = H;
	return Pixels;
}

// A take begins or ends: nothing left over.
void MMGpuBlurReset()
{
	for ( INT s = 0; s < NumSums; s++ )
	{
		Sums[s].N = 0;
		Sums[s].WSum = 0.0f;
	}
	LastValid = 0;
	FillOn = 0;
	for ( INT i = 0; i < NumCheckPics; i++ )
		CheckPics[i].W = CheckPics[i].H = 0;
}
