/*=============================================================================
	MM_Note.cpp: a few lines of text at the top of the window - a recording
	tool's notes ("Recording", where the take goes), in place of the game's
	chat messages.

	MOVIENOTE [REC|STOP|FAIL] [KEEP] [FOR=<s>] | <title> | <line> | <line> ...
	MOVIENOTE OFF

	The title gets a pulsing red dot (REC), a green tick (STOP) or a red
	cross (FAIL) beside
	it. The lines go after FOR seconds of the wall clock (4 by default),
	fading out; the title with them unless KEEP. A new note replaces the
	old one. Text only, white with a black edge, in the game's own bold
	Tahoma at a size that follows the window's height (times NoteScale,
	0.7 by default); nothing at all with NoteOn 0;
	centred, its top NoteTop percent of the way down (5 by default). A
	line too wide for the window wraps at its spaces.

	Drawn on the window after the frame was copied for a take and just
	before it is shown, so it is never in a recording.

	Shared with MMD3D11 (built there with MMD3D11 defined): the layout is
	the same; the font's pages and the drawing are MMNoteD3D's there
	(MMD3D11Note.cpp).
=============================================================================*/

#ifdef MMD3D11
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#define MM_LOG TEXT("MMD3D11")
#define MM_DEVICE UMMD3D11RenderDevice
typedef void* FNoteTex;
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_LOG TEXT("MMOpenGL")
#define MM_DEVICE UOpenGLRenderDevice
typedef GLuint FNoteTex;
#endif

namespace MMNote
{
	static const INT MaxLines = 12;
	static FString  Lines[MaxLines];       // [0] the title
	static INT      NumLines = 0;
	static INT      Icon = 0;              // 0 none, 1 recording (red dot), 2 saved (tick), 3 stopped by a fault (cross)
	static UBOOL    Keep = 0;              // the title stays after the lines go
	static DOUBLE   Shown = 0.0, For = 4.0;

	// The font: one GL texture per page of the game's font, white with its
	// shape in alpha.
	struct FGlyph { FLOAT U, V, UL, VL; INT Page; };
	// the font's character remap, copied (the font itself can be collected
	// with the level it was loaded under)
	static TMap<_WORD, _WORD> Remap;
	static UBOOL    Remapped = 0;
	static INT      FontSize = 0;
	static FNoteTex PageTex[8] = {};
	static INT      PageW[8] = {}, PageH[8] = {};
	static INT      NumPages = 0;
	static TMap<INT, FGlyph> Glyphs;
	static INT      LineH = 0;

