/*=============================================================================
	MM_Bloom.cpp: bloom, in linear light.

	Up to three layers (Bloom..., Bloom2..., Bloom3...; each on with
	Bloom1On/Bloom2On/Bloom3On), each with its own settings, made apart and put on
	the picture one after another:
	  1. Its source: the whole picture, or only what the world, the meshes
	     or the sprites drew (Source; see "Sources" below).
	  2. Bright pass, in linear light: what is brighter (luminance) than
	     Threshold, fading in over Softness, glows in its own colour, as After Effects' Glow
	     takes it; beside it, the colour of the coloured light around, so a
	     white-hot middle glows in the colour round it (see FSDown).
	     Karis-weighted so single bright pixels do not flicker.
	  3. Downsample chain (13-tap) to a few pixels.
	  4. Upsample (9-tap tent): the levels as wide as Radius summed, equal
	     per octave (the 1/r^2 falloff of glow round a light), the widest
	     fading out: the halo starts at what glows and ends at the radius,
	     as a glow's radius does in compositing programs. Anamorphic
	     stretches horizontally (negative: vertically).
	  5. The glow in that colour, times Intensity and the tint.
	At EndFlash, before the HUD and menus, the layers go onto the scene in
	one pass, each with its Blend: 0 screen, 1 add, 2 add in linear light.
	For screen and add the glow is first encoded as the display shows it
	(gamma 2.2), so its faint tail stays visible. Overflow keeps its hue
	(BloomRolloff 1) or clips (0). Brightness and gamma are applied around
	the blend so it matches the screen; the final blit applies them again.
	MOVIEVIEW 1 shows the glow alone.

	Sources: while a layer wants one, every draw of the world tags its
	pixels in the stencil (MMBloomTag: 1 world, 2 meshes, 3 sprites; the
	last to draw a pixel owns it). For the bloom the stencil is copied
	beside a copy of the picture, and only the pixels with the source's tag
	are kept. An additive draw tags only where it is bright, in a second
	draw that writes no colour (MMBloomTagPre), so a sprite tags where it
	shows, not its whole quad, and the world under its dim parts stays
	world.

	With supersampling each source is shrunk to the frame's own size (a box
	average of each S x S block): every layer works at the size it would
	without supersampling, so the glow looks and costs the same either way.

	GL3 path only. Nothing runs with BloomOn 0, Intensity 0, or a pass that
	excludes it (MOVIEBLOOM). The grade comes after, so it affects the glow.
	All GL state touched is saved and restored (FKeep), so the renderer's
	state cache stays valid.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

namespace MMBloom
{
	enum { MAX_LEVELS = 9, LAYERS = 3, KINDS = 4 };
	static GLuint ProgDown = 0, ProgUp = 0, ProgAcc = 0, ProgMix = 0, ProgRes = 0, ProgCopy = 0, ProgSpr = 0, Vao = 0;
	static GLint  ResSrc = -1, ResN = -1, CopySrc = -1, SprSrc = -1, SprSum = -1, SprTwo = -1;
	static GLint  AccSrc = -1, AccK = -1;
	static GLint  MixSrc = -1, MixGlow[LAYERS] = { -1, -1, -1 }, MixCC = -1, MixA = -1, MixB = -1, MixS = -1;
	static GLuint AccTex[LAYERS] = {}, AccFbo[LAYERS] = {}, CopyTex = 0, CopyFbo = 0;
	static INT    CopyW = 0, CopyH = 0;
	static GLint  DownSrc = -1, DownP = -1, DownQ = -1, DownG = -1;
	static GLint  UpSrc = -1, UpBase = -1, UpP = -1, UpQ = -1;
	static GLuint DTex[MAX_LEVELS] = {}, UTex[MAX_LEVELS] = {}, DFbo[MAX_LEVELS] = {}, UFbo[MAX_LEVELS] = {};
	static INT    LW[MAX_LEVELS] = {}, LH[MAX_LEVELS] = {}, Levels = 0, BaseW = 0, BaseH = 0;
	// each source at the frame's size (0: the whole picture), made once a frame
	static GLuint KindTex[KINDS] = {}, KindFbo[KINDS] = {};
	static INT    KindW = 0, KindH = 0;
	// the picture with one source's pixels kept, at the scene's size, and the stencil beside it
	static GLuint MaskTex = 0, MaskFbo = 0, MaskRb = 0;
	static INT    MaskW = 0, MaskH = 0;
	static UBOOL  Failed = 0;
	// the stencil tags: on this frame, and the tag draws now write (0 none)
	static UBOOL  TagOn = 0;
	static INT    TagRef = 0;

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"out vec2 UV;\n"
		"void main()\n"
		"{\n"
		"    vec2 P = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"    UV = P;\n"
		"    gl_Position = vec4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";

	// P: texel size of Src (xy), first pass (z), threshold in linear light (w);
	// Q: softness (x, in linear light); G: the game's gamma (rgb).
	// Out: rgb the colour of the coloured light around (a weighted sum, its
	// size not the glow's), a the glow's strength.
	// The first pass, per pixel c (linear): the strength is its brightest
	// channel where its brightness as seen (luminance) is past the threshold
	// (softly, over Softness) - so a deep blue with its blue at full is not
	// "bright", white is - its colour kept in full as After Effects' Glow
	// keeps it. The colour
	// sum takes the coloured pixels - weighed by how coloured they are, and
	// down to a tenth of the threshold - so a white-hot middle gets the
	// colour of what is round it (an explosion's orange) and a white lamp
	// with nothing coloured round it stays white (FSAcc).
	static const ANSICHAR* FSDown =
		"#version 330 core\n"
		"in vec2 UV;\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"uniform vec4 P;\n"
		"uniform vec4 Q;\n"
		"uniform vec4 G;\n"
		"float max3(vec3 v) { return max(v.r, max(v.g, v.b)); }\n"
		"vec4 S(vec2 o)\n"
		"{\n"
		"    vec4 c = texture(Src, UV + o * P.xy);\n"
		"    if (P.z < 0.5) return c;\n"
		"    // as the screen will show it (the game's gamma), then as light\n"
		"    vec3 l = pow(pow(clamp(c.rgb, 0.0, 1.0), G.rgb), vec3(2.2));\n"
		"    float Br = max3(l);\n"
		"    float Sat = (Br - min(l.r, min(l.g, l.b))) / max(Br, 1e-5);\n"
		"    float Lum = dot(l, vec3(0.2126, 0.7152, 0.0722));\n"
		"    float E = Br * smoothstep(P.w - Q.x, P.w + 1e-4, Lum);\n"
		"    float C = smoothstep(P.w * 0.1, P.w + 1e-4, Br) * Sat * Sat;\n"
		"    return vec4(l * C, E);\n"
		"}\n"
		"vec4 K(vec4 v) { return v / (1.0 + v.a); }\n"
		"void main()\n"
		"{\n"
		"    vec4 a = S(vec2(-2.0,  2.0)), b = S(vec2(0.0,  2.0)), c = S(vec2(2.0,  2.0));\n"
		"    vec4 d = S(vec2(-2.0,  0.0)), e = S(vec2(0.0,  0.0)), f = S(vec2(2.0,  0.0));\n"
		"    vec4 g = S(vec2(-2.0, -2.0)), h = S(vec2(0.0, -2.0)), i = S(vec2(2.0, -2.0));\n"
		"    vec4 j = S(vec2(-1.0,  1.0)), k = S(vec2(1.0,  1.0));\n"
		"    vec4 l = S(vec2(-1.0, -1.0)), m = S(vec2(1.0, -1.0));\n"
		"    vec4 r;\n"
		"    if ( P.z > 0.5 )\n"
		"    {\n"
		"        // groups weighed by their strength: no fireflies\n"
		"        r = K((j + k + l + m) * 0.25) * 0.5\n"
		"          + K((a + b + d + e) * 0.25) * 0.125 + K((b + c + e + f) * 0.25) * 0.125\n"
		"          + K((d + e + g + h) * 0.25) * 0.125 + K((e + f + h + i) * 0.25) * 0.125;\n"
		"        r = r / max(1.0 - r.a, 1e-3);\n"
		"    }\n"
		"    else\n"
		"        r = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;\n"
		"    Out = max(r, vec4(0.0));\n"
		"}\n";

	// P: texel size of Src (xy), this level's weight (z), anamorphic (w);
	// Q: what Src is multiplied by (x: its own weight, for the widest).
	static const ANSICHAR* FSUp =
		"#version 330 core\n"
		"in vec2 UV;\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"uniform sampler2D Base;\n"
		"uniform vec4 P;\n"
		"uniform vec4 Q;\n"
		"void main()\n"
		"{\n"
		"    vec2 St = P.xy * vec2(1.0 + 3.0 * max(P.w, 0.0), 1.0 + 3.0 * max(-P.w, 0.0));\n"
		"    vec4 t = texture(Src, UV) * 4.0;\n"
		"    t += (texture(Src, UV + vec2(St.x, 0.0)) + texture(Src, UV - vec2(St.x, 0.0))\n"
		"        + texture(Src, UV + vec2(0.0, St.y)) + texture(Src, UV - vec2(0.0, St.y))) * 2.0;\n"
		"    t += texture(Src, UV + St) + texture(Src, UV - St)\n"
		"        + texture(Src, UV + vec2(St.x, -St.y)) + texture(Src, UV + vec2(-St.x, St.y));\n"
		"    t /= 16.0;\n"
		"    Out = texture(Base, UV) * P.z + t * Q.x;\n"
		"}\n";

	// The supersampled picture shrunk: each pixel the average of its N x N
	// block.
	static const ANSICHAR* FSRes =
		"#version 330 core\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"uniform int N;\n"
		"void main()\n"
		"{\n"
		"    ivec2 b = ivec2(gl_FragCoord.xy) * N;\n"
		"    vec3 c = vec3(0.0);\n"
		"    for (int y = 0; y < N; y++)\n"
		"        for (int x = 0; x < N; x++)\n"
		"            c += texelFetch(Src, b + ivec2(x, y), 0).rgb;\n"
		"    Out = vec4(c / float(N * N), 1.0);\n"
		"}\n";

	// A picture copied as it is (where the stencil lets it).
	static const ANSICHAR* FSCopy =
		"#version 330 core\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"void main()\n"
		"{\n"
		"    Out = vec4(texelFetch(Src, ivec2(gl_FragCoord.xy), 0).rgb, 1.0);\n"
		"}\n";

	// SpriteNoStack's layer (MM_Sprites.cpp) onto the world: its colour, at
	// the depth of the nearest sprite (kept as 1 - depth in alpha), so what
	// was drawn in front of it after it keeps it hidden. Src holds the
	// brightest sprite m per pixel; Sum (when Two is set) all of them
	// stacked as the game stacks them, T. Two sprites stacked are
	// 1 - (1 - m)(1 - s2) with s2 <= m, so min(T, 1 - (1 - m)^2) is exact for
	// two and holds any more to the brightest one stacked on itself.
	static const ANSICHAR* FSSpr =
		"#version 330 core\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"uniform sampler2D Sum;\n"
		"uniform int Two;\n"
		"void main()\n"
		"{\n"
		"    vec4 s = texelFetch(Src, ivec2(gl_FragCoord.xy), 0);\n"
		"    if (s.a <= 0.0 || max(s.r, max(s.g, s.b)) <= 0.0)\n"
		"        discard;\n"
		"    vec3 c = clamp(s.rgb, 0.0, 1.0);\n"
		"    if (Two != 0)\n"
		"    {\n"
		"        vec3 t = clamp(texelFetch(Sum, ivec2(gl_FragCoord.xy), 0).rgb, 0.0, 1.0);\n"
		"        c = max(c, min(t, 1.0 - (1.0 - c) * (1.0 - c)));\n"
		"    }\n"
		"    Out = vec4(c, 1.0);\n"
		"    gl_FragDepth = clamp(1.0 - s.a, 0.0, 1.0);\n"
		"}\n";

	// A layer's glow from its sums (see FSDown): its strength in the colour
	// of the coloured light round it - white where there is none - times K,
	// its intensity and tint. k: how much of the colour - all of it as soon
	// as there is a little coloured light (a twentieth of the strength), so
	// the falloff of a white-hot middle takes the colour round it.
	static const ANSICHAR* FSAcc =
		"#version 330 core\n"
		"in vec2 UV;\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"uniform vec4 K;\n"
		"float max3(vec3 v) { return max(v.r, max(v.g, v.b)); }\n"
		"void main()\n"
		"{\n"
		"    vec4 v = max(texture(Src, UV), vec4(0.0));\n"
		"    float M = max3(v.rgb);\n"
		"    vec3 Col = M > 1e-6 ? v.rgb / M : vec3(1.0);\n"
		"    float k = clamp(M / (v.a * 0.05 + 1e-5), 0.0, 1.0);\n"
		"    Out = vec4(v.a * mix(vec3(1.0), Col, k) * K.rgb, 1.0);\n"
		"}\n";

	// The glows put onto the world itself, the moment it is drawn (before
	// the HUD and menus): blended as the picture will be shown - so the
	// picture's brightness and gamma (CC: gamma rgb, brightness w; S.z 1
	// when the final blit puts them on) are put on first and taken off
	// again after, and the final blit puts them back exactly.
	// The layers go on one after another, each with its blend (B: layers
	// 1-3, -1 off). A: roll-off (y), view (z: 1 the glows alone, 2 split);
	// S: the picture's size (xy).
	static const ANSICHAR* FSMix =
		"#version 330 core\n"
		"in vec2 UV;\n"
		"out vec4 Out;\n"
		"uniform sampler2D Src;\n"
		"uniform sampler2D Glow0;\n"
		"uniform sampler2D Glow1;\n"
		"uniform sampler2D Glow2;\n"
		"uniform vec4 CC, A, B, S;\n"
		"float max3(vec3 v) { return max(v.r, max(v.g, v.b)); }\n"
		"vec3 Fwd(vec3 c)\n"
		"{\n"
		"    if (S.z < 0.5) return c;\n"
		"    if (CC.w > 1.0)\n"
		"    {\n"
		"        float v = max(max3(c), 0.001);\n"
		"        float e = (1.0 - (2.0 * v - 1.0) * (2.0 * v - 1.0)) * 0.25 * (CC.w - 1.0);\n"
		"        c = clamp(c * ((v + e) / v), 0.0, 1.0);\n"
		"    }\n"
		"    else if (CC.w < 1.0)\n"
		"        c *= CC.w;\n"
		"    return pow(max(c, vec3(0.0)), CC.rgb);\n"
		"}\n"
		"vec3 Inv(vec3 c)\n"
		"{\n"
		"    if (S.z < 0.5) return c;\n"
		"    c = pow(clamp(c, 0.0, 1.0), vec3(1.0) / max(CC.rgb, vec3(1e-3)));\n"
		"    if (CC.w > 1.0)\n"
		"    {\n"
		"        float M = max3(c);\n"
		"        if (M > 0.0)\n"
		"        {\n"
		"            float W = CC.w;\n"
		"            float m = (W - sqrt(max(W * W - 4.0 * (W - 1.0) * M, 0.0))) / (2.0 * (W - 1.0));\n"
		"            c *= m / M;\n"
		"        }\n"
		"    }\n"
		"    else if (CC.w < 1.0 && CC.w > 0.0)\n"
		"        c = clamp(c / CC.w, 0.0, 1.0);\n"
		"    return c;\n"
		"}\n"
		"vec3 Put(vec3 D, vec3 G, float Bl)\n"
		"{\n"
		"    G = max(G, vec3(0.0));\n"
		"    if (Bl > 1.5)\n"
		"        return pow(pow(max(D, vec3(0.0)), vec3(2.2)) + G, vec3(1.0 / 2.2));   // light: added in linear light\n"
		"    G = pow(G, vec3(1.0 / 2.2));   // screen and add: the glow as the display shows it\n"
		"    if (Bl > 0.5)\n"
		"        return D + G;\n"
		"    return vec3(1.0) - (vec3(1.0) - clamp(D, 0.0, 1.0)) * (vec3(1.0) - clamp(G, 0.0, 1.0));\n"
		"}\n"
		"void main()\n"
		"{\n"
		"    vec4 Px = texelFetch(Src, ivec2(gl_FragCoord.xy), 0);\n"
		"    if (A.z > 1.5 && gl_FragCoord.x < S.x * 0.5) { Out = Px; return; }   // split: the left half as the game drew it\n"
		"    vec2 T = gl_FragCoord.xy / S.xy;\n"
		"    vec3 D = (A.z > 0.5 && A.z < 1.5) ? vec3(0.0) : Fwd(Px.rgb);   // the glows alone: on black\n"
		"    if (B.x >= 0.0) D = Put(D, texture(Glow0, T).rgb, B.x);\n"
		"    if (B.y >= 0.0) D = Put(D, texture(Glow1, T).rgb, B.y);\n"
		"    if (B.z >= 0.0) D = Put(D, texture(Glow2, T).rgb, B.z);\n"
		"    float M = max3(D);\n"
		"    if (M > 1.0)\n"
		"        D = mix(clamp(D, 0.0, 1.0), D / M, A.y);\n"
		"    Out = vec4(Inv(clamp(D, 0.0, 1.0)), Px.a);\n"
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
			debugf(TEXT("MMOpenGL: bloom shader failed: %ls"), appFromAnsi(Log));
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
			debugf(TEXT("MMOpenGL: bloom program failed: %ls"), appFromAnsi(Log));
			FOpenGLBase::glDeleteProgram(P);
			return 0;
		}
		return P;
	}

	static void FreeLevels()
	{
		for ( INT i = 0; i < MAX_LEVELS; i++ )
		{
			if ( DTex[i] ) FOpenGLBase::glDeleteTextures(1, &DTex[i]);
			if ( UTex[i] ) FOpenGLBase::glDeleteTextures(1, &UTex[i]);
			if ( DFbo[i] ) FOpenGLBase::glDeleteFramebuffers(1, &DFbo[i]);
			if ( UFbo[i] ) FOpenGLBase::glDeleteFramebuffers(1, &UFbo[i]);
			DTex[i] = UTex[i] = DFbo[i] = UFbo[i] = 0;
		}
		for ( INT L = 0; L < LAYERS; L++ )
		{
			if ( AccTex[L] ) FOpenGLBase::glDeleteTextures(1, &AccTex[L]);
			if ( AccFbo[L] ) FOpenGLBase::glDeleteFramebuffers(1, &AccFbo[L]);
			AccTex[L] = AccFbo[L] = 0;
		}
		Levels = BaseW = BaseH = 0;
	}

	static void FreeSources()
	{
		for ( INT k = 0; k < KINDS; k++ )
		{
			if ( KindTex[k] ) FOpenGLBase::glDeleteTextures(1, &KindTex[k]);
			if ( KindFbo[k] ) FOpenGLBase::glDeleteFramebuffers(1, &KindFbo[k]);
			KindTex[k] = KindFbo[k] = 0;
		}
		if ( MaskTex ) FOpenGLBase::glDeleteTextures(1, &MaskTex);
		if ( MaskFbo ) FOpenGLBase::glDeleteFramebuffers(1, &MaskFbo);
		if ( MaskRb ) FOpenGLBase::glDeleteRenderbuffers(1, &MaskRb);
		MaskTex = MaskFbo = MaskRb = 0;
		KindW = KindH = MaskW = MaskH = 0;
	}

	static void MakeTarget(GLuint& Tex, GLuint& Fbo, INT W, INT H)
	{
		FOpenGLBase::glGenTextures(1, &Tex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, W, H, 0, GL_RGBA, GL_FLOAT, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		FOpenGLBase::glGenFramebuffers(1, &Fbo);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Fbo);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, Tex, 0);
	}
}

// MOVIEBLOOM (a take's pass): -1 as the settings say, 0 off, 1 on. MOVIEVIEW: 0 the
// final picture, 1 the glow alone on black, 2 split (left half before bloom and grade).
INT GMMBloomPass = -1, GMMView = 0;
extern INT GMMXRayFrames;
extern UBOOL GMMXRayTagged;

// A layer's settings (0-2).
struct FMMBloomLayer
{
	UBOOL On;
	FLOAT Intensity, Threshold, Softness, Radius, Anamorphic, R, G, B;
	INT   Blend, Source;
};
static FMMBloomLayer MMLayerOf(UOpenGLRenderDevice* D, INT L)
{
	FMMBloomLayer Y;
	if ( L == 0 )
		Y = { D->Bloom1On != 0, D->BloomIntensity, D->BloomThreshold, D->BloomSoftness, D->BloomRadius, D->BloomAnamorphic, D->BloomTintR, D->BloomTintG, D->BloomTintB, D->BloomBlend, D->BloomSource };
	else if ( L == 1 )
		Y = { D->Bloom2On != 0, D->Bloom2Intensity, D->Bloom2Threshold, D->Bloom2Softness, D->Bloom2Radius, D->Bloom2Anamorphic, D->Bloom2TintR, D->Bloom2TintG, D->Bloom2TintB, D->Bloom2Blend, D->Bloom2Source };
	else
		Y = { D->Bloom3On != 0, D->Bloom3Intensity, D->Bloom3Threshold, D->Bloom3Softness, D->Bloom3Radius, D->Bloom3Anamorphic, D->Bloom3TintR, D->Bloom3TintG, D->Bloom3TintB, D->Bloom3Blend, D->Bloom3Source };
	Y.Intensity = Clamp(Y.Intensity, 0.0f, 10.0f);
	Y.Blend = Clamp(Y.Blend, 0, 2);
	Y.Source = Clamp(Y.Source, 0, 3);
	Y.On = Y.On && Y.Intensity > 0.0f;
	return Y;
}
// Whether the frame gets bloom (a take's pass can leave it out, never put
// it in when it is off).
UBOOL UOpenGLRenderDevice::MMBloomWanted()
{
	if ( BloomOn == 0 || GMMBloomPass == 0 || GetContextType() != CONTEXTTYPE_GL3 || MMPicturePure() )
		return 0;
	for ( INT L = 0; L < 3; L++ )
		if ( MMLayerOf(this, L).On )
			return 1;
	return 0;
}

// For the final blit: only the view now (the split's left half without the
// grade); the glow itself is already on the world (MMBloomComposite).
void UOpenGLRenderDevice::MMBloomParams(FPlane& A)
{
	A = FPlane(1.0f, Clamp(BloomRolloff, 0.0f, 1.0f), (FLOAT)Clamp(GMMView, 0, 2), 0.0f);
}

namespace MMBloom
{
	struct FKeep
	{
		GLint Prog = 0, PrevVao = 0, DrawFb = 0, ReadFb = 0, Vp[4] = {}, Active = 0, Tex[4] = {}, Smp[4] = {};
		GLint Blend = 0, Depth = 0, Scissor = 0, Cull = 0, Stencil = 0, StencilMask = 0xFF, Mask[4] = {1, 1, 1, 1}, DepthMask = 1, BS = 0, BD = 0;
		FKeep()
		{
			FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &Prog);
			FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &PrevVao);
			FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &DrawFb);
			FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &ReadFb);
			FOpenGLBase::glGetIntegerv(GL_VIEWPORT, Vp);
			FOpenGLBase::glGetIntegerv(GL_ACTIVE_TEXTURE, &Active);
			for ( INT u = 0; u < 4; u++ )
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
			for ( INT u = 0; u < 4; u++ )
				FOpenGLBase::glBindSampler(u, 0);
		}
		~FKeep()
		{
			for ( INT u = 0; u < 4; u++ )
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

	static GLint Loc(GLuint P, const char* N) { return FOpenGLBase::glGetUniformLocation(P, N); }

	static UBOOL Setup()
	{
		if ( ProgMix )
			return 1;
		if ( Failed )
			return 0;
		ProgDown = Link(FSDown);
		ProgUp = Link(FSUp);
		ProgAcc = Link(FSAcc);
		ProgMix = Link(FSMix);
		ProgRes = Link(FSRes);
		ProgCopy = Link(FSCopy);
		ProgSpr = Link(FSSpr);
		if ( !ProgDown || !ProgUp || !ProgAcc || !ProgMix || !ProgRes || !ProgCopy || !ProgSpr )
		{
			Failed = 1;
			ProgMix = 0;
			return 0;
		}
		DownSrc = Loc(ProgDown, "Src"); DownP = Loc(ProgDown, "P"); DownQ = Loc(ProgDown, "Q"); DownG = Loc(ProgDown, "G");
		UpSrc = Loc(ProgUp, "Src"); UpBase = Loc(ProgUp, "Base"); UpP = Loc(ProgUp, "P"); UpQ = Loc(ProgUp, "Q");
		AccSrc = Loc(ProgAcc, "Src"); AccK = Loc(ProgAcc, "K");
		MixSrc = Loc(ProgMix, "Src"); MixCC = Loc(ProgMix, "CC");
		MixGlow[0] = Loc(ProgMix, "Glow0"); MixGlow[1] = Loc(ProgMix, "Glow1"); MixGlow[2] = Loc(ProgMix, "Glow2");
		ResSrc = Loc(ProgRes, "Src"); ResN = Loc(ProgRes, "N");
		CopySrc = Loc(ProgCopy, "Src");
		SprSrc = Loc(ProgSpr, "Src");
		SprSum = Loc(ProgSpr, "Sum");
		SprTwo = Loc(ProgSpr, "Two");
		MixA = Loc(ProgMix, "A"); MixB = Loc(ProgMix, "B"); MixS = Loc(ProgMix, "S");
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		return 1;
	}
}

// SpriteNoStack's layer (W x H, MM_Sprites.cpp) onto the world in Target,
// as one sprite: D + S(1 - D), where it is not behind what was drawn later.
// SumTex (or 0): the layer's sprites stacked as the game stacks them.
void UOpenGLRenderDevice::MMBloomSpriteLayer(GLuint LayerTex, GLuint SumTex, INT W, INT H, GLuint Target)
{
	using namespace MMBloom;
	if ( !LayerTex || W <= 0 || H <= 0 || !Setup() )
		return;
	GLint DepthFunc = GL_LEQUAL;
	FOpenGLBase::glGetIntegerv(GL_DEPTH_FUNC, &DepthFunc);
	{
		FKeep Keep;
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Target);
		FOpenGLBase::glViewport(0, 0, W, H);
		FOpenGLBase::glUseProgram(ProgSpr);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, LayerTex);
		FOpenGLBase::glUniform1i(SprSrc, 0);
		FOpenGLBase::glActiveTexture(GL_TEXTURE1);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, SumTex);
		FOpenGLBase::glUniform1i(SprSum, 1);
		FOpenGLBase::glUniform1i(SprTwo, SumTex ? 1 : 0);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glEnable(GL_BLEND);
		FOpenGLBase::glBlendEquation(GL_FUNC_ADD);
		FOpenGLBase::glBlendFuncSeparate(GL_ONE_MINUS_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);
		FOpenGLBase::glEnable(GL_DEPTH_TEST);
		FOpenGLBase::glDepthFunc(GL_LEQUAL);
		FOpenGLBase::glDepthMask(GL_FALSE);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
		FOpenGLBase::glDisable(GL_DEPTH_TEST);
	}
	FOpenGLBase::glDepthFunc((GLenum)DepthFunc);
}

// Layer Ly's glow of the source texture (W x H): a texture half its size
// (AccTex[Ly]), or 0.
GLuint UOpenGLRenderDevice::MMBloomRun(GLuint SceneTex, INT W, INT H, INT Ly)
{
	using namespace MMBloom;
	const FMMBloomLayer Y = MMLayerOf(this, Ly);
	if ( !Y.On || !SceneTex || W < 16 || H < 16 || !Setup() )
		return 0;
	FKeep Keep;

	// The sizes: half the picture, then halved down to a few pixels.
	const INT HW = Max(W / 2, 1), HH = Max(H / 2, 1);
	if ( HW != BaseW || HH != BaseH || !Levels )
	{
		FreeLevels();
		INT w = HW, h = HH;
		while ( Levels < MAX_LEVELS && w >= 2 && h >= 2 )
		{
			LW[Levels] = w;
			LH[Levels] = h;
			MakeTarget(DTex[Levels], DFbo[Levels], w, h);
			MakeTarget(UTex[Levels], UFbo[Levels], w, h);
			Levels++;
			w = Max(w / 2, 1);
			h = Max(h / 2, 1);
		}
		for ( INT L = 0; L < LAYERS; L++ )
			MakeTarget(AccTex[L], AccFbo[L], HW, HH);
		BaseW = HW;
		BaseH = HH;
	}
	FOpenGLBase::glBindVertexArray(Vao);

	// The picture's gamma, as the final blit puts it on (see OpenGL_ShaderWriter.h).
	const FPlane& CC = GlobalRenderData.ColorCorrection;
	const UBOOL UseCC = ColorCorrectionMode == CC_UseFramebuffer;

	// Down: the bright parts, then smaller and smaller.
	const FLOAT T = appPow(Clamp(Y.Threshold, 0.0f, 1.0f), 2.2f);
	const FLOAT Knee = Max(T * Clamp(Y.Softness, 0.0f, 1.0f), 1e-4f);   // how far below the threshold it fades in
	FOpenGLBase::glUseProgram(ProgDown);
	FOpenGLBase::glUniform1i(DownSrc, 0);
	FOpenGLBase::glUniform4f(DownQ, Knee, 0.0f, 0.0f, 0.0f);
	FOpenGLBase::glUniform4f(DownG, UseCC ? CC.X : 1.0f, UseCC ? CC.Y : 1.0f, UseCC ? CC.Z : 1.0f, 0.0f);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	for ( INT l = 0; l < Levels; l++ )
	{
		const INT SW = l ? LW[l - 1] : W, SH = l ? LH[l - 1] : H;
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, l ? DTex[l - 1] : SceneTex);
		if ( !l )
		{
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		}
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, DFbo[l]);
		FOpenGLBase::glViewport(0, 0, LW[l], LH[l]);
		FOpenGLBase::glUniform4f(DownP, 1.0f / SW, 1.0f / SH, l ? 0.0f : 1.0f, T);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	// Up: the levels as wide as Radius (Rad, in the frame's pixels: 4 to
	// 512 at 1080 lines, doubling every seventh of the slider), each
	// weighed 1 - equal per octave, the 1/r^2 falloff of glow round a light
	// - fading out over the next octave, none wider: the halo starts at
	// what glows and ends at the radius. Level l is blurred about 3 * 2^l
	// pixels. Norm keeps the middle about as strong at any radius.
	const FLOAT Rad = (H / 1080.0f) * 4.0f * (FLOAT)appPow(2.0f, 7.0f * Clamp(Y.Radius, 0.0f, 1.0f));
	FLOAT Wl[MAX_LEVELS];
	INT Top = 0;
	FLOAT Sum = 0.0f;
	for ( INT l = 0; l < Levels; l++ )
	{
		const FLOAT Ratio = Max<FLOAT>(3.0f * (FLOAT)(1 << l) / Max(Rad, 1.0f), 1.0f);
		Wl[l] = l ? Clamp<FLOAT>(1.0f - (FLOAT)(appLoge(Ratio) / appLoge(2.0f)), 0.0f, 1.0f) : 1.0f;
		if ( Wl[l] > 0.0f )
			Top = l;
		Sum += Wl[l];
	}
	const FLOAT Norm = 1.0f / (1.0f + 0.25f * (Sum - 1.0f));
	const FLOAT Ana = Clamp(Y.Anamorphic, -1.0f, 1.0f);
	FOpenGLBase::glUseProgram(ProgUp);
	FOpenGLBase::glUniform1i(UpSrc, 0);
	FOpenGLBase::glUniform1i(UpBase, 1);
	GLuint Prev = DTex[Top];
	for ( INT l = Top - 1; l >= 0; l-- )
	{
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Prev);
		FOpenGLBase::glActiveTexture(GL_TEXTURE1);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, DTex[l]);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, UFbo[l]);
		FOpenGLBase::glViewport(0, 0, LW[l], LH[l]);
		FOpenGLBase::glUniform4f(UpP, 1.0f / LW[l + 1], 1.0f / LH[l + 1], Wl[l], Ana);
		FOpenGLBase::glUniform4f(UpQ, l == Top - 1 ? Wl[Top] : 1.0f, 0.0f, 0.0f, 0.0f);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
		Prev = UTex[l];
	}
	// its colour, times its intensity and tint
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, AccFbo[Ly]);
	FOpenGLBase::glViewport(0, 0, HW, HH);
	FOpenGLBase::glUseProgram(ProgAcc);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Prev);
	FOpenGLBase::glUniform1i(AccSrc, 0);
	const FLOAT K = Y.Intensity * Norm / 255.0f;
	FOpenGLBase::glUniform4f(AccK, K * Clamp(Y.R, 0.0f, 255.0f), K * Clamp(Y.G, 0.0f, 255.0f), K * Clamp(Y.B, 0.0f, 255.0f), 0.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);

	// Test (MMGL_BLOOMLOG=1): the glow's average.
	static INT Log = -1;
	if ( Log < 0 )
		Log = MMDevFlag(L"MMGL_BLOOMLOG");
	if ( Log )
	{
		TArray<FLOAT> Px;
		Px.SetSize(HW * HH * 4);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, AccFbo[Ly]);
		FOpenGLBase::glReadPixels(0, 0, HW, HH, GL_RGBA, GL_FLOAT, &Px(0));
		FLOAT Avg[3] = {};
		for ( INT p = 0; p < HW * HH; p++ )
			for ( INT c = 0; c < 3; c++ )
				Avg[c] += Px(p * 4 + c) / (HW * HH);
		debugf(TEXT("MMBLOOM %ix%i levels %i layer %i source %i blend %i glow %f %f %f"), HW, HH, Levels, Ly, Y.Source, Y.Blend, Avg[0], Avg[1], Avg[2]);
	}
	return AccTex[Ly];
}

// The layers' glows (0 for a layer that is off) put onto the world in the
// scene target, before the HUD, each with its blend.
void UOpenGLRenderDevice::MMBloomComposite(const GLuint* Glow, const INT* Blend)
{
	using namespace MMBloom;
	const INT i = Offscreen.CurrentBuffer;
	if ( !Setup() )
		return;
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT W = Offscreen.Width * Scale, H = Offscreen.Height * Scale;
	FKeep Keep;
	// the picture as it is, copied (it cannot be read while it is drawn into)
	if ( !CopyTex || CopyW != W || CopyH != H )
	{
		if ( CopyTex ) FOpenGLBase::glDeleteTextures(1, &CopyTex);
		if ( CopyFbo ) FOpenGLBase::glDeleteFramebuffers(1, &CopyFbo);
		FOpenGLBase::glGenTextures(1, &CopyTex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, CopyTex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, W, H, 0, GL_RGBA, GL_FLOAT, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glGenFramebuffers(1, &CopyFbo);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, CopyFbo);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, CopyTex, 0);
		CopyW = W;
		CopyH = H;
	}
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Offscreen.RenderTarget[i].FBO);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, CopyFbo);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	// drawn into the target the world is drawn into (the multisampled one, with MSAA)
	const GLuint Target = Offscreen.RenderTarget_MSAA[i].IsValid() ? Offscreen.RenderTarget_MSAA[i].FBO : Offscreen.RenderTarget[i].FBO;
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, Target);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glUseProgram(ProgMix);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, CopyTex);
	FOpenGLBase::glUniform1i(MixSrc, 0);
	FLOAT Bl[LAYERS];
	for ( INT L = 0; L < LAYERS; L++ )
	{
		FOpenGLBase::glActiveTexture(GL_TEXTURE1 + L);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Glow[L] ? Glow[L] : CopyTex);
		FOpenGLBase::glUniform1i(MixGlow[L], 1 + L);
		Bl[L] = Glow[L] ? (FLOAT)Blend[L] : -1.0f;
	}
	const FPlane& CC = GlobalRenderData.ColorCorrection;
	FOpenGLBase::glUniform4f(MixCC, CC.X, CC.Y, CC.Z, FOpenGLBase::GetShaderBrightness());
	FOpenGLBase::glUniform4f(MixA, 0.0f, Clamp(BloomRolloff, 0.0f, 1.0f), (FLOAT)Clamp(GMMView, 0, 2), 0.0f);
	FOpenGLBase::glUniform4f(MixB, Bl[0], Bl[1], Bl[2], 0.0f);
	FOpenGLBase::glUniform4f(MixS, (FLOAT)W, (FLOAT)H, ColorCorrectionMode == CC_UseFramebuffer ? 1.0f : 0.0f, 0.0f);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The supersampled picture (W x H times N each way) shrunk to W x H, into
// source K's texture (K 0: the whole picture). 0 if it cannot be.
GLuint UOpenGLRenderDevice::MMBloomShrink(GLuint SceneTex, INT W, INT H, INT N, INT K)
{
	using namespace MMBloom;
	if ( !SceneTex || W < 16 || H < 16 || !Setup() )
		return 0;
	K = Clamp(K, 0, KINDS - 1);
	FKeep Keep;
	if ( KindW != W || KindH != H )
	{
		for ( INT k = 0; k < KINDS; k++ )
		{
			if ( KindTex[k] ) FOpenGLBase::glDeleteTextures(1, &KindTex[k]);
			if ( KindFbo[k] ) FOpenGLBase::glDeleteFramebuffers(1, &KindFbo[k]);
			MakeTarget(KindTex[k], KindFbo[k], W, H);
		}
		KindW = W;
		KindH = H;
	}
	FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, KindFbo[K]);
	FOpenGLBase::glViewport(0, 0, W, H);
	FOpenGLBase::glUseProgram(ProgRes);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, SceneTex);
	FOpenGLBase::glUniform1i(ResSrc, 0);
	FOpenGLBase::glUniform1i(ResN, N);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	return KindTex[K];
}

// Source Kind (1 world, 2 meshes, 3 sprites): the picture with only the
// pixels the stencil gives that tag, at the frame's size (W x H). 0 if the
// scene has no stencil to read.
GLuint UOpenGLRenderDevice::MMBloomMasked(INT Kind, INT W, INT H)
{
	using namespace MMBloom;
	const INT i = Offscreen.CurrentBuffer;
	if ( !Setup() || !Offscreen.ColorAttachment[i].Texture.Texture || !FOpenGLBase::glGetFramebufferAttachmentParameteriv )
		return 0;
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT SW = W * Scale, SH = H * Scale;
	const GLuint Scene = Offscreen.RenderTarget_MSAA[i].IsValid() ? Offscreen.RenderTarget_MSAA[i].FBO : Offscreen.RenderTarget[i].FBO;
	{
		FKeep Keep;
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Scene);
		GLint Type = GL_NONE;
		FOpenGLBase::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &Type);
		if ( Type == GL_NONE )
			return 0;
		if ( !MaskFbo || MaskW != SW || MaskH != SH )
		{
			if ( MaskTex ) FOpenGLBase::glDeleteTextures(1, &MaskTex);
			if ( MaskFbo ) FOpenGLBase::glDeleteFramebuffers(1, &MaskFbo);
			if ( MaskRb ) FOpenGLBase::glDeleteRenderbuffers(1, &MaskRb);
			MakeTarget(MaskTex, MaskFbo, SW, SH);
			FOpenGLBase::glGenRenderbuffers(1, &MaskRb);
			FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, MaskRb);
			FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER_EXT, MMDepthFormat(), SW, SH);
			FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER_EXT, 0);
			FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, MaskFbo);
			FOpenGLBase::glFramebufferRenderbuffer(GL_FRAMEBUFFER_EXT, MMDepthSlot(), GL_RENDERBUFFER_EXT, MaskRb);
			MaskW = SW;
			MaskH = SH;
		}
		// the tags (a multisampled stencil gives one sample's)
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Scene);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, MaskFbo);
		FOpenGLBase::glStencilMask(0xFF);
		FOpenGLBase::glBlitFramebuffer(0, 0, SW, SH, 0, 0, SW, SH, GL_STENCIL_BUFFER_BIT, GL_NEAREST);
		// the picture where they are Kind, black elsewhere
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, MaskFbo);
		FOpenGLBase::glViewport(0, 0, SW, SH);
		FOpenGLBase::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
		FOpenGLBase::glEnable(GL_STENCIL_TEST);
		FOpenGLBase::glStencilFunc(GL_EQUAL, Kind, 0xFF);
		FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
		FOpenGLBase::glStencilMask(0);
		FOpenGLBase::glUseProgram(ProgCopy);
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Offscreen.ColorAttachment[i].Texture.Texture);
		FOpenGLBase::glUniform1i(CopySrc, 0);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	return MMBloomShrink(MaskTex, W, H, Scale, Kind);
}

UBOOL GMMBloomFaint = 0;

// Lock: whether draws tag the stencil this frame (a layer wants a source).
void UOpenGLRenderDevice::MMBloomFrame()
{
	using namespace MMBloom;
	TagOn = 0;
	TagRef = 0;
	GMMBloomFaint = 0;
	GMMXRayTagged = 0;
	if ( GIsEditor || GMMMatte )
		return;
	if ( MMBloomWanted() )
		for ( INT L = 0; L < LAYERS; L++ )
		{
			const FMMBloomLayer Y = MMLayerOf(this, L);
			if ( Y.On && Y.Source )
				TagOn = 1;
		}
	// X-ray asked for the world's pixels in the frames before (MM_XRay.cpp):
	// tagged for it too
	if ( GMMXRayFrames > 0 && GetContextType() == CONTEXTTYPE_GL3 )
	{
		GMMXRayFrames--;
		TagOn = 1;
		GMMXRayTagged = 1;
	}
	// the mesh drawn is known (MM_ActorHook.cpp): the shock combo's meshes
	// are tagged as sprites (MMBloomSpriteMesh)
	if ( TagOn && !GMMActorHookOk )
		MMActorHookInstall();
}

// Meshes that glow with the sprites: the shock combo's ring and ball
// (Botpack's UT_ComboRing, with its UT_RingExplosion4, and ShockRifleWave),
// and anything made from them. Effects of an explosion, drawn as meshes.
static UBOOL MMBloomSpriteMesh(AActor* A)
{
	static TMap<UClass*, UBOOL> Known;
	if ( !A )
		return 0;
	UClass* C = A->GetClass();
	if ( UBOOL* Found = Known.Find(C) )
		return *Found;
	UBOOL Is = 0;
	for ( UClass* K = C; K && !Is; K = K->GetSuperClass() )
		Is = appStricmp(K->GetName(), TEXT("UT_ComboRing")) == 0 || appStricmp(K->GetName(), TEXT("ShockRifleWave")) == 0;
	Known.Set(C, Is);
	return Is;
}

// An additive (translucent) draw tags nothing as it is drawn: it is drawn a
// second time with no colour written (MMBloomTagBright), tagging only where
// it is bright - so the world under an explosion's dim smoke stays world,
// and a sprite does not tag its whole quad. 1 if this draw is one (the
// caller draws it again between MMBloomTagBright(1) and (0)).
UBOOL UOpenGLRenderDevice::MMBloomTagPre(DWORD PolyFlags)
{
	using namespace MMBloom;
	if ( !TagRef || GMMWorldDone || !(PolyFlags & PF_Translucent) || GMMBgBound >= 0 )
		return 0;
	FlushDrawBuffers();
	FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	return 1;
}

void UOpenGLRenderDevice::MMBloomTagBright(UBOOL bOn)
{
	static GLint Mask[4] = { 1, 1, 1, 1 };
	FlushDrawBuffers();
	if ( bOn )
	{
		FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
		FOpenGLBase::glColorMask(0, 0, 0, 0);
		FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
		GMMBloomFaint = 1;
	}
	else
	{
		FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
		GMMBloomFaint = 0;
	}
}

// Before each draw of the world (MMWireBegin): its pixels tagged with what
// it is - 1 world (BSP), 2 meshes, 3 sprites. Draws are batched, so what is
// waiting is drawn first when the tag changes.
void UOpenGLRenderDevice::MMBloomTag(INT Kind)
{
	using namespace MMBloom;
	if ( !TagOn || GMMWorldDone )
		return;
	INT Ref = Kind == 0 ? 1 : (Kind == 1 || Kind == 4) ? 2 : Kind == 2 ? 3 : 0;
	if ( Ref == 2 && GMMActorHookOk && MMBloomSpriteMesh(GMMDrawActor) )
		Ref = 3;
	if ( Ref == TagRef )
		return;
	FlushDrawBuffers();
	if ( !Ref )
		FOpenGLBase::glDisable(GL_STENCIL_TEST);
	else
	{
		if ( !TagRef )
		{
			FOpenGLBase::glEnable(GL_STENCIL_TEST);
			FOpenGLBase::glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
			FOpenGLBase::glStencilMask(0xFF);
		}
		FOpenGLBase::glStencilFunc(GL_ALWAYS, Ref, 0xFF);
	}
	TagRef = Ref;
}

// EndFlash: the world is drawn, the tags are done.
void UOpenGLRenderDevice::MMBloomTagEnd()
{
	using namespace MMBloom;
	if ( !TagRef )
		return;
	FlushDrawBuffers();
	FOpenGLBase::glDisable(GL_STENCIL_TEST);
	TagRef = 0;
}

// The world is drawn (EndFlash), the HUD not yet: the layers' glows made
// and put on it now, so the HUD and menus neither glow nor are covered.
// With MSAA the scene is resolved first into the plain target, to be read.
void UOpenGLRenderDevice::MMBloomScene()
{
	using namespace MMBloom;
	if ( !MMBloomWanted() )
		return;
	const INT i = Offscreen.CurrentBuffer;
	if ( i < 0 || i >= FOffscreen::Buffers || !Offscreen.RenderTarget[i].IsValid() || !Offscreen.ColorAttachment[i].Texture.Texture )
		return;
	FlushDrawBuffers();
	if ( Offscreen.RenderTarget_MSAA[i].IsValid() )
	{
		GLint DrawFb = 0, ReadFb = 0, Scissor = 0;
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &DrawFb);
		FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &ReadFb);
		FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
		if ( Scissor )
			FOpenGLBase::glDisable(GL_SCISSOR_TEST);
		CopyFramebuffer(Offscreen.RenderTarget_MSAA[i].FBO, Offscreen.RenderTarget[i].FBO, Offscreen.Width * Offscreen.RenderTargetScale, Offscreen.Height * Offscreen.RenderTargetScale, false);
		if ( Scissor )
			FOpenGLBase::glEnable(GL_SCISSOR_TEST);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)DrawFb);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)ReadFb);
	}
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT W = Offscreen.Width, H = Offscreen.Height;
	// each source once: the whole picture (shrunk with supersampling), or a tag's pixels
	GLuint Src[KINDS] = {};
	UBOOL Tried[KINDS] = {};
	GLuint Glow[LAYERS] = {};
	INT Blend[LAYERS] = {};
	UBOOL Any = 0;
	for ( INT L = 0; L < LAYERS; L++ )
	{
		const FMMBloomLayer Y = MMLayerOf(this, L);
		if ( !Y.On )
			continue;
		INT K = TagOn ? Y.Source : 0;
		if ( K && !Tried[K] )
		{
			Tried[K] = 1;
			Src[K] = MMBloomMasked(K, W, H);
		}
		if ( K && !Src[K] )
			K = 0;   // no stencil: the whole picture
		if ( !Tried[0] && !K )
		{
			Tried[0] = 1;
			Src[0] = Scale > 1 ? MMBloomShrink(Offscreen.ColorAttachment[i].Texture.Texture, W, H, Scale, 0) : Offscreen.ColorAttachment[i].Texture.Texture;
		}
		if ( !Src[K] )
			continue;
		Glow[L] = MMBloomRun(Src[K], W, H, L);
		Blend[L] = Y.Blend;
		Any = Any || Glow[L];
	}
	if ( Any )
		MMBloomComposite(Glow, Blend);
}

void UOpenGLRenderDevice::MMBloomExit()
{
	using namespace MMBloom;
	if ( ProgDown ) FOpenGLBase::glDeleteProgram(ProgDown);
	if ( ProgUp ) FOpenGLBase::glDeleteProgram(ProgUp);
	if ( ProgAcc ) FOpenGLBase::glDeleteProgram(ProgAcc);
	if ( ProgMix ) FOpenGLBase::glDeleteProgram(ProgMix);
	if ( ProgRes ) FOpenGLBase::glDeleteProgram(ProgRes);
	if ( ProgCopy ) FOpenGLBase::glDeleteProgram(ProgCopy);
	if ( Vao ) FOpenGLBase::glDeleteVertexArrays(1, &Vao);
	ProgDown = ProgUp = ProgAcc = ProgMix = ProgRes = ProgCopy = Vao = 0;
	FreeLevels();
	FreeSources();
	if ( CopyTex ) FOpenGLBase::glDeleteTextures(1, &CopyTex);
	if ( CopyFbo ) FOpenGLBase::glDeleteFramebuffers(1, &CopyFbo);
	CopyTex = CopyFbo = 0;
	CopyW = CopyH = 0;
	TagOn = 0;
	TagRef = 0;
	Failed = 0;
}
