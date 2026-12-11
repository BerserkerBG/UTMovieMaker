/*=============================================================================
	MM_Wire.cpp: wireframe frames, the wire layer, and BSP outlines.

	Drawing BSP polygons with glPolygonMode shows how the engine cut them,
	not the map: polygons arrive clipped to the screen and near plane, as
	triangle fans, and split along BSP planes. So BSP lines are built here:
	each drawn polygon contributes its node's unclipped vertices; an edge
	shared by two coplanar faces (normals within MergeAngle; across surfaces
	unless SURFS=0), including T-junction overlaps, is dropped. The rest is
	drawn once per frame after everything that can hide it, depth-tested
	against the filled faces.

	Faces themselves are filled with the background colour and offset back
	(MMWireBegin), so lines behind them are hidden. Meshes draw their own
	edges, or quads worked out here with QUADS=1.

	Shared with MMD3D11 (the outlines, the quads, how each draw is made:
	MMWireDecide); the state each renderer sets itself (MMWireSet), and the
	wire layer behind the scenes is MMOpenGL's only.
=============================================================================*/

#ifdef MMD3D11
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#define MM_DEVICE UMMD3D11RenderDevice
#define MM_LINE3D(F, C, Fl, A, B) Draw3DLine(F, C, Fl, A, B)
#define MM_CAN_LINE 1
#define MM_FLUSH() DrawBatches()
#else
#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#define MM_DEVICE UOpenGLRenderDevice
#define MM_LINE3D(F, C, Fl, A, B) (this->*m_pDraw3DLine)(F, C, Fl, A, B)
#define MM_CAN_LINE (m_pDraw3DLine != nullptr)
#define MM_FLUSH() FlushDrawBuffers()
#endif
#include <vector>
#include <map>
#include <array>
#include <unordered_set>
#include <set>
#include <algorithm>
#include <math.h>
#include <string.h>

FLOAT GMMWireMergeAngle = 0.0f;   // degrees: faces closer to flat with each other than this share no line (at least 0.5: rounding)
UBOOL GMMWireSurfs = 1;           // merge across different surfaces too (0: every surface keeps its outline)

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

// Whether outlines are waiting to be drawn (MMWireFlush).
UBOOL MMWireHasEdges()
{
	return !MMWire::Edges.empty();
}

// A drawn map polygon's node, for the wireframe's lines.
void MM_DEVICE::MMWireCollect(FSceneNode* InFrame, FSurfaceInfo& Surface, FSurfaceFacet& Facet)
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
	if ( GMMWireLine.W > 0.5f )
		C = FColor((BYTE)Clamp(appRound(GMMWireLine.X * 255.f), 0, 255), (BYTE)Clamp(appRound(GMMWireLine.Y * 255.f), 0, 255), (BYTE)Clamp(appRound(GMMWireLine.Z * 255.f), 0, 255), 255);
	else if ( Surface.Texture && Surface.Texture->MaxColor )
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
void MM_DEVICE::MMWireFlush()
{
	using namespace MMWire;
	FSceneNode* F = Frame;
	Frame = nullptr;
	Nodes.clear();
	if ( !F || Edges.empty() || !MM_CAN_LINE )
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

	const FLOAT CosMerge = appCos(Clamp(GMMWireMergeAngle, 0.5f, 89.0f) * PI / 180.0f);
	MMWireSet(1, 0, 0);   // lines in their own colours, not pushed back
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
				MM_LINE3D(F, Col, LineFlags, L.O + L.D * RunA, L.O + L.D * RunB);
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
				// inside one face: flat with each other, and the same surface (or any, with SURFS=1)
				if ( (E1.N | E2.N) >= CosMerge && (GMMWireSurfs || E1.iSurf == E2.iSurf) )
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
	MM_FLUSH();
}

