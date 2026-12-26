/*=============================================================================
	MM_Wire.cpp: the world as lines and plain surfaces, for a custom shader with
	//@wire (FMMWire; its settings are made in MM_Shaders.cpp, Block).

	LINES. Drawing BSP polygons with glPolygonMode shows how the engine cut them,
	not the map: polygons arrive clipped to the screen and near plane, as
	triangle fans, and split along BSP planes. So BSP lines are built here:
	each drawn polygon contributes its node's unclipped vertices; an edge
	shared by two coplanar faces (across surfaces unless Borders), including
	T-junction overlaps, is dropped. The rest is drawn once per frame after
	everything that can hide it, depth-tested against the filled faces.
	Meshes draw their own edges, or quads worked out here with Quads.

	SURFACES. Faces are filled and offset back, so lines behind them are hidden.
	With what, the shaders work out for every pixel by themselves (WireColor.w from
	6 up, OpenGL_ShaderWriter.h), from where it and the ones beside it are: no
	normals are needed, and nothing changes between two draws of one kind.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include <vector>
#include <map>
#include <array>
#include <unordered_set>
#include <set>
#include <algorithm>
#include <math.h>
#include <string.h>

static FMMWire Look;              // how it is drawn (MMWireAs)

namespace MMWire
{
	struct FEdge
	{
		FVector A, B;      // world
		FVector N;         // the face's normal
		INT     iSurf;
		FColor  C;
	};
	static std::vector<FEdge>   Edges;
	static std::unordered_set<INT> Nodes;   // already taken this scene node
	static FSceneNode*          Frame = nullptr;
	static ULevel*              Level = nullptr;
}

// A drawn map polygon's node, for the wireframe's lines.
void UOpenGLRenderDevice::MMWireCollect(FSceneNode* InFrame, FSurfaceInfo& Surface, FSurfaceFacet& Facet)
{
	using namespace MMWire;
	if ( InFrame != Frame && Frame )
		MMWireFlush();
	Frame = InFrame;
	ULevel* L = Surface.Level;
	if ( !L || !L->Model )
		return;
	Level = L;
	UModel* M = L->Model;
	FColor C(255, 255, 255, 255);
	if ( Look.TextureLines && Surface.Texture && Surface.Texture->MaxColor )
		C = *Surface.Texture->MaxColor;
	for ( FSavedPoly* P = Facet.Polys; P; P = P->Next )
	{
		const INT iNode = P->iNode;
		if ( iNode < 0 || iNode >= M->Nodes.Num() )
			continue;
		if ( !Nodes.insert(iNode).second )
			continue;
		const FBspNode& Node = M->Nodes(iNode);
		const INT n = Node.NumVertices;
		if ( n < 3 || Node.iVertPool < 0 || Node.iVertPool + n > M->Verts.Num() )
			continue;
		const FVector Nrm(Node.Plane.X, Node.Plane.Y, Node.Plane.Z);
		for ( INT i = 0; i < n; i++ )
		{
			const INT a = M->Verts(Node.iVertPool + i).pVertex;
			const INT b = M->Verts(Node.iVertPool + (i + 1) % n).pVertex;
			if ( a < 0 || b < 0 || a >= M->Points.Num() || b >= M->Points.Num() )
				continue;
			FEdge E;
			E.A = M->Points(a);
			E.B = M->Points(b);
			E.N = Nrm;
			E.iSurf = Node.iSurf;
			E.C = C;
			Edges.push_back(E);
		}
	}
}

// The lines of the scene node so far: worked out and drawn (see the top).
void UOpenGLRenderDevice::MMWireFlush()
{
	using namespace MMWire;
	FSceneNode* F = Frame;
	Frame = nullptr;
	Nodes.clear();
	if ( !F || Edges.empty() || !m_pDraw3DLine )
	{
		Edges.clear();
		return;
	}

	// Each edge on its line: a line is its direction (one way round) and the
	// point on it nearest the origin, both rounded, so the pieces of one
	// edge, made from different corners, meet on the same line.
	struct FSeg { FLOAT T0, T1; INT e; };
	struct FLine { FVector O, D; std::vector<FSeg> Segs; };
	std::map<std::array<INT, 6>, FLine> Lines;
	for ( INT e = 0; e < (INT)Edges.size(); e++ )
	{
		const FEdge& E = Edges[e];
		FVector D = E.B - E.A;
		const FLOAT Len = D.Size();
		if ( Len < 0.05f )
			continue;
		D /= Len;
		if ( D.X < -1e-4f || (Abs(D.X) <= 1e-4f && (D.Y < -1e-4f || (Abs(D.Y) <= 1e-4f && D.Z < 0.f))) )
			D = -D;
		const FVector P0 = E.A - D * (E.A | D);
		const std::array<INT, 6> K = { appRound(D.X * 512.f), appRound(D.Y * 512.f), appRound(D.Z * 512.f),
			appRound(P0.X * 2.f), appRound(P0.Y * 2.f), appRound(P0.Z * 2.f) };
		FLine& L = Lines[K];
		if ( L.Segs.empty() )
		{
			L.O = P0;
			L.D = D;
		}
		FLOAT t0 = (E.A - L.O) | L.D, t1 = (E.B - L.O) | L.D;
		if ( t0 > t1 )
			Exchange(t0, t1);
		L.Segs.push_back({ t0, t1, e });
	}

	const FLOAT CosMerge = appCos(0.5f * PI / 180.0f);   // (as good as flat: rounding)
	MMWireSecond();   // lines, not pushed back
	const DWORD LineFlags = LINE_DepthCued;
	std::vector<FLOAT> Ts;
	for ( auto& It : Lines )
	{
		FLine& L = It.second;
		Ts.clear();
		for ( const FSeg& S : L.Segs )
		{
			Ts.push_back(S.T0);
			Ts.push_back(S.T1);
		}
		std::sort(Ts.begin(), Ts.end());
		// a run of pieces drawn as one line
		FLOAT RunA = 0.f, RunB = 0.f;
		INT RunE = -1;
		auto EndRun = [&]()
		{
			if ( RunE >= 0 && RunB - RunA > 0.05f )
			{
				const FEdge& E = Edges[RunE];
				FPlane Col(E.C.R / 255.f, E.C.G / 255.f, E.C.B / 255.f, 1.f);
				(this->*m_pDraw3DLine)(F, Col, LineFlags, L.O + L.D * RunA, L.O + L.D * RunB);
			}
			RunE = -1;
		};
		for ( size_t i = 0; i + 1 < Ts.size(); i++ )
		{
			const FLOAT a = Ts[i], b = Ts[i + 1];
			if ( b - a < 0.05f )
				continue;
			const FLOAT Mid = 0.5f * (a + b);
			INT Cover[3], n = 0;
			for ( const FSeg& S : L.Segs )
				if ( S.T0 <= Mid && Mid <= S.T1 )
				{
					if ( n < 3 )
						Cover[n] = S.e;
					n++;
				}
			UBOOL Draw = n > 0;
			if ( n == 2 )
			{
				const FEdge& E1 = Edges[Cover[0]];
				const FEdge& E2 = Edges[Cover[1]];
				// inside one face: flat with each other, and the same surface (or any, without Borders)
				if ( (E1.N | E2.N) >= CosMerge && (!Look.Borders || E1.iSurf == E2.iSurf) )
					Draw = 0;
			}
			if ( Draw )
			{
				if ( RunE >= 0 && Abs(a - RunB) < 0.05f )
					RunB = b;
				else
				{
					EndRun();
					RunA = a;
					RunB = b;
					RunE = Cover[0];
				}
			}
			else
				EndRun();
		}
		EndRun();
	}
	Edges.clear();
	FlushDrawBuffers();
}

/*-----------------------------------------------------------------------------
	Meshes as quads (Quads): a mesh is made of triangles, and
	its wireframe shows every one. Two triangles that share an edge which
	is the longer diagonal of both, and that are near flat with each other
	(within QuadAngle degrees), are paired into a quad and the edge between
	them left out - best pairs first, each triangle in one pair at most, as
	modelling programs turn triangles into quads. The rest of the edges are
	drawn once each. A single polygon (DrawGouraudPolygon) shows only its
	outline. The first-person weapon keeps the triangle lines (it is drawn
	with its own depth range, which these lines do not have).

	The pairs are decided once and kept, so they do not change from frame to
	frame as the mesh moves (UT's meshes are coarse and their animation
	moves each point a little on its own: decided anew every frame, the pairs
	- and the lines - would flicker). What stays the same from frame to frame
	is each point's place on the texture (U, V): so a triangle is known by
	its three texture places, an edge by its two, and what is decided is
	kept for the mesh and its texture. A triangle is decided on the first
	time it is seen: paired then, or never. Two triangles seen for the first
	time together (turning towards the camera) can still be paired then; one
	already drawn as a triangle keeps its lines. So no line ever comes or
	goes from one frame to the next because of the pairing.
-----------------------------------------------------------------------------*/

