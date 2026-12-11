/*=============================================================================
	MM_Fill.cpp: motion-vector fill between motion blur sub-frames.

	With few sub-frames fast motion shows as separate copies. The fill
	smears each sub-frame along its per-pixel motion over its share of the
	shutter, so the copies join; the sub-frames themselves stay real, so
	rotation, animation and disocclusion are still correct.

	Fill layer (MM_Background.cpp, layer 2): every solid world draw is
	repeated into an R32F target as actor id * 8 + kind (1 BSP, 2 actor,
	3 screen-fixed: first-person weapon and HUD, 4 sky; 0 nothing), keeping
	its depth. Opaque BSP surfaces and mesh triangle lists are not drawn
	one by one: they are collected (MMFillQueueFacet, MMFillQueueTris) and
	drawn together by a program of their own (MMFillFlush), once per scene
	node, so the stock draws keep their batching and the layer is bound a
	few times a frame instead of twice per draw. Masked and other draws go
	in as the stock draw. What is drawn after the world (the HUD, and the
	weapon when it comes then) is not drawn into the layer at all: the
	frame is copied when the world is done and again at the end
	(MMFillHudCopy), and the pixels they changed are screen-fixed. On MOVIEACCUM / MOVIESHOT ... FILL=<share>, MM_GpuBlur.cpp
	reconstructs each pixel's world position from depth and camera, applies
	its actor's movement since the pass's previous sub-frame, reprojects it
	with the previous camera, and smears.

	FILL=<share>: the sub-frame's share of the shutter relative to the time
	since the previous one (UTMovieMaker knows both).

	Meshes drawn as triangle lists (every animated mesh, vertex or
	skeletal) go into the layer by that program (MMFillQueueTris):
	each pixel also keeps which of the frame's triangles it is on and where
	in it (Aux). Each triangle's corners are kept in world space, and the
	pass's previous picture had the same mesh's triangles in the same order,
	so a mesh pixel moves back to the same spot on the same triangle as it
	was then: its animation is followed, not only its actor's movement.
	A mesh whose triangles do not match the previous picture's (another
	level of detail, first seen) moves with its actor as before.

	Limits: translucent surfaces are not in the layer and move with what is
	behind them; the HUD stays fixed; masked meshes (alpha-tested skins)
	and meshes drawn polygon by polygon move with their actor only.

	MOVIEFILL 1/0 enables the layer for a take. MMGL_FILLCHECK=1 (MM_DEV
	builds) logs each sub-frame's distance to the previous one, raw and
	motion-compensated.

	Shared with MMD3D11: all but the drawing - its layer, the batch's draw
	and the frame's copies are MMD3D11Fill.cpp's, the motion worked out
	and the smear MMD3D11Blur.cpp's.
=============================================================================*/

#ifdef MMD3D11
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#define MM_DEVICE UMMD3D11RenderDevice
#define MM_LOG TEXT("MMD3D11")
#define MM_LAYERS_OK 1
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_DEVICE UOpenGLRenderDevice
#define MM_LOG TEXT("MMOpenGL")
#define MM_LAYERS_OK (GetContextType() == CONTEXTTYPE_GL3)
#endif

#ifndef MMD3D11
FPlane GMMFillCol(0, 0, 0, 0);
#endif
DWORD  GMMFillStrip = 0;
const FSceneNode*    GMMFillTriFrame = nullptr;
const FTransTexture* GMMFillTriPts = nullptr;
INT                  GMMFillTriNum = 0;

#ifndef MMD3D11
struct FMMFillCam
{
	FVector O, X, Y, Z;   // the camera: where, and its axes (right, down, ahead)
	FLOAT   R, A;         // the view's width at a distance of 1 (half of it), and its height over width
	FLOAT   V[4];         // the view's place on the layer: x, y, width, height (in the layer's pixels)
	UBOOL   Ok;
};
UBOOL MMGpuFillResolve(const TCHAR* Key, GLuint LayTex, GLuint LayDepth, GLuint LayAux, INT LW, INT LH, const FMMFillCam& Cur, const FMMFillCam& Prev,
	const float* Rows, INT NumRows, const float* Corners, INT NumTris, GLuint HudA, GLuint HudB, FLOAT HudT, INT W, INT H, FLOAT Ratio);
#endif

namespace MMFill
{
	struct FActor
	{
		AActor*  A;
		FVector  Pivot;    // what it turns about (its place)
		FRotator Rot;
	};
	// One mesh draw's triangles: Num of them from First in FState::Verts.
	// Ord: the how-manyth draw of its actor in the frame.
	struct FMeshDraw
	{
		AActor* A;
		INT     Ord, First, Num;
	};
	struct FState
	{
		FMMFillCam         Cam;
		TArray<FActor>     Actors;
		TArray<FMeshDraw>  Draws;
		TArray<FVector>    Verts;     // the triangles' corners in world space, three each
		TArray<DWORD>      Keys;      // each triangle's texture coordinates, hashed: what it is on the mesh
		INT                Serial;
		void Empty()
		{
			Cam.Ok = 0;
			Actors.Empty();
			Draws.Empty();
			Verts.Empty();
			Keys.Empty();
			Serial = -1;
		}
	};
	static const INT MaxTris = 262144;     // a frame's mesh triangles followed (more: by their actor)
	static const INT TabRow  = 1024;       // triangles a row of the corner table
	static FState Cur;          // the frame being drawn (then: just drawn)
	struct FPrev
	{
		TCHAR  Key[64];
		FState S;
	};
	static FPrev Prevs[16];
	static INT   NumPrevs = 0;
	static INT   Serial = 0;
	static UBOOL Ready = 0;