/*-----------------------------------------------------------------------------
	Meshes as quads (MOVIEWIRE QUADS=1): a mesh is made of triangles, and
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

UBOOL GMMWireQuads = 0;
UBOOL GMMWireDecals = 0;          // decals (shadows...) in wireframe frames (MOVIEWIRE DECALS=)
FLOAT GMMWireQuadAngle = 40.0f;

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

void MM_DEVICE::MMWireMeshLines(const FSceneNode* InFrame, const FTransTexture* Pts, INT NumPts, UBOOL bTriangles, const FTextureInfo* Info)
{
	using namespace MMQuad;
	if ( !InFrame || !Pts || NumPts < 3 || !MM_CAN_LINE )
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
		const FLOAT CosQ = appCos(Clamp(GMMWireQuadAngle, 1.0f, 89.0f) * PI / 180.0f);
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
	MMWireSet(1, 0, 0);
	FPlane Col(1.f, 1.f, 1.f, 1.f);
	for ( const auto& D : Draw )
		MM_LINE3D(F, Col, LINE_DepthCued, V[D.first].TransformPointBy(F->Uncoords), V[D.second].TransformPointBy(F->Uncoords));
	MM_FLUSH();
}

/*-----------------------------------------------------------------------------
	Wireframe frames and the wire layer.

	Between the first scene node and EndFlash, every world, mesh and sprite
	draw asks MMWireBegin how to draw. Hidden lines are removed the old way:
	each polygon is filled with the background colour, offset slightly back,
	then its edges drawn, so whatever is drawn in front covers the lines
	behind in any order. State changes go through MMWireSet, which flushes
	only when something changes.
-----------------------------------------------------------------------------*/

UBOOL  GMMWire = 0, GMMWireNow = 0, GMMWirePending = 0;
INT    GMMWireKind[5] = { 0, 0, 0, 0, 0 };
INT    GMMWireSurf[4] = { 0, 0, 1, 1 };
INT    GMMWirePlayerTag = 0;
UTexture* GMMWireTagTex = nullptr;
UBOOL  GMMWireChild = 0;
UBOOL  GMMWireStrip = 0;
FPlane GMMWireLine(1.0f, 1.0f, 1.0f, 0.0f);
FPlane GMMWireBack(0.0f, 0.0f, 0.0f, 1.0f);
FLOAT  GMMWireWidth = 2.0f;

#ifndef MMD3D11