static const FLOAT QuadAngle = 40.0f;

namespace MMQuad
{
	typedef unsigned long long FUV;                 // a texture place: U and V, as their bits
	typedef std::pair<FUV, FUV> FEdgeKey;            // low first
	typedef std::array<FUV, 3> FTriKey;              // sorted
	struct FMeshPairs
	{
		std::set<FEdgeKey> Hidden;                   // the edges inside quads
		std::set<FTriKey>  Paired;                   // the triangles in them
		std::set<FTriKey>  Seen;                     // every triangle ever decided on
	};
	static std::map<std::pair<const void*, const void*>, FMeshPairs> Known;   // by mesh and texture

	static inline unsigned Bits(FLOAT F) { unsigned B; memcpy(&B, &F, 4); return B; }
	static inline FUV UVOf(const FTransTexture& P) { return ((FUV)Bits(P.U) << 32) | (FUV)Bits(P.V); }
}

void UOpenGLRenderDevice::MMWireMeshLines(const FSceneNode* InFrame, const FTransTexture* Pts, INT NumPts, UBOOL bTriangles, const FTextureInfo* Info)
{
	using namespace MMQuad;
	if ( !InFrame || !Pts || NumPts < 3 || !m_pDraw3DLine )
		return;
	FSceneNode* F = const_cast<FSceneNode*>(InFrame);
	// a point: its place on the texture and in the level, exactly (the same
	// point of the mesh comes in the same each time it is used in a draw)
	struct FKey
	{
		FUV UV;
		unsigned X, Y, Z;
		bool operator<(const FKey& O) const
		{
			if ( UV != O.UV ) return UV < O.UV;
			if ( X != O.X ) return X < O.X;
			if ( Y != O.Y ) return Y < O.Y;
			return Z < O.Z;
		}
	};
	std::map<FKey, INT> VIndex;
	std::vector<FVector> V;
	std::vector<FUV> VUV;
	auto Vert = [&](const FTransTexture& P) -> INT
	{
		const FKey K{ UVOf(P), Bits(P.Point.X), Bits(P.Point.Y), Bits(P.Point.Z) };
		auto It = VIndex.find(K);
		if ( It != VIndex.end() )
			return It->second;
		const INT i = (INT)V.size();
		VIndex[K] = i;
		V.push_back(P.Point);
		VUV.push_back(K.UV);
		return i;
	};
	std::vector<std::pair<INT, INT>> Draw;   // edges to draw (vertex indices)
	if ( !bTriangles )
	{
		std::vector<INT> Idx;
		for ( INT i = 0; i < NumPts; i++ )
			Idx.push_back(Vert(Pts[i]));
		for ( INT i = 0; i < NumPts; i++ )
			Draw.push_back({ Idx[i], Idx[(i + 1) % NumPts] });
	}
	else
	{
		const void* MeshKey = GMMDrawActor ? (const void*)GMMDrawActor->Mesh : nullptr;
		const void* TexKey = Info ? (const void*)Info->Texture : nullptr;
		FMeshPairs& Mine = Known[{ MeshKey, TexKey }];

		const INT NT = NumPts / 3;
		std::vector<std::array<INT, 3>> T(NT);
		std::vector<FVector> N(NT);
		std::vector<FTriKey> TK(NT);
		for ( INT t = 0; t < NT; t++ )
		{
			for ( INT k = 0; k < 3; k++ )
				T[t][k] = Vert(Pts[t * 3 + k]);
			N[t] = ((V[T[t][1]] - V[T[t][0]]) ^ (V[T[t][2]] - V[T[t][0]])).SafeNormal();
			TK[t] = { VUV[T[t][0]], VUV[T[t][1]], VUV[T[t][2]] };
			std::sort(TK[t].begin(), TK[t].end());
		}
		auto EdgeKeyOf = [&](std::pair<INT, INT> e)
		{
			FUV a = VUV[e.first], b = VUV[e.second];
			if ( a > b )
				std::swap(a, b);
			return FEdgeKey(a, b);
		};
		// each edge (low index first) and the triangles that have it
		std::map<std::pair<INT, INT>, std::vector<INT>> E;
		for ( INT t = 0; t < NT; t++ )
			for ( INT k = 0; k < 3; k++ )
			{
				INT a = T[t][k], b = T[t][(k + 1) % 3];
				if ( a == b )
					continue;
				if ( a > b )
					Exchange(a, b);
				E[{ a, b }].push_back(t);
			}
		// new pairs, among the triangles not paired yet: flat enough, and the
		// shared edge the longest of both
		const FLOAT CosQ = appCos(QuadAngle * PI / 180.0f);
		struct FCand { FLOAT Score; INT t1, t2; std::pair<INT, INT> e; };
		std::vector<FCand> Cand;
		auto Longest = [&](INT t, std::pair<INT, INT> e)
		{
			const FLOAT L = (V[e.first] - V[e.second]).SizeSquared();
			for ( INT k = 0; k < 3; k++ )
			{
				const INT a = T[t][k], b = T[t][(k + 1) % 3];
				if ( (V[a] - V[b]).SizeSquared() > L * 1.0001f )
					return false;
			}
			return true;
		};
		for ( auto& It : E )
		{
			if ( It.second.size() != 2 )
				continue;
			const INT t1 = It.second[0], t2 = It.second[1];
			if ( VUV[It.first.first] == VUV[It.first.second] || TK[t1] == TK[t2] )
				continue;
			// (only two triangles never seen before are paired: one already drawn
			// as a triangle keeps its lines, so no line ever goes away later)
			if ( Mine.Seen.count(TK[t1]) || Mine.Seen.count(TK[t2]) )
				continue;
			const FLOAT D = N[t1] | N[t2];
			if ( D < CosQ || !Longest(t1, It.first) || !Longest(t2, It.first) )
				continue;
			Cand.push_back({ D, t1, t2, It.first });
		}
		std::sort(Cand.begin(), Cand.end(), [](const FCand& A, const FCand& B) { return A.Score > B.Score; });
		INT Made = 0;
		for ( const FCand& C : Cand )
			if ( !Mine.Paired.count(TK[C.t1]) && !Mine.Paired.count(TK[C.t2]) )
			{
				Mine.Paired.insert(TK[C.t1]);
				Mine.Paired.insert(TK[C.t2]);
				Mine.Hidden.insert(EdgeKeyOf(C.e));
				Made++;
			}
		// (test: MMGL_QUADLOG=1 - new pairs as they are made; they should
		// stop coming after a mesh has been seen from all round)
		static INT bLog = -1;
		if ( bLog < 0 )
			bLog = MMDevFlag(L"MMGL_QUADLOG");
		if ( bLog && Made )
			debugf(TEXT("MMQUAD %ls tex %ls: %i new pairs, %i in all, %i triangles drawn"),
				GMMDrawActor ? GMMDrawActor->GetName() : TEXT("-"), (Info && Info->Texture) ? Info->Texture->GetName() : TEXT("-"),
				Made, (INT)Mine.Hidden.size(), NT);
		for ( INT t = 0; t < NT; t++ )
			Mine.Seen.insert(TK[t]);
		for ( auto& It : E )
			if ( !Mine.Hidden.count(EdgeKeyOf(It.first)) )
				Draw.push_back(It.first);
	}
	MMWireSecond();
	FPlane Col(1.f, 1.f, 1.f, 1.f);
	if ( Look.TextureLines && Info && Info->MaxColor )
		Col = FPlane(Info->MaxColor->R / 255.f, Info->MaxColor->G / 255.f, Info->MaxColor->B / 255.f, 1.f);
	for ( const auto& D : Draw )
		(this->*m_pDraw3DLine)(F, Col, LINE_DepthCued, V[D.first].TransformPointBy(F->Uncoords), V[D.second].TransformPointBy(F->Uncoords));
	FlushDrawBuffers();
}