	// What an actor's mesh moves with: itself - or, a weapon a player
	// holds (seen from outside), the player.
	static AActor* Mover(AActor* A)
	{
		if ( A->Owner && A->Owner->bIsPawn && ((APawn*)A->Owner)->Weapon == A )
			return A->Owner;
		return A;
	}

	// The actor's number this frame (1 on; 0: no room).
	static INT IdOf(AActor* A)
	{
		static AActor* LastA = nullptr;
		static INT LastI = -1, LastSerial = -1;
		if ( A == LastA && LastSerial == Cur.Serial && LastI >= 0 && LastI < Cur.Actors.Num() )
			return LastI + 1;
		INT i;
		for ( i = 0; i < Cur.Actors.Num(); i++ )
			if ( Cur.Actors(i).A == A )
				break;
		if ( i == Cur.Actors.Num() )
		{
			if ( i >= 8000 )
				return 0;
			AActor* M = Mover(A);
			FActor F;
			F.A = A;
			F.Pivot = M->Location + M->PrePivot;
			F.Rot = M->Rotation;
			Cur.Actors.AddItem(F);
		}
		LastA = A;
		LastI = i;
		LastSerial = Cur.Serial;
		return i + 1;
	}

	static FPrev* FindPrev(const TCHAR* Key, UBOOL bMake)
	{
		for ( INT i = 0; i < NumPrevs; i++ )
			if ( appStricmp(Prevs[i].Key, Key) == 0 )
				return &Prevs[i];
		if ( !bMake || NumPrevs >= 16 )
			return nullptr;
		FPrev& P = Prevs[NumPrevs++];
		appStrncpy(P.Key, Key, 64);
		P.S.Empty();
		return &P;
	}

	// What a triangle is on its mesh: its texture coordinates, which the
	// animation does not change. (The engine may draw a mesh's triangles in
	// another order from one frame to the next.)
	static DWORD KeyOf(const FTransTexture* T)
	{
		DWORD H = 2166136261u;
		for ( INT k = 0; k < 3; k++ )
		{
			const DWORD* UV = (const DWORD*)&T[k].U;
			H = (H ^ UV[0]) * 16777619u;
			H = (H ^ ((const DWORD*)&T[k].V)[0]) * 16777619u;
		}
		return H;
	}

	static FVector Centre(const TArray<FVector>& V, INT Tri)
	{
		return (V(Tri * 3) + V(Tri * 3 + 1) + V(Tri * 3 + 2)) * (1.0f / 3.0f);
	}

