/*=============================================================================
	MM_Shaders.cpp: custom shaders (MOVIESHADER), a user's own look for a demo or a
	game of his own.

	Up to fifty fragment shaders, each a text file (*.glsl) in
	System\MMOpenGL\CustomShaders, run over the picture one after another: on
	the finished world, with the weapon and before the HUD, or on the whole picture
	with both. A file has one function,

	  void mainImage(out vec4 Color, in vec2 Pixel)

	called for every pixel. What it can use is written above it as it is built
	(Head, below; CustomShaders\ReadMe.txt tells whoever writes one): the
	picture, how far away each pixel is, the camera, the time, and where the
	shots, the hits and the players are. A shader says what colour a pixel
	gets and nothing else: it cannot run a program, open a file or reach the
	game.

	SETTINGS. A line of the file that starts with //@ is a setting of the
	shader's own (Options): a slider, a check box, a list, a colour, a button, a
	picture. Each becomes a uniform of that name here, and a control of the
	shader's settings window in UTMovieMaker, which asks for them (SETTINGS) and
	keeps the values (SET). One that says when is only in the window then. A
	shader's picture is a file of the same folder, by its plain name. Those that take
	the place of something of the game's can be anywhere (PathOf).

	WHAT A PICTURE CANNOT DO. A shader sees what the game has drawn, and gets by
	with one look at it. A few lines ask for more, and are done by the renderer
	itself:
	  //@replace, //@textures   a texture of the game's as a picture or another one
	                            (MM_Swaps.cpp)
	  //@mesh, //@meshes        a mesh of the game's as another one, or with other
	                            textures (MM_Meshes.cpp)
	  //@sky                    a picture as the sky, or the sky with another look
	                            (MM_Sky.cpp)
	  //@bloom                  what is bright glows (MM_Bloom.cpp); on the world,
	                            and before the file's own mainImage
	  //@wire                   the world as lines and plain surfaces (MM_Wire.cpp)
	  //@shake                  the view shaken by hits (MM_Shake.cpp)

	ORDER. The list of them reads like layers: the last one is run first, and the
	first one last, on top of all others (Rows). What two of them replace, the
	upper one does.

	TIME. iTime and every age go by the game: they stand while it is paused and
	slow down with it. Or, as the user or the file has it, by the film: real
	time, and in a take the video's own (MMFilmTime).

	THE LOCK. In a demo that is played back, and in a level of one's own. Never in a
	net game, neither on a server nor as one.
	  - MOVIESHADER is refused anywhere else, whoever sends it (MMExec).
	  - None of it is in the renderer's settings. UTMovieMaker names the files
	    anew in every level; until then this knows of none.
	  - Before a file is looked at and before a shader is run the engine is asked
	    again (Allowed): the level is fed by a demo file, or it is a game of its own
	    by its own account (NM_Standalone); and either way it has no net driver, which
	    the engine gives it before it is a level of a server's or one that others
	    can join, and which no script can take away. If it is not so, all there is is
	    dropped on the spot: programs, textures, meshes, names.
	  - The first frame of a net game drops it as well (MMShadersFrame), before
	    anything of it is drawn.
	Where shots and players are is gathered behind the same question.

	  MOVIESHADER <1-50> ON CLOCK=<-1|0|1> FILE=<name>
	                             CLOCK: 0 the game's, 1 the film's, -1 as the
	                             file has it
	  MOVIESHADER <1-50> OFF [CLOCK= FILE=]   with a file its settings can be asked
	                             for, and that is all that is done with it
	  MOVIESHADER ORDER <n> <n>...   which of them comes above which, from the top
	  MOVIESHADER <1-50> SET <name>=<value>;...   its settings, all that are not
	                             as the file has them
	  MOVIESHADER <1-50> SETTINGS  a line for the file, and one for each setting
	                             (Describe)
	  MOVIESHADER <1-50> PRESS <name>   a button of its
	  MOVIESHADER <1-50> TEST <kind>    a made-up shot out of the view, which only
	                             this shader is told of
	  MOVIESHADER PASS <-1|0|1> [<1-50>]   0: what changes the picture is left out of
	                             the pass drawn next (a take's); with a number that one
	                             alone is not. (What takes the place of something of
	                             the game's and what shakes the view is in every pass,
	                             or they would not fit each other.)
	  MOVIESHADER PAINTS         the numbers of those that are on and change the picture
	  MOVIESHADER ALLOWED        "yes", where they are
	  MOVIESHADER INK <r> <g> <b>   what a tile has to be drawn with to be seen as
	                             this colour, with the brightness there is
	  MOVIESHADER LIST           the files there are, a | between them
	  MOVIESHADER PICTURES       the pictures there are
	  MOVIESHADER MIDDLE         the mesh and the player in the middle of the picture, a |
	                             between them (MM_Look.cpp)
	  MOVIESHADER WORN           whoever is watched, and a line for each texture on him
	  MOVIESHADER SLOTS <0|1> <what>|<as>   the texture slots there are when a mesh (0)
	                             or a player (1) is shown as something else, and what is
	                             in them: "0=name", a | between them (MM_Meshes.cpp)
	  MOVIESHADER STATE          how each of the fifty is doing: "ok", "off" or
	                             what is wrong, a | between them
	  MOVIESHADER SERIAL         how often each has been built, a | between them
	  MOVIESHADER FOLDER         the folder, in the system's file manager

	A file saved again is built again by itself, but not while a take runs.
	While a window or a menu is open they all go on the world alone, so it can
	be read whatever a shader does.
	OpenGL 3.3 path only. With none on, nothing here runs.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Keep.h"

// (MM_SkyDecode.cpp: the picture readers, apart from the engine's allocator)
bool MMSkyDecode(const unsigned char* D, size_t N, int& W, int& H, float*& Floats, unsigned char*& Bytes, const char*& Kind, char* Err, int ErrLen);
void MMSkyFree(float* Floats, unsigned char* Bytes);

namespace MMShaders
{
	enum { SLOTS = 50, MAX_FILE = 256 * 1024, OUT_SHOTS = 32, OUT_HITS = 32, OUT_MEN = 24, MAX_SHOTS = 128, MAX_HITS = 128,
		MAX_OPTS = 96, MAX_ALL = 240, MAX_PICS = 6, MAX_SWAPS = 12, MESHSLOTS = 8, FIRST_PIC = 2, MAX_PIC_FILE = 64 * 1024 * 1024 };
	enum { U_PIC, U_DEP, U_RES, U_TIME, U_CO, U_CX, U_CY, U_CZ, U_VIEW, U_NUM, U_CLOCK, U_GUN, U_S, U_H, U_P, UNIFORMS };
	static const ANSICHAR* const UName[UNIFORMS] =
		{ "iChannel0", "mm_Dep", "mm_Res", "mm_Time", "mm_CO", "mm_CX", "mm_CY", "mm_CZ", "mm_View", "mm_Num", "mm_Clock", "mm_Gun", "mm_S", "mm_H", "mm_P" };

	enum { CLOCK_GAME, CLOCK_FILM };

	// A setting of the shader's own: a line of its file that starts with //@.
	// Those from O_PATH on are only made by the lines that are a block of them
	// (Block): a picture's file or a texture's name, a mesh's name, a texture's, what a
	// mesh's texture slot is given, any text; how many sections of a kind there are,
	// with a button for one more; and the list of what whoever is watched wears.
	enum { O_SLIDER, O_NUMBER, O_CHECK, O_LIST, O_COLOR, O_BUTTON, O_PICTURE, O_REPLACE, O_MESH, O_SECTION, O_TEXT, O_KINDS,
		O_PATH = O_KINDS, O_MESHNAME, O_SKINNAME, O_SLOT, O_STRING, O_MORE, O_WORN, O_ALL };
	static const TCHAR* const OName[O_ALL] =
		{ TEXT("slider"), TEXT("number"), TEXT("check"), TEXT("list"), TEXT("color"), TEXT("button"), TEXT("texture"), TEXT("replace"), TEXT("mesh"), TEXT("section"), TEXT("text"),
		TEXT("path"), TEXT("meshname"), TEXT("skinname"), TEXT("slot"), TEXT("string"), TEXT("more"), TEXT("worn") };
	// Those whose value is a text.
	static UBOOL Worded(INT Kind)
	{
		return Kind == O_PICTURE || Kind == O_REPLACE || Kind == O_MESH || (Kind >= O_PATH && Kind <= O_STRING);
	}
	struct FOpt
	{
		INT     Kind;
		FString Name, Label, Help;
		FString Items;                 // a list's words, a | between them; a text's: "name=value" of the setting it goes with (see Block)
		FLOAT   Def[3], V[3];          // as the file has it, and as it is (a colour: 0-255)
		FLOAT   Min, Max, Step;
		FString FileDef, File;         // a text: a picture's file, a name
		FString When;                  // the setting is only there while another one is so: its name, "name=value" or "name>value"; two with a & between them
		UBOOL   Own;                   // of a block: no uniform of the shader's
		DOUBLE  Age;                   // a button's: seconds since it was pressed
		GLint   U, USize;
		// the picture as it is on the card
		GLuint  Tex;
		INT     W, H;
		FString Loaded, Path, Why, Say;   // (Path: where the file is, Settled; Why: what is wrong with it)
		SQWORD  Stamp;
		INT     Size;
		FOpt() : Kind(O_TEXT), Min(0.0f), Max(1.0f), Step(0.0f), Own(0), Age(1000000.0), U(-1), USize(-1), Tex(0), W(1), H(1), Stamp(0), Size(0)
		{
			Def[0] = Def[1] = Def[2] = V[0] = V[1] = V[2] = 0.0f;
		}
	};

	// A shot that is not one of the demo's (TEST).
	struct FTest { UBOOL On; INT Shot, Hit; FVector From, To, Back; FLOAT Fly; DOUBLE Age; };

	struct FSlot
	{
		UBOOL   On;
		INT     ClockAs;     // CLOCK_GAME, CLOCK_FILM, or -1: as the file has it
		FString File;        // asked for
		FString Built;       // the file that has been read: what is below is of it
		UBOOL   Made;        // ... and built: Prog, or Say
		SQWORD  Stamp;       // ... as it was then
		INT     Size;
		GLuint  Prog;
		GLint   U[UNIFORMS];
		UBOOL   Depth, Game; // it asks for the depth, for shots, hits and players
		UBOOL   Shot;        // ... for shots or hits
		UBOOL   Paints;      // it has a mainImage
		FString Say;         // what is wrong with it, empty: nothing
		INT     Pictures;
		DOUBLE  LastT;
		FString Values;      // its settings as asked for (SET)
		FString Title, Tests;   // what the file says of itself, and the shots TEST has for it
		INT     ClockFile;
		INT     Covers;      // the setting that says what it covers (mmCovers), or -1
		INT     Shake, Sky, Bloom, Wire;   // the first of the settings of its shake, its sky, its bloom and its wireframe, or -1
		TArray<FOpt> Opts;
		INT     Serial;      // how often its settings have turned out to be others than before
		FString Shape;       // what they are, but for their values
		UBOOL   Whose;       // it asks who fired
		FTest   Test;
		FSlot() : On(0), ClockAs(-1), Made(0), Stamp(0), Size(0), Prog(0), Depth(0), Game(0), Shot(0), Paints(0), Pictures(0), LastT(0.0), ClockFile(CLOCK_GAME), Covers(-1), Shake(-1), Sky(-1), Bloom(-1), Wire(-1), Serial(0), Whose(0)
		{
			appMemzero(&Test, sizeof(Test));
		}
		INT Clock() const { return ClockAs < 0 ? ClockFile : ClockAs; }
		// 0 the world with the weapon, 1 the whole picture
		INT At() const { return Covers >= 0 && Covers < Opts.Num() && Opts(Covers).V[0] > 0.5f; }
		// (one that cannot be read has no settings that count)
		UBOOL Glows() const { return On && Bloom >= 0 && !Say.Len(); }
		UBOOL Wires() const { return On && Wire >= 0 && !Say.Len(); }
	};
	static FSlot Slot[SLOTS];
	static INT   Order[SLOTS], Ordered = 0;   // from the top (ORDER)
	static INT   Pass = -1, Only = -1;   // (PASS; Only: that one alone, -1: all)
	static INT   Look = 0;               // frames until the files are looked at again

	// The view the world was drawn with.
	static UBOOL   View = 0;
	static FCoords Cam;
	static FLOAT   R = 0.0f, A = 0.0f;

	static GLuint Vao = 0, PicTex = 0, PicFbo = 0, DepTex = 0;
	static INT    PicW = 0, PicH = 0;
	static GLint  PicFormat = 0;
	static UBOOL  HaveDepth = 0;         // DepTex is this frame's world

	// ---- the clocks (Clocks)
	static DOUBLE Clock[2] = {};         // seconds of the game (a pause left out) and of the film
	static DOUBLE Went[2] = {};          // and how much of each since the last picture
	static DOUBLE DemoT = 0.0;           // iTime by the game: the demo's own time
	static DOUBLE DemoWas = 0.0;
	static DOUBLE LevelWas = -1.0;
	static ULevel* LevelOf = nullptr;
	static UBOOL  Paused = 0;
	static UBOOL  Moved = 1;             // the demo is somewhere else than it was (a seek)

	// ---- the game: shots, hits and players; when: by both clocks
	struct FShot { AActor* Of; FName Name; INT Kind; FVector From, At, Vel; DOUBLE Born[2], Gone[2]; UBOOL bGone, Seen; const APlayerReplicationInfo* By; };
	struct FHit  { AActor* Of; FName Name; INT Kind; FVector At, Dir; DOUBLE Born[2]; const APlayerReplicationInfo* By; };
	static FShot  Shots[MAX_SHOTS];
	static FHit   Hits[MAX_HITS];
	static INT    NumShots = 0, NumHits = 0;
	static FPlane OutS[OUT_SHOTS * 3], OutH[OUT_HITS * 2], OutP[OUT_MEN * 2];
	static INT    OutNum[3] = {};
	static const APlayerReplicationInfo* Watched = nullptr;   // the player who is watched
	enum { HIS = 64 };                   // with the kind of a shot or a hit of his, or of anybody's while nobody is
	static const DOUBLE KEEP = 4.0;      // seconds one that is gone is still told of

	static const ANSICHAR* VS =
		"#version 330 core\n"
		"void main()\n"
		"{\n"
		"    vec2 P = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"    gl_Position = vec4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";

	// Above the file's own text. mm_...: how it gets here; the rest is what
	// ReadMe.txt tells of.
	static const ANSICHAR* Head =
		"#version 330 core\n"
		"layout(location = 0) out vec4 mm_Out;\n"
		"uniform sampler2D iChannel0;\n"
		"uniform sampler2D mm_Dep;\n"
		"uniform vec4 mm_Res, mm_Time, mm_CO, mm_CX, mm_CY, mm_CZ, mm_View, mm_Num, mm_Clock, mm_Gun;\n"
		"uniform vec4 mm_S[96], mm_H[64], mm_P[48];\n"
		"#define iResolution vec3(mm_Res.xyz)\n"
		"#define iTime mm_Time.x\n"
		"#define iTimeDelta mm_Time.y\n"
		"#define iFrame int(mm_Time.z)\n"
		"#define iMouse vec4(0.0)\n"
		"#define iDate vec4(0.0)\n"
		"#define mmGameTime mm_Clock.x\n"
		"#define mmRealTime mm_Clock.y\n"
		"#define mmPaused (mm_Clock.z > 0.5)\n"
		"#define mmPixels mm_Res.w\n"
		"#define mmView mm_View.xy\n"
		"#define mmCamera mm_CO.xyz\n"
		"#define mmRight mm_CX.xyz\n"
		"#define mmUp (-mm_CY.xyz)\n"
		"#define mmAhead mm_CZ.xyz\n"
		"#define mmShots int(mm_Num.x)\n"
		"#define mmHits int(mm_Num.y)\n"
		"#define mmPlayers int(mm_Num.z)\n"
		"float mmDepth(vec2 uv)\n"
		"{\n"
		"    float z = textureLod(mm_Dep, uv, 0.0).r;\n"
		"    return 2.0 * mm_View.w * mm_View.z / ((mm_View.w + mm_View.z) - (2.0 * z - 1.0) * (mm_View.w - mm_View.z));\n"
		"}\n"
		"vec3 mmRay(vec2 uv)\n"
		"{\n"
		"    vec2 v = (uv * 2.0 - 1.0) * mm_View.xy;\n"
		"    return mmAhead + v.x * mmRight + v.y * mmUp;\n"
		"}\n"
		"vec3 mmWorld(vec2 uv) { return mmCamera + mmRay(uv) * mmDepth(uv); }\n"
		// (what is as near as the gun in hand, where the gun is in the picture)
		"bool mmWeapon(vec2 uv) { return mmDepth(uv) < mm_Clock.w && uv.x > mm_Gun.x && uv.y > mm_Gun.y && uv.x < mm_Gun.z && uv.y < mm_Gun.w; }\n"
		"vec3 mmScreen(vec3 p)\n"
		"{\n"
		"    vec3 d = p - mmCamera;\n"
		"    float z = dot(d, mmAhead);\n"
		"    vec2 v = vec2(dot(d, mmRight), dot(d, mmUp)) / max(z, 1.0);\n"
		"    return vec3(v / mm_View.xy * 0.5 + 0.5, z);\n"
		"}\n"
		"vec3 mmShotPos(int i) { return mm_S[i * 3].xyz; }\n"
		"int mmShotKind(int i) { return int(mm_S[i * 3].w) % 64; }\n"
		"bool mmShotWatched(int i) { return mm_S[i * 3].w > 63.5; }\n"
		"vec3 mmShotFrom(int i) { return mm_S[i * 3 + 1].xyz; }\n"
		"float mmShotAge(int i) { return mm_S[i * 3 + 1].w; }\n"
		"vec3 mmShotVel(int i) { return mm_S[i * 3 + 2].xyz; }\n"
		"float mmShotGone(int i) { return mm_S[i * 3 + 2].w; }\n"
		"vec3 mmHitPos(int i) { return mm_H[i * 2].xyz; }\n"
		"int mmHitKind(int i) { return int(mm_H[i * 2].w) % 64; }\n"
		"bool mmHitWatched(int i) { return mm_H[i * 2].w > 63.5; }\n"
		"vec3 mmHitDir(int i) { return mm_H[i * 2 + 1].xyz; }\n"
		"float mmHitAge(int i) { return mm_H[i * 2 + 1].w; }\n"
		"vec3 mmPlayerPos(int i) { return mm_P[i * 2].xyz; }\n"
		"int mmPlayerTeam(int i) { return int(mm_P[i * 2].w) % 8 - 1; }\n"
		"bool mmPlayerEyes(int i) { return int(mm_P[i * 2].w) % 16 > 7; }\n"
		"bool mmPlayerWatched(int i) { return mm_P[i * 2].w > 15.5; }\n"
		"vec3 mmPlayerVel(int i) { return mm_P[i * 2 + 1].xyz; }\n"
		"float mmPlayerHealth(int i) { return mm_P[i * 2 + 1].w; }\n"
		"float mmHash(vec3 p)\n"
		"{\n"
		"    p = fract(p * 0.1031);\n"
		"    p += dot(p, p.zyx + 31.32);\n"
		"    return fract((p.x + p.y) * p.z);\n"
		"}\n"
		"float mmNoise(vec3 p)\n"
		"{\n"
		"    vec3 i = floor(p), f = fract(p);\n"
		"    f = f * f * (3.0 - 2.0 * f);\n"
		"    vec4 a = vec4(mmHash(i), mmHash(i + vec3(1, 0, 0)), mmHash(i + vec3(0, 1, 0)), mmHash(i + vec3(1, 1, 0)));\n"
		"    vec4 b = vec4(mmHash(i + vec3(0, 0, 1)), mmHash(i + vec3(1, 0, 1)), mmHash(i + vec3(0, 1, 1)), mmHash(i + vec3(1, 1, 1)));\n"
		"    a = mix(a, b, f.z);\n"
		"    a.xy = mix(a.xy, a.zw, f.y);\n"
		"    return mix(a.x, a.y, f.x);\n"
		"}\n";

	// Below it.
	static const ANSICHAR* Tail =
		"\n"
		"void main()\n"
		"{\n"
		"    vec4 mm_c = texelFetch(iChannel0, ivec2(gl_FragCoord.xy), 0), mm_o = mm_c;\n"
		"    mainImage(mm_o, gl_FragCoord.xy);\n"
		"    if (any(isnan(mm_o)) || any(isinf(mm_o))) mm_o = mm_c;\n"
		"    mm_Out = vec4(clamp(mm_o.rgb, 0.0, 1.0), mm_c.a);\n"
		"}\n";

	// The lock: a demo played back or a level of one's own, and no net game of any
	// kind.
	static UBOOL Allowed(UViewport* V)
	{
		return (MMDemoPlaying(V) || MMAlone(V)) && !GMMOnline && V->Actor->XLevel->NetDriver == nullptr;
	}

	// Those that are on, the top one first: as ORDER has them, and what it does not
	// name below that.
	static INT Rows(INT* Out)
	{
		UBOOL In[SLOTS] = {};
		INT n = 0;
		for ( INT i = 0; i < Ordered; i++ )
			if ( Slot[Order[i]].On && !In[Order[i]] )
			{
				In[Order[i]] = 1;
				Out[n++] = Order[i];
			}
		for ( INT i = 0; i < SLOTS; i++ )
			if ( Slot[i].On && !In[i] )
				Out[n++] = i;
		return n;
	}

	// Does shader i change the picture of this pass?
	static UBOOL InPass(INT i)
	{
		return Pass != 0 && (Only < 0 || Only == i);
	}

	static UBOOL AnyOn()
	{
		for ( INT i = 0; i < SLOTS; i++ )
			if ( Slot[i].On )
				return 1;
		return 0;
	}

	// Is there anything of it, asked for or made?
	static UBOOL Anything()
	{
		for ( INT i = 0; i < SLOTS; i++ )
			if ( Slot[i].On || Slot[i].Prog || Slot[i].File.Len() )
				return 1;
		return PicTex != 0;
	}

	static void FreePicture(FOpt& O)
	{
		if ( O.Tex )
			FOpenGLBase::glDeleteTextures(1, &O.Tex);
		O.Tex = 0;
		O.W = O.H = 1;
		O.Loaded = TEXT("");
		O.Say = TEXT("");
	}

	static void FreeProg(FSlot& S)
	{
		if ( S.Prog )
			FOpenGLBase::glDeleteProgram(S.Prog);
		for ( INT i = 0; i < S.Opts.Num(); i++ )
			FreePicture(S.Opts(i));
		S.Prog = 0;
		S.Made = 0;
		S.Built = TEXT("");
		S.Say = TEXT("");
		S.Stamp = 0;
		S.Size = 0;
	}

	static void FreeTextures()
	{
		if ( PicTex ) FOpenGLBase::glDeleteTextures(1, &PicTex);
		if ( DepTex ) FOpenGLBase::glDeleteTextures(1, &DepTex);
		if ( PicFbo ) FOpenGLBase::glDeleteFramebuffers(1, &PicFbo);
		PicTex = DepTex = PicFbo = 0;
		PicW = PicH = 0;
	}

	static void SwapsClear();

	// Everything: what was asked for too.
	static void Drop()
	{
		for ( INT i = 0; i < SLOTS; i++ )
		{
			const INT Serial = Slot[i].Serial;
			FreeProg(Slot[i]);
			Slot[i] = FSlot();
			Slot[i].Serial = Serial + 1;
		}
		FreeTextures();
		SwapsClear();
		MMShakeFrame(nullptr, nullptr, 0.0f, 0.0f, 0);
		MMSkyDrop();
		MMLookDrop();
		Ordered = 0;
		NumShots = NumHits = 0;
		OutNum[0] = OutNum[1] = OutNum[2] = 0;
		appMemzero(OutS, sizeof(OutS));
		appMemzero(OutH, sizeof(OutH));
		appMemzero(OutP, sizeof(OutP));
		LevelOf = nullptr;
		Watched = nullptr;
		LevelWas = -1.0;
		Moved = 1;
		Pass = Only = -1;
		View = 0;
		HaveDepth = 0;
	}

	static FString Folder()
	{
		return FString::Printf(TEXT("MMOpenGL%lsCustomShaders"), PATH_SEPARATOR);
	}

	// A plain file name of the folder's, and a shader's, or a picture's: nothing
	// that leads out of it.
	static UBOOL NameOk(const FString& Name, UBOOL Picture = 0)
	{
		const TCHAR* N = *Name;
		const INT L = Name.Len();
		if ( !(Picture ? MMIsPicture(Name) : L > 5 && !appStricmp(N + L - 5, TEXT(".glsl"))) || L > 80 || appStrstr(N, TEXT("..")) )
			return 0;
		for ( ; *N; N++ )
			if ( *N == '/' || *N == '\\' || *N == ':' || *N == '|' || *N == ';' || *N < 32 )
				return 0;
		return 1;
	}

	// Where a picture is that the user has named: by its whole path, by one that starts in
	// System, or by its name alone in this folder. (Windows copies a path with quotes
	// around it.) A texture's name comes back as it is.
	static FString PathOf(const FString& Name)
	{
		FString S = Name;
		while ( S.Len() && ((*S)[0] == '"' || (*S)[0] == ' ') )
			S = S.Mid(1);
		while ( S.Len() && ((*S)[S.Len() - 1] == '"' || (*S)[S.Len() - 1] == ' ') )
			S = S.Left(S.Len() - 1);
		if ( !MMIsPicture(S) )
			return S;
		FString P;
		for ( INT i = 0; i < S.Len(); i++ )
		{
			const TCHAR C[2] = { (*S)[i] == '/' || (*S)[i] == '\\' ? PATH_SEPARATOR[0] : (*S)[i], 0 };
			P += C;
		}
		if ( (*P)[0] == PATH_SEPARATOR[0] || (P.Len() > 1 && (*P)[1] == ':') )
			return P;
		const FString Here = Folder() + PATH_SEPARATOR + P;
		return GFileManager->FileSize(*Here) >= 0 ? Here : P;
	}

	// Has a file been saved again since it was read? While another program has it open
	// there can be no telling, and that is no yes.
	static UBOOL Newer(const FString& Path, SQWORD Stamp, INT Size)
	{
		const INT Now = GFileManager->FileSize(*Path);
		const SQWORD Time = Now < 0 ? -1 : GFileManager->GetGlobalTime(*Path);
		return Time != -1 && (Time != Stamp || Now != Size);
	}

	static UBOOL Has(const TArray<ANSICHAR>& Text, const ANSICHAR* What)
	{
		return Text.Num() && strstr(&Text(0), What) != nullptr;
	}

	//-------------------------------------------------------------------------
	// A shader's own settings. A line of the file that is a comment to GLSL:
	//
	//   //@slider Power = 1.0  min=0 max=3 step=0.05  label="Strength"  help="..."
	//
	// ReadMe.txt has them all.

	// The next word of a line, or what is between quotes; Quoted: it was.
	static FString Token(const TCHAR*& C, UBOOL* Quoted = nullptr)
	{
		FString W;
		while ( *C == ' ' || *C == '\t' )
			C++;
		if ( Quoted )
			*Quoted = *C == '"';
		if ( *C == '"' )
		{
			const TCHAR* E = ++C;
			while ( *E && *E != '"' )
				E++;
			W = FString(C).Left(E - C);
			C = *E ? E + 1 : E;
			return W;
		}
		const TCHAR* E = C;
		while ( *E && *E != ' ' && *E != '\t' && *E != '=' )
			E++;
		W = FString(C).Left(E - C);
		C = E;
		return W;
	}

	static UBOOL Is(TCHAR C, UBOOL First)
	{
		return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || C == '_' || (!First && C >= '0' && C <= '9');
	}

	// A value as the file, UTMovieMaker or its user writes it.
	static void Value(FOpt& O, const FString& Text, UBOOL Default)
	{
		FLOAT* V = Default ? O.Def : O.V;
		const TCHAR* C = *Text;
		while ( *C == ' ' )
			C++;
		if ( Worded(O.Kind) )
		{
			(Default ? O.FileDef : O.File) = C;
			return;
		}
		if ( O.Kind == O_CHECK )
		{
			V[0] = !appStricmp(C, TEXT("on")) || !appStricmp(C, TEXT("true")) || !appStricmp(C, TEXT("yes")) || appAtof(C) != 0.0f ? 1.0f : 0.0f;
			return;
		}
		if ( O.Kind == O_COLOR )
		{
			if ( *C == '#' )
			{
				const DWORD H = (DWORD)appStrtoi(C + 1, nullptr, 16);
				V[0] = (FLOAT)((H >> 16) & 255);
				V[1] = (FLOAT)((H >> 8) & 255);
				V[2] = (FLOAT)(H & 255);
				return;
			}
			for ( INT i = 0; i < 3; i++ )
			{
				V[i] = Clamp(appAtof(C), 0.0f, 255.0f);
				while ( *C && *C != ' ' && *C != ',' )
					C++;
				while ( *C == ' ' || *C == ',' )
					C++;
			}
			return;
		}
		V[0] = appAtof(C);
		if ( O.Kind == O_LIST )
			V[0] = (FLOAT)Clamp(appRound(V[0]), 0, 63);
		else if ( O.Kind == O_SLIDER || O.Kind == O_NUMBER )
			V[0] = Clamp(V[0], Min(O.Min, O.Max), Max(O.Min, O.Max));
	}

	// A setting made here, not by a line of the file.
	static void Own(FSlot& S, INT Kind, const FString& Name, const TCHAR* Label, const TCHAR* Help, const TCHAR* Def = TEXT(""),
		FLOAT Min = 0.0f, FLOAT Max = 1.0f, FLOAT Step = 0.0f, const TCHAR* Items = TEXT(""), const TCHAR* When = TEXT(""))
	{
		FOpt O;
		O.Kind = Kind;
		O.Own = 1;
		O.Name = Name;
		O.Label = Label;
		O.Help = Help;
		O.Min = Min;
		O.Max = Max;
		O.Step = Step;
		O.Items = Items;
		O.When = When;
		Value(O, Def, 1);
		S.Opts.AddItem(O);
	}

	// The lines that stand for a block of settings. What they do is done by the
	// renderer (see the top); what the settings are called is set down here, and
	// where they are read (Swaps, Skies, Glowing, Shaking) goes by their order.
	// Items says more of a text: "instead", it is what is shown in the place of something;
	// "name=value", it is for when that setting is so - of a mesh's name: then it is a
	// player's. One without a label stands beside the list before it.
	static UBOOL Block(FSlot& S, const FString& Kind, INT Num)
	{
		if ( !appStricmp(*Kind, TEXT("meshes")) || !appStricmp(*Kind, TEXT("textures")) )
		{
			// Num of them to begin with, and a button for more. A section can be taken away:
			// it has the name of the setting that says how many there are.
			const UBOOL Mesh = !appStricmp(*Kind, TEXT("meshes"));
			const TCHAR* const Count = Mesh ? TEXT("Meshes") : TEXT("Textures");
			if ( !Mesh )
				Own(S, O_WORN, TEXT(""), TEXT("Textures you are watching"), TEXT("Right-click one and pick Copy, then paste it into a Replace field with Ctrl+V."));
			for ( INT i = 1; i <= MAX_SWAPS; i++ )
			{
				FString There = FString::Printf(TEXT("%ls>%i"), Count, i - 1);
				Own(S, O_SECTION, TEXT(""), *FString::Printf(TEXT("%ls %i"), Mesh ? TEXT("Mesh") : TEXT("Texture"), i), TEXT(""), TEXT(""), 0, 1, 0, Count, *There);
				if ( !Mesh )
				{
					Own(S, O_SKINNAME, FString::Printf(TEXT("Texture%i"), i), TEXT("Replace"), TEXT("The texture. A * at the end takes all that begin like it."), TEXT(""), 0, 1, 0, TEXT(""), *There);
					Own(S, O_PATH, FString::Printf(TEXT("Picture%i"), i), TEXT("With"), TEXT("A picture, like C:\\Pics\\Rocket.png, or a texture, like Botpack.JuRocket1."), TEXT(""), 0, 1, 0, TEXT(""), *There);
					continue;
				}
				Own(S, O_LIST, FString::Printf(TEXT("MeshBy%i"), i), TEXT("Replace"), TEXT("Whether you name a mesh or a player."), TEXT("0"), 0, 1, 0, TEXT("Mesh|Player"), *There);
				Own(S, O_MESHNAME, FString::Printf(TEXT("Mesh%i"), i), TEXT(""), TEXT("The mesh, like Botpack.Vial, or the player's name."), TEXT(""), 0, 1, 0,
					*FString::Printf(TEXT("MeshBy%i=1"), i), *There);
				Own(S, O_MESHNAME, FString::Printf(TEXT("MeshAs%i"), i), TEXT("With"), TEXT("The mesh to show instead, like Botpack.Boss. Empty = the same mesh."), TEXT(""), 0, 1, 0, TEXT("instead"), *There);
				const FString Custom = FString::Printf(TEXT("MeshSkins%i"), i);
				Own(S, O_CHECK, Custom, TEXT("Custom textures"), TEXT("Lets you change the textures the mesh is shown with."), TEXT("0"), 0, 1, 0, TEXT(""), *There);
				for ( INT k = 0; k < MESHSLOTS; k++ )
					Own(S, O_SLOT, FString::Printf(TEXT("MeshSkin%i_%i"), i, k), *FString::Printf(TEXT("[%i]"), k),
						TEXT("A picture, like C:\\Pics\\Skin.png, or a texture. Empty = as it was."), TEXT(""), 0, 1, 0, TEXT(""), *FString::Printf(TEXT("%ls&%ls"), *There, *Custom));
			}
			Own(S, O_MORE, Count, Mesh ? TEXT("+ Add more meshes") : TEXT("+ Add more textures"), TEXT("Adds a section."), *FString::Printf(TEXT("%i"), Clamp(Num, 1, (INT)MAX_SWAPS)), 0, MAX_SWAPS, 1);
			return 1;
		}
		if ( !appStricmp(*Kind, TEXT("sky")) && S.Sky < 0 )
		{
			S.Sky = S.Opts.Num();
			Own(S, O_PATH, TEXT("SkyImage"), TEXT("Image"), TEXT("The picture's path, like C:\\Skies\\Sunset.hdr. HDR, EXR, PNG, JPG and more. Empty = the level's own sky."));
			Own(S, O_SLIDER, TEXT("SkyExposure"), TEXT("Exposure"), TEXT("Brightens or darkens the sky, in stops."), TEXT("0"), -8, 8);
			Own(S, O_SLIDER, TEXT("SkyContrast"), TEXT("Contrast"), TEXT("Adjusts the sky's contrast."), TEXT("1"), 0.25f, 4);
			Own(S, O_SLIDER, TEXT("SkySaturation"), TEXT("Saturation"), TEXT("Controls the sky's colour intensity."), TEXT("1"), 0, 3);
			Own(S, O_SLIDER, TEXT("SkyRotation"), TEXT("Rotation"), TEXT("Turns the sky around, in degrees, to place its sun or skyline."), TEXT("0"), -180, 180, 1);
			Own(S, O_SLIDER, TEXT("SkyRolloff"), TEXT("Highlight roll-off"), TEXT("Controls how the sky looks where it's brighter than white, like an HDRI's sun."), TEXT("0.5"), 0, 1);
			Own(S, O_COLOR, TEXT("SkyTint"), TEXT("Tint"), TEXT("Tints the sky with a colour."), TEXT("255 255 255"));
			return 1;
		}
		if ( !appStricmp(*Kind, TEXT("bloom")) && S.Bloom < 0 )
		{
			S.Bloom = S.Opts.Num();
			Own(S, O_LIST, TEXT("BloomView"), TEXT("View"), TEXT("Preview mode for judging bloom. Half and half = no glow on the left."), TEXT("0"), 0, 1, 0, TEXT("Picture|Glow alone|Half and half"));
			Own(S, O_SLIDER, TEXT("BloomRolloff"), TEXT("Highlight roll-off"), TEXT("Controls how glow looks where it's brighter than white. 1 = keeps colour, 0 = clips to white."), TEXT("0"), 0, 1, 0.05f);
			static const TCHAR* const Def[FMMBloom::LAYERS][6] =
			{
				{ TEXT("1"), TEXT("0"), TEXT("1"), TEXT("0.9"), TEXT("0.2"), TEXT("0.4") },
				{ TEXT("0"), TEXT("2"), TEXT("0.6"), TEXT("0.85"), TEXT("0.15"), TEXT("0.4") },
				{ TEXT("0"), TEXT("3"), TEXT("0.8"), TEXT("0.95"), TEXT("0.25"), TEXT("0.35") },
			};
			for ( INT i = 0; i < FMMBloom::LAYERS; i++ )
			{
				FString N = FString::Printf(TEXT("Bloom%i"), i + 1), On = N + TEXT("On");
				Own(S, O_SECTION, TEXT(""), *FString::Printf(TEXT("Layer %i"), i + 1), TEXT(""));
				Own(S, O_CHECK, On, TEXT("Layer on"), TEXT("Enables this bloom layer. Active layers are added together."), Def[i][0]);
				Own(S, O_LIST, N + TEXT("Blend"), TEXT("Blending mode"), TEXT("Controls how this layer's glow is added to the picture, similar to Photoshop's blending modes."),
					TEXT("0"), 0, 1, 0, TEXT("Screen|Add|Light"), *On);
				Own(S, O_LIST, N + TEXT("Source"), TEXT("Source"), TEXT("Control and limit what this layer's glow comes from."),
					Def[i][1], 0, 1, 0, TEXT("Everything|World|Meshes|Sprites"), *On);
				Own(S, O_SLIDER, N + TEXT("Intensity"), TEXT("Intensity"), TEXT("Controls how strong this layer's glow is."), Def[i][2], 0, 4, 0.05f, TEXT(""), *On);
				Own(S, O_SLIDER, N + TEXT("Threshold"), TEXT("Threshold range"), TEXT("Controls how bright an area must be to glow. 1 = only white, lower = more of the picture glows."),
					Def[i][3], 0, 1, 0.01f, TEXT(""), *On);
				Own(S, O_SLIDER, N + TEXT("Softness"), TEXT("Softness"), TEXT("Controls how gradually the glow fades in below the threshold. 0 = hard edge, 1 = very gradual."),
					Def[i][4], 0, 1, 0.01f, TEXT(""), *On);
				Own(S, O_SLIDER, N + TEXT("Radius"), TEXT("Glow radius"), TEXT("Controls how far the glow spreads from bright areas."), Def[i][5], 0, 1, 0.01f, TEXT(""), *On);
				Own(S, O_SLIDER, N + TEXT("Anamorphic"), TEXT("Anamorphic"), TEXT("Stretches the glow sideways."), TEXT("0"), -1, 1, 0.05f, TEXT(""), *On);
				Own(S, O_COLOR, N + TEXT("Tint"), TEXT("Glow colour tint"), TEXT("Controls the glow's colour."), TEXT("255 255 255"), 0, 1, 0, TEXT(""), *On);
			}
			return 1;
		}
		if ( !appStricmp(*Kind, TEXT("wire")) && S.Wire < 0 )
		{
			// (Wiring reads them by their order)
			S.Wire = S.Opts.Num();
			const TCHAR* const Models = TEXT("Shaded|Shaded with lines|Lines|As in the game|Hidden");
			Own(S, O_SECTION, TEXT(""), TEXT("Map"), TEXT(""));
			Own(S, O_LIST, TEXT("WireMap"), TEXT("Drawn as"), TEXT("Lines go round the faces of the map. Shaded hides what is behind it."), TEXT("0"), 0, 1, 0, TEXT("Shaded with lines|Shaded|Lines|As in the game|Hidden"));
			Own(S, O_LIST, TEXT("WireShade"), TEXT("Shading"), TEXT("What the colour of a surface goes by."), TEXT("0"), 0, 1, 0,
				TEXT("Floors and walls|One colour|Light from one side|The map's own light|Textures"), TEXT("WireMap<2"));
			Own(S, O_COLOR, TEXT("WireFloor"), TEXT("Floors"), TEXT("Everything you can walk on."), TEXT("61 63 67"), 0, 1, 0, TEXT(""), TEXT("WireMap<2&WireShade=0"));
			Own(S, O_COLOR, TEXT("WireWall"), TEXT("Walls"), TEXT("Everything too steep to walk on."), TEXT("37 37 39"), 0, 1, 0, TEXT(""), TEXT("WireMap<2&WireShade=0"));
			Own(S, O_COLOR, TEXT("WireCeiling"), TEXT("Ceilings"), TEXT("Everything that faces down."), TEXT("22 22 22"), 0, 1, 0, TEXT(""), TEXT("WireMap<2&WireShade=0"));
			Own(S, O_SLIDER, TEXT("WireSoften"), TEXT("Soften"), TEXT("How gradually slopes change from one colour into the next."), TEXT("0"), 0, 1, 0.01f, TEXT(""), TEXT("WireMap<2&WireShade=0"));
			Own(S, O_COLOR, TEXT("WireColour"), TEXT("Colour"), TEXT("The colour of the map. With Textures it tints them."), TEXT("190 190 195"), 0, 1, 0, TEXT(""), TEXT("WireMap<2&WireShade>0"));
			Own(S, O_LIST, TEXT("WireHoles"), TEXT("Surfaces with holes"), TEXT("Grates, fences and leaves."), TEXT("2"), 0, 1, 0, TEXT("Hidden|Lines|Shaded"), TEXT("WireMap<3"));
			Own(S, O_LIST, TEXT("WireGlass"), TEXT("See-through ones"), TEXT("Glass, water and light beams."), TEXT("0"), 0, 1, 0, TEXT("Hidden|Lines|Shaded"), TEXT("WireMap<3"));
			Own(S, O_SECTION, TEXT(""), TEXT("Lines"), TEXT(""));
			Own(S, O_COLOR, TEXT("WireLine"), TEXT("Colour"), TEXT("The colour of the lines."), TEXT("255 255 255"), 0, 1, 0, TEXT(""), TEXT("WireLineOwn=0"));
			Own(S, O_CHECK, TEXT("WireLineOwn"), TEXT("Texture colours"), TEXT("Gives each line the colour of its texture."), TEXT("0"));
			Own(S, O_SLIDER, TEXT("WireWidth"), TEXT("Width"), TEXT("The width of the lines in pixels."), TEXT("1"), 1, 5, 1);
			Own(S, O_CHECK, TEXT("WireBorders"), TEXT("Every surface"), TEXT("Adds the lines between surfaces of one flat face."), TEXT("0"));
			Own(S, O_CHECK, TEXT("WireQuads"), TEXT("Fewer on models"), TEXT("Leaves out the line between two triangles that make a flat face."), TEXT("1"));
			Own(S, O_SECTION, TEXT(""), TEXT("Models"), TEXT(""));
			static const TCHAR* const Of[FMMWire::MODELS][5] =
			{
				{ TEXT("WirePlayers"), TEXT("Players"), TEXT("Players and the weapons they hold."), TEXT("255 24 0"), TEXT("Their colour, where they have no team.") },
				{ TEXT("WireGun"), TEXT("Weapon in hand"), TEXT("The weapon of a view through somebody's eyes."), TEXT("255 24 0"), TEXT("Its colour, where there is no team.") },
				{ TEXT("WirePickups"), TEXT("Pickups"), TEXT("Weapons, ammo, health and all else that lies about."), TEXT("255 240 0"), TEXT("Their colour.") },
				{ TEXT("WireOthers"), TEXT("Other models"), TEXT("Shots, flags, decorations and the rest."), TEXT("0 230 20"), TEXT("Their colour.") },
			};
			for ( INT i = 0; i < FMMWire::MODELS; i++ )
			{
				Own(S, O_LIST, Of[i][0], Of[i][1], Of[i][2], TEXT("0"), 0, 1, 0, Models);
				Own(S, O_COLOR, FString(Of[i][0]) + TEXT("Ink"), TEXT("Colour"), Of[i][4], Of[i][3], 0, 1, 0, TEXT(""), *(FString(Of[i][0]) + TEXT("<2")));
			}
			Own(S, O_CHECK, TEXT("WireTeams"), TEXT("Team colours"), TEXT("Players, their weapons and flags get the colour of their team."), TEXT("1"));
			Own(S, O_LIST, TEXT("WireModelShade"), TEXT("Shading"), TEXT("What the colour of the models goes by."), TEXT("0"), 0, 1, 0, TEXT("One colour|Light from one side|The map's own light"));
			Own(S, O_SECTION, TEXT(""), TEXT("Light"), TEXT(""));
			Own(S, O_SLIDER, TEXT("WireLightTurn"), TEXT("Direction"), TEXT("Where the light from one side comes from, in degrees."), TEXT("35"), -180, 180, 1);
			Own(S, O_SLIDER, TEXT("WireLightHeight"), TEXT("Height"), TEXT("How high it stands, in degrees. 90 = straight above."), TEXT("50"), -90, 90, 1);
			Own(S, O_SLIDER, TEXT("WireLight"), TEXT("Strength"), TEXT("How dark the shaded side gets, for either light. 0 = one flat colour."), TEXT("0.8"), 0, 1, 0.01f);
			Own(S, O_SECTION, TEXT(""), TEXT("Around it"), TEXT(""));
			Own(S, O_COLOR, TEXT("WireSky"), TEXT("Sky"), TEXT("The colour where there is nothing."), TEXT("12 12 13"));
			Own(S, O_CHECK, TEXT("WireEffects"), TEXT("Show effects"), TEXT("Explosions, shots and lights, as the game draws them."), TEXT("1"));
			Own(S, O_SLIDER, TEXT("WireFade"), TEXT("Fade with distance"), TEXT("How far away everything has faded to the colour below. 0 = off."), TEXT("0"), 0, 20000, 100);
			Own(S, O_COLOR, TEXT("WireFadeInk"), TEXT("Fade to"), TEXT("The colour far away."), TEXT("12 12 13"), 0, 1, 0, TEXT(""), TEXT("WireFade>0"));
			return 1;
		}
		if ( appStricmp(*Kind, TEXT("shake")) || S.Shake >= 0 )
			return 0;
		Own(S, O_SECTION, TEXT(""), TEXT("The shake"), TEXT(""));
		S.Shake = S.Opts.Num();
		Own(S, O_LIST, TEXT("ShakeMotion"), TEXT("Motion"), TEXT("How the camera moves. Press Fire to see each one."), TEXT("0"), 0, 1, 0, TEXT("Classic|Blast|Rumble|Rattle|Sway"));
		Own(S, O_SLIDER, TEXT("ShakeStrength"), TEXT("Strength"), TEXT("How hard everything shakes, in percent."), TEXT("100"), 0, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeLength"), TEXT("Length"), TEXT("How long a shake lasts, in percent."), TEXT("100"), 10, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeEase"), TEXT("Ease out"), TEXT("How gently a shake dies down. 0 = it ends quickly."), TEXT("50"), 0, 200, 5);
		Own(S, O_SLIDER, TEXT("ShakeSpeed"), TEXT("Speed"), TEXT("How fast the camera swings, in percent."), TEXT("100"), 10, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeMove"), TEXT("Movement"), TEXT("How far the camera moves. 0 = it only turns."), TEXT("100"), 0, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeTurn"), TEXT("Rotation"), TEXT("How far the camera tilts and turns. 0 = it only moves."), TEXT("100"), 0, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeReach"), TEXT("Reach"), TEXT("How far away a hit is still felt, in percent."), TEXT("100"), 0, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeWalls"), TEXT("Through walls"), TEXT("How much is felt with a wall in between."), TEXT("100"), 0, 100, 5);
		Own(S, O_SLIDER, TEXT("ShakeBuild"), TEXT("Build up"), TEXT("How much each new hit adds to a shake. 0 = nothing."), TEXT("100"), 0, 300, 5);
		Own(S, O_SLIDER, TEXT("ShakeLimit"), TEXT("Limit"), TEXT("How hard many hits together can shake. 100 = like one."), TEXT("140"), 100, 300, 5);
		Own(S, O_SECTION, TEXT(""), TEXT("Shakes in"), TEXT(""));
		Own(S, O_CHECK, TEXT("ShakeFree"), TEXT("Free camera and camera paths"), TEXT("While you fly around or look through a camera."), TEXT("1"));
		Own(S, O_CHECK, TEXT("ShakeEyes"), TEXT("Player views"), TEXT("While you watch a player, or play yourself."), TEXT("1"));
		Own(S, O_SECTION, TEXT(""), TEXT("Whose hits"), TEXT(""));
		Own(S, O_LIST, TEXT("ShakeWho"), TEXT("Players"), TEXT("Whose hits shake the view. Offline, The recorder is you."), TEXT("0"), 0, 1, 0, TEXT("Everybody|The recorder|These players"));
		Own(S, O_STRING, TEXT("ShakeNames"), TEXT("Names"), TEXT("For These players. Names or parts of them, with a comma in between."), TEXT(""), 0, 1, 0, TEXT("ShakeWho=2"));
		Own(S, O_SECTION, TEXT(""), TEXT("How hard, for each weapon"), TEXT(""));
		static const struct { const TCHAR* Label; const TCHAR* Def; } Guns[FMMShake::KINDS] =
		{
			{ TEXT("Rocket, grenade"), TEXT("100") }, { TEXT("Flak ball"), TEXT("90") }, { TEXT("Flak chunks"), TEXT("8") }, { TEXT("Shock beam"), TEXT("70") },
			{ TEXT("Shock ball"), TEXT("70") }, { TEXT("Shock combo"), TEXT("145") }, { TEXT("Instagib"), TEXT("70") }, { TEXT("Ripper blade"), TEXT("10") },
			{ TEXT("Ripper explosion"), TEXT("70") }, { TEXT("Bio sludge"), TEXT("15") }, { TEXT("Pulse ball"), TEXT("15") }, { TEXT("Enforcer"), TEXT("9") },
			{ TEXT("Minigun"), TEXT("7") }, { TEXT("Sniper rifle"), TEXT("22") }, { TEXT("Hammer, chainsaw"), TEXT("30") }, { TEXT("Redeemer"), TEXT("200") },
		};
		for ( INT i = 0; i < FMMShake::KINDS; i++ )
			Own(S, O_SLIDER, FString::Printf(TEXT("ShakeGun%i"), i + 1), Guns[i].Label, TEXT("In percent. 0 = none."), Guns[i].Def, 0, 300, 1);
		return 1;
	}

	// The shake S asks for.
	static void Shaking(const FSlot& S, FMMShake& K)
	{
		const FOpt* O = &S.Opts(S.Shake);
		K.Motion = appRound(O[0].V[0]);
		FLOAT* const Part[] = { &K.Strength, &K.Length, &K.Ease, &K.Speed, &K.Move, &K.Turn, &K.Reach, &K.Walls, &K.Build, &K.Limit };
		for ( INT i = 0; i < ARRAY_COUNT(Part); i++ )
			*Part[i] = O[1 + i].V[0] / 100.0f;
		K.Free = O[12].V[0] > 0.5f;
		K.Eyes = O[13].V[0] > 0.5f;
		K.Who = appRound(O[15].V[0]);
		K.Names = O[16].File;
		for ( INT i = 0; i < FMMShake::KINDS; i++ )
			K.Kind[i] = O[18 + i].V[0] / 100.0f;
	}

	// The bloom S asks for.
	static void Glowing(const FSlot& S, FMMBloom& B)
	{
		const FOpt* O = &S.Opts(S.Bloom);
		B.View = Clamp(appRound(O[0].V[0]), 0, 2);
		B.Rolloff = O[1].V[0];
		O += 2;
		for ( INT i = 0; i < FMMBloom::LAYERS; i++, O += 10 )
		{
			FMMBloom::FLayer& L = B.Layer[i];
			L.Blend = Clamp(appRound(O[2].V[0]), 0, 2);
			L.Source = Clamp(appRound(O[3].V[0]), 0, 3);
			L.Intensity = O[4].V[0];
			L.Threshold = O[5].V[0];
			L.Softness = O[6].V[0];
			L.Radius = O[7].V[0];
			L.Anamorphic = O[8].V[0];
			for ( INT c = 0; c < 3; c++ )
				L.Tint[c] = O[9].V[c] / 255.0f;
			L.On = O[1].V[0] > 0.5f && L.Intensity > 0.0f;
		}
	}

	// The wireframe S asks for.
	static void Wiring(const FSlot& S, FMMWire& W)
	{
		const FOpt* O = &S.Opts(S.Wire);
		auto Pick = [&](INT i){ return appRound(O[i].V[0]); };
		auto Ink = [&](INT i){ return FPlane(O[i].V[0] / 255.0f, O[i].V[1] / 255.0f, O[i].V[2] / 255.0f, 1.0f); };
		static const INT Seen[3] = { FMMWire::HIDDEN, FMMWire::LINES, FMMWire::SHADED_LINES };
		W.World = Clamp(Pick(1), 0, 4);
		W.Shade = Clamp(Pick(2), 0, 4);
		W.Floor = Ink(3);
		W.Wall = Ink(4);
		W.Ceiling = Ink(5);
		W.Soften = O[6].V[0];
		W.Colour = Ink(7);
		W.Holes = Seen[Clamp(Pick(8), 0, 2)];
		W.Glass = Seen[Clamp(Pick(9), 0, 2)];
		W.Line = Ink(11);
		W.TextureLines = Pick(12) != 0;
		W.Width = O[13].V[0];
		W.Borders = Pick(14) != 0;
		W.Quads = Pick(15) != 0;
		static const INT Drawn[5] = { FMMWire::SHADED, FMMWire::SHADED_LINES, FMMWire::LINES, FMMWire::NORMAL, FMMWire::HIDDEN };
		for ( INT i = 0; i < FMMWire::MODELS; i++ )
		{
			W.Model[i].As = Drawn[Clamp(Pick(17 + i * 2), 0, 4)];
			W.Model[i].Colour = Ink(18 + i * 2);
		}
		W.Teams = Pick(25) != 0;
		W.ModelShade = FMMWire::ONE_COLOUR + Clamp(Pick(26), 0, 2);
		W.LightTurn = O[28].V[0];
		W.LightHeight = O[29].V[0];
		W.LightStrength = O[30].V[0];
		W.Back = Ink(32);
		W.Effects = Pick(33) != 0;
		W.Fade = O[34].V[0];
		W.FadeColour = Ink(35);
	}

	// The settings a file has. What is wrong with one: false, and Why.
	static UBOOL Options(FSlot& S, const TArray<ANSICHAR>& Text, FString& Decl, FString& Why)
	{
		S.Title = S.Tests = TEXT("");
		S.ClockFile = CLOCK_GAME;
		S.Covers = S.Shake = S.Sky = S.Bloom = S.Wire = -1;
		INT Line = 0, Pics = 0, Lines = 0;
		for ( const ANSICHAR* At = &Text(0); *At; )
		{
			Line++;
			const ANSICHAR* E = At;
			while ( *E && *E != '\n' && *E != '\r' )
				E++;
			const ANSICHAR* B = At;
			// (either kind of line break is one)
			At = E;
			if ( *At == '\r' && At[1] == '\n' )
				At += 2;
			else if ( *At )
				At++;
			while ( B < E && (*B == ' ' || *B == '\t') )
				B++;
			if ( E - B < 5 || strncmp(B, "//@", 3) )
				continue;
			FString L;
			for ( const ANSICHAR* C = B + 3; C < E && L.Len() < 1000; C++ )
			{
				const TCHAR One[2] = { *C == '\t' ? (TCHAR)' ' : (TCHAR)(BYTE)*C, 0 };
				L += One;
			}
			const TCHAR* C = *L;
			const FString Kind = Token(C);
			while ( *C == ' ' )
				C++;
			if ( !appStricmp(*Kind, TEXT("title")) )
			{
				S.Title = *C == '"' ? Token(C) : FString(C);
				continue;
			}
			if ( !appStricmp(*Kind, TEXT("clock")) )
			{
				const FString W = Token(C);
				S.ClockFile = !appStricmp(*W, TEXT("real")) || !appStricmp(*W, TEXT("film")) ? CLOCK_FILM : CLOCK_GAME;
				continue;
			}
			if ( !appStricmp(*Kind, TEXT("test")) )
			{
				S.Tests = C;
				continue;
			}
			if ( Block(S, Kind, *C ? appAtoi(C) : 3) )
			{
				if ( S.Opts.Num() <= MAX_ALL )
					continue;
				Why = FString::Printf(TEXT("Line %i: more than %i settings"), Line, (INT)MAX_ALL);
				return 0;
			}
			FOpt O;
			O.Kind = 0;
			while ( O.Kind < O_KINDS && appStricmp(*Kind, OName[O.Kind]) )
				O.Kind++;
			if ( !appStricmp(*Kind, TEXT("colour")) )
				O.Kind = O_COLOR;
			else if ( !appStricmp(*Kind, TEXT("picture")) )
				O.Kind = O_PICTURE;
			if ( O.Kind == O_KINDS )
			{
				Why = FString::Printf(TEXT("Line %i: there is no //@%ls"), Line, *Kind);
				return 0;
			}
			if ( ++Lines > MAX_OPTS || S.Opts.Num() >= MAX_ALL )
			{
				Why = FString::Printf(TEXT("Line %i: more than %i settings"), Line, (INT)MAX_OPTS);
				return 0;
			}
			if ( O.Kind == O_SECTION || O.Kind == O_TEXT )
			{
				O.Label = *C == '"' ? Token(C) : FString(C);
				S.Opts.AddItem(O);
				continue;
			}
			O.Name = Token(C);
			for ( INT i = 0; i < Max(O.Name.Len(), 1); i++ )
				if ( O.Kind == O_REPLACE || O.Kind == O_MESH ? !O.Name.Len() || (*O.Name)[i] == ';' || i > 200 : !Is((*O.Name)[i], i == 0) || i > 40 )
				{
					Why = FString::Printf(TEXT("Line %i: a setting needs a name of letters and numbers"), Line);
					return 0;
				}
			for ( INT i = 0; i < S.Opts.Num(); i++ )
				if ( S.Opts(i).Name == O.Name )
				{
					Why = FString::Printf(TEXT("Line %i: there is a %ls already"), Line, *O.Name);
					return 0;
				}
			if ( O.Kind == O_PICTURE && ++Pics > MAX_PICS )
			{
				Why = FString::Printf(TEXT("Line %i: more than %i pictures"), Line, (INT)MAX_PICS);
				return 0;
			}
			O.Label = O.Name;
			if ( O.Kind == O_NUMBER )
			{
				O.Min = -1000000.0f;
				O.Max = 1000000.0f;
			}
			// = its default: up to the first word with a = of its own
			FString Def;
			while ( *C == ' ' )
				C++;
			if ( *C == '=' )
			{
				C++;
				for ( ;; )
				{
					const TCHAR* Back = C;
					UBOOL Quoted;
					const FString W = Token(C, &Quoted);
					while ( *C == ' ' )
						C++;
					if ( !Quoted && (!W.Len() || *C == '=') && Def.Len() )
					{
						C = Back;
						break;
					}
					if ( !W.Len() && !Quoted )
						break;
					Def = Def + (Def.Len() ? TEXT(" ") : TEXT("")) + W;
				}
			}
			// the rest: what=value
			for ( ;; )
			{
				const FString What = Token(C);
				while ( *C == ' ' )
					C++;
				if ( !What.Len() && *C != '=' )
					break;
				if ( *C != '=' )
					continue;
				C++;
				const FString V = Token(C);
				if      ( !appStricmp(*What, TEXT("min")) )   O.Min = appAtof(*V);
				else if ( !appStricmp(*What, TEXT("max")) )   O.Max = appAtof(*V);
				else if ( !appStricmp(*What, TEXT("step")) )  O.Step = Max(appAtof(*V), 0.0f);
				else if ( !appStricmp(*What, TEXT("label")) ) O.Label = V;
				else if ( !appStricmp(*What, TEXT("help")) )  O.Help = V;
				else if ( !appStricmp(*What, TEXT("items")) ) O.Items = V;
				else if ( !appStricmp(*What, TEXT("when")) )  O.When = V;
			}
			if ( O.Max < O.Min )
				Exchange(O.Min, O.Max);
			Value(O, Def, 1);
			if ( O.Kind == O_REPLACE || O.Kind == O_MESH )
			{
				S.Opts.AddItem(O);
				continue;
			}
			// (a list of this name says what the shader covers)
			if ( O.Kind == O_LIST && O.Name == TEXT("mmCovers") )
				S.Covers = S.Opts.Num();
			static const TCHAR* const Type[O_KINDS] =
				{ TEXT("float"), TEXT("float"), TEXT("bool"), TEXT("int"), TEXT("vec3"), TEXT("float"), TEXT("sampler2D"), TEXT(""), TEXT(""), TEXT(""), TEXT("") };
			Decl += FString::Printf(TEXT("#line %i\nuniform %ls %ls;\n"), Line, Type[O.Kind], *O.Name);
			if ( O.Kind == O_PICTURE )
				Decl += FString::Printf(TEXT("uniform vec2 %lsSize;\n"), *O.Name);
			S.Opts.AddItem(O);
		}
		return 1;
	}

	// The settings as they are asked for (Values: "name=value;name=value"), the
	// others as the file has them.
	static void Apply(FSlot& S)
	{
		for ( INT i = 0; i < S.Opts.Num(); i++ )
		{
			FOpt& O = S.Opts(i);
			O.V[0] = O.Def[0];
			O.V[1] = O.Def[1];
			O.V[2] = O.Def[2];
			O.File = O.FileDef;
			if ( !O.Name.Len() )
				continue;
			const FString Key = O.Name + TEXT("=");
			for ( const TCHAR* C = *S.Values; *C; )
			{
				const TCHAR* E = C;
				while ( *E && *E != ';' )
					E++;
				if ( !appStrncmp(C, *Key, Key.Len()) )
				{
					Value(O, FString(C + Key.Len()).Left(E - C - Key.Len()), 0);
					break;
				}
				C = *E ? E + 1 : E;
			}
		}
	}

	// A picture of the folder's onto the card. One that is not there or cannot
	// be read is white, and Say says so.
	static void Picture(FOpt& O)
	{
		FreePicture(O);
		O.Loaded = O.File;
		TArray<BYTE> Out;
		INT W = 0, H = 0;
		float* PF = nullptr;
		if ( O.File.Len() )
		{
			const FString Path = Folder() + PATH_SEPARATOR + O.File;
			TArray<BYTE> File;
			unsigned char* PB = nullptr;
			const char* K = "";
			char Err[160];
			O.Stamp = NameOk(O.File, 1) ? GFileManager->GetGlobalTime(*Path) : 0;
			O.Size = NameOk(O.File, 1) ? GFileManager->FileSize(*Path) : -1;
			if ( !NameOk(O.File, 1) )
				O.Say = O.File + TEXT(": not a picture of the CustomShaders folder");
			else if ( O.Size < 0 )
				O.Say = O.File + TEXT(": no such file");
			else if ( O.Size > MAX_PIC_FILE || !appLoadFileToArray(File, *Path) )
				O.Say = O.File + TEXT(": too large, or not readable");
			else if ( !MMSkyDecode(&File(0), (size_t)File.Num(), W, H, PF, PB, K, Err, sizeof(Err)) )
				O.Say = O.File + TEXT(": ") + appFromAnsi(Err);
			else if ( W < 1 || H < 1 || W > FOpenGLBase::MaxTextureSize || H > FOpenGLBase::MaxTextureSize )
				O.Say = FString::Printf(TEXT("%ls: %ix%i is too large"), *O.File, W, H);
			else
			{
				// (the lowest row first, so that up in the picture is up in uv)
				const INT Row = W * (PF ? 16 : 4);
				Out.Add(Row * H);
				for ( INT y = 0; y < H; y++ )
					appMemcpy(&Out((H - 1 - y) * Row), PF ? (BYTE*)PF + y * Row : (BYTE*)PB + y * Row, Row);
			}
			MMSkyFree(PF, PB);
		}
		const UBOOL Light = PF != nullptr && Out.Num();
		if ( !Out.Num() )
		{
			W = H = 1;
			Out.Add(4);
			appMemset(&Out(0), 255, 4);
		}
		O.W = W;
		O.H = H;
		FOpenGLBase::glGenTextures(1, &O.Tex);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, O.Tex);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, Light ? GL_RGBA16F : GL_RGBA8, W, H, 0, GL_RGBA, Light ? GL_FLOAT : GL_UNSIGNED_BYTE, &Out(0));
		FOpenGLBase::glGenerateMipmap(GL_TEXTURE_2D);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		debugf(TEXT("MMOpenGL: custom shader picture %ls"), O.Say.Len() ? *O.Say : O.File.Len() ? *FString::Printf(TEXT("%ls, %ix%i"), *O.File, W, H) : TEXT("none"));
	}

	// Where the file is that a setting names, looked for when it is another name, and now
	// and then (bLook); and, of a picture, when it was saved. All that in one text: when
	// that is another one, the file is to be taken again.
	static const FString& Settled(FOpt& O, UBOOL bLook)
	{
		if ( O.Loaded == O.File && O.Path.Len() && !bLook )
			return O.Path;
		const FString Path = PathOf(O.File);
		if ( O.Loaded != O.File || Path != O.Path || (MMIsPicture(Path) && Newer(Path, O.Stamp, O.Size)) )
		{
			O.Loaded = O.File;
			O.Path = Path;
			O.Stamp = MMIsPicture(Path) ? GFileManager->GetGlobalTime(*Path) : 0;
			O.Size = MMIsPicture(Path) ? GFileManager->FileSize(*Path) : 0;
		}
		return O.Path;
	}

	static FString Dated(FOpt& O, UBOOL bLook)
	{
		const FString& Path = Settled(O, bLook);
		return FString::Printf(TEXT("%ls %i %i"), *Path, (INT)(O.Stamp & 0x7FFFFFFF), O.Size);
	}

	// How many sections of a block there are: the setting of that name.
	static INT CountOf(const FSlot& S, const FString& Name)
	{
		for ( INT i = 0; i < S.Opts.Num(); i++ )
			if ( S.Opts(i).Kind == O_MORE && S.Opts(i).Name == Name )
				return appRound(S.Opts(i).V[0]);
		return 0;
	}

	static FString Swapped;      // what has been told, in one text

	static void SwapsClear()
	{
		Swapped = TEXT("");
		if ( GMMSwaps )
			MMSwapsClear();
		if ( GMMMeshSwaps )
			MMMeshesClear();
	}

	// The textures and the meshes the shaders that are on replace, told to
	// MM_Swaps.cpp and MM_Meshes.cpp when that changes: the top one's first, which
	// count before the others.
	static void Swaps(UBOOL bLook)
	{
		// (Slot: the first of a mesh's texture slots, if they are to have something else)
		struct FPair { FString What; FOpt* As; FOpt* Slot; UBOOL Mesh, Player; };
		TArray<FPair> All;
		FString Now;
		INT R[SLOTS];
		const INT Num = Rows(R);
		for ( INT n = 0; n < Num; n++ )
		{
			FSlot& S = Slot[R[n]];
			INT Nth = 0, Most = 0;   // which section of its block, and how many there are
			for ( INT k = 0; k < S.Opts.Num(); k++ )
			{
				FOpt* O = &S.Opts(k);
				if ( O->Kind == O_SECTION )
				{
					Nth = O->Items.Len() ? Nth + 1 : 0;
					Most = O->Items.Len() ? CountOf(S, O->Items) : 0;
					continue;
				}
				FPair P;
				P.Slot = nullptr;
				P.Player = 0;
				P.Mesh = O->Kind == O_MESH || O->Kind == O_MESHNAME;
				if ( O->Kind == O_REPLACE || O->Kind == O_MESH )
				{
					P.What = O->Name;
					P.As = O;
				}
				else if ( O->Kind == O_SKINNAME || O->Kind == O_MESHNAME )
				{
					// of a block: what is replaced, and behind it what with (see Block)
					P.What = O->File;
					P.As = O + 1;
					if ( P.Mesh )
					{
						P.Player = O[-1].V[0] > 0.5f;
						for ( INT i = 0; i < MESHSLOTS && O[2].V[0] > 0.5f; i++ )
							if ( O[3 + i].File.Len() )
								P.Slot = O + 3;
					}
					k += P.Mesh ? 2 + MESHSLOTS : 1;
				}
				else
					continue;
				P.As->Say = TEXT("");
				for ( INT i = 0; P.Mesh && O->Kind == O_MESHNAME && i < MESHSLOTS; i++ )
					O[3 + i].Say = TEXT("");
				if ( Nth > Most || !P.What.Len() || (!P.As->File.Len() && !P.Slot) )
					continue;
				Now += FString::Printf(TEXT("%i %i %ls="), P.Mesh, P.Player, *P.What);
				Now += P.Mesh ? P.As->File : Dated(*P.As, bLook);
				for ( INT i = 0; P.Slot && i < MESHSLOTS; i++ )
					Now += FString(TEXT(",")) + (P.Slot[i].File.Len() ? Dated(P.Slot[i], bLook) : FString());
				Now += TEXT(";");
				All.AddItem(P);
			}
		}
		const UBOOL Anew = Now != Swapped;
		if ( Anew )
		{
			SwapsClear();
			Swapped = Now;
			for ( INT i = 0; i < All.Num(); i++ )
			{
				FPair& P = All(i);
				if ( P.Mesh )
				{
					UTexture* Stand[MESHSLOTS] = {};
					for ( INT k = 0; P.Slot && k < MESHSLOTS; k++ )
						if ( P.Slot[k].File.Len() )
							Stand[k] = MMSwapStand(P.Slot[k].Path, P.Slot[k].Why);
					MMMeshAdd(P.What, P.As->File, P.Player, Stand);
					continue;
				}
				P.As->Why = MMSwapAdd(P.What, P.As->Path);
				debugf(TEXT("MMOpenGL: custom shader texture %ls: %ls %ls"), *P.What, *P.As->File, *P.As->Why);
			}
		}
		if ( GMMSwaps )
			MMSwapsFrame();
		if ( GMMMeshSwaps )
			MMMeshesFrame(LevelOf);
		for ( INT i = 0, n = 0; i < All.Num(); i++ )
		{
			FPair& P = All(i);
			if ( P.Mesh )
				P.As->Say = MMMeshSay(n++);
			else if ( P.As->Why.Len() )
				P.As->Say = P.As->File + TEXT(": ") + P.As->Why;
			for ( INT k = 0; P.Slot && k < MESHSLOTS; k++ )
				if ( P.Slot[k].File.Len() && P.Slot[k].Why.Len() )
					P.Slot[k].Say = P.Slot[k].File + TEXT(": ") + P.Slot[k].Why;
		}
	}

	// The wireframe of this pass's picture, the top one's if there are several.
	static void Wires(const INT* R, INT Num)
	{
		for ( INT n = 0; n < Num; n++ )
			if ( Slot[R[n]].Wires() && InPass(R[n]) )
			{
				FMMWire W;
				Wiring(Slot[R[n]], W);
				MMWireAs(&W);
				MMActorHookInstall();
				return;
			}
	}

	// The sky the shaders that are on ask for, told to MM_Sky.cpp: the upper one's.
	static void Skies(UBOOL bLook)
	{
		FMMSky K;
		UBOOL Has = 0;
		INT R[SLOTS];
		const INT Num = Rows(R);
		for ( INT n = 0; n < Num; n++ )
		{
			FSlot& S = Slot[R[n]];
			if ( S.Sky < 0 )
				continue;
			FOpt* O = &S.Opts(S.Sky);
			O->Say = TEXT("");
			if ( Has )
				continue;
			Has = 1;
			K.Stamp = 0;
			K.Size = 0;
			if ( O->File.Len() )
			{
				K.File = Settled(*O, bLook);
				K.Stamp = O->Stamp;
				K.Size = O->Size;
				if ( *MMSkySay() )
					O->Say = O->File + TEXT(": ") + MMSkySay();
			}
			K.Exposure = O[1].V[0];
			K.Contrast = O[2].V[0];
			K.Saturation = O[3].V[0];
			K.Rotation = O[4].V[0];
			K.Rolloff = O[5].V[0];
			for ( INT c = 0; c < 3; c++ )
				K.Tint[c] = O[6].V[c] / 255.0f;
		}
		MMSkySet(Has ? &K : nullptr);
	}

	// The compiler's first complaint, in one line: "Line 12: ..." where it says
	// which in one of the ways they have, "0:12(5): error: ...", "0(12) : error
	// C1503: ..." or "ERROR: 0:12: ...".
	static FString FirstLine(const ANSICHAR* Log)
	{
		FString S;
		const ANSICHAR* At = Log;
		if ( strncmp(At, "ERROR: ", 7) == 0 )
			At += 7;
		if ( At[0] == '0' && (At[1] == ':' || At[1] == '(') && At[2] >= '0' && At[2] <= '9' )
		{
			S = FString::Printf(TEXT("Line %i: "), atoi(At + 2));
			At += 2;
			while ( (*At >= '0' && *At <= '9') || (*At && strchr("():, ", *At)) )
				At++;
			if ( strncmp(At, "error", 5) == 0 )
			{
				At += 5;
				while ( *At && *At != ':' && *At != '\n' )
					At++;
				while ( *At == ':' || *At == ' ' )
					At++;
			}
			Log = At;
		}
		for ( const ANSICHAR* C = Log; *C && S.Len() < 160; C++ )
		{
			if ( *C == '\n' || *C == '\r' )
			{
				if ( S.Len() > 10 )
					break;
				continue;
			}
			TCHAR One[2] = { *C == '|' ? (TCHAR)'/' : (TCHAR)(BYTE)*C, 0 };
			S += One;
		}
		return S.Len() ? S : FString(TEXT("the graphics card's compiler refuses it"));
	}

	static GLuint Compile(GLenum Type, const ANSICHAR* const* Src, INT Num, FString& Why)
	{
		const GLuint S = FOpenGLBase::glCreateShader(Type);
		FOpenGLBase::glShaderSource(S, Num, (const GLchar**)Src, nullptr);
		FOpenGLBase::glCompileShader(S);
		GLint Ok = 0;
		FOpenGLBase::glGetShaderiv(S, GL_COMPILE_STATUS, &Ok);
		if ( Ok )
			return S;
		static ANSICHAR Log[4096];
		Log[0] = 0;
		FOpenGLBase::glGetShaderInfoLog(S, ARRAY_COUNT(Log) - 1, nullptr, Log);
		Why = FirstLine(Log);
		debugf(TEXT("MMOpenGL: custom shader: %ls"), appFromAnsi(Log));
		FOpenGLBase::glDeleteShader(S);
		return 0;
	}

	// Has its file been saved again since it was read?
	static UBOOL Saved(const FSlot& S)
	{
		return NameOk(S.File) && Newer(Folder() + PATH_SEPARATOR + S.File, S.Stamp, S.Size);
	}

	// The file read, for its settings, and built (Make). What is wrong goes into Say.
	static void Read(FSlot& S, INT Nr, UBOOL Make)
	{
		const FString Path = Folder() + PATH_SEPARATOR + S.File;
		if ( S.Built != S.File && S.Sky >= 0 )
			MMSkyDrop();
		FreeProg(S);
		S.Built = S.File;
		S.Made = Make;
		S.Pictures = 0;
		S.Opts.Empty();
		S.Title = S.Tests = TEXT("");
		S.Shot = S.Paints = S.Whose = 0;
		S.Covers = S.Shake = S.Sky = S.Bloom = S.Wire = -1;
		if ( !NameOk(S.File) )
		{
			S.Say = TEXT("not a .glsl file of the CustomShaders folder");
			return;
		}
		S.Stamp = GFileManager->GetGlobalTime(*Path);
		S.Size = GFileManager->FileSize(*Path);
		if ( S.Size < 0 )
		{
			S.Say = TEXT("no such file");
			return;
		}
		TArray<BYTE> File;
		if ( S.Size > MAX_FILE || !appLoadFileToArray(File, *Path) )
		{
			S.Say = S.Size > MAX_FILE ? TEXT("the file is too large") : TEXT("the file cannot be read");
			return;
		}
		// as text: no byte order mark, and no #version of its own
		TArray<ANSICHAR> Text;
		INT From = File.Num() > 2 && File(0) == 0xEF && File(1) == 0xBB && File(2) == 0xBF ? 3 : 0;
		for ( INT i = From; i < File.Num(); i++ )
			Text.AddItem(File(i) ? (ANSICHAR)File(i) : ' ');
		Text.AddItem(0);
		for ( ANSICHAR* V = strstr(&Text(0), "#version"); V; V = strstr(V, "#version") )
			V[0] = V[1] = '/';
		S.Paints = Has(Text, "mainImage");
		if ( !S.Paints && !Has(Text, "//@replace") && !Has(Text, "//@textures") && !Has(Text, "//@mesh") && !Has(Text, "//@shake") && !Has(Text, "//@sky") && !Has(Text, "//@bloom") && !Has(Text, "//@wire") )
		{
			S.Say = TEXT("it has no mainImage function");
			return;
		}
		S.Depth = Has(Text, "mmDepth") || Has(Text, "mmWorld") || Has(Text, "mmWeapon") || Has(Text, "mm_Dep");
		S.Shot = Has(Text, "mmShot") || Has(Text, "mmHit");
		S.Whose = Has(Text, "mmHitWatched");
		S.Game = S.Shot || Has(Text, "mmPlayer");
		FString Why, Decl;
		if ( !Options(S, Text, Decl, Why) )
		{
			S.Say = Why;
			debugf(TEXT("MMOpenGL: custom shader %i: %ls not built - %ls"), Nr + 1, *S.File, *Why);
			return;
		}
		if ( !S.Paints || !Make )
		{
			// (nothing for the picture, only for what is drawn into it: there is no more to it)
			Apply(S);
			if ( Make )
				debugf(TEXT("MMOpenGL: custom shader %i: %ls read"), Nr + 1, *S.File);
			return;
		}
		Decl += TEXT("#line 1\n");
		TArray<ANSICHAR> Own;
		for ( const TCHAR* C = *Decl; *C; C++ )
			Own.AddItem((ANSICHAR)*C);
		Own.AddItem(0);
		const ANSICHAR* Src[4] = { Head, &Own(0), &Text(0), Tail };
		const GLuint V = Compile(GL_VERTEX_SHADER, &VS, 1, Why);
		const GLuint F = V ? Compile(GL_FRAGMENT_SHADER, Src, 4, Why) : 0;
		if ( F )
		{
			S.Prog = FOpenGLBase::glCreateProgram();
			FOpenGLBase::glAttachShader(S.Prog, V);
			FOpenGLBase::glAttachShader(S.Prog, F);
			FOpenGLBase::glLinkProgram(S.Prog);
			GLint Ok = 0;
			FOpenGLBase::glGetProgramiv(S.Prog, GL_LINK_STATUS, &Ok);
			if ( !Ok )
			{
				static ANSICHAR Log[4096];
				Log[0] = 0;
				FOpenGLBase::glGetProgramInfoLog(S.Prog, ARRAY_COUNT(Log) - 1, nullptr, Log);
				Why = FirstLine(Log);
				debugf(TEXT("MMOpenGL: custom shader: %ls"), appFromAnsi(Log));
				FOpenGLBase::glDeleteProgram(S.Prog);
				S.Prog = 0;
			}
		}
		if ( V ) FOpenGLBase::glDeleteShader(V);
		if ( F ) FOpenGLBase::glDeleteShader(F);
		if ( S.Prog )
		{
			for ( INT i = 0; i < UNIFORMS; i++ )
				S.U[i] = FOpenGLBase::glGetUniformLocation(S.Prog, UName[i]);
			for ( INT i = 0; i < S.Opts.Num(); i++ )
			{
				FOpt& O = S.Opts(i);
				if ( O.Name.Len() && O.Kind != O_REPLACE && O.Kind != O_MESH && !O.Own )
					O.U = FOpenGLBase::glGetUniformLocation(S.Prog, appToAnsi(*O.Name));
				if ( O.Kind == O_PICTURE )
					O.USize = FOpenGLBase::glGetUniformLocation(S.Prog, appToAnsi(*(O.Name + TEXT("Size"))));
			}
			Apply(S);
		}
		else
			S.Say = Why;
		debugf(TEXT("MMOpenGL: custom shader %i: %ls %ls"), Nr + 1, *S.File, S.Prog ? TEXT("built") : *(FString(TEXT("not built - ")) + S.Say));
	}

	static GLuint Texture(GLint Format, GLenum Fmt, GLenum Type, GLint Filter, INT W, INT H)
	{
		GLuint T = 0;
		FOpenGLBase::glGenTextures(1, &T);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, T);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, Format, W, H, 0, Fmt, Type, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, Filter);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, Filter);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		return T;
	}

	//-------------------------------------------------------------------------
	// The game.

	// What a projectile, or the effect a hit leaves, is, by its class or the
	// nearest one above it that is listed; ReadMe.txt has the numbers. -1: not
	// told of.
	struct FKind { const TCHAR* Name; INT Kind; };
	static const FKind ShotKinds[] =
	{
		{ TEXT("RocketMk2"), 1 }, { TEXT("UT_Grenade"), 2 }, { TEXT("flakslug"), 3 }, { TEXT("UTChunk"), 4 }, { TEXT("ShockProj"), 5 },
		{ TEXT("Razor2"), 6 }, { TEXT("UT_BioGel"), 7 }, { TEXT("PlasmaSphere"), 8 }, { TEXT("WarShell"), 9 }, { TEXT("TranslocatorTarget"), 10 },
		{ TEXT("UT_ShellCase"), -1 }, { TEXT("ShellCase"), -1 }, { TEXT("MTracer"), -1 }, { TEXT("PBolt"), -1 }, { TEXT("Projectile"), 0 },
	};
	static const FKind HitKinds[] =
	{
		{ TEXT("UT_SpriteBallChild"), -1 }, { TEXT("SuperShockExplo"), -1 }, { TEXT("UT_SpriteBallExplosion"), 1 },
		{ TEXT("UT_FlameExplosion"), 3 }, { TEXT("FlameExplosion"), 3 }, { TEXT("RipperPulse"), 6 }, { TEXT("UT_GreenGelPuff"), 7 },
		{ TEXT("ShockWave"), 9 }, { TEXT("UT_RingExplosion4"), -1 }, { TEXT("UT_ComboRing"), 11 }, { TEXT("UT_SuperRing2"), 12 },
		{ TEXT("UT_SuperRing"), -1 }, { TEXT("UT_RingExplosion5"), 13 }, { TEXT("UT_RingExplosion"), 5 },
		{ TEXT("UT_HeavyWallHitEffect"), 15 }, { TEXT("UT_WallHit"), 14 },
	};
	static INT KindOf(UClass* C, const FKind* K, INT Num)
	{
		for ( ; C; C = C->GetSuperClass() )
			for ( INT i = 0; i < Num; i++ )
				if ( !appStricmp(C->GetName(), K[i].Name) )
					return K[i].Kind;
		return -1;
	}

	// The same for a class looked up before: there are few of them, and many
	// actors.
	static INT Kinds(UClass* C, UBOOL Hit)
	{
		struct FSeen { UClass* C; FName Name; INT Kind; };
		static FSeen Seen[2][1024];
		FSeen& S = Seen[Hit][((size_t)C >> 6) & 1023];
		if ( S.C != C || S.Name != C->GetFName() )
		{
			S.C = C;
			S.Name = C->GetFName();
			S.Kind = Hit ? KindOf(C, HitKinds, ARRAY_COUNT(HitKinds)) : KindOf(C, ShotKinds, ARRAY_COUNT(ShotKinds));
		}
		return S.Kind;
	}

	// The Num nearest to Eye of what At gives a place for, their numbers in Out.
	template<class T> static INT Nearest(const T* List, INT Num, const FVector& Eye, INT* Out, INT Max)
	{
		static FLOAT D[MAX_SHOTS > MAX_HITS ? MAX_SHOTS : MAX_HITS];
		INT n = 0;
		for ( INT i = 0; i < Num; i++ )
		{
			const FLOAT Dist = (List[i].At - Eye).SizeSquared();
			INT k = n < Max ? n : Max - 1;
			if ( n == Max && Dist >= D[k] )
				continue;
			for ( ; k > 0 && D[k - 1] > Dist; k-- )
			{
				D[k] = D[k - 1];
				Out[k] = Out[k - 1];
			}
			D[k] = Dist;
			Out[k] = i;
			if ( n < Max )
				n++;
		}
		return n;
	}

	// Once a frame: how much time has gone by. The game's stands while the level
	// is paused; the demo's own as well, but goes on with the world when that
	// runs on after the demo's end (World float).
	static void Clocks(UViewport* V)
	{
		ULevel* L = V->Actor->XLevel;
		const DOUBLE T = L->TimeSeconds.GetDouble(), Film = MMFilmTime(), D = GMMInDemo ? MMDemoNow(L) : T;
		const DOUBLE Gone = T - LevelWas;
		Moved = L != LevelOf || LevelWas < 0.0 || Gone < -0.001 || Gone > 1.5;
		Paused = L->GetLevelInfo()->Pauser.Len() > 0;
		Went[CLOCK_GAME] = Moved || Paused ? 0.0 : Max(Gone, 0.0);
		Went[CLOCK_FILM] = L != LevelOf ? 0.0 : Max(Film - Clock[CLOCK_FILM], 0.0);
		Clock[CLOCK_GAME] += Went[CLOCK_GAME];
		Clock[CLOCK_FILM] = Film;
		if ( Moved || Abs(D - DemoWas) > 0.0000001 )
			DemoT = D;
		else
			DemoT += Went[CLOCK_GAME];
		DemoWas = D;
		LevelWas = T;
		LevelOf = L;
	}

	// How long what the user sets off (a button, a test shot) has gone on: by the
	// shader's clock, and in a pause by the film's, or nothing would come of it.
	static DOUBLE Step(const FSlot& S)
	{
		return Went[Paused ? CLOCK_FILM : S.Clock()];
	}

	// How old an actor is, going by its class's LifeSpan: at most Most.
	static DOUBLE AgeOf(AActor* A, DOUBLE Most)
	{
		const FLOAT Life = ((AActor*)A->GetClass()->GetDefaultObject())->LifeSpan;
		return Life > 0.0f && A->LifeSpan > 0.0f && A->LifeSpan < Life ? Min<DOUBLE>(Life - A->LifeSpan, Most) : 0.0;
	}

	// The player who is watched, or whose shot is; null: a free camera.
	static const APlayerReplicationInfo* WatchedPlayer(UViewport* V)
	{
		const AActor* A = MMWatched(V);
		const APawn* P = !A ? nullptr : A->IsA(APawn::StaticClass()) ? (APawn*)A : A->Instigator;
		return P ? P->PlayerReplicationInfo : nullptr;
	}

	static void Gather(UViewport* V)
	{
		ULevel* L = V->Actor->XLevel;
		Watched = WatchedPlayer(V);
		// Somewhere else in the demo: nothing of before is told of. What is there
		// already has been there for a while.
		if ( Moved )
			NumShots = NumHits = 0;
		const DOUBLE Most = Moved ? 10.0 : Went[CLOCK_GAME];
		for ( INT i = 0; i < NumShots; i++ )
			Shots[i].Seen = 0;
		INT Men = 0;
		for ( INT n = 0; n < L->Actors.Num(); n++ )
		{
			AActor* Ac = L->Actors(n);
			if ( !Ac || Ac->bDeleteMe || Ac->bHidden )
				continue;
			if ( Ac->IsA(AProjectile::StaticClass()) )
			{
				const INT K = Kinds(Ac->GetClass(), 0);
				if ( K < 0 )
					continue;
				INT i = 0;
				while ( i < NumShots && (Shots[i].Of != Ac || Shots[i].Name != Ac->GetFName() || Shots[i].bGone) )
					i++;
				if ( i == NumShots )
				{
					if ( NumShots == MAX_SHOTS )
						continue;
					NumShots++;
					const DOUBLE Age = AgeOf(Ac, Most);
					Shots[i].Of = Ac;
					Shots[i].Name = Ac->GetFName();
					Shots[i].Kind = K;
					Shots[i].From = Moved && Ac->Physics == PHYS_Projectile ? Ac->Location - Ac->Velocity * (FLOAT)Age : Ac->Location;
					for ( INT c = 0; c < 2; c++ )
						Shots[i].Born[c] = Clock[c] - Age;
					Shots[i].bGone = 0;
					Shots[i].By = nullptr;
				}
				if ( !Shots[i].By && Ac->Instigator )
					Shots[i].By = Ac->Instigator->PlayerReplicationInfo;
				Shots[i].At = Ac->Location;
				Shots[i].Vel = Ac->Velocity;
				Shots[i].Seen = 1;
			}
			else if ( Ac->IsA(APawn::StaticClass()) )
			{
				APawn* P = (APawn*)Ac;
				if ( Men == OUT_MEN || !P->PlayerReplicationInfo || P->PlayerReplicationInfo->bIsSpectator || P->Health <= 0 || !P->Mesh )
					continue;
				const UBOOL Eyes = (V->Actor->ViewTarget ? V->Actor->ViewTarget : V->Actor) == P && !V->Actor->bBehindView;
				const INT Team = P->PlayerReplicationInfo->Team < 4 ? P->PlayerReplicationInfo->Team + 1 : 0;
				OutP[Men * 2] = FPlane(P->Location.X, P->Location.Y, P->Location.Z, (FLOAT)(Team + (Eyes ? 8 : 0) + (P->PlayerReplicationInfo == Watched ? 16 : 0)));
				OutP[Men * 2 + 1] = FPlane(P->Velocity.X, P->Velocity.Y, P->Velocity.Z, (FLOAT)P->Health);
				Men++;
			}
			else if ( Ac->LifeSpan > 0.0f && !Ac->bStatic )
			{
				const INT K = Kinds(Ac->GetClass(), 1);
				if ( K < 0 )
					continue;
				INT i = 0;
				while ( i < NumHits && (Hits[i].Of != Ac || Hits[i].Name != Ac->GetFName()) )
					i++;
				if ( i < NumHits || NumHits == MAX_HITS )
					continue;
				NumHits++;
				const DOUBLE Age = AgeOf(Ac, Most);
				Hits[i].Of = Ac;
				Hits[i].Name = Ac->GetFName();
				Hits[i].Kind = K;
				Hits[i].At = Ac->Location;
				Hits[i].Dir = Ac->Rotation.Vector();
				Hits[i].By = Ac->Instigator && Ac->Instigator->PlayerReplicationInfo ? Ac->Instigator->PlayerReplicationInfo : MMWhose(L, K, Ac->Location);
				for ( INT c = 0; c < 2; c++ )
					Hits[i].Born[c] = Clock[c] - Age;
			}
		}
		// (the pointers of those that are gone are only ever compared)
		for ( INT i = NumShots - 1; i >= 0; i-- )
		{
			FShot& S = Shots[i];
			if ( !S.Seen && !S.bGone )
			{
				S.bGone = 1;
				S.Gone[0] = Clock[0];
				S.Gone[1] = Clock[1];
			}
			if ( S.bGone && Clock[0] - S.Gone[0] > KEEP && Clock[1] - S.Gone[1] > KEEP )
				Shots[i] = Shots[--NumShots];
		}
		for ( INT i = NumHits - 1; i >= 0; i-- )
			if ( Clock[0] - Hits[i].Born[0] > KEEP && Clock[1] - Hits[i].Born[1] > KEEP )
				Hits[i] = Hits[--NumHits];
		OutNum[2] = Men;
	}

	// The shots TEST has: what flies (0: nothing), what it leaves, how fast.
	struct FTestKind { const TCHAR* Name; const TCHAR* Word; INT Shot, Hit; FLOAT Speed; };
	static const FTestKind TestKinds[] =
	{
		{ TEXT("Rocket"), TEXT("rocket"), 1, 1, 900.0f }, { TEXT("Grenade"), TEXT("grenade"), 2, 1, 700.0f }, { TEXT("Flak ball"), TEXT("flak"), 3, 3, 1200.0f },
		{ TEXT("Shock ball"), TEXT("ball"), 5, 5, 1000.0f }, { TEXT("Shock combo"), TEXT("combo"), 5, 11, 1000.0f }, { TEXT("Shock beam"), TEXT("beam"), 0, 13, 0.0f },
		{ TEXT("Ripper blade"), TEXT("ripper"), 6, 6, 1300.0f }, { TEXT("Bio"), TEXT("bio"), 7, 7, 800.0f }, { TEXT("Pulse ball"), TEXT("pulse"), 8, 13, 1450.0f },
		{ TEXT("Bullet"), TEXT("bullet"), 0, 14, 0.0f }, { TEXT("Sniper rifle"), TEXT("sniper"), 0, 15, 0.0f }, { TEXT("Instagib"), TEXT("instagib"), 0, 12, 0.0f },
		{ TEXT("Redeemer"), TEXT("redeemer"), 9, 9, 600.0f },
	};

	// Those a shader has a use for: the file's //@test, or all of them.
	static FString TestsOf(const FSlot& S)
	{
		FString All;
		if ( !S.Shot && !S.Tests.Len() && S.Shake < 0 )
			return All;
		for ( INT i = 0; i < ARRAY_COUNT(TestKinds); i++ )
			if ( !S.Tests.Len() || S.Tests.Caps().InStr(FString(TestKinds[i].Word).Caps()) >= 0 )
				All = All + (All.Len() ? TEXT("|") : TEXT("")) + TestKinds[i].Name;
		return All;
	}

	// A made-up shot out of the view, onto what is in front of it.
	static UBOOL Fire(FSlot& S, UViewport* V, const TCHAR* Name)
	{
		INT k = 0;
		while ( k < ARRAY_COUNT(TestKinds) && appStricmp(TestKinds[k].Name, Name) && appStricmp(TestKinds[k].Word, Name) )
			k++;
		if ( k == ARRAY_COUNT(TestKinds) || !View )
			return 0;
		const FTestKind& K = TestKinds[k];
		FTest& T = S.Test;
		// out in front, where all of it can be seen, or the wall before that
		FCheckResult Hit(1.0f);
		const FVector End = Cam.Origin + Cam.ZAxis * 500.0f;
		const UBOOL Clear = V->Actor->XLevel->SingleLineCheck(Hit, V->Actor, End, Cam.Origin, TRACE_Level | TRACE_Movers);
		T.On = 1;
		T.Shot = K.Shot;
		T.Hit = K.Hit;
		T.From = Cam.Origin + Cam.ZAxis * 20.0f + Cam.XAxis * 10.0f + Cam.YAxis * 10.0f;
		T.To = Clear ? End : Hit.Location + Hit.Normal * 4.0f;
		T.Back = Clear ? -Cam.ZAxis : Hit.Normal;
		T.Fly = K.Speed > 0.0f ? (T.To - T.From).Size() / K.Speed : 0.0f;
		T.Age = 0.0;
		return 1;
	}

	// The shots and hits as this shader is told of them, by its clock.
	static void Tell(FSlot& S)
	{
		const INT c = S.Clock();
		const DOUBLE Now = Clock[c];
		INT Num = 0, Near[Max<INT>(OUT_SHOTS, OUT_HITS)];
		FTest& T = S.Test;
		if ( T.On && T.Age > T.Fly + KEEP )
			T.On = 0;
		if ( T.On && T.Shot )
		{
			const FVector Way = T.To - T.From;
			const FLOAT U = Min((FLOAT)T.Age / T.Fly, 1.0f);
			const FVector P = T.From + Way * U, Vel = Way / T.Fly;
			OutS[0] = FPlane(P.X, P.Y, P.Z, (FLOAT)(T.Shot + HIS));
			OutS[1] = FPlane(T.From.X, T.From.Y, T.From.Z, (FLOAT)T.Age);
			OutS[2] = FPlane(Vel.X, Vel.Y, Vel.Z, U < 1.0f ? 0.0f : Max((FLOAT)T.Age - T.Fly, 0.0001f));
			Num = 1;
		}
		INT n = Nearest(Shots, NumShots, Cam.Origin, Near, OUT_SHOTS);
		for ( INT k = 0; k < n && Num < OUT_SHOTS; k++ )
		{
			const FShot& O = Shots[Near[k]];
			const FLOAT Gone = O.bGone ? Max((FLOAT)(Now - O.Gone[c]), 0.0001f) : 0.0f;
			if ( Gone > KEEP )
				continue;
			OutS[Num * 3] = FPlane(O.At.X, O.At.Y, O.At.Z, (FLOAT)(O.Kind + (!Watched || O.By == Watched ? (INT)HIS : 0)));
			OutS[Num * 3 + 1] = FPlane(O.From.X, O.From.Y, O.From.Z, (FLOAT)(Now - O.Born[c]));
			OutS[Num * 3 + 2] = FPlane(O.Vel.X, O.Vel.Y, O.Vel.Z, Gone);
			Num++;
		}
		OutNum[0] = Num;
		Num = 0;
		if ( T.On && T.Age >= T.Fly )
		{
			OutH[0] = FPlane(T.To.X, T.To.Y, T.To.Z, (FLOAT)(T.Hit + HIS));
			OutH[1] = FPlane(T.Back.X, T.Back.Y, T.Back.Z, (FLOAT)T.Age - T.Fly);
			Num = 1;
		}
		n = Nearest(Hits, NumHits, Cam.Origin, Near, OUT_HITS);
		for ( INT k = 0; k < n && Num < OUT_HITS; k++ )
		{
			const FHit& H = Hits[Near[k]];
			const DOUBLE Age = Now - H.Born[c];
			if ( Age > KEEP )
				continue;
			OutH[Num * 2] = FPlane(H.At.X, H.At.Y, H.At.Z, (FLOAT)(H.Kind + (!Watched || H.By == Watched ? (INT)HIS : 0)));
			OutH[Num * 2 + 1] = FPlane(H.Dir.X, H.Dir.Y, H.Dir.Z, (FLOAT)Age);
			Num++;
		}
		OutNum[1] = Num;
	}

	// A line for the file, then one for each setting, what is in them apart by
	// tabs (SETTINGS):
	//   file: title, the test shots, the clock it asks for, its number in SERIAL,
	//         1 if time is anything to it
	//   setting: kind, name, label, help, value, the file's own value, min, max,
	//            step, items, when it is there, what is wrong
	// Shape: only what they are, whatever they are set to.
	static FString Describe(const FSlot& S, UBOOL Shape = 0)
	{
		FString All = FString::Printf(TEXT("%ls\t%ls\t%i\t%i\t%i\n"), *S.Title, *TestsOf(S), S.ClockFile, Shape ? 0 : S.Serial, S.Paints || S.Shake >= 0);
		for ( INT i = 0; i < S.Opts.Num(); i++ )
		{
			const FOpt& O = S.Opts(i);
			FString V[2];
			for ( INT k = Shape ? 1 : 0; k < 2; k++ )
			{
				const FLOAT* F = k ? O.Def : O.V;
				V[k] = Worded(O.Kind) ? (k ? O.FileDef : O.File)
					: O.Kind == O_COLOR ? FString::Printf(TEXT("%i %i %i"), appRound(F[0]), appRound(F[1]), appRound(F[2]))
					: FString::Printf(TEXT("%f"), F[0]);
			}
			All += FString::Printf(TEXT("%ls\t%ls\t%ls\t%ls\t%ls\t%ls\t"), OName[O.Kind], *O.Name, *O.Label, *O.Help, *V[0], *V[1]);
			All += FString::Printf(TEXT("%f\t%f\t%f\t%ls\t%ls\t%ls\n"), O.Min, O.Max, O.Step, *O.Items, *O.When, Shape ? TEXT("") : *O.Say);
		}
		return All;
	}

	// Read, and is there anything new for the one who shows its settings?
	static void Build(FSlot& S, INT Nr, UBOOL Make)
	{
		Read(S, Nr, Make);
		const FString Shape = S.File + TEXT("\n") + Describe(S, 1);
		if ( Shape != S.Shape )
		{
			S.Shape = Shape;
			S.Serial++;
		}
	}
}

// Lock: in a net game nothing is left of it. Elsewhere all is made ready that the
// picture needs: files read and built, what is replaced, and what has been shot.
void UOpenGLRenderDevice::MMShadersFrame()
{
	using namespace MMShaders;
	View = 0;
	HaveDepth = 0;
	GMMGun.Reach = 0.0f;
	const UBOOL bAllowed = Allowed(Viewport);
	if ( !bAllowed && (Anything() || GMMLook) )
	{
		Drop();
		debugf(TEXT("MMOpenGL: custom shaders dropped - neither a demo nor a game of your own"));
	}
	MMLookFrame();
	if ( bAllowed && (GMMLook || GMMMeshSwaps) )
		MMActorHookInstall();

	// Files saved again since, looked at twice a second or so, one at a time; not in a take.
	const UBOOL Take = MMTimeLockedFPS() > 0.0;
	if ( --Look < 0 )
		Look = SLOTS - 1;
	FSlot& Off = Slot[Look];
	if ( !Off.On && Off.Built.Len() )
	{
		// one that is off, but has been asked for its settings; or it is gone
		if ( !Off.File.Len() )
		{
			if ( Off.Sky >= 0 )
				MMSkyDrop();
			FreeProg(Off);
		}
		else if ( !Take && Off.Built == Off.File && Saved(Off) )
			Build(Off, Look, 0);
	}
	MMWireAs(nullptr);
	if ( !AnyOn() || GetContextType() != CONTEXTTYPE_GL3 || GIsEditor )
	{
		SwapsClear();
		MMShakeFrame(Viewport, nullptr, 0.0f, 0.0f, 0);
		MMSkySet(nullptr);
		return;
	}
	Clocks(Viewport);
	UBOOL Game = 0, Whose = 0, Gun = 0;
	const FSlot* Shaken = nullptr;
	INT R[SLOTS];
	const INT Num = Rows(R);
	for ( INT n = 0; n < Num; n++ )
	{
		FSlot& S = Slot[R[n]];
		const UBOOL Anew = S.Built != S.File || !S.Made, Looked = !Anew && !Take && Look == R[n];
		if ( Anew || (Looked && Saved(S)) )
			Build(S, R[n], 1);
		if ( S.Prog )
			// its pictures: another one picked, or the file saved again
			for ( INT k = 0; k < S.Opts.Num(); k++ )
			{
				FOpt& O = S.Opts(k);
				if ( O.Kind != O_PICTURE )
					continue;
				const FString Path = Folder() + PATH_SEPARATOR + O.File;
				if ( !O.Tex || O.Loaded != O.File || (Looked && O.File.Len() && NameOk(O.File, 1) && Newer(Path, O.Stamp, O.Size)) )
				{
					GLint Prev = 0;
					FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &Prev);
					Picture(O);
					FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)Prev);
				}
			}
		Game = Game || (S.Prog && S.Game);
		Whose = Whose || (S.Prog && S.Whose);
		Gun = Gun || (S.Prog && S.Depth);
		// (two that shake: the upper one does)
		if ( !Shaken && S.Shake >= 0 )
			Shaken = &S;
		const DOUBLE D = Step(S);
		S.Test.Age += D;
		for ( INT k = 0; k < S.Opts.Num(); k++ )
			S.Opts(k).Age += D;
	}
	if ( Gun )
		MMActorHookInstall();   // (a mod's gun in the hand is an actor)
	Swaps(Look == 0 && !Take);
	Skies(Look == 0 && !Take);
	Wires(R, Num);
	FMMShake K;
	if ( Shaken )
		Shaking(*Shaken, K);
	MMShakeFrame(Viewport, Shaken ? &K : nullptr, (FLOAT)Went[Shaken ? Shaken->Clock() : (INT)CLOCK_GAME],
		(FLOAT)Went[Paused ? (INT)CLOCK_FILM : Shaken ? Shaken->Clock() : (INT)CLOCK_GAME], Moved, Whose);
	// (after that, which knows whose the hits are)
	if ( Game )
		Gather(Viewport);
}

// Lock, after that: does a bloom of this frame's glow from something of its own (the
// world, meshes, sprites)? Then what is drawn is marked with what it is.
UBOOL MMShadersBloomTags()
{
	using namespace MMShaders;
	for ( INT i = 0; i < SLOTS; i++ )
	{
		if ( !Slot[i].Glows() || !InPass(i) )
			continue;
		FMMBloom B;
		Glowing(Slot[i], B);
		for ( INT k = 0; k < FMMBloom::LAYERS; k++ )
			if ( B.Layer[k].On && B.Layer[k].Source )
				return 1;
	}
	return 0;
}

// SetSceneNode, the main view: its camera, if it fills the picture.
void UOpenGLRenderDevice::MMShadersNode(FSceneNode* Frame)
{
	using namespace MMShaders;
	if ( GMMWorldDone || Frame->Parent || !AnyOn() )
		return;
	View = !Frame->Viewport->IsOrtho() && Frame->XB == 0 && Frame->YB == 0 && Frame->X == Viewport->SizeX && Frame->Y == Viewport->SizeY && m_RProjZ > 0.0f;
	Cam = Frame->Coords;
	R = m_RProjZ;
	A = m_Aspect;
}

// The shaders of one place (At), over the scene as it stands: at EndFlash the
// world's, at Unlock the whole picture's.
void UOpenGLRenderDevice::MMShadersRun(INT At)
{
	using namespace MMShaders;
	if ( !AnyOn() )
		return;
	if ( !Allowed(Viewport) )
	{
		Drop();
		return;
	}
	const INT b = Offscreen.CurrentBuffer;
	if ( !View || Pass == 0 || GMMMatte || GMMDepthViewNow || GetContextType() != CONTEXTTYPE_GL3 || GIsEditor
		|| b < 0 || b >= FOffscreen::Buffers || !Offscreen.RenderTarget[b].IsValid() || !Offscreen.ColorAttachment[b].Texture.Texture )
		return;

	// While a window is open they all go on the world, so the window can be
	// read whatever a shader does.
	const UBOOL Window = Viewport->bShowWindowsMouse && MMTimeLockedFPS() <= 0.0;
	UBOOL Any = 0, Depth = 0, Glow = 0;
	INT Up[SLOTS];
	const INT Num = Rows(Up);
	for ( INT n = 0; n < Num; n++ )
	{
		const FSlot& S = Slot[Up[n]];
		if ( !InPass(Up[n]) )
			continue;
		Glow = Glow || (At == 0 && S.Glows());
		if ( !S.Prog )
			continue;
		Any = Any || (Window ? 0 : S.At()) == At;
		Depth = Depth || S.Depth;
	}
	const UBOOL Pics = Any || (At == 0 && Depth);
	if ( !Pics && !Glow )
		return;

	FlushDrawBuffers();
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT W = Offscreen.Width * Scale, H = Offscreen.Height * Scale;
	const GLuint Scene = Offscreen.RenderTarget_MSAA[b].IsValid() ? Offscreen.RenderTarget_MSAA[b].FBO : Offscreen.RenderTarget[b].FBO;
	const GLint Format = (GLint)Offscreen.ColorAttachment[b].Texture.Format;
	if ( !Vao )
		FOpenGLBase::glGenVertexArrays(1, &Vao);
	FMMKeep Keep(Vao);
	FOpenGLBase::glActiveTexture(GL_TEXTURE0);
	if ( Pics && (!PicFbo || PicW != W || PicH != H || PicFormat != Format) )
	{
		FreeTextures();
		PicTex = Texture(Format, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR, W, H);
		DepTex = Texture(MMDepthFormat(), GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, GL_NEAREST, W, H);
		FOpenGLBase::glGenFramebuffers(1, &PicFbo);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, PicFbo);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, PicTex, 0);
		FOpenGLBase::glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, MMDepthSlot(), GL_TEXTURE_2D, DepTex, 0);
		PicW = W;
		PicH = H;
		PicFormat = Format;
		HaveDepth = 0;
	}
	// the depth as the world and the weapon left it (with MSAA: resolved)
	if ( At == 0 && Depth )
	{
		FOpenGLBase::glDepthMask(GL_TRUE);
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Scene);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, PicFbo);
		FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		FOpenGLBase::glDepthMask(GL_FALSE);
		HaveDepth = 1;
	}
	// (the lowest one first)
	for ( INT n = Num - 1; n >= 0; n-- )
	{
		FSlot& S = Slot[Up[n]];
		if ( !InPass(Up[n]) )
			continue;
		if ( At == 0 && S.Glows() )
		{
			FMMBloom B;
			Glowing(S, B);
			MMBloomScene(B);
		}
		if ( !S.Prog || (Window ? 0 : S.At()) != At || (S.Depth && !HaveDepth) )
			continue;
		// (a picture more only where its clock has gone on: a pause or a take's
		// other passes show the same one)
		const DOUBLE T = S.Clock() == CLOCK_GAME ? DemoT : Clock[CLOCK_FILM];
		const FLOAT Gone = (FLOAT)Clamp<DOUBLE>(T - S.LastT, 0.0, 1.0);
		if ( T != S.LastT )
			S.Pictures++;
		S.LastT = T;
		if ( S.Shot )
			Tell(S);
		// the picture so far, read by the shader that draws it anew
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, Scene);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, PicFbo);
		FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		FOpenGLBase::glBindFramebuffer(GL_FRAMEBUFFER_EXT, Scene);
		FOpenGLBase::glViewport(0, 0, W, H);
		FOpenGLBase::glUseProgram(S.Prog);
		FOpenGLBase::glActiveTexture(GL_TEXTURE1);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, DepTex);
		for ( INT k = 0, Unit = FIRST_PIC; k < S.Opts.Num(); k++ )
		{
			const FOpt& O = S.Opts(k);
			if ( O.Kind == O_PICTURE )
			{
				FOpenGLBase::glActiveTexture(GL_TEXTURE0 + Unit);
				FOpenGLBase::glBindTexture(GL_TEXTURE_2D, O.Tex);
				FOpenGLBase::glUniform1i(O.U, Unit++);
				FOpenGLBase::glUniform2f(O.USize, (FLOAT)O.W, (FLOAT)O.H);
			}
			else if ( O.U >= 0 && (O.Kind == O_CHECK || O.Kind == O_LIST) )
				FOpenGLBase::glUniform1i(O.U, appRound(O.V[0]));
			else if ( O.Kind == O_COLOR )
				FOpenGLBase::glUniform3f(O.U, O.V[0] / 255.0f, O.V[1] / 255.0f, O.V[2] / 255.0f);
			else if ( O.U >= 0 )
				FOpenGLBase::glUniform1f(O.U, O.Kind == O_BUTTON ? (FLOAT)O.Age : O.V[0]);
		}
		FOpenGLBase::glActiveTexture(GL_TEXTURE0);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, PicTex);
		const GLint* U = S.U;
		FOpenGLBase::glUniform1i(U[U_PIC], 0);
		FOpenGLBase::glUniform1i(U[U_DEP], 1);
		FOpenGLBase::glUniform4f(U[U_RES], (FLOAT)W, (FLOAT)H, 1.0f, (FLOAT)Scale);
		FOpenGLBase::glUniform4f(U[U_TIME], (FLOAT)T, Gone, (FLOAT)S.Pictures, 0.0f);
		FOpenGLBase::glUniform4f(U[U_CLOCK], (FLOAT)DemoT, (FLOAT)Clock[CLOCK_FILM], Paused ? 1.0f : 0.0f, GMMGun.Reach);
		FOpenGLBase::glUniform4f(U[U_GUN], 0.5f + 0.5f * GMMGun.X0 / R - 2.0f / W, 0.5f - 0.5f * GMMGun.Y1 / (R * A) - 2.0f / H,
			0.5f + 0.5f * GMMGun.X1 / R + 2.0f / W, 0.5f - 0.5f * GMMGun.Y0 / (R * A) + 2.0f / H);
		FOpenGLBase::glUniform4f(U[U_CO], Cam.Origin.X, Cam.Origin.Y, Cam.Origin.Z, 0.0f);
		FOpenGLBase::glUniform4f(U[U_CX], Cam.XAxis.X, Cam.XAxis.Y, Cam.XAxis.Z, 0.0f);
		FOpenGLBase::glUniform4f(U[U_CY], Cam.YAxis.X, Cam.YAxis.Y, Cam.YAxis.Z, 0.0f);
		FOpenGLBase::glUniform4f(U[U_CZ], Cam.ZAxis.X, Cam.ZAxis.Y, Cam.ZAxis.Z, 0.0f);
		FOpenGLBase::glUniform4f(U[U_VIEW], R, R * A, zNear, zFar);
		if ( S.Game )
		{
			FOpenGLBase::glUniform4f(U[U_NUM], (FLOAT)OutNum[0], (FLOAT)OutNum[1], (FLOAT)OutNum[2], 0.0f);
			FOpenGLBase::glUniform4fv(U[U_S], OUT_SHOTS * 3, &OutS[0].X);
			FOpenGLBase::glUniform4fv(U[U_H], OUT_HITS * 2, &OutH[0].X);
			FOpenGLBase::glUniform4fv(U[U_P], OUT_MEN * 2, &OutP[0].X);
		}
		FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, 3);
	}
}

void UOpenGLRenderDevice::MMShadersExit()
{
	using namespace MMShaders;
	for ( INT i = 0; i < SLOTS; i++ )
		FreeProg(Slot[i]);   // (built again when next needed)
	FreeTextures();
	if ( Vao )
		FOpenGLBase::glDeleteVertexArrays(1, &Vao);
	Vao = 0;
	HaveDepth = 0;
}

UBOOL UOpenGLRenderDevice::MMShadersExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	using namespace MMShaders;
	if ( !ParseCommand(&Cmd, TEXT("MOVIESHADER")) )
		return 0;
	// (refused before it gets here, by MMExec; asked once more)
	MMWhere(Viewport);   // (a level just entered is told of them before its first frame)
	if ( !Allowed(Viewport) )
	{
		Ar.Log(TEXT("MMOpenGL: only while a demo plays, or in a game of your own"));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("ALLOWED")) )
	{
		Ar.Log(TEXT("yes"));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("MIDDLE")) )
	{
		Ar.Log(*MMLookMiddle());
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("WORN")) )
	{
		Ar.Log(*MMLookWorn(Viewport));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("SLOTS")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		const UBOOL Player = *Cmd == '1';
		const FString Rest = *Cmd ? Cmd + 1 : TEXT("");
		INT At = 0;
		while ( At < Rest.Len() && (*Rest)[At] == ' ' )
			At++;
		const FString Both = Rest.Mid(At);
		const INT Cut = Both.InStr(TEXT("|"));
		const FString What = Cut < 0 ? Both : Both.Left(Cut), As = Cut < 0 ? FString() : Both.Mid(Cut + 1);
		Ar.Log(What.Len() || As.Len() ? *MMMeshSlots(What, As, Player, Viewport->Actor->XLevel) : TEXT(""));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("ORDER")) )
	{
		for ( Ordered = 0; Ordered < SLOTS; )
		{
			while ( *Cmd == ' ' )
				Cmd++;
			if ( !*Cmd )
				break;
			const INT n = appAtoi(Cmd) - 1;
			if ( n >= 0 && n < SLOTS )
				Order[Ordered++] = n;
			while ( *Cmd && *Cmd != ' ' )
				Cmd++;
		}
		return 1;
	}
	const UBOOL Pictures = ParseCommand(&Cmd, TEXT("PICTURES"));
	if ( Pictures || ParseCommand(&Cmd, TEXT("LIST")) )
	{
		TArray<FString> Files = GFileManager->FindFiles(*(Folder() + PATH_SEPARATOR + (Pictures ? TEXT("*.*") : TEXT("*.glsl"))), 1, 0);
		FString All;
		// in the alphabet's order
		for ( INT n = Files.Num(); n > 0; n-- )
		{
			INT First = 0;
			for ( INT i = 1; i < Files.Num(); i++ )
				if ( appStricmp(*Files(i), *Files(First)) < 0 )
					First = i;
			if ( NameOk(Files(First), Pictures) )
				All = All + (All.Len() ? TEXT("|") : TEXT("")) + Files(First);
			Files.Remove(First);
		}
		Ar.Log(*All);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("FOLDER")) )
	{
		GFileManager->MakeDirectory(*Folder(), 1);
		Ar.Logf(TEXT("MMOpenGL: %ls %ls"), MMOpenFolder(Folder()) ? TEXT("opened") : TEXT("could not open"), *Folder());
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("STATE")) )
	{
		FString All;
		for ( INT i = 0; i < SLOTS; i++ )
		{
			FString Say = !Slot[i].On ? TEXT("off") : Slot[i].Say.Len() ? *Slot[i].Say : TEXT("ok");
			for ( INT k = 0; k < Slot[i].Opts.Num() && Say == TEXT("ok"); k++ )
				if ( Slot[i].Opts(k).Say.Len() )
					Say = Slot[i].Opts(k).Say;
			All = All + (i ? TEXT("|") : TEXT("")) + Say;
		}
		Ar.Log(*All);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("SERIAL")) )
	{
		FString All;
		for ( INT i = 0; i < SLOTS; i++ )
			All += FString::Printf(TEXT("%ls%i"), i ? TEXT("|") : TEXT(""), Slot[i].Serial);
		Ar.Log(*All);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("INK")) )
	{
		FLOAT C[3] = { 0.0f, 0.0f, 0.0f };
		for ( INT k = 0; k < 3; k++ )
		{
			while ( *Cmd == ' ' )
				Cmd++;
			C[k] = Clamp(appAtof(Cmd) / 255.0f, 0.0f, 1.0f);
			while ( *Cmd && *Cmd != ' ' )
				Cmd++;
		}
		const FPlane As = MMExactColour(FPlane(C[0], C[1], C[2], 1.0f), 1, GlobalRenderData.ColorCorrection);
		Ar.Logf(TEXT("%i %i %i"), appRound(As.X * 255.0f), appRound(As.Y * 255.0f), appRound(As.Z * 255.0f));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("PAINTS")) )
	{
		FString All;
		INT R[SLOTS];
		const INT Num = Rows(R);
		for ( INT n = 0; n < Num; n++ )
		{
			const FSlot& S = Slot[R[n]];
			if ( !S.Say.Len() && (S.Paints || S.Glows() || S.Wires()) )
				All += FString::Printf(TEXT("%ls%i"), All.Len() ? TEXT(" ") : TEXT(""), R[n] + 1);
		}
		Ar.Log(*All);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("PASS")) )
	{
		Pass = Clamp(appAtoi(Cmd), -1, 1);
		while ( *Cmd && *Cmd != ' ' )
			Cmd++;
		while ( *Cmd == ' ' )
			Cmd++;
		Only = *Cmd ? Clamp(appAtoi(Cmd), 1, (INT)SLOTS) - 1 : -1;
		return 1;
	}
	const INT Nr = appAtoi(Cmd) - 1;
	if ( Nr < 0 || Nr >= SLOTS )
	{
		Ar.Log(TEXT("MMOpenGL: MOVIESHADER <1-50> ON CLOCK=<-1|0|1> FILE=<name>, <1-50> OFF, SET, SETTINGS, PRESS or TEST, ORDER, PASS, PAINTS, INK, ALLOWED, LIST, PICTURES, MIDDLE, WORN, SLOTS, STATE, SERIAL or FOLDER"));
		return 1;
	}
	while ( *Cmd && *Cmd != ' ' )
		Cmd++;
	while ( *Cmd == ' ' )
		Cmd++;
	FSlot& S = Slot[Nr];
	if ( ParseCommand(&Cmd, TEXT("SETTINGS")) )
	{
		if ( S.File.Len() && S.Built != S.File && GL && GL->Context == FOpenGLBase::CurrentContext )
			Build(S, Nr, 0);
		Ar.Log(*Describe(S));
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("SET")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		S.Values = Cmd;
		Apply(S);
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("PRESS")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		for ( INT i = 0; i < S.Opts.Num(); i++ )
			if ( S.Opts(i).Kind == O_BUTTON && S.Opts(i).Name == Cmd )
				S.Opts(i).Age = 0.0;
		return 1;
	}
	if ( ParseCommand(&Cmd, TEXT("TEST")) )
	{
		while ( *Cmd == ' ' )
			Cmd++;
		if ( S.Shake >= 0 )
			MMShakeTest(Cmd);
		if ( !Fire(S, Viewport, Cmd) && S.Shake < 0 )
			Ar.Log(TEXT("MMOpenGL: no such test shot"));
		return 1;
	}
	const UBOOL On = ParseCommand(&Cmd, TEXT("ON"));
	INT As = -1;
	Parse(Cmd, TEXT("CLOCK="), As);
	S.ClockAs = As == CLOCK_GAME || As == CLOCK_FILM ? As : -1;
	const TCHAR* F = appStrfind(Cmd, TEXT("FILE="));
	S.File = F ? F + 5 : TEXT("");
	S.On = On && S.File.Len() > 0;
	Ar.Logf(TEXT("MMOpenGL: custom shader %i %ls"), Nr + 1, S.On ? *S.File : TEXT("off"));
	return 1;
}
