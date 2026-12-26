/*=============================================================================
	MM_Draw.h: how MMOpenGL issues one primitive.

	The stock draw functions call one of these in place of their render path
	call. Each issues the stock draw (Draw) the way the frame needs it - as
	lines and plain surfaces in a wireframe frame, coloured in a matte frame -
	and then again into each active background layer: matte, fill.
	With no take running, each reduces to a plain Draw().

	Included by OpenGL.cpp only.
=============================================================================*/
#pragma once

// BSP surface. Collect hands the polygon to the wire outline builder; Queue
// hands it to a layer's batch: Queue(L, colour) (the fill: colour unused).
template<class FDraw, class FCollect, class FQueue>
void UOpenGLRenderDevice::MMDrawWorld(bool bPath, FSceneNode* Frame, DWORD OrigFlags, DWORD& SurfFlags, FDraw Draw, FCollect Collect, FQueue Queue)
{
	const INT Wire = MMWireBegin(0, OrigFlags);
	SurfFlags &= ~GMMWireStrip;
	const UBOOL Tag2 = bPath && Wire == 1 && MMBloomTagPre(OrigFlags);
	if ( bPath && Wire && Wire != 6 )
		Draw();
	if ( Tag2 )
	{
		MMBloomTagBright(1);
		Draw();
		MMBloomTagBright(0);
	}
	if ( Wire == 3 || Wire == 6 )
		Collect();
	FPlane Flat;
	if ( bPath && MMMatteBgWant(0, OrigFlags) )
	{
		if ( MMMatteBgFlat(Flat) && MMBgQueueOk(MM_BG_MATTE, SurfFlags) )
			Queue(MM_BG_MATTE, Flat);
		else
		{
			MMMatteBgBegin(OrigFlags);
			Draw();
			MMMatteBgEnd();
		}
	}
	const INT Fill = bPath && (Wire || !GMMWireNow) ? MMFillBgBegin(0, OrigFlags, !(SurfFlags & PF_Masked)) : 0;
	if ( Fill == 2 )
		Queue(MM_BG_FILL, Flat);   // collected, drawn with the others in one go (MM_Fill.cpp)
	else if ( Fill )
	{
		const DWORD Was = SurfFlags;
		SurfFlags &= ~GMMFillStrip;
		Draw();
		SurfFlags = Was;
		MMFillBgEnd();
	}
}

// Mesh (polygon or triangle list). Lines draws the mesh's own outline when
// wireframe meshes are drawn as quads.
template<class FDraw, class FLines>
void UOpenGLRenderDevice::MMDrawMeshWire(bool bPath, INT Kind, INT Wire, FDraw& Draw, FLines& Lines)
{
	const UBOOL Quads = (Wire == 2 || Wire == 5) && Kind != 3 && MMWireQuads();
	if ( bPath && Wire )
	{
		if ( !(Quads && Wire == 5) )
			Draw();
		if ( Quads )
			Lines();
		else if ( Wire == 2 )
		{
			MMWireSecond();
			Draw();
		}
	}
}

template<class FDraw, class FLines>
void UOpenGLRenderDevice::MMDrawMesh(bool bPath, DWORD PolyFlags, DWORD& SurfFlags, FDraw Draw, FLines Lines)
{
	const INT Kind = MMMeshKind();
	const INT Wire = MMWireBegin(Kind, PolyFlags);
	SurfFlags &= ~GMMWireStrip;
	const UBOOL Tag2 = bPath && Wire == 1 && MMBloomTagPre(PolyFlags);
	MMDrawMeshWire(bPath, Kind, Wire, Draw, Lines);
	if ( Tag2 )
	{
		MMBloomTagBright(1);
		Draw();
		MMBloomTagBright(0);
	}
	FPlane Flat;
	if ( bPath && MMMatteBgWant(Kind, PolyFlags) )
	{
		if ( Kind != 3 && GMMFillTriPts && MMMatteBgFlat(Flat) && MMBgQueueOk(MM_BG_MATTE, PolyFlags) )
			MMBgQueueTris(MM_BG_MATTE, GMMFillTriFrame, GMMFillTriPts, GMMFillTriNum, PolyFlags, Flat);
		else
		{
			MMMatteBgBegin(PolyFlags);
			Draw();
			MMMatteBgEnd();
		}
	}
	const INT Fill = bPath && (Wire || !GMMWireNow) ? MMFillBgBegin(Kind, PolyFlags, GMMFillTriPts && !(PolyFlags & PF_Masked)) : 0;
	if ( Fill == 2 )
		MMFillQueueTris(PolyFlags);   // a triangle list: collected with its own vertex motion
	else if ( Fill )
	{
		const DWORD Was = SurfFlags;
		SurfFlags &= ~GMMFillStrip;
		Draw();
		SurfFlags = Was;
		MMFillBgEnd();
	}
}

// Tile or tile list.
template<class FDraw>
void UOpenGLRenderDevice::MMDrawSprite(bool bPath, DWORD PolyFlags, DWORD& SurfFlags, FDraw Draw)
{
	const INT Wire = MMWireBegin(2, PolyFlags);
	const UBOOL Tag2 = bPath && Wire == 1 && MMBloomTagPre(PolyFlags);
	if ( Tag2 )
	{
		Draw();
		MMBloomTagBright(1);
		Draw();
		MMBloomTagBright(0);
	}
	else if ( bPath && Wire )
	{
		Draw();
		if ( Wire == 2 )
		{
			MMWireSecond();
			Draw();
		}
	}
	if ( bPath && MMMatteBgWant(2, PolyFlags) )
	{
		MMMatteBgBegin(PolyFlags);
		Draw();
		MMMatteBgEnd();
	}
	if ( bPath && (Wire || !GMMWireNow) && MMFillBgBegin(2, PolyFlags, 0) )
	{
		const DWORD Was = SurfFlags;
		SurfFlags &= ~GMMFillStrip;
		Draw();
		SurfFlags = Was;
		MMFillBgEnd();
	}
}
