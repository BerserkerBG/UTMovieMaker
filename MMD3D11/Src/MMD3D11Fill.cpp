/*=============================================================================
	MMD3D11Fill.cpp: MMD3D11's drawing for the motion layer (MMOpenGL's
	MM_Fill.cpp, built in, says what goes into it and works out where each
	pixel was in the pass's last picture).

	  The batch   the opaque map surfaces and mesh triangle lists of a scene
	              node, collected by MM_Fill.cpp (position, code, triangle,
	              place on it), drawn into the layer in one draw: the code
	              into its first target, the triangle and place into the
	              second (Aux). Drawn with the scene's projection and view,
	              after anything batched before it.
	  The copies  the scene as the world left it, and as the weapon and HUD
	              left it (EndFlash, Unlock): where they differ, a pixel
	              stays put on the screen.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include <d3dcompiler.h>
#include <string.h>

namespace MMFillD3D
{
	static ID3D11VertexShader* VS = nullptr;
	static ID3D11PixelShader* PS = nullptr;
	static ID3D11InputLayout* Layout = nullptr;
	static ID3D11Buffer* VB = nullptr;
	static UINT VBBytes = 0;
	static ID3D11Buffer* CB = nullptr;
	static ID3D11BlendState* Opaque = nullptr;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* Depth = nullptr;
	static UBOOL Failed = 0;
	static ID3D11Texture2D* Hud[2] = {};
	static ID3D11ShaderResourceView* HudSrv[2] = {};
	static INT HudW[2] = {}, HudH[2] = {};

	template<class T> static void Rel(T*& P)
	{
		if (P)
			P->Release();
		P = nullptr;
	}

	// MM_Fill.cpp's MeshVS / MeshFS: projected as the scene's shader does,
	// the code into the first target, the triangle (number + 1, 0 none),
	// the place on it and the code into the second.
	static const char* Code =
		"cbuffer FillConstants { float4x4 Proj; };\n"
		"struct VIn { float3 Pos : POSITION; float4 Tri : TEXCOORD0; };\n"
		"struct VOut { float4 Pos : SV_Position; nointerpolation float Code : TEXCOORD0; nointerpolation float Tri : TEXCOORD1; float2 Bary : TEXCOORD2; };\n"
		"VOut VSMain(VIn I)\n"
		"{\n"
		"    VOut O;\n"
		"    O.Pos = mul(Proj, float4(I.Pos, 1.0));\n"
		"    O.Code = I.Tri.x;\n"
		"    O.Tri = I.Tri.y;\n"
		"    O.Bary = I.Tri.zw;\n"
		"    return O;\n"
		"}\n"
		"struct POut { float Code : SV_Target0; float4 Aux : SV_Target1; };\n"
		"POut PSMain(VOut I)\n"
		"{\n"
		"    POut O;\n"
		"    O.Code = I.Code;\n"
		"    O.Aux = float4(I.Tri, I.Bary, I.Code);\n"
		"    return O;\n"
		"}\n";

	static ID3DBlob* Compile(const char* Entry, const char* Target)
	{
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		const HRESULT R = D3DCompile(Code, strlen(Code), "MMFill", nullptr, nullptr, Entry, Target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors);
		if (FAILED(R) && Errors)
		{
			std::string Msg((const char*)Errors->GetBufferPointer(), Errors->GetBufferSize());
			debugf(TEXT("MMD3D11: fill mesh shader failed: %ls"), appFromAnsi(Msg.c_str()));
		}
		Rel(Errors);
		if (FAILED(R))
		{
			Rel(Blob);
			return nullptr;
		}
		return Blob;
	}

	static UBOOL Setup()
	{
		if (PS)
			return 1;
		if (Failed || !GMMD3D11 || !GMMD3D11->Device)
			return 0;
		Failed = 1;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3DBlob* B = Compile("VSMain", "vs_5_0");
		if (B)
		{
			const D3D11_INPUT_ELEMENT_DESC E[2] =
			{
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			};
			Dev->CreateVertexShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &VS);
			Dev->CreateInputLayout(E, 2, B->GetBufferPointer(), B->GetBufferSize(), &Layout);
			B->Release();
		}
		B = Compile("PSMain", "ps_5_0");
		if (B)
		{
			Dev->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &PS);
			B->Release();
		}
		UBOOL Ok = VS && PS && Layout;
		if (Ok)
		{
			D3D11_BUFFER_DESC Desc = {};
			Desc.ByteWidth = 64;
			Desc.Usage = D3D11_USAGE_DEFAULT;
			Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			Ok = SUCCEEDED(Dev->CreateBuffer(&Desc, nullptr, &CB));
		}
		if (Ok)
		{
			D3D11_BLEND_DESC Desc = {};
			Desc.IndependentBlendEnable = FALSE;
			Desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			Ok = SUCCEEDED(Dev->CreateBlendState(&Desc, &Opaque));
		}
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
			D3D11_DEPTH_STENCIL_DESC Desc = {};
			Desc.DepthEnable = TRUE;
			Desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
			Desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
			Ok = SUCCEEDED(Dev->CreateDepthStencilState(&Desc, &Depth));
		}
		if (!Ok)
		{
			debugf(TEXT("MMD3D11: the motion layer's batch could not be set up; its draws go in one by one"));
			return 0;
		}
		Failed = 0;
		return 1;
	}
}

using namespace MMFillD3D;

UBOOL MMFillDrawOk()
{
	return Setup();
}

// The scene node is clipped by a plane (a mirror, a warp zone): its draws
// go in one by one, as drawn.
UBOOL MMFillClipped()
{
	return GMMD3D11 && GMMD3D11->CurrentFrame && GMMD3D11->CurrentFrame->NearClip.W != 0.0f;
}

// The projection the batch is drawn with: the scene's now.
const float* MMFillProjection()
{
	return GMMD3D11 ? (const float*)&GMMD3D11->SceneConstants.ObjectToProjection : nullptr;
}

// The batch drawn into the motion layer (V: Floats floats, 7 a vertex).
void MMFillDrawQueue(const float* V, INT Floats, const float* Proj)
{
	UMMD3D11RenderDevice* D = GMMD3D11;
	if (!D || !D->IsLocked || !Setup() || Floats < 21)
		return;
	const UINT Bytes = (UINT)Floats * sizeof(float);
	if (!VB || VBBytes < Bytes)
	{
		Rel(VB);
		D3D11_BUFFER_DESC Desc = {};
		Desc.ByteWidth = Max<UINT>(Bytes, 1u << 20);
		Desc.Usage = D3D11_USAGE_DYNAMIC;
		Desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		Desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if (FAILED(D->Device->CreateBuffer(&Desc, nullptr, &VB)))
		{
			VB = nullptr;
			VBBytes = 0;
			return;
		}
		VBBytes = Desc.ByteWidth;
	}
	// what was batched before it first
	D->MMFlushIfLocked();
	ID3D11DeviceContext* Ctx = D->Context;
	D3D11_MAPPED_SUBRESOURCE M = {};
	if (FAILED(Ctx->Map(VB, 0, D3D11_MAP_WRITE_DISCARD, 0, &M)))
		return;
	memcpy(M.pData, V, Bytes);
	Ctx->Unmap(VB, 0);
	if (!MMFillBindBoth())
	{
		D->MMRestoreScenePass();
		return;
	}
	Ctx->UpdateSubresource(CB, 0, nullptr, Proj, 0, 0);
	const UINT Stride = 7 * sizeof(float), Offset = 0;
	Ctx->IASetVertexBuffers(0, 1, &VB, &Stride, &Offset);
	Ctx->IASetInputLayout(Layout);
	Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	Ctx->VSSetShader(VS, nullptr, 0);
	Ctx->VSSetConstantBuffers(0, 1, &CB);
	Ctx->GSSetShader(nullptr, nullptr, 0);
	Ctx->PSSetShader(PS, nullptr, 0);
	Ctx->RSSetState(Raster);
	Ctx->RSSetViewports(1, &D->SceneViewport);
	Ctx->OMSetBlendState(Opaque, nullptr, 0xffffffff);
	Ctx->OMSetDepthStencilState(Depth, 0);
	Ctx->Draw((UINT)(Floats / 7), 0);
	// (the scene's state back: buffers, shaders, targets, view)
	D->MMRestoreScenePass();
}

// The scene as it is now copied (i 0: the world done; 1: with the weapon
// and HUD), at its size.
UBOOL MMFillCopyFrame(INT i, INT& W, INT& H)
{
	UMMD3D11RenderDevice* D = GMMD3D11;
	if (!D || i < 0 || i > 1 || !D->IsLocked)
		return 0;
	D->MMFlushIfLocked();
	ID3D11Texture2D* Src = D->SceneBuffers.ColorBuffer;
	if (!Src)
		return 0;
	D3D11_TEXTURE2D_DESC Desc = {};
	Src->GetDesc(&Desc);
	const UBOOL bMS = Desc.SampleDesc.Count > 1;
	if (!Hud[i] || HudW[i] != (INT)Desc.Width || HudH[i] != (INT)Desc.Height)
	{
		Rel(Hud[i]);
		Rel(HudSrv[i]);
		D3D11_TEXTURE2D_DESC C = Desc;
		C.SampleDesc.Count = 1;
		C.SampleDesc.Quality = 0;
		C.MipLevels = 1;
		C.Usage = D3D11_USAGE_DEFAULT;
		C.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		C.CPUAccessFlags = 0;
		C.MiscFlags = 0;
		if (FAILED(D->Device->CreateTexture2D(&C, nullptr, &Hud[i])) || FAILED(D->Device->CreateShaderResourceView(Hud[i], nullptr, &HudSrv[i])))
		{
			Rel(Hud[i]);
			Rel(HudSrv[i]);
			return 0;
		}
		HudW[i] = Desc.Width;
		HudH[i] = Desc.Height;
	}
	if (bMS)
		D->Context->ResolveSubresource(Hud[i], 0, Src, 0, Desc.Format);
	else
		D->Context->CopyResource(Hud[i], Src);
	W = HudW[i];
	H = HudH[i];
	return 1;
}

// The motion layer's pictures and the frame's copies (MMD3D11Blur.cpp).
UBOOL MMFillViews(FMMFillViews& V)
{
	if (!MMFillViewsOf(V))
		return 0;
	V.HudA = HudSrv[0];
	V.HudB = HudSrv[1];
	return 1;
}

void MMFillFree()
{
	Rel(VS); Rel(PS); Rel(Layout); Rel(VB); Rel(CB); Rel(Opaque); Rel(Raster); Rel(Depth);
	for (INT i = 0; i < 2; i++)
	{
		Rel(Hud[i]);
		Rel(HudSrv[i]);
		HudW[i] = HudH[i] = 0;
	}
	VBBytes = 0;
	Failed = 0;
}