	// The corner table for the resolve: for each triangle of this frame,
	// where its corners were in the previous picture (W 1), or nothing (W
	// 0: it moves with its actor). A draw matches the previous picture's
	// draw of the same actor and Ord; one that jumped (respawned,
	// teleported) does not. A triangle matches the one in the same place in
	// that draw if their keys agree, otherwise the nearest with its key.
	static INT CornersOf(const FState& Now, const FState& Was, TArray<float>& Out)
	{
		const INT NumTris = Now.Verts.Num() / 3;
		if ( NumTris <= 0 || !Was.Draws.Num() )
			return 0;
		const INT Rows = (NumTris + TabRow - 1) / TabRow;
		Out.Empty();
		Out.AddZeroed(Rows * TabRow * 3 * 4);
		UBOOL Any = 0;
		for ( INT d = 0; d < Now.Draws.Num(); d++ )
		{
			const FMeshDraw& D = Now.Draws(d);
			const FMeshDraw* P = nullptr;
			for ( INT e = 0; e < Was.Draws.Num(); e++ )
			{
				const FMeshDraw& E = Was.Draws(e);
				if ( E.A == D.A && E.Ord == D.Ord )
				{
					P = &E;
					break;
				}
			}
			if ( !P || (Now.Verts(D.First * 3) - Was.Verts(P->First * 3)).SizeSquared() > 600.0f * 600.0f )
				continue;
			TMultiMap<DWORD, INT> ByKey;
			UBOOL bMap = 0;
			for ( INT t = 0; t < D.Num; t++ )
			{
				const INT i = D.First + t;
				INT j = -1;
				if ( t < P->Num && Was.Keys(P->First + t) == Now.Keys(i) )
					j = P->First + t;
				else
				{
					if ( !bMap )
					{
						for ( INT u = 0; u < P->Num; u++ )
							ByKey.Add(Was.Keys(P->First + u), P->First + u);
						bMap = 1;
					}
					TArray<INT> Same;
					ByKey.MultiFind(Now.Keys(i), Same);
					const FVector C = Centre(Now.Verts, i);
					FLOAT Best = 200.0f * 200.0f;
					for ( INT c = 0; c < Same.Num(); c++ )
					{
						const FLOAT Dist = (Centre(Was.Verts, Same(c)) - C).SizeSquared();
						if ( Dist < Best )
						{
							Best = Dist;
							j = Same(c);
						}
					}
					if ( j < 0 )
						continue;
				}
				float* T = &Out(((i / TabRow) * TabRow * 3 + (i % TabRow) * 3) * 4);
				for ( INT k = 0; k < 3; k++ )
				{
					const FVector& V = Was.Verts(j * 3 + k);
					T[k * 4 + 0] = V.X;
					T[k * 4 + 1] = V.Y;
					T[k * 4 + 2] = V.Z;
					T[k * 4 + 3] = 1.0f;
				}
			}
			Any = 1;
		}
		return Any ? NumTris : 0;
	}

#ifndef MMD3D11
	// The program the batch is drawn into the layer with (MMFillFlush):
	// position as the stock shader projects it, the code into the layer,
	// and the triangle (its number + 1; 0 none) and the pixel's place in it
	// into Aux. A vertex: position, code, triangle, place (QueueStride floats).
	static GLuint MeshProg = 0, MeshVao = 0, MeshVbo = 0;
	static GLint  MeshProj = -1;
	static const INT QueueStride = 7;
	static UBOOL  MeshFailed = 0;
	typedef void (APIENTRY *FDrawBuffersFn)(GLsizei, const GLenum*);
	typedef void (APIENTRY *FMatrix4fvFn)(GLint, GLsizei, GLboolean, const GLfloat*);
	static FDrawBuffersFn DrawBuffers = nullptr;
	static FMatrix4fvFn   Matrix4fv = nullptr;
#else
	static const INT QueueStride = 7;   // a vertex: position, code, triangle, place (MMD3D11Fill.cpp)
	static UBOOL MeshSetup() { return MMFillDrawOk(); }
#endif

	// The batch: what goes into the layer this frame and has not been drawn
	// yet, and the projection it is drawn with.
	static TArray<float>  Queue;
	static FLOAT          QueueProj[16];
	static const INT      QueueMax = 6 * 1024 * 1024;   // floats; more: drawn, and a new batch begun
	// The frame as the world left it and as the weapon and HUD left it
	// (MMFillHudCopy): what they cover stays put on the screen.
#ifdef MMD3D11
	static UBOOL  HudTex[2] = { 0, 0 };   // (the copies are MMD3D11Fill.cpp's)
#else
	static GLuint HudTex[2] = { 0, 0 }, HudFbo[2] = { 0, 0 };
#endif
	static INT    HudW[2] = { 0, 0 }, HudH[2] = { 0, 0 }, HudSerial[2] = { -1, -1 };
	static UBOOL HudOn()
	{
		return HudTex[0] && HudTex[1] && HudSerial[0] == Cur.Serial && HudSerial[1] == Cur.Serial
			&& HudW[0] == HudW[1] && HudH[0] == HudH[1] && HudW[0] == GMMBg[MM_BG_FILL].W && HudH[0] == GMMBg[MM_BG_FILL].H;
	}
	// How much a colour channel must change (0-1) for a pixel to count as covered.
	static FLOAT HudT()
	{
		const INT T = MMDevInt(L"MMGL_FILLHUDT", 56);
		return Max<FLOAT>((FLOAT)T, 1.0f) / 255.0f;
	}

	static INT            StatStock = 0, StatFlush = 0, StatTris = 0, StatK[5] = { 0, 0, 0, 0, 0 }, StatWhy[4] = { 0, 0, 0, 0 };   // this frame (MMGL_FILLSTAT)

#ifndef MMD3D11
	static const ANSICHAR* MeshVS =
		"#version 330 core\n"
		"layout(location = 0) in vec3 InPos;\n"
		"layout(location = 1) in vec4 InTri;\n"
		"uniform mat4 Proj;\n"
		"flat out float Code;\n"
		"flat out float Tri;\n"
		"out vec2 Bary;\n"
		"void main()\n"
		"{\n"
		"    gl_Position = Proj * vec4(InPos, 1.0);\n"
		"    Code = InTri.x;\n"
		"    Tri = InTri.y;\n"
		"    Bary = InTri.zw;\n"
		"}\n";
	static const ANSICHAR* MeshFS =
		"#version 330 core\n"
		"flat in float Code;\n"
		"flat in float Tri;\n"
		"in vec2 Bary;\n"
		"layout(location = 0) out vec4 Out0;\n"
		"layout(location = 1) out vec4 Out1;\n"
		"void main()\n"
		"{\n"
		"    Out0 = vec4(Code, 0.0, 0.0, 1.0);\n"
		"    Out1 = vec4(Tri, Bary, Code);\n"
		"}\n";