/*-----------------------------------------------------------------------------
	A frame of it.

	Between the first scene node and EndFlash, every world, mesh and sprite
	draw asks MMWireBegin how to draw. Hidden lines are removed the old way:
	each polygon is filled, offset slightly back, then its edges drawn, so
	whatever is drawn in front covers the lines behind in any order. State
	changes go through MMWireSet, which flushes only when something changes.
-----------------------------------------------------------------------------*/

UBOOL  GMMWire = 0, GMMWireNow = 0, GMMWirePending = 0;
UBOOL  GMMWireChild = 0;
DWORD  GMMWireStrip = 0;

// The colours as they have to be drawn (MMExactColour).
static FPlane DrawWorldAs, DrawLine, DrawModel[FMMWire::MODELS], DrawTeam[4];

// Are a model's lines worked out here (MMWireMeshLines), or simply drawn?
UBOOL MMWireQuads()
{
	return Look.Quads;
}

void MMWireAs(const FMMWire* W)
{
	GMMWire = W != nullptr;
	if ( W )
		Look = *W;
}

// What has to be drawn for C to be on the screen: with bBlit the last blit still applies the
// renderer's brightness and gamma.
FPlane MMExactColour(const FPlane& In, UBOOL bBlit, const FPlane& Gamma)
{
	FLOAT C[3] = { In.X, In.Y, In.Z };
	if ( bBlit )
	{
		const FLOAT G[3] = { Gamma.X, Gamma.Y, Gamma.Z };
		FLOAT M = 0.0f;
		for ( INT k = 0; k < 3; k++ )
		{
			C[k] = (C[k] > 0.0f && G[k] > 0.0f) ? appPow(C[k], 1.0f / G[k]) : C[k];
			M = Max(M, C[k]);
		}
		const FLOAT W = FOpenGLBase::GetShaderBrightness();
		if ( M > 0.0f && W > 1.0f )
		{
			// brightness W > 1 maps the strongest channel m to
			// W m - (W-1) m^2: solve for m
			const FLOAT D = Max(W * W - 4.0f * (W - 1.0f) * M, 0.0f);
			const FLOAT m = (W - appSqrt(D)) / (2.0f * (W - 1.0f));
			for ( INT k = 0; k < 3; k++ )
				C[k] = Clamp(C[k] * m / M, 0.0f, 1.0f);
		}
		else if ( W < 1.0f && W > 0.0f )
			for ( INT k = 0; k < 3; k++ )
				C[k] = Clamp(C[k] / W, 0.0f, 1.0f);
	}
	return FPlane(C[0], C[1], C[2], In.W);
}