	// A vertex: position (pixels from the top left), texture coordinates,
	// colour, kind (0 a glyph, 1 a solid shape, 2 a disc, 3 a tick, 4 a tick's
	// outline: thicker, 5 a cross, 6 a cross's outline).
	static const INT Stride = 9;

#ifndef MMD3D11
	static GLuint   Prog = 0, Vao = 0, Vbo = 0;
	static GLint    UTex = -1;
	static UBOOL    Failed = 0;

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"layout(location = 0) in vec2 InPos;\n"
		"layout(location = 1) in vec2 InUV;\n"
		"layout(location = 2) in vec4 InCol;\n"
		"layout(location = 3) in float InKind;\n"
		"uniform vec4 Size;\n"
		"out vec2 UV;\n"
		"out vec4 Col;\n"
		"flat out float Kind;\n"
		"void main()\n"
		"{\n"
		"    gl_Position = vec4(InPos.x / Size.x * 2.0 - 1.0, 1.0 - InPos.y / Size.y * 2.0, 0.0, 1.0);\n"
		"    UV = InUV;\n"
		"    Col = InCol;\n"
		"    Kind = InKind;\n"
		"}\n";
	static const ANSICHAR* FS =
		"#version 330 core\n"
		"in vec2 UV;\n"
		"in vec4 Col;\n"
		"flat in float Kind;\n"
		"uniform sampler2D Tex;\n"
		"layout(location = 0) out vec4 Out0;\n"
		"float Seg(vec2 P, vec2 A, vec2 B)\n"
		"{\n"
		"    vec2 D = B - A;\n"
		"    return length(P - A - D * clamp(dot(P - A, D) / dot(D, D), 0.0, 1.0));\n"
		"}\n"
		"void main()\n"
		"{\n"
		"    float A = 1.0;\n"
		"    if (Kind < 0.5)\n"
		"        A = texture(Tex, UV).a;\n"
		"    else if (Kind > 4.5)\n"
		"    {\n"
		"        float D = min(Seg(UV, vec2(-0.6, -0.6), vec2(0.6, 0.6)), Seg(UV, vec2(-0.6, 0.6), vec2(0.6, -0.6)));\n"
		"        float T = Kind > 5.5 ? 0.4 : 0.24;\n"
		"        A = clamp((T - D) / max(fwidth(D), 1e-4), 0.0, 1.0);\n"
		"    }\n"
		"    else if (Kind > 2.5)\n"
		"    {\n"
		"        float D = min(Seg(UV, vec2(-0.72, 0.02), vec2(-0.22, 0.52)), Seg(UV, vec2(-0.22, 0.52), vec2(0.74, -0.56)));\n"
		"        float T = Kind > 3.5 ? 0.4 : 0.24;\n"
		"        A = clamp((T - D) / max(fwidth(D), 1e-4), 0.0, 1.0);\n"
		"    }\n"
		"    else if (Kind > 1.5)\n"
		"    {\n"
		"        float D = length(UV);\n"
		"        A = clamp((1.0 - D) / max(fwidth(D), 1e-4), 0.0, 1.0);\n"
		"    }\n"
		"    Out0 = vec4(Col.rgb, Col.a * A);\n"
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
			FOpenGLBase::glDeleteShader(S);
			return 0;
		}
		return S;
	}

	static UBOOL Setup()
	{
		if ( Prog )
			return 1;
		if ( Failed )
			return 0;
		Failed = 1;
		const GLuint V = Shader(GL_VERTEX_SHADER, VS), F = Shader(GL_FRAGMENT_SHADER, FS);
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
			debugf(TEXT("%ls: the notes' program failed to link; no notes on screen"), MM_LOG);
			return 0;
		}
		UTex = FOpenGLBase::glGetUniformLocation(P, "Tex");
		GLint PrevVao = 0, PrevBuf = 0;
		FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &PrevVao);
		FOpenGLBase::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &PrevBuf);
		FOpenGLBase::glGenVertexArrays(1, &Vao);
		FOpenGLBase::glGenBuffers(1, &Vbo);
		FOpenGLBase::glBindVertexArray(Vao);
		FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, Vbo);
		for ( INT i = 0; i < 4; i++ )
			FOpenGLBase::glEnableVertexAttribArray(i);
		FOpenGLBase::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, Stride * sizeof(float), (void*)0);
		FOpenGLBase::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, Stride * sizeof(float), (void*)(2 * sizeof(float)));
		FOpenGLBase::glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, Stride * sizeof(float), (void*)(4 * sizeof(float)));
		FOpenGLBase::glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, Stride * sizeof(float), (void*)(8 * sizeof(float)));
		FOpenGLBase::glBindVertexArray((GLuint)PrevVao);
		FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, (GLuint)PrevBuf);
		Prog = P;
		Failed = 0;
		return 1;
	}
