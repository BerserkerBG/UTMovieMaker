/*=============================================================================
	MMD3D11Depth.cpp: the depth of the frame for MM_Capture.cpp's depth maps
	(MOVIEDEPTH in a take with DEPTH=1) and the depth view (MOVIEDEPTHVIEW).

	MM_Capture.cpp and MM_Encoders.cpp take the depth as OpenGL gives it:
	window depth 0-1 of a projection with the planes NearZ and FarZ. A pass
	here reads MMD3D11's depth buffer (sample 0 with MSAA), undoes its
	projection (planes 1 and 32768; the world drawn into the depth range
	0.1-1) and writes the same distance as such a depth, NearZ 1, FarZ 32768
	(MMDepthParams), into a float target, copied to the card's staging
	textures as the frames are (MMRead). The depth view shades the distance
	on the card with MM_Encoders.cpp's curves and draws it over the world.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include "../../MMOpenGL/Inc/MM_Capture.h"
#include <d3dcompiler.h>

namespace MMDepthD3D
{
	static ID3D11VertexShader* VS = nullptr;
	static ID3D11PixelShader* PSRead[2] = {};    // to OpenGL's depth: plain, multisampled
	static ID3D11PixelShader* PSShade[2] = {};   // the depth view
	static ID3D11Buffer* CB = nullptr;
	static ID3D11BlendState* Opaque = nullptr;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* NoDepth = nullptr;
	static ID3D11Texture2D* Target = nullptr;      // the depth as OpenGL's, R32_FLOAT
	static ID3D11RenderTargetView* TargetView = nullptr;
	static INT TW = 0, TH = 0;
	static ID3D11Texture2D* Staging[2] = {};
	static UBOOL Failed = 0;

	static const char* VSCode =
		"struct VOut { float4 Pos : SV_Position; };\n"
		"VOut main(uint Id : SV_VertexID)\n"
		"{\n"
		"    VOut O;\n"
		"    float2 P = float2((float)((Id << 1) & 2), (float)(Id & 2));\n"
		"    O.Pos = float4(P.x * 2.0 - 1.0, 1.0 - P.y * 2.0, 0.0, 1.0);\n"
		"    return O;\n"
		"}\n";

	// C0: the depth map settings - near, far (units), curve, white far;
	// C1: Near, Far of the depth (1, 32768).
	static const char* Common =
		"cbuffer DepthConstants { float4 C0; float4 C1; };\n"
		"struct VOut { float4 Pos : SV_Position; };\n"
		"#ifdef MS\n"
		"Texture2DMS<float> Depth : register(t0);\n"
		"float Read(float2 P) { return Depth.Load(int2(P), 0); }\n"
		"#else\n"
		"Texture2D<float> Depth : register(t0);\n"
		"float Read(float2 P) { return Depth.Load(int3(P, 0)); }\n"
		"#endif\n"
		// the distance along the view: MMD3D11's projection undone (the
		// world in the depth range 0.1-1; nearer: on the near plane)
		"float Units(float D)\n"
		"{\n"
		"    float n = C1.x, f = C1.y;\n"
		"    float Ndc = saturate((D - 0.1) / 0.9);\n"
		"    return f * n / (f - Ndc * (f - n));\n"
		"}\n";

	static const char* PSReadCode =
		"float main(VOut I) : SV_Target\n"
		"{\n"
		"    float n = C1.x, f = C1.y;\n"
		"    float z = Units(Read(I.Pos.xy));\n"
		"    return ((f + n - 2.0 * n * f / z) / (f - n) + 1.0) * 0.5;\n"
		"}\n";

	// MM_Encoders.cpp's DepthShade
	static const char* PSShadeCode =
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    float D = Units(Read(I.Pos.xy));\n"
		"    float N = max(C0.x, 0.0), F = max(C0.y, N + 1.0);\n"
		"    float t;\n"
		"    if (C0.z > 0.5 && C0.z < 1.5)\n"
		"    {\n"
		"        float n1 = N + 1.0, d1 = max(D, N) + 1.0;\n"
		"        t = log(d1 / n1) / log((F + 1.0) / n1);\n"
		"    }\n"
		"    else if (C0.z > 1.5)\n"
		"    {\n"
		"        float n1 = max(N, 1.0), d1 = max(D, n1);\n"
		"        t = (1.0 / n1 - 1.0 / d1) / (1.0 / n1 - 1.0 / F);\n"
		"    }\n"
		"    else\n"
		"        t = (D - N) / (F - N);\n"
		"    t = saturate(t);\n"
		"    if (C0.w < 0.5) t = 1.0 - t;\n"
		"    return float4(t, t, t, 1.0);\n"
		"}\n";

	static ID3DBlob* Compile(const char* Code, const char* Target, UBOOL MS)
	{
		const UBOOL VSOnly = Target[0] == 'v';
		std::string Src = std::string(MS ? "#define MS 1\n" : "") + (VSOnly ? "" : Common) + Code;
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		const HRESULT R = D3DCompile(Src.data(), Src.size(), "MMDepth", nullptr, nullptr, "main", Target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors);
		if (FAILED(R) && Errors)
		{
			std::string Msg((const char*)Errors->GetBufferPointer(), Errors->GetBufferSize());
			debugf(TEXT("MMD3D11: depth shader failed: %ls"), appFromAnsi(Msg.c_str()));
		}
		if (Errors)
			Errors->Release();
		if (FAILED(R))
		{
			if (Blob)
				Blob->Release();
			return nullptr;
		}
		return Blob;
	}

	static ID3D11PixelShader* MakePS(const char* Code, UBOOL MS)
	{
		ID3DBlob* B = Compile(Code, "ps_5_0", MS);
		if (!B)
			return nullptr;
		ID3D11PixelShader* PS = nullptr;
		GMMD3D11->Device->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &PS);
		B->Release();
		return PS;
	}

	static void FreeTarget()
	{
		if (TargetView) TargetView->Release();
		if (Target) Target->Release();
		for (INT i = 0; i < 2; i++)
		{
			if (Staging[i]) Staging[i]->Release();
			Staging[i] = nullptr;
		}
		TargetView = nullptr;
		Target = nullptr;
		TW = TH = 0;
	}

	void Free()
	{
		FreeTarget();
		if (VS) VS->Release();
		for (INT i = 0; i < 2; i++)
		{
			if (PSRead[i]) PSRead[i]->Release();
			if (PSShade[i]) PSShade[i]->Release();
			PSRead[i] = PSShade[i] = nullptr;
		}
		if (CB) CB->Release();
		if (Opaque) Opaque->Release();
		if (Raster) Raster->Release();
		if (NoDepth) NoDepth->Release();
		VS = nullptr; CB = nullptr; Opaque = nullptr; Raster = nullptr; NoDepth = nullptr;
		Failed = 0;
	}

	static UBOOL Setup()
	{
		if (VS)
			return 1;
		if (Failed || !GMMD3D11 || !GMMD3D11->Device)
			return 0;
		Failed = 1;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3DBlob* V = Compile(VSCode, "vs_5_0", 0);
		if (V)
		{
			Dev->CreateVertexShader(V->GetBufferPointer(), V->GetBufferSize(), nullptr, &VS);
			V->Release();
		}
		for (INT ms = 0; ms < 2; ms++)
		{
			PSRead[ms] = MakePS(PSReadCode, ms);
			PSShade[ms] = MakePS(PSShadeCode, ms);
		}
		UBOOL Ok = VS && PSRead[0] && PSRead[1] && PSShade[0] && PSShade[1];
		if (Ok)
		{
			D3D11_BUFFER_DESC Desc = {};
			Desc.ByteWidth = 32;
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
			Free();
			Failed = 1;
			debugf(TEXT("MMD3D11: the depth passes could not be set up; no depth maps or depth view"));
			return 0;
		}
		Failed = 0;
		return 1;
	}

	// One full-screen pass with the depth buffer read (the scene's depth
	// target unbound for it) into Rtv.
	static UBOOL Pass(ID3D11PixelShader* const* PS, ID3D11RenderTargetView* Rtv, INT W, INT H, const MMCap::FDepthParams& P)
	{
		UMMD3D11RenderDevice* D = GMMD3D11;
		ID3D11ShaderResourceView* Srv = D->MMDepthSRV.get();
		if (!Srv)
			return 0;
		ID3D11DeviceContext* Ctx = D->Context;
		Ctx->OMSetRenderTargets(1, &Rtv, nullptr);
		D3D11_VIEWPORT Vp = {};
		Vp.Width = (FLOAT)W;
		Vp.Height = (FLOAT)H;
		Vp.MaxDepth = 1.0f;
		Ctx->RSSetViewports(1, &Vp);
		const FLOAT C[8] = { P.Near, P.Far, (FLOAT)P.Curve, (FLOAT)P.WhiteFar, P.NearZ, P.FarZ, 0, 0 };
		Ctx->UpdateSubresource(CB, 0, nullptr, C, 0, 0);
		Ctx->IASetInputLayout(nullptr);
		Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		Ctx->VSSetShader(VS, nullptr, 0);
		Ctx->RSSetState(Raster);
		Ctx->OMSetBlendState(Opaque, nullptr, 0xffffffff);
		Ctx->OMSetDepthStencilState(NoDepth, 0);
		Ctx->PSSetShader(PS[D->SceneBuffers.Multisample > 1 ? 1 : 0], nullptr, 0);
		Ctx->PSSetConstantBuffers(0, 1, &CB);
		Ctx->PSSetShaderResources(0, 1, &Srv);
		Ctx->Draw(3, 0);
		ID3D11ShaderResourceView* None = nullptr;
		Ctx->PSSetShaderResources(0, 1, &None);
		return 1;
	}
}

// The depth of the frame so far into staging buffer i (0-1) as OpenGL would
// give it, W x H (the scene's size).
bool MMRead::CopyDepth(int i, int W, int H)
{
	using namespace MMDepthD3D;
	UMMD3D11RenderDevice* D = GMMD3D11;
	if (i < 0 || i > 1 || !D || !D->Device || !D->Context || !Setup())
		return false;
	if (W != D->SceneBuffers.Width || H != D->SceneBuffers.Height)
		return false;
	if (!Target || TW != W || TH != H)
	{
		FreeTarget();
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = DXGI_FORMAT_R32_FLOAT;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_RENDER_TARGET;
		UBOOL Ok = SUCCEEDED(D->Device->CreateTexture2D(&Desc, nullptr, &Target))
			&& SUCCEEDED(D->Device->CreateRenderTargetView(Target, nullptr, &TargetView));
		Desc.Usage = D3D11_USAGE_STAGING;
		Desc.BindFlags = 0;
		Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		for (INT k = 0; k < 2 && Ok; k++)
			Ok = SUCCEEDED(D->Device->CreateTexture2D(&Desc, nullptr, &Staging[k]));
		if (!Ok)
		{
			FreeTarget();
			return false;
		}
		TW = W;
		TH = H;
	}
	MMCap::FDepthParams P = D->MMDepthParams();
	if (!Pass(PSRead, TargetView, W, H, P))
		return false;
	D->Context->CopyResource(Staging[i], Target);
	D->MMRestoreScenePass();
	return true;
}

// Depth buffer i into Out (W x H floats, rows bottom-up: the scene is drawn
// bottom-up, as OpenGL's - Present turns it the right way up); waits for the
// card.
bool MMRead::TakeDepth(int i, float* Out, int W, int H)
{
	using namespace MMDepthD3D;
	UMMD3D11RenderDevice* D = GMMD3D11;
	if (i < 0 || i > 1 || !D || !D->Context || !Staging[i] || TW != W || TH != H)
		return false;
	D3D11_MAPPED_SUBRESOURCE M = {};
	if (FAILED(D->Context->Map(Staging[i], 0, D3D11_MAP_READ, 0, &M)) || !M.pData)
		return false;
	for (int y = 0; y < H; y++)
		memcpy(Out + (size_t)y * W, (const uint8_t*)M.pData + (size_t)y * M.RowPitch, (size_t)W * 4);
	D->Context->Unmap(Staging[i], 0);
	return true;
}

// The depth view: the world shaded by its depth (MOVIEDEPTHSET's settings)
// drawn over it, the depth cleared after so the weapon and HUD still draw.
void UMMD3D11RenderDevice::MMDepthView()
{
	using namespace MMDepthD3D;
	if (!GMMDepthViewNow || !Viewport || !Setup())
		return;
	DrawBatches();
	if (!Pass(PSShade, SceneBuffers.ColorBufferView, SceneBuffers.Width, SceneBuffers.Height, MMDepthParams()))
		return;
	GMMDepthViewShown = 1;
	MMRestoreScenePass();
	Context->ClearDepthStencilView(SceneBuffers.DepthBufferView, D3D11_CLEAR_DEPTH, 1.0f, 0);
}

void UMMD3D11RenderDevice::MMDepthExit()
{
	MMDepthD3D::Free();
}