// GL state last set by MMWireSet.
static UBOOL GMMWLine = 0, GMMWOffset = 0;
static INT   GMMWColour = 0;   // 0 as drawn, 3 matte colour, 4 raw (GMMFillCol)

void UOpenGLRenderDevice::MMWireSet(UBOOL bLine, INT Colour, UBOOL bOffset)
{
	const UBOOL bColourOk = (FGlobalRender_UBO::Buffer != 0) && FOpenGLBase::glNamedBufferSubData;
	if ( !bColourOk )
		Colour = 0;
	static FPlane SentMatte(0, 0, 0, 0), SentFill(-1, -1, -1, -1);
	if ( bLine == GMMWLine && Colour == GMMWColour && bOffset == GMMWOffset
		&& (Colour != 3 || SentMatte == GMMMatteCol) && (Colour != 4 || SentFill == GMMFillCol) )
		return;
	FlushDrawBuffers();
	if ( bLine != GMMWLine )
	{
		FOpenGLBase::glPolygonMode(GL_FRONT_AND_BACK, bLine ? GL_LINE : GL_FILL);
		GMMWLine = bLine;
	}
	if ( bOffset != GMMWOffset )
	{
		if ( bOffset )
		{
			FOpenGLBase::glPolygonOffset(1.0f, 2.0f);
			FOpenGLBase::glEnable(GL_POLYGON_OFFSET_FILL);
		}
		else
		{
			FOpenGLBase::glDisable(GL_POLYGON_OFFSET_FILL);
			FOpenGLBase::glPolygonOffset(-1.0f, -1.0f);   // as the renderer keeps it
		}
		GMMWOffset = bOffset;
	}
	if ( Colour != GMMWColour || (Colour == 3 && SentMatte != GMMMatteCol) || (Colour == 4 && SentFill != GMMFillCol) )
	{
		if ( Colour == 3 )   // Alpha Matte's colour for this draw. (The matte layer gets no gamma.)
		{
			const FPlane C = MMExactColour(GMMMatteCol, ColorCorrectionMode == CC_UseFramebuffer && !GMMMatteBgDrawing, GlobalRenderData.ColorCorrection);
			GlobalRenderData.WireColor = FPlane(C.X, C.Y, C.Z, 1.0f);
			SentMatte = GMMMatteCol;
		}
		else if ( Colour == 4 )   // raw, W included: a wireframe's (MMWireDecide), fill layer ids (MM_Fill.cpp), cutout mode (MM_Matte.cpp)
		{
			GlobalRenderData.WireColor = GMMFillCol;
			SentFill = GMMFillCol;
		}
		else
			GlobalRenderData.WireColor = FPlane(0.0f, 0.0f, 0.0f, 0.0f);
		GlobalRenderData.BufferAll();
		GMMWColour = Colour;
	}
}