#endif

	static void FreeFont()
	{
		for ( INT i = 0; i < NumPages; i++ )
			if ( PageTex[i] )
#ifdef MMD3D11
				MMNoteD3D::FreeTexture(PageTex[i]);
#else
				FOpenGLBase::glDeleteTextures(1, &PageTex[i]);
#endif
		appMemzero(PageTex, sizeof(PageTex));
		NumPages = 0;
		Glyphs.Empty();
		Remap.Empty();
		Remapped = 0;
		FontSize = 0;
		LineH = 0;
	}

	// The game's bold Tahoma nearest to Size pixels (UWindowFonts has 10 to 40).
	static UBOOL LoadFont(INT Size)
	{
		static const INT Sizes[] = { 10, 12, 15, 17, 20, 22, 25, 27, 30, 32, 35, 37, 40 };
		INT Best = Sizes[0];
		for ( INT i = 0; i < ARRAY_COUNT(Sizes); i++ )
			if ( Abs(Sizes[i] - Size) < Abs(Best - Size) )
				Best = Sizes[i];
		if ( FontSize == Best && NumPages )
			return 1;
		FreeFont();
		UFont* F = Cast<UFont>(UObject::StaticLoadObject(UFont::StaticClass(), nullptr, *FString::Printf(TEXT("UWindowFonts.TahomaB%i"), Best), nullptr, LOAD_NoWarn | LOAD_Quiet, nullptr));
		if ( !F || !F->Pages.Num() )
			return 0;
#ifndef MMD3D11
		GLint PrevTex = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
#endif
		for ( INT p = 0; p < F->Pages.Num() && p < ARRAY_COUNT(PageTex); p++ )
		{
			UTexture* T = F->Pages(p).Texture;
			if ( !T || !T->Mips.Num() )
				continue;
			FMipmap& M = T->Mips(0);
			M.DataArray.Load();
			const INT W = M.USize, H = M.VSize;
			if ( W <= 0 || H <= 0 || M.DataArray.Num() < W * H )
				continue;
			TArray<BYTE> Px(W * H * 4);
			for ( INT i = 0; i < W * H; i++ )
			{
				BYTE A = 0;
				if ( T->Format == TEXF_P8 )
				{
					const BYTE Ix = M.DataArray(i);
					if ( Ix && T->Palette && Ix < T->Palette->Colors.Num() )
					{
						const FColor& C = T->Palette->Colors(Ix);
						A = Max(C.R, Max(C.G, C.B));
					}
				}
				else if ( T->Format == TEXF_BGRA8 && M.DataArray.Num() >= W * H * 4 )
				{
					const BYTE* C = &M.DataArray(i * 4);
					A = Min(C[3], Max(C[0], Max(C[1], C[2])));
				}
				Px(i * 4 + 0) = Px(i * 4 + 1) = Px(i * 4 + 2) = 255;
				Px(i * 4 + 3) = A;
			}
#ifdef MMD3D11
			FNoteTex Tex = MMNoteD3D::MakeTexture(W, H, &Px(0));
			if ( !Tex )
				continue;
#else
			GLuint Tex = 0;
			FOpenGLBase::glGenTextures(1, &Tex);
			FOpenGLBase::glBindTexture(GL_TEXTURE_2D, Tex);
			FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, &Px(0));
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#endif
			PageTex[p] = Tex;
			PageW[p] = W;
			PageH[p] = H;
			NumPages = p + 1;
			const INT PerPage = F->CharactersPerPage > 0 ? F->CharactersPerPage : F->Pages(p).Characters.Num();
			for ( INT c = 0; c < F->Pages(p).Characters.Num(); c++ )
			{
				const FFontCharacter& Ch = F->Pages(p).Characters(c);
				if ( Ch.USize <= 0 || Ch.VSize <= 0 )
					continue;
				FGlyph G = { (FLOAT)Ch.StartU, (FLOAT)Ch.StartV, (FLOAT)Ch.USize, (FLOAT)Ch.VSize, p };
				Glyphs.Set(p * PerPage + c, G);
				LineH = Max(LineH, Ch.VSize);
			}
		}