// GL state last set by MMWireSet.
static UBOOL GMMWLine = 0, GMMWOffset = 0;
static INT   GMMWColour = 0;   // 0 texture, 1 line colour, 2 background, 3 matte colour, 4 raw (GMMFillCol)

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
		if ( Colour == 3 )   // Alpha Matte's colour for this draw
		{
			// The final blit applies brightness and gamma; pre-invert them so
			// the colour comes out exactly. The matte layer gets no gamma.
			FLOAT C[3] = { GMMMatteCol.X, GMMMatteCol.Y, GMMMatteCol.Z };
			if ( ColorCorrectionMode == CC_UseFramebuffer && !GMMMatteBgDrawing )
			{
				const FPlane& CC = GlobalRenderData.ColorCorrection;
				const FLOAT G[3] = { CC.X, CC.Y, CC.Z };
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
			GlobalRenderData.WireColor = FPlane(C[0], C[1], C[2], 1.0f);
			SentMatte = GMMMatteCol;
		}
		else if ( Colour == 4 )   // raw, W included: fill layer ids (MM_Fill.cpp), cutout mode (MM_Matte.cpp)
		{
			GlobalRenderData.WireColor = GMMFillCol;
			SentFill = GMMFillCol;
		}
		else if ( Colour == 1 )
			GlobalRenderData.WireColor = FPlane(GMMWireLine.X, GMMWireLine.Y, GMMWireLine.Z, 1.0f);
		else if ( Colour == 2 )
			GlobalRenderData.WireColor = FPlane(GMMWireBack.X, GMMWireBack.Y, GMMWireBack.Z, 1.0f);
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

#endif

// Mesh kind: 3 first-person weapon, 4 a player or the weapon he holds, 1 any
// other mesh.
INT MM_DEVICE::MMMeshKind(const FTextureInfo& Info)
{
	if ( GUglyHackFlags & HACKFLAGS_NoNearZ )
		return 3;
	if ( !GMMWireNow )
		return 1;
	// By actor (MM_ActorHook.cpp): a pawn that is not a spectator, or its weapon.
	if ( GMMActorHookOk )
	{
		if ( GUglyHackFlags & HACKFLAGS_DrawingDecal )
			return 1;
		AActor* A = GMMDrawActor;
		if ( !A )
			return 1;
		static UClass* Spectator = nullptr;
		if ( !Spectator )
			Spectator = FindObject<UClass>(ANY_PACKAGE, TEXT("Spectator"));
		if ( A->bIsPawn )
			return (Spectator && A->IsA(Spectator)) ? 1 : 4;
		if ( A->Owner && A->Owner->bIsPawn && ((APawn*)A->Owner)->Weapon == A )
			return 4;
		return 1;
	}
	if ( !GMMWirePlayerTag || !GMMWireTagTex )
		return 1;
	const UBOOL bMarked = Info.Texture == GMMWireTagTex;
	if ( GMMWirePlayerTag == 1 )
		return bMarked ? 4 : 1;
	// others marked: unmarked meshes are players, decals never
	if ( bMarked || (GUglyHackFlags & HACKFLAGS_DrawingDecal) )
		return 1;
	return 4;
}

#ifndef MMD3D11

// How the next draw is made:
//   0 skipped, 1 normally,
//   2 mesh filled then outlined (call MMWireSecond, draw again),
//   3 BSP filled, outline collected (MMWireCollect),
//   5 mesh outline only, 6 BSP outline only.
// GMMWireStrip: draw without blend flags (fill and lines are flat colours).
INT UOpenGLRenderDevice::MMWireBegin(INT Kind, DWORD PolyFlags)
{
	GMMWireStrip = 0;
	MMDevCountDraw(Kind);
	MMBloomTag(Kind);
	MMHudOnTop(Kind);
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
		const INT Draw = MMMatteRule(Kind == 4 ? 1 : Kind, PolyFlags);
		MMWireSet(0, (Draw && GMMMatteCol.W > 0.5f) ? 3 : 0, 0);
		return Draw;
	}
	return MMWireDecide(Kind, PolyFlags);
}

#endif

// MMWireBegin's part for a wireframe frame (and the wire layer), with its
// return codes; the state set through MMWireSet.
INT MM_DEVICE::MMWireDecide(INT Kind, DWORD PolyFlags)
{
	if ( !GMMWireNow )
		return 1;
	// No sprites, and nothing seen through child scene nodes.
	if ( Kind == 2 || GMMWireChild )
		return 0;
	// Decals only with DECALS=1.
	if ( Kind != 0 && (GUglyHackFlags & HACKFLAGS_DrawingDecal) && !GMMWireDecals )
		return 0;
	if ( (PolyFlags & PF_Invisible) && !(PolyFlags & PF_FakeBackdrop) )
		return 0;
	if ( Kind == 3 )
		Kind = 4;   // the weapon follows the player setting
	const INT How = GMMWireKind[Clamp(Kind, 0, 4)];
	if ( How == 2 )
		return 0;
	if ( How == 1 )
	{
		MMWireSet(0, 0, 0);
		return 1;
	}
	const INT Surf = (PolyFlags & PF_Modulated) ? 3 : (PolyFlags & (PF_Translucent | PF_AlphaBlend)) ? 2 : (PolyFlags & PF_Masked) ? 1 : 0;
	const INT Mode = GMMWireSurf[Surf];
	if ( Mode == 2 )
		return 0;
	GMMWireStrip = 1;
	if ( Mode == 1 )
	{
		// outline only: hides nothing
		if ( Kind == 0 )
			return 6;
		MMWireSet(1, GMMWireLine.W > 0.5f ? 1 : 0, 0);
		return 5;
	}
	// filled with the background colour, offset back, to hide lines behind
	MMWireSet(0, 2, 1);
	return Kind == 0 ? 3 : 2;
}

#ifndef MMD3D11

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

#endif