// Whether MMWireSet's current colour mode is Colour.
UBOOL MMWireColourIs(INT Colour)
{
	return GMMWColour == Colour;
}

// Mesh kind: 3 first-person weapon, 1 any other mesh.
INT UOpenGLRenderDevice::MMMeshKind()
{
	return (GUglyHackFlags & HACKFLAGS_NoNearZ) ? 3 : 1;
}

// Which of the models the mesh drawn now is (MM_ActorHook.cpp knows whose it is), and its
// team if it shows one: 0 to 3, or -1.
static INT ModelOf(INT Kind, UViewport* Viewport, INT& Team)
{
	static UClass *Spectator = nullptr, *Carcass = nullptr, *Pickup = nullptr, *Flag[2] = {};
	static UBOOL Looked = 0;
	Team = -1;
	AActor* A = GMMActorHookOk ? GMMDrawActor : nullptr;
	const APlayerPawn* Me = Viewport ? (const APlayerPawn*)Viewport->Actor : nullptr;
	const UBOOL Gun = Kind == 3 || MMGunActor(Viewport);
	if ( !A && !Gun )
		return FMMWire::OTHERS;
	if ( !Looked || !Spectator )
	{
		Looked = 1;
		Spectator = FindObject<UClass>(ANY_PACKAGE, TEXT("Spectator"));
		Carcass = FindObject<UClass>(ANY_PACKAGE, TEXT("Carcass"));
		Pickup = FindObject<UClass>(ANY_PACKAGE, TEXT("Inventory"));
		Flag[0] = FindObject<UClass>(ANY_PACKAGE, TEXT("RedFlag"));
		Flag[1] = FindObject<UClass>(ANY_PACKAGE, TEXT("BlueFlag"));
	}
	// (the gun is of whoever is watched; what somebody owns is on him, what lies about is
	// nobody's)
	AActor* P = Gun ? MMWatched(Viewport) : A->bIsPawn ? A : A->Owner && A->Owner->bIsPawn && Pickup && A->IsA(Pickup) ? A->Owner : nullptr;
	if ( Gun || (P && !(Spectator && P->IsA(Spectator))) )
	{
		const APlayerReplicationInfo* Info = P && P->bIsPawn ? ((APawn*)P)->PlayerReplicationInfo : nullptr;
		if ( Look.Teams && Info && Info->Team < 4 && Me && Me->GameReplicationInfo && Me->GameReplicationInfo->bTeamGame )
			Team = Info->Team;
		return Gun ? FMMWire::GUN : FMMWire::PLAYERS;
	}
	if ( Carcass && A->IsA(Carcass) )
		return FMMWire::PLAYERS;
	for ( INT i = 0; i < 2; i++ )
		if ( Look.Teams && Flag[i] && A->IsA(Flag[i]) )
			Team = i;
	return Pickup && A->IsA(Pickup) ? FMMWire::PICKUPS : FMMWire::OTHERS;
}