#ifndef MMD3D11
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
#endif
		if ( !NumPages || !Glyphs.Num() )
		{
			FreeFont();
			return 0;
		}
		Remapped = F->IsRemapped;
		Remap = F->CharRemap;
		FontSize = Best;
		return 1;
	}

	static const FGlyph* Glyph(TCHAR C)
	{
		if ( Remapped )
		{
			const _WORD* R = Remap.Find((_WORD)C);
			C = R ? (TCHAR)*R : ' ';
		}
		const FGlyph* G = Glyphs.Find((INT)C);
		return G ? G : Glyphs.Find((INT)'?');
	}

	static FLOAT Width(const FString& S)
	{
		FLOAT W = 0.0f;
		for ( INT i = 0; i < S.Len(); i++ )
			if ( const FGlyph* G = Glyph((*S)[i]) )
				W += G->UL;
		return W;
	}

	// Each page's quads, and the shapes'.
	static TArray<float> Quads[9];

	static void Quad(INT List, FLOAT X, FLOAT Y, FLOAT W, FLOAT H, FLOAT U0, FLOAT V0, FLOAT U1, FLOAT V1, const FPlane& C, FLOAT Kind)
	{
		const FLOAT P[6][4] = {
			{ X, Y, U0, V0 }, { X + W, Y, U1, V0 }, { X + W, Y + H, U1, V1 },
			{ X, Y, U0, V0 }, { X + W, Y + H, U1, V1 }, { X, Y + H, U0, V1 } };
		float* V = &Quads[List](Quads[List].Add(6 * Stride));
		for ( INT i = 0; i < 6; i++, V += Stride )
		{
			V[0] = P[i][0]; V[1] = P[i][1]; V[2] = P[i][2]; V[3] = P[i][3];
			V[4] = C.X; V[5] = C.Y; V[6] = C.Z; V[7] = C.W; V[8] = Kind;
		}
	}

	static void Text(const FString& S, FLOAT X, FLOAT Y, const FPlane& C)
	{
		for ( INT i = 0; i < S.Len(); i++ )
		{
			const FGlyph* G = Glyph((*S)[i]);
			if ( !G )
				continue;
			const FLOAT PW = (FLOAT)PageW[G->Page], PH = (FLOAT)PageH[G->Page];
			Quad(G->Page, X, Y, G->UL, G->VL, G->U / PW, G->V / PH, (G->U + G->UL) / PW, (G->V + G->VL) / PH, C, 0.0f);
			X += G->UL;
		}
	}

	// A line in white with a black edge (Edge pixels each way).
	static void EdgedText(const FString& S, FLOAT X, FLOAT Y, FLOAT Edge, FLOAT A)
	{
		const FPlane Black(0.0f, 0.0f, 0.0f, A), White(1.0f, 1.0f, 1.0f, A);
		for ( INT dy = -1; dy <= 1; dy++ )
			for ( INT dx = -1; dx <= 1; dx++ )
				if ( dx || dy )
					Text(S, X + dx * Edge, Y + dy * Edge, Black);
		Text(S, X, Y, White);
	}

	// S in pieces no wider than MaxW, broken at spaces.
	static void Wrap(const FString& S, FLOAT MaxW, TArray<FString>& Out)
	{
		FString Rest = S;
		while ( Rest.Len() )
		{
			if ( Width(Rest) <= MaxW )
			{
				new(Out) FString(Rest);
				return;
			}
			INT Cut = -1;
			for ( INT i = 1; i < Rest.Len(); i++ )
				if ( (*Rest)[i] == ' ' && Width(Rest.Left(i)) <= MaxW )
					Cut = i;
			if ( Cut <= 0 )
			{
				// no space early enough: as many letters as fit
				Cut = 1;
				while ( Cut < Rest.Len() && Width(Rest.Left(Cut + 1)) <= MaxW )
					Cut++;
			}
			new(Out) FString(Rest.Left(Cut));
			Rest = Rest.Mid(Cut);
			while ( Rest.Len() && (*Rest)[0] == ' ' )
				Rest = Rest.Mid(1);
		}
	}
}

// MOVIENOTE ...: see the top.
UBOOL MM_DEVICE::MMNoteExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	using namespace MMNote;
	if ( !ParseCommand(&Cmd, TEXT("MOVIENOTE")) )
		return 0;
	if ( ParseCommand(&Cmd, TEXT("OFF")) )
	{
		NumLines = 0;
		Ar.Logf(TEXT("%ls: note off"), MM_LOG);
		return 1;
	}
	const TCHAR* Bar = appStrchr(Cmd, '|');
	FString Opts = Bar ? FString(Cmd).Left(Bar - Cmd) : FString(Cmd);
	Icon = 0;
	Keep = 0;
	For = 4.0;
	const TCHAR* O = *Opts;
	FString Word;
	while ( ParseToken(O, Word, 0) )
	{
		if ( Word == TEXT("REC") )
			Icon = 1;
		else if ( Word == TEXT("STOP") )
			Icon = 2;
		else if ( Word == TEXT("FAIL") )
			Icon = 3;
		else if ( Word == TEXT("KEEP") )
			Keep = 1;
		else if ( Word.Left(4) == TEXT("FOR=") )
			For = Clamp<DOUBLE>(appAtof(*Word.Mid(4)), 0.5, 600.0);
	}
	NumLines = 0;
	while ( Bar && NumLines < MaxLines )
	{
		const TCHAR* Next = appStrchr(Bar + 1, '|');
		FString L = Next ? FString(Bar + 1).Left(Next - Bar - 1) : FString(Bar + 1);
		while ( L.Len() && (*L)[0] == ' ' )
			L = L.Mid(1);
		while ( L.Len() && (*L)[L.Len() - 1] == ' ' )
			L = L.Left(L.Len() - 1);
		Lines[NumLines++] = L;
		Bar = Next;
	}
	Shown = appSecondsNew();
	Ar.Logf(TEXT("%ls: note of %i lines"), MM_LOG, NumLines);
	return 1;
}