void MM_DEVICE::MMWireSecond()
{
	MMWireSet(1, GMMWireLine.W > 0.5f ? 1 : 0, 0);
}

#ifndef MMD3D11

// How a BSP surface goes into the wire layer, decided as MMWireBegin
// decides it for a wireframe frame: 3 filled with the background colour and
// outlined, 6 outlined only, -1 not at all, 0 through the stock draw with the
// layer bound (MMWireBgBegin: drawn normally, or not this way now).
INT UOpenGLRenderDevice::MMWireBgWorldMode(FSceneNode* InFrame, DWORD PolyFlags)
{
	using namespace MMWire;
	if ( !GMMBg[1].Now || GMMWorldDone || GMMWireNow || GMMBgBound >= 0 || !FOpenGLBase::glPolygonMode )
		return 0;
	if ( GMMWireChild )
		return -1;
	if ( (PolyFlags & PF_Invisible) && !(PolyFlags & PF_FakeBackdrop) )
		return -1;
	const INT How = GMMWireKind[0];
	if ( How == 2 )
		return -1;
	if ( How == 1 )
		return 0;
	const INT Surf = (PolyFlags & PF_Modulated) ? 3 : (PolyFlags & (PF_Translucent | PF_AlphaBlend)) ? 2 : (PolyFlags & PF_Masked) ? 1 : 0;
	const INT Mode = GMMWireSurf[Surf];
	if ( Mode == 2 )
		return -1;
	// (outlines noted for another scene node are drawn first, with the layer bound)
	if ( InFrame != Frame && Frame && !Edges.empty() )
		return 0;
	return Mode == 1 ? 6 : 3;
}

// Redirect the next draw into the wire layer (MM_Background.cpp), drawn as in
// a wireframe frame. Returns 0 when the layer is not active.
UBOOL UOpenGLRenderDevice::MMWireBgBegin(DWORD PolyFlags)
{
	if ( !GMMBg[1].Now || GMMWorldDone || GMMWireNow || GMMBgBound >= 0 || !FOpenGLBase::glPolygonMode )
		return 0;
	// (what is see-through goes over what was collected: that goes in first)
	if ( PolyFlags & MMSeeThrough )
		MMBgFlushBatch(MM_BG_WIRE);
	GMMBg[1].Clear = GMMWireBack;
	if ( !MMBgBind(1) )
		return 0;
	GMMWireNow = 1;
	if ( FOpenGLBase::glLineWidth )
		FOpenGLBase::glLineWidth(Clamp(GMMWireWidth, 1.0f, 8.0f) * Max<INT>((INT)Offscreen.RenderTargetScale, 1));
	return 1;
}

void UOpenGLRenderDevice::MMWireBgEnd()
{
	FlushDrawBuffers();
	MMWireSet(0, 0, 0);
	if ( FOpenGLBase::glLineWidth )
		FOpenGLBase::glLineWidth(1.0f);
	GMMWireNow = 0;
	GMMWireStrip = 0;
	MMBgUnbind();
}

// End of a wireframe frame's world: weapon, HUD and menus draw normally.
void UOpenGLRenderDevice::MMWireEnd()
{
	MMWireFlush();
	MMWireSet(0, 0, 0);
	FlushDrawBuffers();
	if ( FOpenGLBase::glLineWidth )
		FOpenGLBase::glLineWidth(1.0f);
	GMMWireNow = 0;
}

// First scene node of a wireframe frame: clear to the background colour and
// empty the depth (the game does not clear the screen), then draw the world
// as lines.
void UOpenGLRenderDevice::MMWireFrameBegin(FSceneNode* Frame)
{
	GMMWirePending = 0;
	FPlane Back = GMMWireBack;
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
	// line width in output pixels regardless of supersampling
	if ( FOpenGLBase::glLineWidth )
		FOpenGLBase::glLineWidth(Clamp(GMMWireWidth, 1.0f, 8.0f) * Max<INT>((INT)Offscreen.RenderTargetScale, 1));
	GMMWireNow = 1;
	MMWireSet(1, GMMWireLine.W > 0.5f ? 1 : 0, 0);
}

#endif