// How the next draw is made:
//   0 skipped, 1 normally,
//   2 mesh filled then outlined (call MMWireSecond, draw again),
//   3 BSP filled, outline collected (MMWireCollect), 4 filled only,
//   5 mesh outline only, 6 BSP outline only.
// GMMWireStrip: the flags to draw without (fills and lines are flat colours).
INT UOpenGLRenderDevice::MMWireBegin(INT Kind, DWORD PolyFlags)
{
	GMMWireStrip = 0;
	MMDevCountDraw(Kind);
	MMBloomTag(Kind);
	MMHudOnTop(Kind);
	if ( Kind == 3 || (Kind == 1 && MMGunActor(Viewport)) )
		MMGunDrawn();
	// The weapon is drawn last; read the depth before it unless wanted.
	if ( Kind == 3 && !GMMDepthGot && !MMDepthWeapon() )
		MMDepthPoint();
	if ( GMMDepthViewNow && Kind == 3 && !MMDepthWeapon() )
		return 0;
	// Clean plate: no first-person gun (even after the world: some views
	// draw it after EndFlash), no decals.
	if ( GMMClean && !GIsEditor )
	{
		if ( Kind == 3 && GMMCleanGun )
			return 0;
		if ( Kind != 0 && GMMCleanDecals && (GUglyHackFlags & HACKFLAGS_DrawingDecal) && !GMMWorldDone )
			return 0;
	}
	// Matte frame: each world draw coloured, normal or skipped (MM_Matte.cpp).
	if ( GMMMatte && !GMMWireNow && !GMMWorldDone && !GIsEditor )
	{
		const INT Draw = MMMatteRule(Kind, PolyFlags);
		MMWireSet(0, (Draw && GMMMatteCol.W > 0.5f) ? 3 : 0, 0);
		return Draw;
	}
	return MMWireDecide(Kind, PolyFlags);
}