	static GLuint MeshShader(GLenum Type, const ANSICHAR* Src)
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
			debugf(TEXT("MMOpenGL: fill mesh shader failed: %ls"), appFromAnsi(Log));
			FOpenGLBase::glDeleteShader(S);
			return 0;
		}
		return S;
	}

	static UBOOL MeshSetup()
	{
		if ( MeshProg )
			return 1;
		if ( MeshFailed )
			return 0;
		MeshFailed = 1;
		DrawBuffers = (FDrawBuffersFn)FOpenGLBase::GetGLProc("glDrawBuffers");
		Matrix4fv = (FMatrix4fvFn)FOpenGLBase::GetGLProc("glUniformMatrix4fv");
		if ( !DrawBuffers || !Matrix4fv )
			return 0;
		const GLuint V = MeshShader(GL_VERTEX_SHADER, MeshVS), F = MeshShader(GL_FRAGMENT_SHADER, MeshFS);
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
			debugf(TEXT("MMOpenGL: fill mesh program failed to link"));
			return 0;
		}
		MeshProj = FOpenGLBase::glGetUniformLocation(P, "Proj");
		GLint PrevVao = 0, PrevBuf = 0;
		FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &PrevVao);
		FOpenGLBase::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &PrevBuf);
		FOpenGLBase::glGenVertexArrays(1, &MeshVao);
		FOpenGLBase::glGenBuffers(1, &MeshVbo);
		FOpenGLBase::glBindVertexArray(MeshVao);
		FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, MeshVbo);
		FOpenGLBase::glEnableVertexAttribArray(0);
		FOpenGLBase::glEnableVertexAttribArray(1);
		FOpenGLBase::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, QueueStride * sizeof(float), (void*)0);
		FOpenGLBase::glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, QueueStride * sizeof(float), (void*)(3 * sizeof(float)));
		FOpenGLBase::glBindVertexArray((GLuint)PrevVao);
		FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, (GLuint)PrevBuf);
		MeshProg = P;
		MeshFailed = 0;
		return 1;
	}
#endif

	// How a point on actor E moves back to where it was in the last
	// picture: three rows (x, y, z) of a turn and a shift. Not seen then,
	// or jumped (respawned, teleported): as the map, not moving.
	static void RowsOf(const FActor& E, const FState& Was, float* Out)
	{
		const float Id[12] = { 1,0,0,0, 0,1,0,0, 0,0,1,0 };
		appMemcpy(Out, Id, sizeof(Id));
		for ( INT j = 0; j < Was.Actors.Num(); j++ )
		{
			const FActor& P = Was.Actors(j);
			if ( P.A != E.A )
				continue;
			if ( (E.Pivot - P.Pivot).SizeSquared() > 600.0f * 600.0f )
				return;
			// the actor's axes in the world, now and then: a point's place
			// on the actor now, put back on it as it was
			const FCoords C = GMath.UnitCoords / E.Rot;
			const FCoords Q = GMath.UnitCoords / P.Rot;
			const FVector* Cn[3] = { &C.XAxis, &C.YAxis, &C.ZAxis };
			const FVector* Pn[3] = { &Q.XAxis, &Q.YAxis, &Q.ZAxis };
			FLOAT M[3][3];
			for ( INT r = 0; r < 3; r++ )
				for ( INT c = 0; c < 3; c++ )
				{
					FLOAT s = 0.0f;
					for ( INT k = 0; k < 3; k++ )
						s += (&Pn[k]->X)[r] * (&Cn[k]->X)[c];
					M[r][c] = s;
				}
			// P' = M (P - Pivot) + PivotThen
			for ( INT r = 0; r < 3; r++ )
			{
				Out[r * 4 + 0] = M[r][0];
				Out[r * 4 + 1] = M[r][1];
				Out[r * 4 + 2] = M[r][2];
				Out[r * 4 + 3] = (&P.Pivot.X)[r] - (M[r][0] * E.Pivot.X + M[r][1] * E.Pivot.Y + M[r][2] * E.Pivot.Z);
			}
			return;
		}
	}
}

using namespace MMFill;

// Once a frame (Lock, from MMBgFrame): a new frame's record.
void MMFillFrame()
{
	if ( !GMMBg[2].Now )
		return;
	Serial++;
	Cur.Empty();
	Cur.Serial = Serial;
	Queue.EmptyNoRealloc();
	if ( StatFlush + StatStock && MMDevFlag(L"MMGL_FILLSTAT") )
		debugf(TEXT("MMFILLSTAT %i stock draws (kind 1 %i, 2 %i, 3 %i, 4 %i; not batchable %i, cover %i, clip %i), %i batches, %i triangles"), StatStock,
			StatK[1], StatK[2], StatK[3], StatK[4], StatWhy[0], StatWhy[1], StatWhy[2], StatFlush, StatTris);
	StatStock = StatFlush = StatTris = 0;
	for ( INT i = 0; i < 5; i++ ) StatK[i] = 0;
	for ( INT i = 0; i < 4; i++ ) StatWhy[i] = 0;
}

