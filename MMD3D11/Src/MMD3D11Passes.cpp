/*=============================================================================
	MMD3D11Passes.cpp: MMOpenGL's passes drawn into the frame itself - the
	clean plate (MOVIECLEAN) and the matte (MOVIEMATTE, MOVIEMATTERULES),
	with MMOpenGL's MM_Matte.cpp built in - and the stencil's tags, for
	bloom's sources and X-ray (MMOpenGL's MM_Bloom.cpp and MM_XRay.cpp).

	Each draw of the world asks MMDrawBegin whether and how it is drawn, as
	MMOpenGL's MMWireBegin. A flat colour reaches the scene shader as
	WireColor (constant buffer b1), set per batch (MMWireColor), with
	MMOpenGL's modes: w 1 the colour in place of the draw's own, alpha kept;
	2 the same with alpha 0; 3 alpha 1; 4 alpha the brightest channel;
	5 x where the draw covers the pixel (by alpha, or y 2 by brightness);
	6 the draw as it is, its dim parts dropped (the tagging draw below).

	Tags: while a bloom layer takes its source from the world, the meshes
	or the sprites, or X-ray asked for the world in the frames before, each
	draw of the world writes what it is into the stencil - 1 world, 2
	meshes, 3 sprites (and the shock combo's meshes) - the last to draw a
	pixel owning it. A translucent draw is drawn as it is without tagging,
	then again with no colour written and its dim parts dropped, tagging
	only where it is bright. The stencil's use is a batch's too
	(MMStencil): DrawEntry picks the pipeline's depth state with the
	stencil added (MMStencilState).

	X-ray (UTMovieMaker's, drawn from the HUD):
	  MOVIEXRAYZ        the depth of the level's surfaces wiped (to far)
	                    where the stencil says world; without the tags this
	                    frame the whole depth: "xray z all"
	  MOVIEXRAYMASK 1   the draws that follow mark their pixels (bit 0x80)
	  MOVIEXRAYMASK 3   the same, nothing drawn
	  MOVIEXRAYMASK 2   the draws that follow only outside the marks
	  MOVIEXRAYMASK 0   the marks cleared
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include "UTF16.h"
#include <d3dcompiler.h>
#include <vector>

INT   GMMXRayFrames = 0;     // frames the world is still tagged for X-ray
UBOOL GMMXRayTagged = 0;     // this frame's world is tagged

namespace MMPassD3D
{
	struct FState
	{
		ID3D11DepthStencilState* Base;
		INT Mode;
		ID3D11DepthStencilState* State;
	};
	static std::vector<FState> States;
	static ID3D11BlendState* NoColour = nullptr;
	static ID3D11VertexShader* FarVS = nullptr;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* ZWorld = nullptr;
	static ID3D11DepthStencilState* MarksOff = nullptr;
	static UBOOL Failed = 0;

	// a triangle over the whole target at the far plane
	static const char* FarVSCode =
		"float4 main(uint Id : SV_VertexID) : SV_Position\n"
		"{\n"
		"    float2 P = float2((float)((Id << 1) & 2), (float)(Id & 2));\n"
		"    return float4(P * 2.0 - 1.0, 1.0, 1.0);\n"
		"}\n";

	static UBOOL Setup(ID3D11Device* Dev)
	{
		if (FarVS)
			return 1;
		if (Failed)
			return 0;
		Failed = 1;
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		if (SUCCEEDED(D3DCompile(FarVSCode, strlen(FarVSCode), "MMFar", nullptr, nullptr, "main", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors)))
		{
			Dev->CreateVertexShader(Blob->GetBufferPointer(), Blob->GetBufferSize(), nullptr, &FarVS);
			Blob->Release();
		}
		if (Errors)
			Errors->Release();
		UBOOL Ok = FarVS != nullptr;
		if (Ok)
		{
			D3D11_RASTERIZER_DESC Desc = {};
			Desc.FillMode = D3D11_FILL_SOLID;
			Desc.CullMode = D3D11_CULL_NONE;
			Desc.DepthClipEnable = FALSE;
			Ok = SUCCEEDED(Dev->CreateRasterizerState(&Desc, &Raster));
		}
		if (Ok)
		{
			// depth to far where the stencil's tag is the world's (1)
			D3D11_DEPTH_STENCIL_DESC Desc = {};
			Desc.DepthEnable = TRUE;
			Desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
			Desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
			Desc.StencilEnable = TRUE;
			Desc.StencilReadMask = 0x03;
			Desc.StencilWriteMask = 0x00;
			Desc.FrontFace.StencilFunc = D3D11_COMPARISON_EQUAL;
			Desc.FrontFace.StencilFailOp = Desc.FrontFace.StencilDepthFailOp = Desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
			Desc.BackFace = Desc.FrontFace;
			Ok = SUCCEEDED(Dev->CreateDepthStencilState(&Desc, &ZWorld));
		}
		if (Ok)
		{
			// X-ray's mark bit (0x80) cleared, the tags kept
			D3D11_DEPTH_STENCIL_DESC Desc = {};
			Desc.DepthEnable = FALSE;
			Desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
			Desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
			Desc.StencilEnable = TRUE;
			Desc.StencilReadMask = 0xFF;
			Desc.StencilWriteMask = 0x80;
			Desc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
			Desc.FrontFace.StencilFailOp = Desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
			Desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
			Desc.BackFace = Desc.FrontFace;
			Ok = SUCCEEDED(Dev->CreateDepthStencilState(&Desc, &MarksOff));
		}
		if (!Ok)
		{
			debugf(TEXT("MMD3D11: X-ray's depth pass could not be set up"));
			return 0;
		}
		Failed = 0;
		return 1;
	}
}

void UMMD3D11RenderDevice::MMPassesFree()
{
	using namespace MMPassD3D;
	for (FState& S : States)
		if (S.State)
			S.State->Release();
	States.clear();
	if (NoColour) NoColour->Release();
	if (FarVS) FarVS->Release();
	if (Raster) Raster->Release();
	if (ZWorld) ZWorld->Release();
	if (MarksOff) MarksOff->Release();
	NoColour = nullptr; FarVS = nullptr; Raster = nullptr; ZWorld = MarksOff = nullptr;
	Failed = 0;
}

// The stencil's use for the draws that follow (MMST_..., with its reference).
void UMMD3D11RenderDevice::MMStencil(INT Mode, INT Ref)
{
	if (Batch.MMStencilMode == Mode && Batch.MMStencilRef == Ref)
		return;
	AddDrawBatch();
	Batch.MMStencilMode = (uint8_t)Mode;
	Batch.MMStencilRef = (uint8_t)Ref;
}

// A pipeline's depth state with the stencil used as Mode says.
ID3D11DepthStencilState* UMMD3D11RenderDevice::MMStencilState(ID3D11DepthStencilState* Base, INT Mode)
{
	using namespace MMPassD3D;
	for (const FState& S : States)
		if (S.Base == Base && S.Mode == Mode)
			return S.State;
	D3D11_DEPTH_STENCIL_DESC Desc = {};
	if (Base)
		Base->GetDesc(&Desc);
	else
	{
		Desc.DepthEnable = TRUE;
		Desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		Desc.DepthFunc = D3D11_COMPARISON_LESS;
	}
	Desc.StencilEnable = TRUE;
	D3D11_DEPTH_STENCILOP_DESC Op = {};
	Op.StencilFailOp = Op.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
	Op.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
	Op.StencilFunc = D3D11_COMPARISON_ALWAYS;
	if (Mode == MMST_TAG || Mode == MMST_TAGBRIGHT)
	{
		Desc.StencilReadMask = 0xFF;
		Desc.StencilWriteMask = 0xFF;
	}
	else if (Mode == MMST_XMARK || Mode == MMST_XMARKHIDE)
	{
		Desc.StencilReadMask = 0x80;
		Desc.StencilWriteMask = 0x80;
	}
	else
	{
		// MMST_XOUT: only where not marked
		Desc.StencilReadMask = 0x80;
		Desc.StencilWriteMask = 0x00;
		Op.StencilPassOp = D3D11_STENCIL_OP_KEEP;
		Op.StencilFunc = D3D11_COMPARISON_NOT_EQUAL;
	}
	Desc.FrontFace = Desc.BackFace = Op;
	ID3D11DepthStencilState* State = nullptr;
	if (FAILED(Device->CreateDepthStencilState(&Desc, &State)))
		State = nullptr;
	States.push_back({ Base, Mode, State });
	return State ? State : Base;
}

// A blend state that writes nothing (the tagging draw, X-ray's MASK 3).
ID3D11BlendState* UMMD3D11RenderDevice::MMNoColourState()
{
	using namespace MMPassD3D;
	if (!NoColour)
	{
		D3D11_BLEND_DESC Desc = {};
		Desc.RenderTarget[0].BlendEnable = FALSE;
		Desc.RenderTarget[0].RenderTargetWriteMask = 0;
		if (FAILED(Device->CreateBlendState(&Desc, &NoColour)))
			NoColour = nullptr;
	}
	return NoColour;
}

// Around the second draw of a translucent one (MMTagTwice): no colour, its
// dim parts dropped, its pixels tagged.
void UMMD3D11RenderDevice::MMTagBright(UBOOL bOn)
{
	if (bOn)
	{
		MMStencil(MMST_TAGBRIGHT, MMTagRefNow);
		MMWireColor(vec4(0.0f, 0.0f, 0.0f, 6.0f));
	}
	else
	{
		MMStencil(MMST_NONE, 0);
		MMWireColor(vec4(0.0f));
	}
}

// Meshes that glow with the sprites: the shock combo's ring and ball
// (Botpack's UT_ComboRing, with its UT_RingExplosion4, and ShockRifleWave),
// and anything made from them (MM_Bloom.cpp's).
static UBOOL MMBloomSpriteMesh(AActor* A)
{
	static TMap<UClass*, UBOOL> Known;
	if (!A)
		return 0;
	UClass* C = A->GetClass();
	if (UBOOL* Found = Known.Find(C))
		return *Found;
	UBOOL Is = 0;
	for (UClass* K = C; K && !Is; K = K->GetSuperClass())
		Is = appStricmp(K->GetName(), TEXT("UT_ComboRing")) == 0 || appStricmp(K->GetName(), TEXT("ShockRifleWave")) == 0;
	Known.Set(C, Is);
	return Is;
}

// A pass over the whole scene target with no colour written, the depth
// and stencil as State says (X-ray's).
void UMMD3D11RenderDevice::MMFullPass(ID3D11DepthStencilState* State, UINT Ref)
{
	using namespace MMPassD3D;
	DrawBatches();
	Context->IASetInputLayout(nullptr);
	Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	Context->VSSetShader(FarVS, nullptr, 0);
	Context->PSSetShader(nullptr, nullptr, 0);
	Context->RSSetState(Raster);
	Context->OMSetBlendState(MMNoColourState(), nullptr, 0xffffffff);
	Context->OMSetDepthStencilState(State, Ref);
	D3D11_VIEWPORT Vp = {};
	Vp.Width = (FLOAT)SceneBuffers.Width;
	Vp.Height = (FLOAT)SceneBuffers.Height;
	Vp.MaxDepth = 1.0f;
	Context->RSSetViewports(1, &Vp);
	Context->Draw(3, 0);
	MMRestoreScenePass();
}

UBOOL UMMD3D11RenderDevice::MMXRayExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (ParseCommand(&Cmd, TEXT("MOVIEXRAYZ")))
	{
		// asked for: the next frames' world is tagged
		GMMXRayFrames = 3;
		if (!GMMXRayTagged || !IsLocked || !MMPassD3D::Setup(Device))
		{
			Ar.Log(TEXT("xray z all"));
			return 1;
		}
		MMFullPass(MMPassD3D::ZWorld, 1);
		Ar.Log(TEXT("xray z world"));
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("MOVIEXRAYMASK")))
	{
		const INT M = appAtoi(Cmd);
		if (M == 1)
			MMStencil(MMST_XMARK, 0x80);
		else if (M == 3)
			MMStencil(MMST_XMARKHIDE, 0x80);
		else if (M == 2)
			MMStencil(MMST_XOUT, 0x80);
		else
		{
			MMStencil(MMST_NONE, 0);
			if (IsLocked && MMPassD3D::Setup(Device))
				MMFullPass(MMPassD3D::MarksOff, 0);
		}
		Ar.Logf(TEXT("xray mask %i"), M);
		return 1;
	}
	return 0;
}

// The colour that the present pass's brightness and gamma turn into C, so a
// matte colour comes out exactly (MMOpenGL's MMWireSet does the same for its
// final blit).
vec4 UMMD3D11RenderDevice::MMPreGamma(const FPlane& C)
{
	const vec4& G = MMGammaNow;
	const FLOAT E[3] = { G.x, G.y, G.z };
	FLOAT Out[3] = { C.X, C.Y, C.Z };
	FLOAT M = 0.0f;
	for (INT k = 0; k < 3; k++)
	{
		Out[k] = (Out[k] > 0.0f && E[k] > 0.0f) ? appPow(Out[k], 1.0f / E[k]) : Out[k];
		M = Max(M, Out[k]);
	}
	// (brightness: in the OpenGL and Balanced modes only, before the gamma)
	const FLOAT W = GammaMode == 0 ? 1.0f : G.w;
	if (M > 0.0f && W > 1.0f)
	{
		// brightness W > 1 maps the strongest channel m to W m - (W-1) m^2:
		// solved for m
		const FLOAT D = Max(W * W - 4.0f * (W - 1.0f) * M, 0.0f);
		const FLOAT m = (W - appSqrt(D)) / (2.0f * (W - 1.0f));
		for (INT k = 0; k < 3; k++)
			Out[k] = Clamp(Out[k] * m / M, 0.0f, 1.0f);
	}
	else if (W < 1.0f && W > 0.0f)
		for (INT k = 0; k < 3; k++)
			Out[k] = Clamp(Out[k] / W, 0.0f, 1.0f);
	return vec4(Out[0], Out[1], Out[2], 1.0f);
}

// The scene shader's WireColor for the draws that follow.
void UMMD3D11RenderDevice::MMWireColor(const vec4& C)
{
	if (C == Batch.WireColor)
		return;
	AddDrawBatch();
	Batch.WireColor = C;
}

// Lock: what this frame draws differently.
void UMMD3D11RenderDevice::MMPassesFrame(BYTE* InHitData)
{
	// (nothing is queued yet)
	Batch.WireColor = vec4(0.0f);
	Batch.MMStencilMode = 0;
	Batch.MMStencilRef = 0;
	Batch.MMLine = 0;
	Batch.MMOffset = 0;
	MMDrawRepeat = 0;
	// a wireframe frame starts at the first scene node (MMWireFrameBegin)
	GMMWireNow = 0;
	GMMWirePending = GMMWire && !GIsEditor && !InHitData;
	GMMWireChild = 0;
	MMBgFrame();   // which layers behind the scenes this frame makes (MMD3D11Layers.cpp)
	MMMatteFrame(Viewport);
	if (GMMMatte)
		MMGammaNow = GetPresentPushConstants().GammaCorrection;
	// whether the draws tag the stencil: a bloom layer wants a source, or
	// X-ray asked for the world in the frames before
	MMTagOn = 0;
	GMMXRayTagged = 0;
	if (GIsEditor || GMMMatte)
		return;
	MMTagOn = MMBloomSources();
	if (GMMXRayFrames > 0)
	{
		GMMXRayFrames--;
		MMTagOn = 1;
		GMMXRayTagged = 1;
	}
	// (the mesh drawn is known: the shock combo's meshes are tagged as sprites)
	if (MMTagOn && !GMMActorHookOk)
		MMActorHookInstall();
}

// How the next draw is made: 0 skipped, 1 drawn (in the colour and state
// set), or one of the MMDRAW_ ways (MMDrawOther). Kind: 0 the map, 1 a
// mesh, 2 a sprite, 3 the first-person gun, 4 a player (MMMeshKind).
INT UMMD3D11RenderDevice::MMDrawBegin(INT Kind, DWORD PolyFlags, const FTextureInfo* Info)
{
	// (MMDrawOther's draws: as decided before them)
	if (MMDrawRepeat)
		return 1;
	const INT How = MMDrawMain(Kind, PolyFlags);
	// the layers behind the scenes (MMD3D11Layers.cpp): the draw made into
	// them after the frame's (MMDRAW_LAYERS)
	if (GIsEditor || (!GMMBg[MM_BG_MATTE].Now && !GMMBg[MM_BG_WIRE].Now && !GMMBg[MM_BG_FILL].Now) || (GMMWorldDone && Kind != 3))
		return How;
	MMHowNow = How;
	MMKindNow = Kind;
	MMFlagsNow = PolyFlags;
	MMWireKindNow = Kind;
	if (Info && GMMBg[MM_BG_WIRE].Now)
	{
		// (a player in the wire layer: as told apart there)
		GMMWireNow = 1;
		MMWireKindNow = MMMeshKind(*Info);
		GMMWireNow = 0;
	}
	return MMDRAW_LAYERS;
}

// The frame's own part of MMDrawBegin.
INT UMMD3D11RenderDevice::MMDrawMain(INT Kind, DWORD PolyFlags)
{
	GMMWireStrip = 0;
	// Clean plate: no first-person gun (even after the world: some views
	// draw it after EndFlash), no decals.
	if (GMMClean && !GIsEditor)
	{
		if (Kind == 3 && GMMCleanGun)
			return 0;
		if (Kind != 0 && GMMCleanDecals && (GUglyHackFlags & HACKFLAGS_DrawingDecal) && !GMMWorldDone)
			return 0;
	}
	// Matte frame: each world draw coloured, normal or skipped (MM_Matte.cpp).
	if (GMMMatte && !GMMWireNow && !GMMWorldDone && !GIsEditor)
	{
		const INT Draw = MMMatteRule(Kind == 4 ? 1 : Kind, PolyFlags);
		MMWireColor((Draw && GMMMatteCol.W > 0.5f) ? MMPreGamma(GMMMatteCol) : vec4(0.0f));
		return Draw;
	}
	// Wireframe frame (MM_Wire.cpp): filled and outlined, or outlined only.
	// A mesh's quads (QUADS=1) are lines of their own (MMWireMeshLines),
	// not the weapon's.
	if (GMMWireNow)
	{
		const INT Wire = MMWireDecide(Kind, PolyFlags);
		const UBOOL Quads = GMMWireQuads && Kind != 3;
		switch (Wire)
		{
		case 2: return Quads ? MMDRAW_AND : MMDRAW_TWICE;
		case 3: return MMDRAW_AND;
		case 5: return Quads ? MMDRAW_ONLY : 1;
		case 6: return MMDRAW_ONLY;
		default: return Wire;
		}
	}
	// The stencil's tags: what drew the pixel. A translucent draw is drawn
	// twice (MMDRAW_TAG).
	if (MMTagOn && !GMMWorldDone)
	{
		INT Ref = Kind == 0 ? 1 : (Kind == 1 || Kind == 4) ? 2 : Kind == 2 ? 3 : 0;
		if (Ref == 2 && GMMActorHookOk && MMBloomSpriteMesh(GMMDrawActor))
			Ref = 3;
		if (Ref && (PolyFlags & PF_Translucent))
		{
			MMStencil(MMST_NONE, 0);
			MMTagRefNow = Ref;
			return MMDRAW_TAG;
		}
		MMStencil(Ref ? MMST_TAG : MMST_NONE, Ref);
	}
	return 1;
}

static INT GMMWColour = 0;

// The wireframe's state for the draws that follow (MMOpenGL's MMWireSet):
// as lines (bLine), filled pushed back (bOffset); Colour 0 the draw's own,
// 1 the line colour, 2 the background colour, 4 GMMFillCol as it is (the
// motion layer's code, the cutout's mode).
void UMMD3D11RenderDevice::MMWireSet(UBOOL bLine, INT Colour, UBOOL bOffset)
{
	GMMWColour = Colour;
	vec4 C(0.0f);
	if (Colour == 4)
		C = vec4(GMMFillCol.X, GMMFillCol.Y, GMMFillCol.Z, GMMFillCol.W);
	else if (Colour == 1)
		C = vec4(GMMWireLine.X, GMMWireLine.Y, GMMWireLine.Z, 1.0f);
	else if (Colour == 2)
		C = vec4(GMMWireBack.X, GMMWireBack.Y, GMMWireBack.Z, 1.0f);
	MMWireColor(C);
	if (Batch.MMLine != (bLine ? 1 : 0) || Batch.MMOffset != (bOffset ? 1 : 0))
	{
		AddDrawBatch();
		Batch.MMLine = bLine ? 1 : 0;
		Batch.MMOffset = bOffset ? 1 : 0;
	}
}

// Whether MMWireSet's current colour mode is Colour.
UBOOL MMWireColourIs(INT Colour)
{
	return GMMWColour == Colour;
}

// First scene node of a wireframe frame: the background colour, the depth
// emptied, the world drawn as lines from here.
void UMMD3D11RenderDevice::MMWireFrameBegin()
{
	GMMWirePending = 0;
	DrawBatches();
	const FLOAT Back[4] = { GMMWireBack.X, GMMWireBack.Y, GMMWireBack.Z, 1.0f };
	Context->ClearRenderTargetView(SceneBuffers.ColorBufferView, Back);
	Context->ClearDepthStencilView(SceneBuffers.DepthBufferView, D3D11_CLEAR_DEPTH, 1.0f, 0);
	GMMWireNow = 1;
	MMWireSet(1, GMMWireLine.W > 0.5f ? 1 : 0, 0);
}

// End of a wireframe frame's world: the outlines drawn; the weapon, HUD and
// menus draw normally.
void UMMD3D11RenderDevice::MMWireEnd()
{
	MMWireFlush();
	MMWireSet(0, 0, 0);
	DrawBatches();
	GMMWireNow = 0;
	GMMWireStrip = 0;
}

// The constant buffers behind WireColor (b1) and the lines' width (b2), the
// wide lines' geometry shaders, the pushed-back fill.
void UMMD3D11RenderDevice::MMPassesCreate()
{
	D3D11_BUFFER_DESC Desc = {};
	Desc.Usage = D3D11_USAGE_DEFAULT;
	Desc.ByteWidth = sizeof(vec4);
	Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	const vec4 Zero(0.0f);
	D3D11_SUBRESOURCE_DATA Init = {};
	Init.pSysMem = &Zero;
	HRESULT result = Device->CreateBuffer(&Desc, &Init, MMWireBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateBuffer(MMWireBuffer) failed");
	SetDebugName(MMWireBuffer, "MMWireBuffer");
	MMWireSent = vec4(0.0f);


	// glPolygonOffset(1, 2)
	for (INT i = 0; i < 2; i++)
	{
		D3D11_RASTERIZER_DESC R = {};
		ScenePass.RasterizerState[i]->GetDesc(&R);
		R.DepthBias = 2;
		R.SlopeScaledDepthBias = 1.0f;
		R.DepthBiasClamp = 0.0f;
		if (FAILED(Device->CreateRasterizerState(&R, MMOffsetRaster[i].TypedInitPtr())))
			MMOffsetRaster[i].reset();
	}
}

// DrawEntry: the wireframe's fill pushed back, or not.
void UMMD3D11RenderDevice::MMWireStateSend(const DrawBatchEntry& entry)
{
	const INT ms = SceneBuffers.Multisample > 1 ? 1 : 0;
	Context->RSSetState((entry.MMOffset && MMOffsetRaster[ms]) ? MMOffsetRaster[ms].get() : ScenePass.RasterizerState[ms].get());
}

// The wireframe's lines (MMOpenGL draws them with glPolygonMode and
// glLineWidth): what was drawn while they are on - lines, or triangles whose
// edges are the lines - drawn as bands GMMWireWidth pixels across along the
// minor axis, as OpenGL draws wide lines. Each end keeps its vertex (colour,
// texture place), so a line in the texture's colours looks as it does there.
void UMMD3D11RenderDevice::MMBandUse(size_t vcount, size_t icount)
{
	MMBandHeld = 0;
	const UBOOL bLines = MMBandLines || (Batch.Pipeline && Batch.Pipeline->PrimitiveTopology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
	MMBandLines = 0;
	if (!Batch.Pipeline)
		return;
	// (bands are triangles: a line in a lines' pipeline drawn in a triangles' one)
	if (Batch.Pipeline->PrimitiveTopology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST)
		SetPipeline(GetPipeline(PF_Highlighted | PF_Occlude));
	const mat4& M = SceneConstants.ObjectToProjection;
	const vec4 Px = M * vec4(1.0f, 0.0f, 0.0f, 0.0f), Py = M * vec4(0.0f, 1.0f, 0.0f, 0.0f);
	const FLOAT W = Clamp(GMMWireWidth, 1.0f, 8.0f);
	const size_t n = Min(icount, MMBandI.size());
	if (bLines)
	{
		for (size_t i = 0; i + 1 < n; i += 2)
			if (MMBandI[i] < vcount && MMBandI[i + 1] < vcount)
				MMBand(MMBandV[MMBandI[i]], MMBandV[MMBandI[i + 1]], W, Px, Py);
	}
	else
	{
		for (size_t i = 0; i + 2 < n; i += 3)
			for (INT k = 0; k < 3; k++)
			{
				const uint32_t a = MMBandI[i + k], b = MMBandI[i + (k + 1) % 3];
				if (a < vcount && b < vcount)
					MMBand(MMBandV[a], MMBandV[b], W, Px, Py);
			}
	}
}

// One band from A to B (camera space, as the scene's vertices are).
void UMMD3D11RenderDevice::MMBand(const SceneVertex& InA, const SceneVertex& InB, FLOAT W, const vec4& Px, const vec4& Py)
{
	const mat4& M = SceneConstants.ObjectToProjection;
	SceneVertex A = InA, B = InB;
	vec4 CA = M * vec4(A.Position, 1.0f), CB = M * vec4(B.Position, 1.0f);
	// (a line through the camera's plane: the part in front)
	const FLOAT e = 1e-3f;
	if (CA.w < e && CB.w < e)
		return;
	auto Cut = [&](SceneVertex& V, vec4& CV, const SceneVertex& O, const vec4& CO)
	{
		const FLOAT t = (e - CV.w) / (CO.w - CV.w);
		V.Position = V.Position + (O.Position - V.Position) * t;
		V.TexCoord = V.TexCoord + (O.TexCoord - V.TexCoord) * t;
		V.TexCoord2 = V.TexCoord2 + (O.TexCoord2 - V.TexCoord2) * t;
		V.TexCoord3 = V.TexCoord3 + (O.TexCoord3 - V.TexCoord3) * t;
		V.TexCoord4 = V.TexCoord4 + (O.TexCoord4 - V.TexCoord4) * t;
		V.Color = V.Color + (O.Color - V.Color) * t;
		CV = M * vec4(V.Position, 1.0f);
	};
	if (CA.w < e)
		Cut(A, CA, B, CB);
	else if (CB.w < e)
		Cut(B, CB, A, CA);
	const FLOAT dx = (CB.x / CB.w - CA.x / CA.w) * SceneViewport.Width;
	const FLOAT dy = (CB.y / CB.w - CA.y / CA.w) * SceneViewport.Height;
	// half the width, in clip units at w 1, across the minor axis
	FLOAT ox = 0.0f, oy = 0.0f;
	if (Abs(dx) >= Abs(dy))
		oy = W / Max(SceneViewport.Height, 1.0f);
	else
		ox = W / Max(SceneViewport.Width, 1.0f);
	// a camera-space offset that moves the clip position by (ox, oy) w
	// (the projection maps x and y to clip x and y alone)
	auto Off = [&](const SceneVertex& V, const vec4& CV, FLOAT s) -> SceneVertex
	{
		SceneVertex O = V;
		if (ox != 0.0f && Px.x != 0.0f)
			O.Position.x += s * ox * CV.w / Px.x;
		if (oy != 0.0f && Py.y != 0.0f)
			O.Position.y += s * oy * CV.w / Py.y;
		return O;
	};
	auto alloc = ReserveVerticesRaw(4, 6);
	if (!alloc.vptr)
		return;
	alloc.vptr[0] = Off(A, CA, 1.0f);
	alloc.vptr[1] = Off(A, CA, -1.0f);
	alloc.vptr[2] = Off(B, CB, -1.0f);
	alloc.vptr[3] = Off(B, CB, 1.0f);
	const uint32_t v = alloc.vpos;
	const uint32_t idx[6] = { v, v + 1, v + 2, v, v + 2, v + 3 };
	memcpy(alloc.iptr, idx, sizeof(idx));
	SceneVertexPos += 4;
	SceneIndexPos += 6;
}

// DrawEntry: the batch's WireColor into the buffer, when it changed.
void UMMD3D11RenderDevice::MMWireColorSend(const vec4& C)
{
	if (C == MMWireSent || !MMWireBuffer)
		return;
	Context->UpdateSubresource(MMWireBuffer, 0, nullptr, &C, 0, 0);
	MMWireSent = C;
}

// The batches drawn, when a frame is being drawn (the passes run between
// frames too: a take's motion blur, MMD3D11Blur.cpp).
void UMMD3D11RenderDevice::MMFlushIfLocked()
{
	// Only while the scene's vertices are mapped (the frame's drawing).
	// After Unlock's last DrawBatches they are unmapped; a DrawBatches
	// there (a take's adds run at the end of Unlock) mapped them again
	// with NO_OVERWRITE and kept them mapped, so the next Lock skipped its
	// DISCARD and wrote the frame over vertices the card was still drawing.
	if (IsLocked && SceneVertices)
		DrawBatches();
}
