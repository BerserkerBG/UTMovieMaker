/*=============================================================================
	MMD3D11Bloom.cpp: bloom, in linear light - MMOpenGL's (MM_Bloom.cpp) on
	Direct3D 11, with the same settings, the same shader maths and the same
	place in the frame: at EndFlash, before the HUD and menus.

	Up to three layers (Bloom..., Bloom2..., Bloom3...; each on with
	Bloom1On/Bloom2On/Bloom3On), each made apart from the picture:
	  1. Bright pass in linear light, as the screen will show it (the
	     game's gamma), with the colour of the coloured light around.
	  2. Downsample chain (13-tap) to a few pixels.
	  3. Upsample (9-tap tent), the levels as wide as Radius summed.
	  4. The glow in that colour, times Intensity and the tint.
	Then the layers go onto the scene one after another, each with its
	Blend: 0 screen, 1 add, 2 add in linear light. MOVIEVIEW 1 shows the
	glow alone, 2 the left half without bloom and grade.

	A layer's source is the whole picture, or only what the world, the
	meshes or the sprites drew (Source 1-3): the pixels whose stencil tag
	says so (MMD3D11Passes.cpp), the rest black.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include <d3dcompiler.h>

// MOVIEBLOOM (a take's pass): -1 as the settings say, 0 off, 1 on. MOVIEVIEW: 0 the
// final picture, 1 the glow alone on black, 2 split (left half before bloom and grade).
INT GMMBloomPass = -1, GMMView = 0;

namespace MMBloomD3D
{
	enum { MAX_LEVELS = 9, LAYERS = 3 };

	struct FTarget
	{
		ID3D11Texture2D* Tex = nullptr;
		ID3D11RenderTargetView* Rtv = nullptr;
		ID3D11ShaderResourceView* Srv = nullptr;
		void Free()
		{
			if (Srv) Srv->Release();
			if (Rtv) Rtv->Release();
			if (Tex) Tex->Release();
			Tex = nullptr; Rtv = nullptr; Srv = nullptr;
		}
	};

	static FTarget DT[MAX_LEVELS], UT[MAX_LEVELS], Acc[LAYERS], Kind[4];
	static INT LW[MAX_LEVELS] = {}, LH[MAX_LEVELS] = {}, Levels = 0, BaseW = 0, BaseH = 0;

	static ID3D11VertexShader* VS = nullptr;
	static ID3D11PixelShader* PSDown = nullptr;
	static ID3D11PixelShader* PSUp = nullptr;
	static ID3D11PixelShader* PSAcc = nullptr;
	static ID3D11PixelShader* PSMix = nullptr;
	static ID3D11PixelShader* PSKind[2] = {};   // a source's pixels (one sample, multisampled)
	static ID3D11Buffer* CB = nullptr;
	static ID3D11SamplerState* Linear = nullptr;
	static ID3D11BlendState* Opaque = nullptr;
	static INT KindW = 0, KindH = 0;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* NoDepth = nullptr;
	static UBOOL Failed = 0;

	// a full-screen triangle; UV (0,0) at the top left
	static const char* VSCode =
		"struct VOut { float4 Pos : SV_Position; float2 UV : BloomUV; };\n"
		"VOut main(uint Id : SV_VertexID)\n"
		"{\n"
		"    VOut O;\n"
		"    float2 P = float2((float)((Id << 1) & 2), (float)(Id & 2));\n"
		"    O.UV = P;\n"
		"    O.Pos = float4(P.x * 2.0 - 1.0, 1.0 - P.y * 2.0, 0.0, 1.0);\n"
		"    return O;\n"
		"}\n";

	static const char* Common =
		"cbuffer BloomConstants { float4 C0; float4 C1; float4 C2; float4 C3; };\n"
		"struct VOut { float4 Pos : SV_Position; float2 UV : BloomUV; };\n"
		"SamplerState Lin : register(s0);\n"
		"float max3(float3 v) { return max(v.r, max(v.g, v.b)); }\n";

	// MM_Bloom.cpp's FSDown. P = C0: texel size of Src (xy), first pass (z),
	// threshold in linear light (w); Q = C1: softness (x); G = C2: the gamma (rgb).
	static const char* PSDownCode =
		"Texture2D Src : register(t0);\n"
		"float4 S(float2 UV, float2 o)\n"
		"{\n"
		"    float4 c = Src.Sample(Lin, UV + o * C0.xy);\n"
		"    if (C0.z < 0.5) return c;\n"
		"    float3 l = pow(pow(clamp(c.rgb, 0.0, 1.0), C2.rgb), 2.2);\n"
		"    float Br = max3(l);\n"
		"    float Sat = (Br - min(l.r, min(l.g, l.b))) / max(Br, 1e-5);\n"
		"    float Lum = dot(l, float3(0.2126, 0.7152, 0.0722));\n"
		"    float E = Br * smoothstep(C0.w - C1.x, C0.w + 1e-4, Lum);\n"
		"    float C = smoothstep(C0.w * 0.1, C0.w + 1e-4, Br) * Sat * Sat;\n"
		"    return float4(l * C, E);\n"
		"}\n"
		"float4 K(float4 v) { return v / (1.0 + v.a); }\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    float2 UV = I.UV;\n"
		"    float4 a = S(UV, float2(-2.0,  2.0)), b = S(UV, float2(0.0,  2.0)), c = S(UV, float2(2.0,  2.0));\n"
		"    float4 d = S(UV, float2(-2.0,  0.0)), e = S(UV, float2(0.0,  0.0)), f = S(UV, float2(2.0,  0.0));\n"
		"    float4 g = S(UV, float2(-2.0, -2.0)), h = S(UV, float2(0.0, -2.0)), i = S(UV, float2(2.0, -2.0));\n"
		"    float4 j = S(UV, float2(-1.0,  1.0)), k = S(UV, float2(1.0,  1.0));\n"
		"    float4 l = S(UV, float2(-1.0, -1.0)), m = S(UV, float2(1.0, -1.0));\n"
		"    float4 r;\n"
		"    if (C0.z > 0.5)\n"
		"    {\n"
		"        r = K((j + k + l + m) * 0.25) * 0.5\n"
		"          + K((a + b + d + e) * 0.25) * 0.125 + K((b + c + e + f) * 0.25) * 0.125\n"
		"          + K((d + e + g + h) * 0.25) * 0.125 + K((e + f + h + i) * 0.25) * 0.125;\n"
		"        r = r / max(1.0 - r.a, 1e-3);\n"
		"    }\n"
		"    else\n"
		"        r = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;\n"
		"    return max(r, 0.0);\n"
		"}\n";

	// MM_Bloom.cpp's FSUp. P = C0: texel size of Src (xy), this level's
	// weight (z), anamorphic (w); Q = C1: what Src is multiplied by (x).
	static const char* PSUpCode =
		"Texture2D Src : register(t0);\n"
		"Texture2D Base : register(t1);\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    float2 UV = I.UV;\n"
		"    float2 St = C0.xy * float2(1.0 + 3.0 * max(C0.w, 0.0), 1.0 + 3.0 * max(-C0.w, 0.0));\n"
		"    float4 t = Src.Sample(Lin, UV) * 4.0;\n"
		"    t += (Src.Sample(Lin, UV + float2(St.x, 0.0)) + Src.Sample(Lin, UV - float2(St.x, 0.0))\n"
		"        + Src.Sample(Lin, UV + float2(0.0, St.y)) + Src.Sample(Lin, UV - float2(0.0, St.y))) * 2.0;\n"
		"    t += Src.Sample(Lin, UV + St) + Src.Sample(Lin, UV - St)\n"
		"        + Src.Sample(Lin, UV + float2(St.x, -St.y)) + Src.Sample(Lin, UV + float2(-St.x, St.y));\n"
		"    t /= 16.0;\n"
		"    return Base.Sample(Lin, UV) * C0.z + t * C1.x;\n"
		"}\n";

	// MM_Bloom.cpp's FSAcc. K = C0.
	static const char* PSAccCode =
		"Texture2D Src : register(t0);\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    float4 v = max(Src.Sample(Lin, I.UV), 0.0);\n"
		"    float M = max3(v.rgb);\n"
		"    float3 Col = M > 1e-6 ? v.rgb / M : float3(1.0, 1.0, 1.0);\n"
		"    float k = clamp(M / (v.a * 0.05 + 1e-5), 0.0, 1.0);\n"
		"    return float4(v.a * lerp(float3(1.0, 1.0, 1.0), Col, k) * C0.rgb, 1.0);\n"
		"}\n";

	// MM_Bloom.cpp's FSMix. CC = C0: gamma (rgb), brightness (w); A = C1:
	// roll-off (y), view (z); B = C2: layers' blends (-1 off); S = C3: size (xy).
	static const char* PSMixCode =
		"Texture2D Src : register(t0);\n"
		"Texture2D Glow0 : register(t1);\n"
		"Texture2D Glow1 : register(t2);\n"
		"Texture2D Glow2 : register(t3);\n"
		"float3 Fwd(float3 c)\n"
		"{\n"
		"    if (C0.w > 1.0)\n"
		"    {\n"
		"        float v = max(max3(c), 0.001);\n"
		"        float e = (1.0 - (2.0 * v - 1.0) * (2.0 * v - 1.0)) * 0.25 * (C0.w - 1.0);\n"
		"        c = clamp(c * ((v + e) / v), 0.0, 1.0);\n"
		"    }\n"
		"    else if (C0.w < 1.0)\n"
		"        c *= C0.w;\n"
		"    return pow(max(c, 0.0), C0.rgb);\n"
		"}\n"
		"float3 Inv(float3 c)\n"
		"{\n"
		"    c = pow(clamp(c, 0.0, 1.0), 1.0 / max(C0.rgb, 1e-3));\n"
		"    if (C0.w > 1.0)\n"
		"    {\n"
		"        float M = max3(c);\n"
		"        if (M > 0.0)\n"
		"        {\n"
		"            float W = C0.w;\n"
		"            float m = (W - sqrt(max(W * W - 4.0 * (W - 1.0) * M, 0.0))) / (2.0 * (W - 1.0));\n"
		"            c *= m / M;\n"
		"        }\n"
		"    }\n"
		"    else if (C0.w < 1.0 && C0.w > 0.0)\n"
		"        c = clamp(c / C0.w, 0.0, 1.0);\n"
		"    return c;\n"
		"}\n"
		"float3 Put(float3 D, float3 G, float Bl)\n"
		"{\n"
		"    G = max(G, 0.0);\n"
		"    if (Bl > 1.5)\n"
		"        return pow(pow(max(D, 0.0), 2.2) + G, 1.0 / 2.2);\n"
		"    G = pow(G, 1.0 / 2.2);\n"
		"    if (Bl > 0.5)\n"
		"        return D + G;\n"
		"    return 1.0 - (1.0 - clamp(D, 0.0, 1.0)) * (1.0 - clamp(G, 0.0, 1.0));\n"
		"}\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    float4 Px = Src.Load(int3(I.Pos.xy, 0));\n"
		"    if (C1.z > 1.5 && I.Pos.x < C3.x * 0.5) return Px;\n"
		"    float2 T = I.Pos.xy / C3.xy;\n"
		"    float3 D = (C1.z > 0.5 && C1.z < 1.5) ? float3(0.0, 0.0, 0.0) : Fwd(Px.rgb);\n"
		"    if (C2.x >= 0.0) D = Put(D, Glow0.Sample(Lin, T).rgb, C2.x);\n"
		"    if (C2.y >= 0.0) D = Put(D, Glow1.Sample(Lin, T).rgb, C2.y);\n"
		"    if (C2.z >= 0.0) D = Put(D, Glow2.Sample(Lin, T).rgb, C2.z);\n"
		"    float M = max3(D);\n"
		"    if (M > 1.0)\n"
		"        D = lerp(clamp(D, 0.0, 1.0), D / M, C1.y);\n"
		"    return float4(Inv(clamp(D, 0.0, 1.0)), Px.a);\n"
		"}\n";

	// A source's pixels: the picture where the stencil's tag is C0.x, black
	// elsewhere (a multisampled stencil gives one sample's).
	static const char* PSKindCode =
		"Texture2D Src : register(t0);\n"
		"Texture2D<uint2> Tags : register(t1);\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    int3 P = int3(I.Pos.xy, 0);\n"
		"    return Tags.Load(P).g == (uint)C0.x ? Src.Load(P) : float4(0.0, 0.0, 0.0, 1.0);\n"
		"}\n";
	static const char* PSKindMSCode =
		"Texture2D Src : register(t0);\n"
		"Texture2DMS<uint2> Tags : register(t1);\n"
		"float4 main(VOut I) : SV_Target\n"
		"{\n"
		"    int2 P = int2(I.Pos.xy);\n"
		"    return Tags.Load(P, 0).g == (uint)C0.x ? Src.Load(int3(P, 0)) : float4(0.0, 0.0, 0.0, 1.0);\n"
		"}\n";

	static ID3DBlob* Compile(const char* A, const char* B, const char* Target)
	{
		std::string Code = std::string(A) + (B ? B : "");
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		const HRESULT R = D3DCompile(Code.data(), Code.size(), "MMBloom", nullptr, nullptr, "main", Target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors);
		if (FAILED(R) && Errors)
		{
			std::string Msg((const char*)Errors->GetBufferPointer(), Errors->GetBufferSize());
			debugf(TEXT("MMD3D11: bloom shader failed: %ls"), appFromAnsi(Msg.c_str()));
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

	static ID3D11PixelShader* MakePS(const char* Code)
	{
		ID3DBlob* B = Compile(Common, Code, "ps_5_0");
		if (!B)
			return nullptr;
		ID3D11PixelShader* PS = nullptr;
		GMMD3D11->Device->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &PS);
		B->Release();
		return PS;
	}

	static void FreeLevels()
	{
		for (INT i = 0; i < MAX_LEVELS; i++)
		{
			DT[i].Free();
			UT[i].Free();
		}
		for (INT L = 0; L < LAYERS; L++)
			Acc[L].Free();
		for (INT k = 0; k < 4; k++)
			Kind[k].Free();
		Levels = BaseW = BaseH = KindW = KindH = 0;
	}

	static UBOOL MakeTarget(FTarget& T, INT W, INT H)
	{
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		ID3D11Device* Dev = GMMD3D11->Device;
		return SUCCEEDED(Dev->CreateTexture2D(&Desc, nullptr, &T.Tex))
			&& SUCCEEDED(Dev->CreateRenderTargetView(T.Tex, nullptr, &T.Rtv))
			&& SUCCEEDED(Dev->CreateShaderResourceView(T.Tex, nullptr, &T.Srv));
	}

	void Free()
	{
		FreeLevels();
		if (VS) VS->Release();
		if (PSDown) PSDown->Release();
		if (PSUp) PSUp->Release();
		if (PSAcc) PSAcc->Release();
		if (PSMix) PSMix->Release();
		for (INT k = 0; k < 2; k++)
		{
			if (PSKind[k]) PSKind[k]->Release();
			PSKind[k] = nullptr;
		}
		if (CB) CB->Release();
		if (Linear) Linear->Release();
		if (Opaque) Opaque->Release();
		if (Raster) Raster->Release();
		if (NoDepth) NoDepth->Release();
		VS = nullptr; PSDown = PSUp = PSAcc = PSMix = nullptr; CB = nullptr; Linear = nullptr;
		Opaque = nullptr; Raster = nullptr; NoDepth = nullptr;
		Failed = 0;
	}

	static UBOOL Setup()
	{
		if (PSMix)
			return 1;
		if (Failed || !GMMD3D11 || !GMMD3D11->Device)
			return 0;
		Failed = 1;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3DBlob* V = Compile(VSCode, nullptr, "vs_5_0");
		if (V)
		{
			Dev->CreateVertexShader(V->GetBufferPointer(), V->GetBufferSize(), nullptr, &VS);
			V->Release();
		}
		PSDown = MakePS(PSDownCode);
		PSUp = MakePS(PSUpCode);
		PSAcc = MakePS(PSAccCode);
		PSMix = MakePS(PSMixCode);
		PSKind[0] = MakePS(PSKindCode);
		PSKind[1] = MakePS(PSKindMSCode);
		UBOOL Ok = VS && PSDown && PSUp && PSAcc && PSMix && PSKind[0] && PSKind[1];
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
			D3D11_SAMPLER_DESC Desc = {};
			Desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
			Desc.AddressU = Desc.AddressV = Desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
			Desc.MaxLOD = D3D11_FLOAT32_MAX;
			Desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
			Ok = SUCCEEDED(Dev->CreateSamplerState(&Desc, &Linear));
		}
		if (Ok)
		{
			D3D11_BLEND_DESC Desc = {};
			Desc.RenderTarget[0].BlendEnable = FALSE;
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
			debugf(TEXT("MMD3D11: bloom could not be set up; no bloom"));
			return 0;
		}
		Failed = 0;
		return 1;
	}

	static void Pass(ID3D11DeviceContext* Ctx, ID3D11PixelShader* PS, ID3D11RenderTargetView* Rtv, INT W, INT H, const FLOAT* C, ID3D11ShaderResourceView* const* Srv, UINT NumSrv)
	{
		ID3D11ShaderResourceView* None[4] = {};
		Ctx->PSSetShaderResources(0, 4, None);
		Ctx->OMSetRenderTargets(1, &Rtv, nullptr);
		D3D11_VIEWPORT Vp = {};
		Vp.Width = (FLOAT)W;
		Vp.Height = (FLOAT)H;
		Vp.MaxDepth = 1.0f;
		Ctx->RSSetViewports(1, &Vp);
		Ctx->UpdateSubresource(CB, 0, nullptr, C, 0, 0);
		Ctx->PSSetShader(PS, nullptr, 0);
		Ctx->PSSetShaderResources(0, NumSrv, Srv);
		Ctx->Draw(3, 0);
	}
}

// A layer's settings (0-2), as MM_Bloom.cpp's MMLayerOf.
struct FMMBloomLayerD3D
{
	UBOOL On;
	FLOAT Intensity, Threshold, Softness, Radius, Anamorphic, R, G, B;
	INT   Blend, Source;
};
static FMMBloomLayerD3D MMLayerOf(UMMD3D11RenderDevice* D, INT L)
{
	FMMBloomLayerD3D Y;
	if (L == 0)
		Y = { D->Bloom1On != 0, D->BloomIntensity, D->BloomThreshold, D->BloomSoftness, D->BloomRadius, D->BloomAnamorphic, D->BloomTintR, D->BloomTintG, D->BloomTintB, D->BloomBlend, D->BloomSource };
	else if (L == 1)
		Y = { D->Bloom2On != 0, D->Bloom2Intensity, D->Bloom2Threshold, D->Bloom2Softness, D->Bloom2Radius, D->Bloom2Anamorphic, D->Bloom2TintR, D->Bloom2TintG, D->Bloom2TintB, D->Bloom2Blend, D->Bloom2Source };
	else
		Y = { D->Bloom3On != 0, D->Bloom3Intensity, D->Bloom3Threshold, D->Bloom3Softness, D->Bloom3Radius, D->Bloom3Anamorphic, D->Bloom3TintR, D->Bloom3TintG, D->Bloom3TintB, D->Bloom3Blend, D->Bloom3Source };
	Y.Intensity = Clamp(Y.Intensity, 0.0f, 10.0f);
	Y.Blend = Clamp(Y.Blend, 0, 2);
	Y.Source = Clamp(Y.Source, 0, 3);
	Y.On = Y.On && Y.Intensity > 0.0f;
	return Y;
}

// Whether a layer this frame takes its source from the stencil's tags
// (MMD3D11Passes.cpp tags the draws then).
UBOOL UMMD3D11RenderDevice::MMBloomSources()
{
	if (!MMBloomWanted())
		return 0;
	for (INT L = 0; L < 3; L++)
	{
		const FMMBloomLayerD3D Y = MMLayerOf(this, L);
		if (Y.On && Y.Source)
			return 1;
	}
	return 0;
}

// Whether the frame gets bloom (a take's pass can leave it out, never put it
// in when it is off).
UBOOL UMMD3D11RenderDevice::MMBloomWanted()
{
	if (BloomOn == 0 || GMMBloomPass == 0 || MMPicturePure() || GIsEditor || !Viewport || Viewport->IsOrtho())
		return 0;
	for (INT L = 0; L < 3; L++)
		if (MMLayerOf(this, L).On)
			return 1;
	return 0;
}

// The world is drawn (EndFlash), the HUD not yet: the layers' glows made
// and put on it now, so the HUD and menus neither glow nor are covered.
void UMMD3D11RenderDevice::MMBloomScene()
{
	using namespace MMBloomD3D;
	if (!MMBloomWanted() || !Setup())
		return;
	const INT W = SceneBuffers.Width, H = SceneBuffers.Height;
	if (W < 16 || H < 16)
		return;
	DrawBatches();

	// the picture as it is, into PPImage[0] (resolved with MSAA): read while
	// the scene target is drawn into
	if (SceneBuffers.Multisample > 1)
		Context->ResolveSubresource(SceneBuffers.PPImage[0], 0, SceneBuffers.ColorBuffer, 0, DXGI_FORMAT_R16G16B16A16_FLOAT);
	else
		Context->CopyResource(SceneBuffers.PPImage[0], SceneBuffers.ColorBuffer);

	// the sizes: half the picture, then halved down to a few pixels
	const INT HW = Max(W / 2, 1), HH = Max(H / 2, 1);
	if (HW != BaseW || HH != BaseH || !Levels)
	{
		FreeLevels();
		INT w = HW, h = HH;
		UBOOL Ok = 1;
		while (Ok && Levels < MAX_LEVELS && w >= 2 && h >= 2)
		{
			LW[Levels] = w;
			LH[Levels] = h;
			Ok = MakeTarget(DT[Levels], w, h) && MakeTarget(UT[Levels], w, h);
			Levels++;
			w = Max(w / 2, 1);
			h = Max(h / 2, 1);
		}
		for (INT L = 0; L < LAYERS && Ok; L++)
			Ok = MakeTarget(Acc[L], HW, HH);
		if (!Ok)
		{
			FreeLevels();
			return;
		}
		BaseW = HW;
		BaseH = HH;
	}

	ID3D11DeviceContext* Ctx = Context;
	Ctx->IASetInputLayout(nullptr);
	Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	Ctx->VSSetShader(VS, nullptr, 0);
	Ctx->RSSetState(Raster);
	Ctx->OMSetBlendState(Opaque, nullptr, 0xffffffff);
	Ctx->OMSetDepthStencilState(NoDepth, 0);
	Ctx->PSSetConstantBuffers(0, 1, &CB);
	Ctx->PSSetSamplers(0, 1, &Linear);

	// the gamma the present shader puts on (brightness: OpenGL and Balanced only)
	const PresentPushConstants PC = GetPresentPushConstants();
	const FLOAT CCw = GammaMode == 0 ? 1.0f : PC.GammaCorrection.w;

	ID3D11ShaderResourceView* Scene = SceneBuffers.PPImageShaderView[0];
	ID3D11ShaderResourceView* Glow[LAYERS] = {};
	FLOAT Bl[LAYERS] = { -1.0f, -1.0f, -1.0f };
	UBOOL Any = 0;
	UBOOL KindMade[4] = {};
	for (INT Ly = 0; Ly < LAYERS; Ly++)
	{
		const FMMBloomLayerD3D Y = MMLayerOf(this, Ly);
		if (!Y.On)
			continue;
		// its source: the whole picture, or a tag's pixels
		ID3D11ShaderResourceView* Source = Scene;
		const INT Src = (MMTagOn && MMStencilSRV) ? Y.Source : 0;
		if (Src)
		{
			if (KindW != W || KindH != H)
			{
				for (INT k = 0; k < 4; k++)
					Kind[k].Free();
				KindW = W;
				KindH = H;
			}
			if (!KindMade[Src] && (Kind[Src].Tex || MakeTarget(Kind[Src], W, H)))
			{
				const FLOAT C[16] = { (FLOAT)Src };
				ID3D11ShaderResourceView* S[2] = { Scene, MMStencilSRV.get() };
				Pass(Ctx, PSKind[SceneBuffers.Multisample > 1 ? 1 : 0], Kind[Src].Rtv, W, H, C, S, 2);
				KindMade[Src] = 1;
			}
			if (KindMade[Src])
				Source = Kind[Src].Srv;
		}
		// Down: the bright parts, then smaller and smaller.
		const FLOAT T = appPow(Clamp(Y.Threshold, 0.0f, 1.0f), 2.2f);
		const FLOAT Knee = Max(T * Clamp(Y.Softness, 0.0f, 1.0f), 1e-4f);
		for (INT l = 0; l < Levels; l++)
		{
			const INT SW = l ? LW[l - 1] : W, SH = l ? LH[l - 1] : H;
			const FLOAT C[16] = { 1.0f / SW, 1.0f / SH, l ? 0.0f : 1.0f, T, Knee, 0, 0, 0,
				PC.GammaCorrection.x, PC.GammaCorrection.y, PC.GammaCorrection.z, 0, 0, 0, 0, 0 };
			ID3D11ShaderResourceView* S = l ? DT[l - 1].Srv : Source;
			Pass(Ctx, PSDown, DT[l].Rtv, LW[l], LH[l], C, &S, 1);
		}
		// Up: the levels as wide as Radius (see MM_Bloom.cpp)
		const FLOAT Rad = (H / 1080.0f) * 4.0f * (FLOAT)appPow(2.0f, 7.0f * Clamp(Y.Radius, 0.0f, 1.0f));
		FLOAT Wl[MAX_LEVELS];
		INT Top = 0;
		FLOAT Sum = 0.0f;
		for (INT l = 0; l < Levels; l++)
		{
			const FLOAT Ratio = Max<FLOAT>(3.0f * (FLOAT)(1 << l) / Max(Rad, 1.0f), 1.0f);
			Wl[l] = l ? Clamp<FLOAT>(1.0f - (FLOAT)(appLoge(Ratio) / appLoge(2.0f)), 0.0f, 1.0f) : 1.0f;
			if (Wl[l] > 0.0f)
				Top = l;
			Sum += Wl[l];
		}
		const FLOAT Norm = 1.0f / (1.0f + 0.25f * (Sum - 1.0f));
		const FLOAT Ana = Clamp(Y.Anamorphic, -1.0f, 1.0f);
		ID3D11ShaderResourceView* Prev = DT[Top].Srv;
		for (INT l = Top - 1; l >= 0; l--)
		{
			const FLOAT C[16] = { 1.0f / LW[l + 1], 1.0f / LH[l + 1], Wl[l], Ana, l == Top - 1 ? Wl[Top] : 1.0f, 0, 0, 0 };
			ID3D11ShaderResourceView* S[2] = { Prev, DT[l].Srv };
			Pass(Ctx, PSUp, UT[l].Rtv, LW[l], LH[l], C, S, 2);
			Prev = UT[l].Srv;
		}
		// its colour, times its intensity and tint
		const FLOAT K = Y.Intensity * Norm / 255.0f;
		const FLOAT C[16] = { K * Clamp(Y.R, 0.0f, 255.0f), K * Clamp(Y.G, 0.0f, 255.0f), K * Clamp(Y.B, 0.0f, 255.0f), 0 };
		Pass(Ctx, PSAcc, Acc[Ly].Rtv, HW, HH, C, &Prev, 1);
		Glow[Ly] = Acc[Ly].Srv;
		Bl[Ly] = (FLOAT)Y.Blend;
		Any = 1;
	}

	if (Any)
	{
		// the layers onto the world, in the scene target
		const FLOAT C[16] = { PC.GammaCorrection.x, PC.GammaCorrection.y, PC.GammaCorrection.z, CCw,
			0.0f, Clamp(BloomRolloff, 0.0f, 1.0f), (FLOAT)Clamp(GMMView, 0, 2), 0.0f,
			Bl[0], Bl[1], Bl[2], 0.0f,
			(FLOAT)W, (FLOAT)H, 1.0f, 0.0f };
		ID3D11ShaderResourceView* S[4] = { Scene, Glow[0] ? Glow[0] : Scene, Glow[1] ? Glow[1] : Scene, Glow[2] ? Glow[2] : Scene };
		Pass(Ctx, PSMix, SceneBuffers.ColorBufferView, W, H, C, S, 4);
	}

	// the scene pass as Lock left it
	ID3D11ShaderResourceView* None[4] = {};
	Ctx->PSSetShaderResources(0, 4, None);
	MMRestoreScenePass();
}

void UMMD3D11RenderDevice::MMBloomExit()
{
	MMBloomD3D::Free();
}