// The camera of the frame's world (SetSceneNode, the main view).
void MMFillCamera(const FCoords& C, FLOAT R, FLOAT A, FLOAT VX, FLOAT VY, FLOAT VW, FLOAT VH)
{
	if ( !GMMBg[2].Now || GMMWorldDone )
		return;
	Cur.Cam.O = C.Origin;
	Cur.Cam.X = C.XAxis;
	Cur.Cam.Y = C.YAxis;
	Cur.Cam.Z = C.ZAxis;
	Cur.Cam.R = R;
	Cur.Cam.A = A;
	Cur.Cam.V[0] = VX;
	Cur.Cam.V[1] = VY;
	Cur.Cam.V[2] = VW;
	Cur.Cam.V[3] = VH;
	Cur.Cam.Ok = R > 0.0f && VW > 0.0f && VH > 0.0f;
}

// Whether the draw about to be made goes into the motion layer, and its
// colour there (Kind: 0 the map, 1 a mesh, 2 a sprite, 3 the first-person gun).
// 0: not at all. 1: by the stock draw, the layer bound now (MMFillBgEnd
// after it). 2: into the batch (MMFillQueueFacet / MMFillQueueTris; nothing
// bound) - only when bCanQueue (an opaque BSP surface or triangle list).
INT MM_DEVICE::MMFillBgBegin(INT Kind, DWORD PolyFlags, UBOOL bCanQueue)
{
	if ( !GMMBg[2].Now || GMMWireNow || GMMMatte || GMMBgBound >= 0 || !MM_LAYERS_OK )
		return 0;
	const DWORD SeeThrough = PF_Translucent | PF_Modulated | PF_Highlighted
#ifdef PF_AlphaBlend
		| PF_AlphaBlend
#endif
		;
	GMMFillStrip = 0;
	FLOAT Cover = 0.0f;   // HUD only: 1 covers by alpha, 2 by brightness (shader mode 5)
	if ( PolyFlags & PF_Invisible )
		return 0;
	if ( PolyFlags & SeeThrough )
	{
		// In the world: moves with what is behind it, so not drawn. After the
		// world (HUD): drawn without blending, but only where it actually
		// covers the picture, so the world around and between its shapes
		// is still filled.
		if ( !GMMWorldDone )
			return 0;
		GMMFillStrip = SeeThrough;
		Cover = (PolyFlags & (PF_Translucent | PF_Modulated)) ? 2.0f : 1.0f;
	}
	INT K = 1, Id = 0;
	if ( GMMWorldDone || Kind == 3 )
		K = 3;                       // stays put on the screen
	else if ( Kind == 2 )
		return 0;                    // a sprite: moves as what is behind it
	else if ( GMMWireChild )
		K = 4;                       // the sky (or a mirror): turns with the camera only
	else if ( Kind == 1 && GMMDrawActor && !(GUglyHackFlags & HACKFLAGS_DrawingDecal) )
	{
		Id = IdOf(GMMDrawActor);
		K = Id ? 2 : 1;
	}
	GMMFillCol = FPlane((FLOAT)(Id * 8 + K), Cover, 0.0f, Cover > 0.0f ? 5.0f : 1.0f);
	GMMBg[2].Clear = FPlane(0, 0, 0, 1);
	// Opaque world draws are order-free (the layer's depth sorts them), so
	// they are collected and drawn together; the screen-fixed ones come
	// after the world, so what was collected is drawn before them.
#ifdef MMD3D11
	// (a scene node of its own flushes the batch: MMD3D11Fill.cpp)
	const UBOOL bClipped = MMFillClipped();
	const float* Proj = MMFillProjection();
#else
	const UBOOL bClipped = NumClipPlanes != 0;
	const float* Proj = &GlobalRenderData.ProjectionMatrix[0][0];
#endif
	if ( bCanQueue && K != 3 && Cover == 0.0f && !bClipped && !MMDevFlag(L"MMGL_FILLNOBATCH") && MeshSetup() )
	{
		if ( Queue.Num() && appMemcmp(QueueProj, Proj, sizeof(QueueProj)) != 0 )
			MMFillFlush();
		if ( Queue.Num() > QueueMax )
			MMFillFlush();
		if ( !Queue.Num() )
			appMemcpy(QueueProj, Proj, sizeof(QueueProj));
		return 2;
	}
	if ( K == 3 && GMMWorldDone && !MMDevFlag(L"MMGL_FILLHUDDRAW") )
		return 0;   // after the world: by the frame's change (MMFillHudCopy)
	if ( K == 3 )
		MMFillFlush();
	if ( !MMBgBind(2) )
		return 0;
	StatStock++;
	StatK[K]++;
	if ( K != 3 ) StatWhy[!bCanQueue ? 0 : Cover != 0.0f ? 1 : 2]++;
	MMWireSet(0, 4, 0);
	if ( !MMWireColourIs(4) )
	{
		// (the colour cannot be put in: nothing drawn here)
		MMBgUnbind();
		return 0;
	}
	return 1;
}