// MMWireBegin's part for a wireframe frame, with its return codes.
INT UOpenGLRenderDevice::MMWireDecide(INT Kind, DWORD PolyFlags)
{
	if ( !GMMWireNow )
		return 1;
	// Nothing seen through child scene nodes, and no decals.
	if ( GMMWireChild || (Kind != 0 && (GUglyHackFlags & HACKFLAGS_DrawingDecal)) )
		return 0;
	if ( (PolyFlags & PF_Invisible) && !(PolyFlags & PF_FakeBackdrop) )
		return 0;
	const UBOOL Glass = (PolyFlags & (PF_Translucent | PF_Modulated | PF_AlphaBlend)) != 0, Holes = (PolyFlags & PF_Masked) != 0;
	INT As, Shade, Team = -1;
	FPlane C;
	if ( Kind == 2 || (Kind != 0 && Glass) )
	{
		As = Look.Effects ? FMMWire::NORMAL : FMMWire::HIDDEN;
		Shade = FMMWire::TEXTURES;
	}
	else if ( Kind == 0 )
	{
		As = Look.World;
		if ( As != FMMWire::NORMAL && As != FMMWire::HIDDEN && (Glass || Holes) )
			As = Glass ? Look.Glass : Look.Holes;
		if ( As == FMMWire::SHADED_LINES && Look.World == FMMWire::SHADED )
			As = FMMWire::SHADED;
		Shade = Look.Shade;
		C = DrawWorldAs;
	}
	else
	{
		const INT M = ModelOf(Kind, Viewport, Team);
		As = Look.Model[M].As;
		Shade = Look.ModelShade;
		C = Team >= 0 ? DrawTeam[Team] : DrawModel[M];
	}
	if ( As == FMMWire::HIDDEN )
		return 0;
	if ( As == FMMWire::NORMAL )
	{
		MMWireSet(0, 0, 0);
		return 1;
	}
	GMMWireStrip = PF_Translucent | PF_Modulated | PF_AlphaBlend | PF_Masked | PF_Invisible;
	if ( As == FMMWire::LINES )
	{
		// outline only: hides nothing
		if ( Kind == 0 )
			return 6;
		MMWireSecond();
		return 5;
	}
	// filled, offset back to hide the lines behind. A texture's holes stay holes.
	if ( Holes )
		GMMWireStrip &= ~PF_Masked;
	GMMFillCol = FPlane(C.X, C.Y, C.Z, 6.0f + Shade);
	MMWireSet(0, 4, 1);
	return As == FMMWire::SHADED ? 4 : Kind == 0 ? 3 : 2;
}

// Polygon mode and offset put back as MMWireSet last set them (after a draw
// of MM_Background.cpp's own that changed them).
void UOpenGLRenderDevice::MMWireStateBack()
{
	if ( FOpenGLBase::glPolygonMode )
		FOpenGLBase::glPolygonMode(GL_FRONT_AND_BACK, GMMWLine ? GL_LINE : GL_FILL);
	if ( GMMWOffset )
	{
		FOpenGLBase::glPolygonOffset(1.0f, 2.0f);
		FOpenGLBase::glEnable(GL_POLYGON_OFFSET_FILL);
	}
	else
	{
		FOpenGLBase::glDisable(GL_POLYGON_OFFSET_FILL);
		FOpenGLBase::glPolygonOffset(-1.0f, -1.0f);
	}
}

// Lines from now on, in their colour or that of their texture.
void UOpenGLRenderDevice::MMWireSecond()
{
	GMMFillCol = Look.TextureLines ? FPlane(1.0f, 1.0f, 1.0f, 10.0f) : FPlane(DrawLine.X, DrawLine.Y, DrawLine.Z, 7.0f);
	MMWireSet(1, 4, 0);
}

// End of a wireframe frame's world: HUD and menus draw normally.
void UOpenGLRenderDevice::MMWireEnd()
{
	MMWireFlush();
	MMWireSet(0, 0, 0);
	FlushDrawBuffers();
	if ( FOpenGLBase::glLineWidth )
		FOpenGLBase::glLineWidth(1.0f);
	GMMWireNow = 0;
}

