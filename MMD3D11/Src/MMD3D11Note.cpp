/*=============================================================================
	MMD3D11Note.cpp: MMD3D11's drawing of the notes on the window (MMOpenGL's
	MM_Note.cpp, built into MMD3D11, lays them out).

	The same quads as MMOpenGL's, with the same shapes (a disc, a tick, a
	cross, each with its edge), drawn onto the back buffer after the frame
	was copied for a take and before Present.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include <d3dcompiler.h>

namespace MMNoteD3D
{
	static ID3D11VertexShader* VS = nullptr;
	static ID3D11PixelShader*  PS = nullptr;
	static ID3D11InputLayout*  Layout = nullptr;
	static ID3D11Buffer*       VB = nullptr;
	static UINT                VBBytes = 0;
	static ID3D11Buffer*       CB = nullptr;
	static ID3D11BlendState*   Blend = nullptr;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* NoDepth = nullptr;
	static ID3D11SamplerState* Sampler = nullptr;
	static UBOOL               Failed = 0;

	static const char* VSCode =
		"cbuffer NoteConstants { float4 Size; };\n"
		"struct VIn { float2 Pos : AttrPos; float2 UV : AttrUV; float4 Col : AttrColor; float Kind : AttrKind; };\n"
		"struct VOut { float4 Pos : SV_Position; float2 UV : NoteUV; float4 Col : NoteColor; nointerpolation float Kind : NoteKind; };\n"
		"VOut main(VIn I)\n"
		"{\n"
		"    VOut O;\n"
		"    O.Pos = float4(I.Pos.x / Size.x * 2.0 - 1.0, 1.0 - I.Pos.y / Size.y * 2.0, 0.0, 1.0);\n"
		"    O.UV = I.UV;\n"
		"    O.Col = I.Col;\n"
		"    O.Kind = I.Kind;\n"
		"    return O;\n"
		"}\n";

	static const char* PSCode =
		"Texture2D Tex : register(t0);\n"
		"SamplerState Smp : register(s0);\n"
		"struct VOut { float4 Pos : SV_Position; float2 UV : NoteUV; float4 Col : NoteColor; nointerpolation float Kind : NoteKind; };\n"
		"float Seg(float2 P, float2 A, float2 B)\n"
		"{\n"
		"    float2 D = B - A;\n"
		"    return length(P - A - D * clamp(dot(P - A, D) / dot(D, D), 0.0, 1.0));\n"
		"}\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    float A = 1.0;\n"
		"    if (I.Kind < 0.5)\n"
		"        A = Tex.Sample(Smp, I.UV).a;\n"
		"    else if (I.Kind > 4.5)\n"
		"    {\n"
		"        float D = min(Seg(I.UV, float2(-0.6, -0.6), float2(0.6, 0.6)), Seg(I.UV, float2(-0.6, 0.6), float2(0.6, -0.6)));\n"
		"        float T = I.Kind > 5.5 ? 0.4 : 0.24;\n"
		"        A = clamp((T - D) / max(fwidth(D), 1e-4), 0.0, 1.0);\n"
		"    }\n"
		"    else if (I.Kind > 2.5)\n"
		"    {\n"
		"        float D = min(Seg(I.UV, float2(-0.72, 0.02), float2(-0.22, 0.52)), Seg(I.UV, float2(-0.22, 0.52), float2(0.74, -0.56)));\n"
		"        float T = I.Kind > 3.5 ? 0.4 : 0.24;\n"
		"        A = clamp((T - D) / max(fwidth(D), 1e-4), 0.0, 1.0);\n"
		"    }\n"
		"    else if (I.Kind > 1.5)\n"
		"    {\n"
		"        float D = length(I.UV);\n"
		"        A = clamp((1.0 - D) / max(fwidth(D), 1e-4), 0.0, 1.0);\n"
		"    }\n"
		"    return float4(I.Col.rgb, I.Col.a * A);\n"
		"}\n";

	static ID3DBlob* Compile(const char* Code, const char* Target)
	{
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		const HRESULT R = D3DCompile(Code, strlen(Code), "MMNote", nullptr, nullptr, "main", Target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors);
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

	UBOOL Setup()
	{
		if (VS)
			return 1;
		if (Failed || !GMMD3D11 || !GMMD3D11->Device)
			return 0;
		Failed = 1;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3DBlob* V = Compile(VSCode, "vs_5_0");
		ID3DBlob* P = Compile(PSCode, "ps_5_0");
		UBOOL Ok = V && P
			&& SUCCEEDED(Dev->CreateVertexShader(V->GetBufferPointer(), V->GetBufferSize(), nullptr, &VS))
			&& SUCCEEDED(Dev->CreatePixelShader(P->GetBufferPointer(), P->GetBufferSize(), nullptr, &PS));
		if (Ok)
		{
			const D3D11_INPUT_ELEMENT_DESC Elements[] =
			{
				{ "AttrPos",   0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "AttrUV",    0, DXGI_FORMAT_R32G32_FLOAT,       0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "AttrColor", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "AttrKind",  0, DXGI_FORMAT_R32_FLOAT,          0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			};
			Ok = SUCCEEDED(Dev->CreateInputLayout(Elements, 4, V->GetBufferPointer(), V->GetBufferSize(), &Layout));
		}
		if (V) V->Release();
		if (P) P->Release();
		if (Ok)
		{
			D3D11_BUFFER_DESC Desc = {};
			Desc.ByteWidth = 16;
			Desc.Usage = D3D11_USAGE_DEFAULT;
			Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			Ok = SUCCEEDED(Dev->CreateBuffer(&Desc, nullptr, &CB));
		}
		if (Ok)
		{
			// alpha blended, colour only (as MMOpenGL: colour mask 1, 1, 1, 0)
			D3D11_BLEND_DESC Desc = {};
			Desc.RenderTarget[0].BlendEnable = TRUE;
			Desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
			Desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
			Desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
			Desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
			Desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
			Desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			Desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
			Ok = SUCCEEDED(Dev->CreateBlendState(&Desc, &Blend));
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
		if (Ok)
		{
			D3D11_SAMPLER_DESC Desc = {};
			Desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
			Desc.AddressU = Desc.AddressV = Desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
			Desc.MaxLOD = D3D11_FLOAT32_MAX;
			Desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
			Ok = SUCCEEDED(Dev->CreateSamplerState(&Desc, &Sampler));
		}
		if (!Ok)
		{
			Free();
			Failed = 1;
			debugf(TEXT("MMD3D11: the notes' shaders failed; no notes on screen"));
			return 0;
		}
		Failed = 0;
		return 1;
	}

	void* MakeTexture(INT W, INT H, const BYTE* RGBA)
	{
		if (!GMMD3D11 || !GMMD3D11->Device)
			return nullptr;
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_IMMUTABLE;
		Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA Data = {};
		Data.pSysMem = RGBA;
		Data.SysMemPitch = W * 4;
		ID3D11Texture2D* Tex = nullptr;
		if (FAILED(GMMD3D11->Device->CreateTexture2D(&Desc, &Data, &Tex)))
			return nullptr;
		ID3D11ShaderResourceView* View = nullptr;
		const HRESULT R = GMMD3D11->Device->CreateShaderResourceView(Tex, nullptr, &View);
		Tex->Release();
		return SUCCEEDED(R) ? View : nullptr;
	}

	void FreeTexture(void* Tex)
	{
		if (Tex)
			((ID3D11ShaderResourceView*)Tex)->Release();
	}

	void Draw(INT PX, INT PY, const TArray<float>* Quads, void* const* PageTex, INT NumPages, INT Stride)
	{
		if (!VS || !GMMD3D11 || !GMMD3D11->Context || !GMMD3D11->BackBufferView)
			return;
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;

		// one vertex buffer for all the lists, each drawn from its place in it
		INT Total = 0;
		for (INT n = 0; n <= NumPages; n++)
			Total += Quads[n == 0 ? 8 : n - 1].Num();
		if (!Total)
			return;
		const UINT Bytes = Total * sizeof(float);
		if (!VB || VBBytes < Bytes)
		{
			if (VB)
				VB->Release();
			VB = nullptr;
			D3D11_BUFFER_DESC Desc = {};
			Desc.ByteWidth = Max<UINT>(Bytes, 64 * 1024);
			Desc.Usage = D3D11_USAGE_DYNAMIC;
			Desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			Desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
			if (FAILED(GMMD3D11->Device->CreateBuffer(&Desc, nullptr, &VB)))
				return;
			VBBytes = Desc.ByteWidth;
		}
		D3D11_MAPPED_SUBRESOURCE M = {};
		if (FAILED(Ctx->Map(VB, 0, D3D11_MAP_WRITE_DISCARD, 0, &M)))
			return;
		INT First[9] = {};
		INT At = 0;
		for (INT n = 0; n <= NumPages; n++)
		{
			const INT List = n == 0 ? 8 : n - 1;
			First[List] = At / Stride;
			if (Quads[List].Num())
				memcpy((float*)M.pData + At, &Quads[List](0), Quads[List].Num() * sizeof(float));
			At += Quads[List].Num();
		}
		Ctx->Unmap(VB, 0);

		const float Size[4] = { (float)PX, (float)PY, 0.0f, 0.0f };
		Ctx->UpdateSubresource(CB, 0, nullptr, Size, 0, 0);

		ID3D11RenderTargetView* Rtv = GMMD3D11->BackBufferView;
		Ctx->OMSetRenderTargets(1, &Rtv, nullptr);
		D3D11_VIEWPORT Vp = {};
		Vp.Width = (float)PX;
		Vp.Height = (float)PY;
		Vp.MaxDepth = 1.0f;
		Ctx->RSSetViewports(1, &Vp);
		Ctx->RSSetState(Raster);
		Ctx->OMSetBlendState(Blend, nullptr, 0xffffffff);
		Ctx->OMSetDepthStencilState(NoDepth, 0);
		const UINT VStride = Stride * sizeof(float), Offset = 0;
		Ctx->IASetVertexBuffers(0, 1, &VB, &VStride, &Offset);
		Ctx->IASetInputLayout(Layout);
		Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		Ctx->VSSetShader(VS, nullptr, 0);
		Ctx->VSSetConstantBuffers(0, 1, &CB);
		Ctx->PSSetShader(PS, nullptr, 0);
		Ctx->PSSetSamplers(0, 1, &Sampler);
		// the shapes (list 8), then each page of the font
		for (INT n = 0; n <= NumPages; n++)
		{
			const INT List = n == 0 ? 8 : n - 1;
			if (!Quads[List].Num())
				continue;
			ID3D11ShaderResourceView* View = (ID3D11ShaderResourceView*)(List < 8 ? PageTex[List] : PageTex[0]);
			Ctx->PSSetShaderResources(0, 1, &View);
			Ctx->Draw(Quads[List].Num() / Stride, First[List]);
		}
		ID3D11ShaderResourceView* None = nullptr;
		Ctx->PSSetShaderResources(0, 1, &None);
	}

	void Free()
	{
		if (VS) VS->Release();
		if (PS) PS->Release();
		if (Layout) Layout->Release();
		if (VB) VB->Release();
		if (CB) CB->Release();
		if (Blend) Blend->Release();
		if (Raster) Raster->Release();
		if (NoDepth) NoDepth->Release();
		if (Sampler) Sampler->Release();
		VS = nullptr; PS = nullptr; Layout = nullptr; VB = nullptr; CB = nullptr;
		Blend = nullptr; Raster = nullptr; NoDepth = nullptr; Sampler = nullptr;
		VBBytes = 0;
		Failed = 0;
	}
}