// A BSP surface into the batch, its polygons as the stock path splits them
// (fans), with no triangle of its own.
void MM_DEVICE::MMFillQueueFacet(FSurfaceFacet& Facet)
{
	const FLOAT Code = (FLOAT)(INT)(GMMFillCol.X + 0.5f);
	for ( FSavedPoly* Poly = Facet.Polys; Poly; Poly = Poly->Next )
	{
		const INT N = Poly->NumPts;
		if ( N < 3 )
			continue;
		float* V = &Queue(Queue.Add((N - 2) * 3 * QueueStride));
		for ( INT v = 2; v < N; v++ )
		{
			const FVector* P[3] = { &Poly->Pts[0]->Point, &Poly->Pts[v - 1]->Point, &Poly->Pts[v]->Point };
			for ( INT j = 0; j < 3; j++, V += QueueStride )
			{
				V[0] = P[j]->X;
				V[1] = P[j]->Y;
				V[2] = P[j]->Z;
				V[3] = Code;
				V[4] = 0.0f;
				V[5] = 0.0f;
				V[6] = 0.0f;
			}
		}
	}
}

// The mesh triangles being drawn (GMMFillTri*) into the batch. An actor's
// mesh (not in a sky or mirror, room left this frame) keeps its triangles,
// so each of its pixels gets its triangle and place in it (see the top);
// any other moves as its code says.
void MM_DEVICE::MMFillQueueTris(DWORD PolyFlags)
{
	const FSceneNode* Frame = GMMFillTriFrame;
	const FTransTexture* Pts = GMMFillTriPts;
	const INT NumTris = GMMFillTriNum / 3;
	const INT Code = (INT)(GMMFillCol.X + 0.5f);
	if ( !Frame || !Pts || NumTris <= 0 )
		return;
	const UBOOL bFollow = (Code & 7) == 2 && GMMDrawActor && !GMMWireChild && Frame->NearClip.W == 0.0f
		&& Cur.Verts.Num() / 3 + NumTris <= MaxTris && !MMDevFlag(L"MMGL_FILLRIGID");

	// The triangles kept, in world space, in the order drawn.
	INT First = 0;
	if ( bFollow )
	{
		FMeshDraw D;
		D.A = GMMDrawActor;
		D.Ord = 0;
		for ( INT d = 0; d < Cur.Draws.Num(); d++ )
			if ( Cur.Draws(d).A == D.A )
				D.Ord++;
		D.First = First = Cur.Verts.Num() / 3;
		D.Num = NumTris;
		Cur.Draws.AddItem(D);
		const INT Base = Cur.Verts.Add(NumTris * 3);
		for ( INT i = 0; i < NumTris * 3; i++ )
			Cur.Verts(Base + i) = Pts[i].Point.TransformPointBy(Frame->Uncoords);
		const INT KeyBase = Cur.Keys.Add(NumTris);
		for ( INT t = 0; t < NumTris; t++ )   // (environment-mapped: its coordinates follow the view, so by its place)
			Cur.Keys(KeyBase + t) = (PolyFlags & PF_Environment) ? (DWORD)t : KeyOf(Pts + t * 3);
	}

	// What is drawn: as the stock path does it (DrawGouraudTriangles_GLSL3),
	// outcoded and back-facing triangles left out.
	const UBOOL Mirror = Frame->Mirror == -1.f;
	const FLOAT FCode = (FLOAT)Code;
	for ( INT t = 0; t < NumTris; t++ )
	{
		const FTransTexture* T[3] = { Pts + t * 3, Pts + t * 3 + 1, Pts + t * 3 + 2 };
		INT K[3] = { 0, 1, 2 };
		if ( T[0]->Flags & T[1]->Flags & T[2]->Flags )
			continue;
		if ( Mirror )
		{
			Exchange(T[0], T[2]);
			Exchange(K[0], K[2]);
		}
		if ( FTriple(T[0]->Point, T[1]->Point, T[2]->Point) <= 0.0f )
		{
			if ( !(PolyFlags & PF_TwoSided) )
				continue;
			Exchange(T[2], T[0]);
			Exchange(K[2], K[0]);
		}
		float* V = &Queue(Queue.Add(3 * QueueStride));
		for ( INT j = 0; j < 3; j++, V += QueueStride )
		{
			V[0] = T[j]->Point.X;
			V[1] = T[j]->Point.Y;
			V[2] = T[j]->Point.Z;
			V[3] = FCode;
			V[4] = bFollow ? (float)(First + t + 1) : 0.0f;
			V[5] = K[j] == 1 ? 1.0f : 0.0f;
			V[6] = K[j] == 2 ? 1.0f : 0.0f;
		}
	}
}

// The batch drawn into the layer, in one draw. Called before anything that
// needs the layer complete or changes what the batch was made for: a new
// scene node, ClearZ, the end of the world, the screen-fixed draws, the end
// of the frame.
#ifdef MMD3D11

void MM_DEVICE::MMFillFlush()
{
	if ( !Queue.Num() )
		return;
	MMFillDrawQueue(&Queue(0), Queue.Num(), QueueProj);
	StatFlush++;
	StatTris += Queue.Num() / (QueueStride * 3);
	Queue.EmptyNoRealloc();
}