// What the shaders work the surfaces' colours out from (OpenGL_ShaderWriter.h).
void UOpenGLRenderDevice::MMWireLook(FSceneNode* Frame)
{
	const UBOOL Blit = ColorCorrectionMode == CC_UseFramebuffer;
	const FPlane& G = GlobalRenderData.ColorCorrection;
	const FLOAT S = (FLOAT)Max<INT>((INT)Offscreen.RenderTargetScale, 1);
	const FLOAT W = Max(Frame->X * S, 1.0f), H = Max(Frame->Y * S, 1.0f), X = Frame->XB * S, Y = (Viewport->SizeY - Frame->Y - Frame->YB) * S;
	FPlane* L = GlobalRenderData.WireLook;
	L[0] = FPlane(2.0f / W, 2.0f / H, -1.0f - 2.0f * X / W, -1.0f - 2.0f * Y / H);
	L[1] = FPlane(Frame->Coords.XAxis.X, Frame->Coords.XAxis.Y, Frame->Coords.XAxis.Z, Clamp(Look.Soften, 0.0f, 1.0f));
	L[2] = FPlane(Frame->Coords.YAxis.X, Frame->Coords.YAxis.Y, Frame->Coords.YAxis.Z, 0.0f);
	L[3] = FPlane(Frame->Coords.ZAxis.X, Frame->Coords.ZAxis.Y, Frame->Coords.ZAxis.Z, 0.0f);
	L[4] = MMExactColour(Look.Floor, Blit, G);
	L[5] = MMExactColour(Look.Ceiling, Blit, G);
	const FLOAT Turn = Look.LightTurn * PI / 180.0f, Up = Look.LightHeight * PI / 180.0f;
	L[6] = FPlane(appCos(Up) * appCos(Turn), appCos(Up) * appSin(Turn), appSin(Up), Clamp(Look.LightStrength, 0.0f, 1.0f));
	L[7] = MMExactColour(Look.FadeColour, Blit, G);
	L[7].W = Look.Fade > 1.0f ? 1.0f / Look.Fade : 0.0f;
	GlobalRenderData.BufferAll();

	static const FPlane Teams[4] = { FPlane(1.0f, 0.094f, 0.0f, 1.0f), FPlane(0.1f, 0.38f, 1.0f, 1.0f), FPlane(0.1f, 0.85f, 0.2f, 1.0f), FPlane(1.0f, 0.84f, 0.1f, 1.0f) };
	for ( INT i = 0; i < 4; i++ )
		DrawTeam[i] = MMExactColour(Teams[i], Blit, G);
	for ( INT i = 0; i < FMMWire::MODELS; i++ )
		DrawModel[i] = MMExactColour(Look.Model[i].Colour, Blit, G);
	DrawWorldAs = MMExactColour(Look.Shade == FMMWire::FACING ? Look.Wall : Look.Colour, Blit, G);
	DrawLine = MMExactColour(Look.Line, Blit, G);
}

// First scene node of a wireframe frame: clear to the background colour and
// empty the depth (the game does not clear the screen), then draw the world
// as lines.
void UOpenGLRenderDevice::MMWireFrameBegin(FSceneNode* Frame)
{
	GMMWirePending = 0;
	FPlane Back = MMExactColour(Look.Back, ColorCorrectionMode == CC_UseFramebuffer, GlobalRenderData.ColorCorrection);
	Back.W = 1.0f;
	(this->*m_pFillScreen)( nullptr, &Back, 0);
	FlushDrawBuffers();
	// the fill wrote depth as well: clear it with depth writes enabled
	GLint DepthWrite = GL_TRUE;
	FOpenGLBase::glGetIntegerv(GL_DEPTH_WRITEMASK, &DepthWrite);
	GLint Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	if ( Scissor )
		FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glDepthMask(GL_TRUE);
	FOpenGLBase::glClearDepthf(1.0f);
	FOpenGLBase::glClear(GL_DEPTH_BUFFER_BIT);
	FOpenGLBase::glDepthMask(DepthWrite ? GL_TRUE : GL_FALSE);
	if ( Scissor )
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);

	// the fill changed program and state: set the scene up again
	(this->*m_pSetSceneNode)(Frame);
	GMMWLine = 0;
	GMMWOffset = 0;
	GMMWColour = 0;
	MMWireLook(Frame);
	// line width in output pixels regardless of supersampling
	if ( FOpenGLBase::glLineWidth )
		FOpenGLBase::glLineWidth(Clamp(Look.Width, 1.0f, 8.0f) * Max<INT>((INT)Offscreen.RenderTargetScale, 1));
	GMMWireNow = 1;
	MMWireSecond();
}