// The note on the window, just before it is shown (MMUnlockFrame).
void MM_DEVICE::MMNoteDraw()
{
	using namespace MMNote;
#ifdef MMD3D11
	if ( !NumLines || !NoteOn || GIsEditor || !Viewport )
		return;
#else
	if ( !NumLines || !NoteOn || GIsEditor || GetContextType() != CONTEXTTYPE_GL3 || !Viewport )
		return;
#endif
	const DOUBLE Age = appSecondsNew() - Shown;
	const UBOOL LinesOn = Age < For;
	if ( !LinesOn && !Keep )
	{
		NumLines = 0;
		return;
	}
	const INT PX = Viewport->PhysicalSizeX > 0 ? Viewport->PhysicalSizeX : Viewport->SizeX;
	const INT PY = Viewport->PhysicalSizeY > 0 ? Viewport->PhysicalSizeY : Viewport->SizeY;
	// a 50th of the height at NoteScale 1 (30 pixels at 1440, 22 at 1080, 15 at 720),
	// within the font's sizes: never under 10 pixels, never over 40
#ifdef MMD3D11
	if ( PX < 64 || PY < 64 || !MMNoteD3D::Setup() || !LoadFont(Clamp(appRound(PY / 50.0f * Clamp(NoteScale, 0.5f, 2.0f)), 10, 40)) )
		return;
#else
	if ( PX < 64 || PY < 64 || !Setup() || !LoadFont(Clamp(appRound(PY / 50.0f * Clamp(NoteScale, 0.5f, 2.0f)), 10, 40)) )
		return;
#endif
	// fading out over the last half second
	const FLOAT Fade = (FLOAT)Clamp((For - Age) / 0.5, 0.0, 1.0);
	const FLOAT Edge = Max(1.0f, appRound(LineH / 22.0f) * 1.0f);
	const FLOAT MaxW = PX * 0.8f;

	for ( INT i = 0; i < ARRAY_COUNT(Quads); i++ )
		Quads[i].Empty();
	FLOAT Y = appRound(PY * Clamp(NoteTop, 0.0f, 90.0f) / 100.0f);
	for ( INT l = 0; l < NumLines; l++ )
	{
		const FLOAT A = (l == 0 && Keep) ? 1.0f : Fade;
		if ( A <= 0.0f || (l > 0 && !LinesOn) )
			break;
		TArray<FString> Pieces;
		Wrap(Lines[l], MaxW, Pieces);
		for ( INT p = 0; p < Pieces.Num(); p++ )
		{
			const FLOAT W = Width(Pieces(p));
			// the title's mark beside it, the two centred together
			const FLOAT Mark = (l == 0 && p == 0 && Icon) ? appRound(LineH * 0.55f) : 0.0f;
			const FLOAT Gap = Mark > 0.0f ? appRound(LineH * 0.35f) : 0.0f;
			const FLOAT X = appRound((PX - W - Gap - Mark) * 0.5f);
			EdgedText(Pieces(p), X, Y, Edge, A);
			if ( Mark > 0.0f )
			{
				const FLOAT MX = X + W + Gap, MY = Y + appRound((LineH - Mark) * 0.5f);
				if ( Icon == 1 )
				{
					// a red dot, breathing once a second
					const FLOAT Pulse = 0.55f + 0.45f * appCos((FLOAT)(Age * 2.0 * PI));
					Quad(8, MX - Edge, MY - Edge, Mark + 2 * Edge, Mark + 2 * Edge, -1.0f, -1.0f, 1.0f, 1.0f, FPlane(0, 0, 0, A * Pulse), 2.0f);
					Quad(8, MX, MY, Mark, Mark, -1.0f, -1.0f, 1.0f, 1.0f, FPlane(0.9f, 0.08f, 0.08f, A * Pulse), 2.0f);
				}
				else
				{
					const FLOAT T = appRound(LineH * 0.8f), TY = MY - appRound((T - Mark) * 0.5f);
					// a green tick (saved) or a red cross (stopped by a fault), with a black edge
					const UBOOL bCross = (Icon == 3);
					Quad(8, MX, TY, T, T, -1.0f, -1.0f, 1.0f, 1.0f, FPlane(0, 0, 0, A), bCross ? 6.0f : 4.0f);
					Quad(8, MX, TY, T, T, -1.0f, -1.0f, 1.0f, 1.0f, bCross ? FPlane(0.95f, 0.15f, 0.12f, A) : FPlane(0.25f, 0.9f, 0.35f, A), bCross ? 5.0f : 3.0f);
				}
			}
			Y += LineH;
		}
	}

#ifdef MMD3D11
	MMNoteD3D::Draw(PX, PY, Quads, PageTex, NumPages, Stride);
#else
	GLint Prog0 = 0, Vao0 = 0, Buf0 = 0, Active = 0, Tex0 = 0, Smp0 = 0, Fbo0 = 0, Blend = 0, Depth = 0, Cull = 0, Scissor = 0;
	GLint BS = 0, BD = 0, VP[4] = {}, Mask[4] = { 1, 1, 1, 1 };
	FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &Prog0);
	FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &Vao0);
	FOpenGLBase::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &Buf0);
	FOpenGLBase::glGetIntegerv(GL_ACTIVE_TEXTURE, &Active);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &Tex0);
	FOpenGLBase::glGetIntegerv(GL_SAMPLER_BINDING, &Smp0);
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &Fbo0);
	FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
	FOpenGLBase::glGetIntegerv(GL_BLEND_SRC_RGB, &BS);
	FOpenGLBase::glGetIntegerv(GL_BLEND_DST_RGB, &BD);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
	FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	FOpenGLBase::glGetIntegerv(GL_VIEWPORT, VP);
	FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);

	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GMMPresentFBO);
	FOpenGLBase::glViewport(0, 0, PX, PY);
	FOpenGLBase::glDisable(GL_DEPTH_TEST);
	FOpenGLBase::glDisable(GL_CULL_FACE);
	FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glColorMask(1, 1, 1, 0);
	FOpenGLBase::glEnable(GL_BLEND);
	FOpenGLBase::glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	FOpenGLBase::glUseProgram(Prog);
	FOpenGLBase::glUniform4f(FOpenGLBase::glGetUniformLocation(Prog, "Size"), (FLOAT)PX, (FLOAT)PY, 0.0f, 0.0f);
	FOpenGLBase::glUniform1i(UTex, 0);
	FOpenGLBase::glBindSampler(0, 0);
	FOpenGLBase::glBindVertexArray(Vao);
	FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, Vbo);
	// the shapes (list 8), then each page of the font
	for ( INT n = 0; n <= NumPages; n++ )
	{
		const INT List = (n == 0) ? 8 : n - 1;
		if ( !Quads[List].Num() )
			continue;
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, List < 8 ? PageTex[List] : PageTex[0]);
		FOpenGLBase::glBufferData(GL_ARRAY_BUFFER, Quads[List].Num() * sizeof(float), &Quads[List](0), GL_STREAM_DRAW);
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, Quads[List].Num() / Stride);
	}

	FOpenGLBase::glUseProgram((GLuint)Prog0);
	FOpenGLBase::glBindVertexArray((GLuint)Vao0);
	FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, (GLuint)Buf0);
	FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)Tex0);
	FOpenGLBase::glBindSampler(0, (GLuint)Smp0);
	FOpenGLBase::glActiveTexture((GLenum)Active);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)Fbo0);
	FOpenGLBase::glViewport(VP[0], VP[1], VP[2], VP[3]);
	FOpenGLBase::glBlendFunc((GLenum)BS, (GLenum)BD);
	if ( !Blend ) FOpenGLBase::glDisable(GL_BLEND);
	if ( Depth ) FOpenGLBase::glEnable(GL_DEPTH_TEST);
	if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
	if ( Scissor ) FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
#endif
}

// The renderer shuts down: its GL objects go with the context.
void MM_DEVICE::MMNoteFree()
{
	using namespace MMNote;
	FreeFont();
#ifdef MMD3D11
	MMNoteD3D::Free();
#else
	if ( Prog )
	{
		FOpenGLBase::glDeleteProgram(Prog);
		FOpenGLBase::glDeleteVertexArrays(1, &Vao);
		FOpenGLBase::glDeleteBuffers(1, &Vbo);
	}
	Prog = Vao = Vbo = 0;
	Failed = 0;
#endif
}