void MM_DEVICE::MMFillBgEnd()
{
	MMWireSet(0, 0, 0);
	MMBgUnbind();
}

// The frame copied as it is now: i 0 when the world is done, 1 when the
// weapon and HUD are on too (see MMOpenGL's below).
void MM_DEVICE::MMFillHudCopy(INT i)
{
	FMMBgLayer& B = GMMBg[MM_BG_FILL];
	if ( i < 0 || i > 1 || !B.Now || GMMMatte || MMDevFlag(L"MMGL_FILLHUDDRAW") )
		return;
	if ( i == 1 && HudSerial[0] != Cur.Serial )
		return;
	INT W = 0, H = 0;
	if ( !MMFillCopyFrame(i, W, H) )
		return;
	HudTex[i] = 1;
	HudW[i] = W;
	HudH[i] = H;
	HudSerial[i] = Cur.Serial;
}

#else

void UOpenGLRenderDevice::MMFillFlush()
{
	if ( !Queue.Num() )
		return;
	if ( GMMBgBound >= 0 || !MeshProg || !MMBgBind(MM_BG_FILL) || !GMMBg[MM_BG_FILL].Aux )
	{
		if ( GMMBgBound == MM_BG_FILL )
			MMBgUnbind();
		Queue.Empty();
		return;
	}
	GLint Prog = 0, Vao = 0, Buf = 0, Blend = 0, Depth = 0, DepthMask = 1, Cull = 0, Mask[4] = { 1, 1, 1, 1 };
	FOpenGLBase::glGetIntegerv(GL_CURRENT_PROGRAM, &Prog);
	FOpenGLBase::glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &Vao);
	FOpenGLBase::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &Buf);
	FOpenGLBase::glGetIntegerv(GL_BLEND, &Blend);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_TEST, &Depth);
	FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthMask);
	FOpenGLBase::glGetIntegerv(GL_CULL_FACE, &Cull);
	FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
	FOpenGLBase::glDisable(GL_BLEND);
	FOpenGLBase::glDisable(GL_CULL_FACE);
	FOpenGLBase::glEnable(GL_DEPTH_TEST);
	FOpenGLBase::glDepthMask(GL_TRUE);
	FOpenGLBase::glColorMask(1, 1, 1, 1);
	const GLenum Both[2] = { GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT };
	DrawBuffers(2, Both);
	FOpenGLBase::glUseProgram(MeshProg);
	Matrix4fv(MeshProj, 1, GL_FALSE, QueueProj);
	FOpenGLBase::glBindVertexArray(MeshVao);
	FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, MeshVbo);
	FOpenGLBase::glBufferData(GL_ARRAY_BUFFER, Queue.Num() * sizeof(float), &Queue(0), GL_STREAM_DRAW);
	FOpenGLBase::glDrawArrays(GL_TRIANGLES, 0, Queue.Num() / QueueStride);
	StatFlush++;
	StatTris += Queue.Num() / (QueueStride * 3);
	DrawBuffers(1, Both);
	FOpenGLBase::glUseProgram((GLuint)Prog);
	FOpenGLBase::glBindVertexArray((GLuint)Vao);
	FOpenGLBase::glBindBuffer(GL_ARRAY_BUFFER, (GLuint)Buf);
	if ( Blend ) FOpenGLBase::glEnable(GL_BLEND);
	if ( !Depth ) FOpenGLBase::glDisable(GL_DEPTH_TEST);
	if ( Cull ) FOpenGLBase::glEnable(GL_CULL_FACE);
	FOpenGLBase::glDepthMask((GLboolean)DepthMask);
	FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
	MMBgUnbind();
	Queue.EmptyNoRealloc();
}

void UOpenGLRenderDevice::MMFillBgEnd()
{
	FlushDrawBuffers();
	MMWireSet(0, 0, 0);
	MMBgUnbind();
}

// The frame copied as it is now (layer-sized, as drawn: before any
// downsampling): i 0 when the world is done (end of EndFlash, after the
// screen flash), 1 when the weapon and HUD are on too (Unlock). Where the
// two differ the motion layer counts the pixel as screen-fixed: one copy
// each instead of every weapon and HUD draw made again into the layer.
void UOpenGLRenderDevice::MMFillHudCopy(INT i)
{
	FMMBgLayer& B = GMMBg[MM_BG_FILL];
	if ( i < 0 || i > 1 || !B.Now || GMMMatte || GetContextType() != CONTEXTTYPE_GL3 || !FOpenGLBase::glBlitFramebuffer || MMDevFlag(L"MMGL_FILLHUDDRAW") )
		return;
	if ( i == 1 && HudSerial[0] != Cur.Serial )
		return;
	FlushDrawBuffers();
	const INT Scale = Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const INT W = (Offscreen.IsActive() ? Offscreen.Width : Viewport->SizeX) * Scale;
	const INT H = (Offscreen.IsActive() ? Offscreen.Height : Viewport->SizeY) * Scale;
	if ( W <= 0 || H <= 0 )
		return;
	if ( !HudFbo[i] || HudW[i] != W || HudH[i] != H )
	{
		if ( HudFbo[i] )
		{
			FOpenGLBase::glDeleteFramebuffers(1, &HudFbo[i]);
			FOpenGLBase::glDeleteTextures(1, &HudTex[i]);
		}
		GLint PrevTex = 0, PrevDraw = 0;
		FOpenGLBase::glGetIntegerv(GL_TEXTURE_BINDING_2D, &PrevTex);
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
		FOpenGLBase::glGenTextures(1, &HudTex[i]);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, HudTex[i]);
		FOpenGLBase::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		FOpenGLBase::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		FOpenGLBase::glBindTexture(GL_TEXTURE_2D, (GLuint)PrevTex);
		FOpenGLBase::glGenFramebuffers(1, &HudFbo[i]);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, HudFbo[i]);
		FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, HudTex[i], 0);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
		HudW[i] = W;
		HudH[i] = H;
	}
	GLint Draw = 0, Read = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &Draw);
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &Read);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	if ( Scissor )
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)Draw);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, HudFbo[i]);
	FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)Draw);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)Read);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	HudSerial[i] = Cur.Serial;
}

