/*=============================================================================
	MMD3D11Layers.cpp: the pictures drawn behind the scenes with the frame
	(MMOpenGL's MM_Background.cpp): every draw of the world issued a second
	time, differently, into a layer of its own, so each layer matches its
	frame exactly.

	  0 Matte  MOVIEMATTEBG 1 (MM_Matte.cpp): the world black, the kept
	           actors in flat colours or as drawn (ALPHA=1: the cutout).
	  1 Wire   MOVIEWIREBG 1 (MM_Wire.cpp): the world as lines.
	  2 Motion MOVIEFILL 1 (MM_Fill.cpp): what each pixel is (R32F, the
	           actor's number and kind), with its depth read later, and
	           for the mesh triangles drawn by MMD3D11Fill.cpp, which
	           triangle and where on it (Aux, RGBA32F). Never read back:
	           MMD3D11Blur.cpp works the motion out from it on the card.

	A layer is a target of the scene's size (RGBA8, with its own depth),
	cleared the first time a frame draws into it. Its draws are batches like
	any other: a batch says which target it goes to (MMLayer), and DrawEntry
	binds it (MMBgTarget). At the end of the frame each layer is copied for
	reading back (MMCaptureBg) - the cutout with the picture's brightness,
	gamma and grade put on first, as MMOpenGL's MMGpuLook - and MOVIESHOT ...
	MATTE / WIRE saves it with the frame (MMBgReadLast). Bloom and the grade
	do not apply otherwise.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include <d3dcompiler.h>
#include <string.h>

FMMBgLayer GMMBg[MM_BG_LAYERS] = {};
INT GMMBgBound = -1;
FPlane GMMFillCol(0, 0, 0, 0);

namespace MMLayerD3D
{
	struct FLayer
	{
		ID3D11Texture2D* Tex = nullptr;
		ID3D11RenderTargetView* Rtv = nullptr;
		ID3D11ShaderResourceView* Srv = nullptr;
		ID3D11Texture2D* Depth = nullptr;
		ID3D11DepthStencilView* Dsv = nullptr;
		ID3D11ShaderResourceView* DepthSrv = nullptr;   // (the motion layer's)
		ID3D11Texture2D* AuxTex = nullptr;
		ID3D11RenderTargetView* AuxRtv = nullptr;
		ID3D11ShaderResourceView* AuxSrv = nullptr;
		ID3D11Texture2D* LookTex = nullptr;      // the cutout with the look put on
		ID3D11RenderTargetView* LookRtv = nullptr;
		ID3D11ShaderResourceView* LookSrv = nullptr;
		UBOOL Looked = 0;                        // the frame just made has its look in LookTex
		ID3D11Texture2D* Staging[2] = {};
		INT W = 0, H = 0;
		INT PW[2] = {}, PH[2] = {};
		UBOOL Valid[2] = {};
		INT Cur = 0;
	};
	static FLayer Layers[3];   // matte, wire, motion

	static ID3D11VertexShader* VS = nullptr;
	static ID3D11PixelShader* PSLook = nullptr;
	static ID3D11Buffer* CB = nullptr;
	static ID3D11BlendState* Opaque = nullptr;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* NoDepth = nullptr;
	static UBOOL Failed = 0;

	template<class T> static void Rel(T*& P)
	{
		if (P)
			P->Release();
		P = nullptr;
	}

	static void FreeLayer(FLayer& B)
	{
		Rel(B.Tex); Rel(B.Rtv); Rel(B.Srv); Rel(B.Depth); Rel(B.Dsv); Rel(B.DepthSrv);
		Rel(B.AuxTex); Rel(B.AuxRtv); Rel(B.AuxSrv);
		Rel(B.LookTex); Rel(B.LookRtv); Rel(B.LookSrv);
		Rel(B.Staging[0]); Rel(B.Staging[1]);
		B.W = B.H = 0;
		B.Valid[0] = B.Valid[1] = 0;
	}

	// a full-screen triangle
	static const char* VSCode =
		"float4 main(uint Id : SV_VertexID) : SV_Position\n"
		"{\n"
		"    float2 P = float2((float)((Id << 1) & 2), (float)(Id & 2));\n"
		"    return float4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";

	// MM_GpuBlur.cpp's FSLook: the cutout (premultiplied) with brightness,
	// gamma (K.x) and the grade put on. CC: gamma (rgb), brightness (w).
	static const char* PSLookCode =
		"cbuffer LookConstants { float4 CC; float4 GA; float4 GB; float4 GC; float4 K; };\n"
		"Texture2D Src : register(t0);\n"
		"float max3(float3 v) { return max(v.r, max(v.g, v.b)); }\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    float4 s = Src.Load(int3(Pos.xy, 0));\n"
		"    float a = s.a;\n"
		"    float3 c = a > 0.002 ? clamp(s.rgb / a, 0.0, 1.0) : s.rgb;\n"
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
		"        c = pow(max(c, 0.0), CC.rgb);\n"
		"    }\n"
		"    if (GA.w > 0.5)\n"
		"    {\n"
		"        const float3 Luma = float3(0.2126, 0.7152, 0.0722);\n"
		"        float3 L = pow(clamp(c, 0.0, 1.0), 2.2);\n"
		"        L *= exp2(GA.x) * GB.rgb;\n"
		"        L = 0.18 * pow(max(L, 0.0) / 0.18, GA.y);\n"
		"        float Y = dot(L, Luma);\n"
		"        float Sat = max(max3(L) - min(L.r, min(L.g, L.b)), 0.0) / max(max3(L), 1e-5);\n"
		"        float S = GA.z * (1.0 + GC.z * (1.0 - clamp(Sat, 0.0, 1.0)));\n"
		"        L = max(Y + (L - Y) * S, 0.0);\n"
		"        c = pow(clamp(L, 0.0, 1.0), 1.0 / 2.2);\n"
		"    }\n"
		"    return float4(a > 0.002 ? c * a : c, a);\n"
		"}\n";

	static ID3DBlob* Compile(const char* Code, const char* Target)
	{
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		const HRESULT R = D3DCompile(Code, strlen(Code), "MMLayer", nullptr, nullptr, "main", Target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors);
		if (Errors)
			Errors->Release();
		if (FAILED(R))
		{
			Rel(Blob);
			return nullptr;
		}
		return Blob;
	}

	static UBOOL Setup(ID3D11Device* Dev)
	{
		if (PSLook)
			return 1;
		if (Failed)
			return 0;
		Failed = 1;
		ID3DBlob* B = Compile(VSCode, "vs_5_0");
		if (B)
		{
			Dev->CreateVertexShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &VS);
			B->Release();
		}
		B = Compile(PSLookCode, "ps_5_0");
		if (B)
		{
			Dev->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &PSLook);
			B->Release();
		}
		UBOOL Ok = VS && PSLook;
		if (Ok)
		{
			D3D11_BUFFER_DESC Desc = {};
			Desc.ByteWidth = 80;
			Desc.Usage = D3D11_USAGE_DEFAULT;
			Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			Ok = SUCCEEDED(Dev->CreateBuffer(&Desc, nullptr, &CB));
		}
		if (Ok)
		{
			D3D11_BLEND_DESC Desc = {};
			Desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			Ok = SUCCEEDED(Dev->CreateBlendState(&Desc, &Opaque));
		}
		if (Ok)
		{
			D3D11_RASTERIZER_DESC Desc = {};
			Desc.FillMode = D3D11_FILL_SOLID;
			Desc.CullMode = D3D11_CULL_NONE;
			Desc.DepthClipEnable = TRUE;
			Ok = SUCCEEDED(Dev->CreateRasterizerState(&Desc, &Raster));
		}
		if (Ok)
		{
			D3D11_DEPTH_STENCIL_DESC Desc = {};
			Desc.DepthEnable = FALSE;
			Desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
			Desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
			Ok = SUCCEEDED(Dev->CreateDepthStencilState(&Desc, &NoDepth));
		}
		if (!Ok)
		{
			debugf(TEXT("MMD3D11: the matte cutout's look could not be set up"));
			return 0;
		}
		Failed = 0;
		return 1;
	}

	// The layer's target and depth at the scene's size.
	static UBOOL Make(FLayer& B, ID3D11Device* Dev, INT W, INT H, UBOOL bMotion)
	{
		if (B.Tex && B.W == W && B.H == H)
			return 1;
		FreeLayer(B);
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = bMotion ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		UBOOL Ok = SUCCEEDED(Dev->CreateTexture2D(&Desc, nullptr, &B.Tex))
			&& SUCCEEDED(Dev->CreateRenderTargetView(B.Tex, nullptr, &B.Rtv))
			&& SUCCEEDED(Dev->CreateShaderResourceView(B.Tex, nullptr, &B.Srv));
		if (bMotion)
		{
			Desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			Ok = Ok && SUCCEEDED(Dev->CreateTexture2D(&Desc, nullptr, &B.AuxTex))
				&& SUCCEEDED(Dev->CreateRenderTargetView(B.AuxTex, nullptr, &B.AuxRtv))
				&& SUCCEEDED(Dev->CreateShaderResourceView(B.AuxTex, nullptr, &B.AuxSrv));
		}
		// (the motion layer's depth is read: its motion from where each pixel is)
		Desc.Format = bMotion ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_D24_UNORM_S8_UINT;
		Desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | (bMotion ? D3D11_BIND_SHADER_RESOURCE : 0);
		D3D11_DEPTH_STENCIL_VIEW_DESC Dv = {};
		Dv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		Dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
		Ok = Ok && SUCCEEDED(Dev->CreateTexture2D(&Desc, nullptr, &B.Depth))
			&& SUCCEEDED(Dev->CreateDepthStencilView(B.Depth, &Dv, &B.Dsv));
		if (bMotion)
		{
			D3D11_SHADER_RESOURCE_VIEW_DESC Sv = {};
			Sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
			Sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			Sv.Texture2D.MipLevels = 1;
			Ok = Ok && SUCCEEDED(Dev->CreateShaderResourceView(B.Depth, &Sv, &B.DepthSrv));
		}
		if (!Ok)
		{
			FreeLayer(B);
			debugf(TEXT("MMD3D11: a picture behind the scenes could not be made (%ix%i)"), W, H);
			return 0;
		}
		B.W = W;
		B.H = H;
		return 1;
	}
}

// Lock: which layers this frame makes.
void MMBgFrame()
{
	for (INT L = 0; L < MM_BG_LAYERS; L++)
	{
		GMMBg[L].Now = GMMBg[L].On && MMCaptureOn() && !GIsEditor;
		GMMBg[L].Drawn = 0;
	}
	GMMBgBound = -1;
	MMFillFrame();
}

// A take begins or ends: no layer's picture left over.
void MMBgReset()
{
	for (INT L = 0; L < 2; L++)
	{
		MMLayerD3D::Layers[L].Valid[0] = MMLayerD3D::Layers[L].Valid[1] = 0;
		GMMBg[L].Last = -1;
	}
	GMMBg[MM_BG_FILL].Last = -1;
}

// The draws that follow go into layer L (their batches say so), or into the
// frame again.
UBOOL UMMD3D11RenderDevice::MMBgBind(INT L)
{
	if (L < 0 || L >= MM_BG_LAYERS)
		return 0;
	GMMBgBound = L;
	MMStencil(MMST_NONE, 0);
	if (Batch.MMLayer != L + 1)
	{
		AddDrawBatch();
		Batch.MMLayer = (uint8_t)(L + 1);
	}
	return 1;
}

namespace MMLayerD3D
{
	// The layer cleared, the first time a frame draws into it.
	static void FirstUse(ID3D11DeviceContext* Ctx, INT L)
	{
		FLayer& B = Layers[L];
		if (GMMBg[L].Drawn)
			return;
		const FPlane& C = GMMBg[L].Clear;
		const FLOAT Col[4] = { C.X, C.Y, C.Z, GMMBg[L].Transparent ? 0.0f : 1.0f };
		const FLOAT Zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		Ctx->ClearRenderTargetView(B.Rtv, L == MM_BG_FILL ? Zero : Col);
		if (B.AuxRtv)
			Ctx->ClearRenderTargetView(B.AuxRtv, Zero);
		Ctx->ClearDepthStencilView(B.Dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
		GMMBg[L].Drawn = 1;
		GMMBg[L].W = B.W;
		GMMBg[L].H = B.H;
	}
}

// The motion layer bound with its triangle target too (MMD3D11Fill.cpp's
// batch of opaque draws), made and cleared as any layer.
UBOOL MMFillBindBoth()
{
	using namespace MMLayerD3D;
	UMMD3D11RenderDevice* D = GMMD3D11;
	if (!D || !Make(Layers[MM_BG_FILL], D->Device, D->SceneBuffers.Width, D->SceneBuffers.Height, 1) || !Layers[MM_BG_FILL].AuxRtv)
		return 0;
	FLayer& B = Layers[MM_BG_FILL];
	ID3D11RenderTargetView* Views[2] = { B.Rtv, B.AuxRtv };
	D->Context->OMSetRenderTargets(2, Views, B.Dsv);
	FirstUse(D->Context, MM_BG_FILL);
	D->MMBoundTarget = -1;   // (DrawEntry binds again)
	return 1;
}

// The motion layer's pictures for working out its motion (MMD3D11Blur.cpp),
// with the frame's copies (MMD3D11Fill.cpp).
UBOOL MMFillViewsOf(FMMFillViews& V)
{
	using namespace MMLayerD3D;
	const FLayer& B = Layers[MM_BG_FILL];
	if (!B.Srv || !B.DepthSrv || !B.AuxSrv)
		return 0;
	V.Code = B.Srv;
	V.Depth = B.DepthSrv;
	V.Aux = B.AuxSrv;
	V.W = B.W;
	V.H = B.H;
	return 1;
}

void UMMD3D11RenderDevice::MMBgUnbind()
{
	GMMBgBound = -1;
	if (Batch.MMLayer != 0)
	{
		AddDrawBatch();
		Batch.MMLayer = 0;
	}
}

// DrawEntry: the target a batch goes to (0 the scene, 1 + a layer), the
// layer made and cleared the first time a frame draws into it.
void UMMD3D11RenderDevice::MMBgTarget(INT Target)
{
	using namespace MMLayerD3D;
	MMBoundTarget = Target;
	const INT L = Target - 1;
	if (L < 0 || L >= MM_BG_LAYERS || !Make(Layers[L], Device, SceneBuffers.Width, SceneBuffers.Height, L == MM_BG_FILL))
	{
		ID3D11RenderTargetView* Views[2] = { SceneBuffers.ColorBufferView, SceneBuffers.HitBufferView };
		Context->OMSetRenderTargets(2, Views, SceneBuffers.DepthBufferView);
		MMBoundTarget = 0;
		return;
	}
	FLayer& B = Layers[L];
	// (the motion layer: its first target only - the draws made as they
	// are write no triangle)
	Context->OMSetRenderTargets(1, &B.Rtv, B.Dsv);
	FirstUse(Context, L);
}

// The frame's depth cleared (the first-person gun is drawn in front of
// everything so): the layers' too.
void UMMD3D11RenderDevice::MMBgClearZ()
{
	using namespace MMLayerD3D;
	MMFillFlush();
	for (INT L = 0; L < MM_BG_LAYERS; L++)
		if (GMMBg[L].Now && GMMBg[L].Drawn && Layers[L].Dsv)
			Context->ClearDepthStencilView(Layers[L].Dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
}

// The matte layer (MM_Matte.cpp's MMMatteBgBegin, MMMatteBgEnd): the rule's
// colour (no gamma to work back through: the layer gets none), or the
// cutout's mode.
void UMMD3D11RenderDevice::MMMatteBgBegin()
{
	MMBgBind(MM_BG_MATTE);
	GMMMatteBgDrawing = 1;
	MMWireSet(0, 0, 0);
	if (GMMBg[MM_BG_MATTE].Transparent)
		MMWireColor(GMMFillCol.W > 0.5f ? vec4(GMMFillCol.X, GMMFillCol.Y, GMMFillCol.Z, GMMFillCol.W) : vec4(0.0f));
	else
		MMWireColor(GMMMatteCol.W > 0.5f ? vec4(GMMMatteCol.X, GMMMatteCol.Y, GMMMatteCol.Z, 1.0f) : vec4(0.0f));
}

void UMMD3D11RenderDevice::MMMatteBgEnd()
{
	GMMMatteBgDrawing = 0;
	MMWireSet(0, 0, 0);
	MMBgUnbind();
}

// The wire layer (MM_Wire.cpp's MMWireBgBegin, MMWireBgEnd): drawn as a
// wireframe frame is. Not when the frame is one, nor after the world.
UBOOL UMMD3D11RenderDevice::MMWireBgBegin()
{
	if (!GMMBg[MM_BG_WIRE].Now || GMMWorldDone || GMMWireNow || GMMBgBound >= 0)
		return 0;
	GMMBg[MM_BG_WIRE].Clear = GMMWireBack;
	MMBgBind(MM_BG_WIRE);
	GMMWireNow = 1;
	return 1;
}

void UMMD3D11RenderDevice::MMWireBgEnd()
{
	MMWireSet(0, 0, 0);
	GMMWireNow = 0;
	GMMWireStrip = 0;
	MMBgUnbind();
}

// A scene node ends, or the world: the wire layer's outlines so far drawn
// into it, with the projection they were made with.
void UMMD3D11RenderDevice::MMBgWireFlush()
{
	if (GMMBg[MM_BG_WIRE].Now && MMWireHasEdges() && !GMMWorldDone && MMWireBgBegin())
	{
		MMWireFlush();
		MMWireBgEnd();
	}
}

// The frame just made: each layer copied to be read back (the cutout with
// the look on); one the frame made nothing in is cleared first, so it has
// one.
void UMMD3D11RenderDevice::MMCaptureBg()
{
	using namespace MMLayerD3D;
	// the motion layer: its batch drawn; cleared if the frame drew nothing
	// in it
	MMFillFlush();
	DrawBatches();
	if (GMMBg[MM_BG_FILL].Now && !GMMBg[MM_BG_FILL].Drawn)
	{
		MMBgTarget(MM_BG_FILL + 1);
		MMRestoreScenePass();
	}
	for (INT L = 0; L < 2; L++)
	{
		FMMBgLayer& G = GMMBg[L];
		FLayer& B = Layers[L];
		if (!G.Now)
		{
			G.Last = -1;
			continue;
		}
		if (!G.Drawn)
		{
			MMBgTarget(L + 1);
			MMRestoreScenePass();
		}
		if (!B.Tex)
		{
			G.Last = -1;
			continue;
		}
		ID3D11Texture2D* Source = B.Tex;
		B.Looked = 0;
		// the cutout: brightness, gamma and grade, as the frame gets them
		FPlane GA, GB, GC;
		MMGradeParams(GA, GB, GC);
		if (G.Transparent && Setup(Device))
		{
			if (!B.LookTex)
			{
				D3D11_TEXTURE2D_DESC Desc = {};
				B.Tex->GetDesc(&Desc);
				Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
				if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &B.LookTex)) || FAILED(Device->CreateRenderTargetView(B.LookTex, nullptr, &B.LookRtv))
					|| FAILED(Device->CreateShaderResourceView(B.LookTex, nullptr, &B.LookSrv)))
				{
					Rel(B.LookTex);
					Rel(B.LookRtv);
					Rel(B.LookSrv);
				}
			}
			if (B.LookRtv)
			{
				const PresentPushConstants PC = GetPresentPushConstants();
				const FLOAT C[20] = { PC.GammaCorrection.x, PC.GammaCorrection.y, PC.GammaCorrection.z, GammaMode == 0 ? 1.0f : PC.GammaCorrection.w,
					GA.X, GA.Y, GA.Z, GA.W, GB.X, GB.Y, GB.Z, GB.W, GC.X, GC.Y, GC.Z, GC.W, 1.0f, 0.0f, 0.0f, 0.0f };
				Context->UpdateSubresource(CB, 0, nullptr, C, 0, 0);
				Context->OMSetRenderTargets(1, &B.LookRtv, nullptr);
				D3D11_VIEWPORT Vp = {};
				Vp.Width = (FLOAT)B.W;
				Vp.Height = (FLOAT)B.H;
				Vp.MaxDepth = 1.0f;
				Context->RSSetViewports(1, &Vp);
				Context->IASetInputLayout(nullptr);
				Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
				Context->VSSetShader(VS, nullptr, 0);
				Context->PSSetShader(PSLook, nullptr, 0);
				Context->PSSetConstantBuffers(0, 1, &CB);
				Context->PSSetShaderResources(0, 1, &B.Srv);
				Context->RSSetState(Raster);
				Context->OMSetBlendState(Opaque, nullptr, 0xffffffff);
				Context->OMSetDepthStencilState(NoDepth, 0);
				Context->Draw(3, 0);
				ID3D11ShaderResourceView* None = nullptr;
				Context->PSSetShaderResources(0, 1, &None);
				MMRestoreScenePass();
				Source = B.LookTex;
				B.Looked = 1;
			}
		}
		const INT i = B.Cur;
		if (!B.Staging[i])
		{
			D3D11_TEXTURE2D_DESC Desc = {};
			B.Tex->GetDesc(&Desc);
			Desc.Usage = D3D11_USAGE_STAGING;
			Desc.BindFlags = 0;
			Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &B.Staging[i])))
			{
				B.Staging[i] = nullptr;
				G.Last = -1;
				continue;
			}
		}
		Context->CopyResource(B.Staging[i], Source);
		B.PW[i] = B.W;
		B.PH[i] = B.H;
		B.Valid[i] = 1;
		G.Last = i;
		B.Cur = i ^ 1;
	}
}

// Layer L of the frame just drawn, rows bottom-up as the frame's - or, if
// that frame had none, a picture of its background colour at FallW x FallH.
uint8_t* MMBgReadLast(INT L, INT& OutW, INT& OutH, INT FallW, INT FallH)
{
	using namespace MMLayerD3D;
	FMMBgLayer& G = GMMBg[L];
	const INT i = G.Last;
	FLayer* B = (L >= 0 && L < 2) ? &Layers[L] : nullptr;
	if (!B || i < 0 || !B->Valid[i] || !B->Staging[i] || !GMMD3D11 || !GMMD3D11->Context)
	{
		OutW = FallW;
		OutH = FallH;
		if (OutW <= 0 || OutH <= 0)
			return nullptr;
		uint8_t* P = MMCap::NewFrame((size_t)OutW * OutH * 4);
		if (P)
		{
			const uint8_t C[4] = { (uint8_t)appRound(G.Clear.X * 255.f), (uint8_t)appRound(G.Clear.Y * 255.f), (uint8_t)appRound(G.Clear.Z * 255.f), (uint8_t)(G.Transparent ? 0 : 255) };
			for (size_t k = 0; k < (size_t)OutW * OutH; k++)
				memcpy(P + k * 4, C, 4);
		}
		return P;
	}
	OutW = B->PW[i];
	OutH = B->PH[i];
	const size_t Row = (size_t)OutW * 4;
	uint8_t* Pixels = MMCap::NewFrame(Row * OutH);
	if (!Pixels)
		return nullptr;
	D3D11_MAPPED_SUBRESOURCE M = {};
	if (SUCCEEDED(GMMD3D11->Context->Map(B->Staging[i], 0, D3D11_MAP_READ, 0, &M)) && M.pData)
	{
		// (the scene is drawn bottom-up: the rows come as they are)
		for (INT y = 0; y < OutH; y++)
			memcpy(Pixels + (size_t)y * Row, (const uint8_t*)M.pData + (size_t)y * M.RowPitch, Row);
		GMMD3D11->Context->Unmap(B->Staging[i], 0);
	}
	else
		memset(Pixels, 0, Row * OutH);
	return Pixels;
}

// The picture layer L of the frame just made has, on the graphics card (the
// cutout's with its look on), for the motion blur there (MMD3D11Blur.cpp).
ID3D11ShaderResourceView* MMBgSource(INT L, INT& W, INT& H)
{
	using namespace MMLayerD3D;
	if (L < 0 || L > 1 || !Layers[L].Srv)
		return nullptr;
	W = Layers[L].W;
	H = Layers[L].H;
	return (Layers[L].Looked && Layers[L].LookSrv) ? Layers[L].LookSrv : Layers[L].Srv;
}

void UMMD3D11RenderDevice::MMBgFree()
{
	using namespace MMLayerD3D;
	for (INT L = 0; L < MM_BG_LAYERS; L++)
		FreeLayer(Layers[L]);
	Rel(VS); Rel(PSLook); Rel(CB); Rel(Opaque); Rel(Raster); Rel(NoDepth);
	Failed = 0;
	MMBoundTarget = 0;
}