#endif

// A MOVIEACCUM / MOVIESHOT ... FILL=<share> of pass Key (the frame just
// drawn, W x H): its motion worked out, for the adds that follow (until
// MMFillDone). False: none (the pass's first picture, no layer...).
UBOOL MMFillPrepare(const TCHAR* Key, FLOAT Ratio, INT W, INT H)
{
	Ready = 0;
	FMMBgLayer& B = GMMBg[2];
#ifdef MMD3D11
	if ( Ratio <= 0.0f || !B.On || !B.Now || !B.Drawn || !Cur.Cam.Ok || Cur.Serial < 0 )
		return 0;
#else
	if ( Ratio <= 0.0f || !B.On || !B.Now || !B.Drawn || !B.Fbo || !Cur.Cam.Ok || Cur.Serial < 0 )
		return 0;
#endif
	FPrev* P = FindPrev(Key, 1);
	if ( !P )
		return 0;
	if ( P->S.Serial == Cur.Serial )
		return 0;   // (the same frame twice: nothing moved)
	UBOOL Ok = 0;
	if ( P->S.Cam.Ok )
	{
		const INT N = Cur.Actors.Num();
		TArray<float> Rows;
		Rows.Add((N + 1) * 12);
		RowsOf(FActor(), FState(), &Rows(0));   // number 0: not an actor
		for ( INT i = 0; i < N; i++ )
			RowsOf(Cur.Actors(i), P->S, &Rows((i + 1) * 12));
		static TArray<float> Corners;
		const INT NumTris = CornersOf(Cur, P->S, Corners);
#ifdef MMD3D11
		Ok = MMGpuFillResolve(Key, Cur.Cam, P->S.Cam, &Rows(0), N + 1,
			NumTris ? &Corners(0) : nullptr, NumTris, HudOn() ? HudT() : 0.0f, W, H, Clamp(Ratio, 0.0f, 4.0f));
#else
		Ok = MMGpuFillResolve(Key, B.Tex, B.Depth, B.Aux, B.W, B.H, Cur.Cam, P->S.Cam, &Rows(0), N + 1,
			NumTris ? &Corners(0) : nullptr, NumTris, HudTex[0], HudTex[1], HudOn() ? HudT() : 0.0f, W, H, Clamp(Ratio, 0.0f, 4.0f));
#endif
	}
	P->S.Cam = Cur.Cam;
	P->S.Actors = Cur.Actors;
	P->S.Draws = Cur.Draws;
	P->S.Verts = Cur.Verts;
	P->S.Keys = Cur.Keys;
	P->S.Serial = Cur.Serial;
	Ready = Ok;
	return Ok;
}

void MMFillDone()
{
	if ( Ready )
		MMGpuFillOff();
	Ready = 0;
}

// A take begins or ends: no pass's last picture kept.
void MMFillReset()
{
	for ( INT i = 0; i < NumPrevs; i++ )
		Prevs[i].S.Empty();
	Ready = 0;
	MMGpuFillMotionReset();
}

// MOVIEFILL 1|0: the motion layer made with each frame of a take.
UBOOL MMFillExec(const TCHAR* Cmd, FOutputDevice& Ar, UBOOL bGL3)
{
	if ( !ParseCommand(&Cmd, TEXT("MOVIEFILL")) )
		return 0;
	while ( *Cmd == ' ' )
		Cmd++;
	if ( *Cmd )
	{
		GMMBg[2].On = appAtoi(Cmd) != 0 && bGL3;
		GMMBg[2].Float = 1;
		GMMBg[2].NoRead = 1;
		GMMBg[2].Clear = FPlane(0, 0, 0, 1);
		if ( GMMBg[2].On )
		{
			MMActorHookInstall();
		}
	}
	Ar.Logf(TEXT("%ls: motion blur fill %ls"), MM_LOG, GMMBg[2].On ? TEXT("on") : (bGL3 ? TEXT("off") : TEXT("off (needs OpenGL 3)")));
	return 1;
}
