/*=============================================================================
	MMD3D11Blur.cpp: a take's motion blur added up on the graphics card,
	with its motion fill (MMOpenGL's MM_GpuBlur.cpp).

	A blurred frame is the weighted average of many pictures (MOVIEACCUM,
	then MOVIESHOT). Each pass keeps an RGBA32F sum on the card; each
	picture is added in one draw, and only the average is read back. The
	maths are the processor's (MM_Capture.cpp): the picture as light (its
	lookup tables in a 256 x 1 texture: r to light, g the bright trails'
	boost, b the boosted light), the boost by the brightest channel, the
	average, then the trails' end (clip, keep the colour, or roll back).

	MMGpuBlurTake copies the finished picture at the end of the frame (from
	MMCaptureFrame), so it is still there when the take asks for it on the
	next tick. The matte and wire layers are added from their own pictures
	(MMBgSource). The frame's picture is the window's, rows top-down; the
	layers' are the scene's, bottom-up: a sum knows which it holds and is
	read back bottom-up, as the frames are.

	The fill (MOVIEACCUM / MOVIESHOT ... FILL=, MM_Fill.cpp): from the
	motion layer (MMD3D11Fill.cpp) each pixel's motion since the pass's last
	picture (Vel, the picture's size, rows top-down as the frame's), the
	strongest in each block of 32 x 32 pixels and near it (Tile, Nbr), and
	each picture added smeared along it (PSFill) - MMOpenGL's maths, the
	layer read with OpenGL's rows and depth. A layer's picture (rows
	bottom-up) reads the motion the other way up.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include <d3dcompiler.h>
#include <string.h>

extern FLOAT GMMFillGap;   // MM_Capture.cpp: the GAP= of the picture being added

namespace MMBlurD3D
{
	struct FSum
	{
		TCHAR Pass[64];
		ID3D11Texture2D* Tex;
		ID3D11RenderTargetView* Rtv;
		ID3D11ShaderResourceView* Srv;
		INT   W, H, N;
		FLOAT WSum;
		UBOOL Alpha;     // its alpha added up too (Alpha cutout)
		UBOOL TopDown;   // its pictures' rows top-down (the window's)
	};
	static FSum Sums[16];
	static INT  NumSums = 0;

	static ID3D11VertexShader* VS = nullptr;
	static ID3D11PixelShader* PSAdd = nullptr;
	static ID3D11PixelShader* PSAvg = nullptr;
	static ID3D11Buffer* CB = nullptr;
	static ID3D11Texture2D* TabTex = nullptr;
	static ID3D11ShaderResourceView* TabSrv = nullptr;
	static ID3D11BlendState* Add = nullptr;
	static ID3D11BlendState* Opaque = nullptr;
	static ID3D11RasterizerState* Raster = nullptr;
	static ID3D11DepthStencilState* NoDepth = nullptr;
	static ID3D11Texture2D* LastTex = nullptr;
	static ID3D11ShaderResourceView* LastSrv = nullptr;
	static ID3D11Texture2D* LastStaging = nullptr;
	static INT LastW = 0, LastH = 0;
	static DXGI_FORMAT LastFormat = DXGI_FORMAT_UNKNOWN;
	static UBOOL LastValid = 0;
	static ID3D11Texture2D* OutTex = nullptr;       // an average
	static ID3D11RenderTargetView* OutRtv = nullptr;
	static ID3D11Texture2D* OutStaging = nullptr;
	static INT OutW = 0, OutH = 0;
	static UBOOL Failed = 0;

	// the fill
	static const INT Tile = 32;     // the most a picture is smeared (half its smear, in pixels)
	static ID3D11PixelShader* PSVel = nullptr;
	static ID3D11PixelShader* PSTile = nullptr;
	static ID3D11PixelShader* PSNbr = nullptr;
	static ID3D11PixelShader* PSFill = nullptr;
	static ID3D11Buffer* FillCB = nullptr;           // 14 vectors
	struct FTarget
	{
		ID3D11Texture2D* Tex = nullptr;
		ID3D11RenderTargetView* Rtv = nullptr;
		ID3D11ShaderResourceView* Srv = nullptr;
	};
	static FTarget Vel, Tiles, Nbr;
	static INT VelW = 0, VelH = 0, TileW = 0, TileH = 0;
	static ID3D11Texture2D* ActTex = nullptr;       // the actors' moves (3 x rows)
	static ID3D11ShaderResourceView* ActSrv = nullptr;
	static INT ActRows = 0;
	static ID3D11Texture2D* CornTex = nullptr;      // the mesh triangles' corners then (1024 x 3 a row)
	static ID3D11ShaderResourceView* CornSrv = nullptr;
	static INT CornRows = 0;
	static UBOOL FillOn = 0, FillFailed = 0;
	static FLOAT FillHalf = 0.0f;
	// a pass's strongest motion read back a picture late (MMGpuFillMotion)
	struct FMotionRead
	{
		TCHAR Key[64];
		ID3D11Texture2D* Staging;
		INT   N, SW, SH;
		UBOOL Pending;
		FLOAT Last, LastGap, Gap;
	};
	static FMotionRead Reads[16];
	static INT NumReads = 0;

	template<class T> static void Rel(T*& P)
	{
		if (P)
			P->Release();
		P = nullptr;
	}

	static const char* VSCode =
		"float4 main(uint Id : SV_VertexID) : SV_Position\n"
		"{\n"
		"    float2 P = float2((float)((Id << 1) & 2), (float)(Id & 2));\n"
		"    return float4(P * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";

	// MM_GpuBlur.cpp's FSAdd. K: x the weight, y 1 the boost on, z 1 the
	// alpha added up too, w the colour's alpha; C: a colour all over (w 1).
	static const char* PSAddCode =
		"cbuffer BlurConstants { float4 K; float4 C; };\n"
		"Texture2D Src : register(t0);\n"
		"Texture2D Tab : register(t1);\n"
		"int Idx(float v) { return clamp(int(v * 255.0 + 0.5), 0, 255); }\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    float4 s = C.w > 0.5 ? float4(C.rgb, K.w) : Src.Load(int3(Pos.xy, 0));\n"
		"    float3 c = s.rgb;\n"
		"    int3 i = int3(Idx(c.r), Idx(c.g), Idx(c.b));\n"
		"    float3 L = float3(Tab.Load(int3(i.r, 0, 0)).r, Tab.Load(int3(i.g, 0, 0)).r, Tab.Load(int3(i.b, 0, 0)).r);\n"
		"    float F = K.x;\n"
		"    if (K.y > 0.5)\n"
		"        F *= Tab.Load(int3(max(i.r, max(i.g, i.b)), 0, 0)).g;\n"
		"    return float4(L * F, K.z > 0.5 ? s.a * K.x : 0.0);\n"
		"}\n";

	// MM_GpuBlur.cpp's FSAvg. K: x 1 / the weights, y the trails' end (0
	// none, 1 keep colour, 2 roll back), z the gamma, w 1 the alpha kept.
	static const char* PSAvgCode =
		"cbuffer BlurConstants { float4 K; float4 C; };\n"
		"Texture2D Sum : register(t0);\n"
		"Texture2D Tab : register(t1);\n"
		"float Unboost(float y)\n"
		"{\n"
		"    if (y >= Tab.Load(int3(255, 0, 0)).b) return 1.0;\n"
		"    int Lo = 0, Hi = 255;\n"
		"    for (int s = 0; s < 9 && Hi - Lo > 1; s++)\n"
		"    {\n"
		"        int Mid = (Lo + Hi) / 2;\n"
		"        if (Tab.Load(int3(Mid, 0, 0)).b <= y) Lo = Mid; else Hi = Mid;\n"
		"    }\n"
		"    float YL = Tab.Load(int3(Lo, 0, 0)).b, YH = Tab.Load(int3(Hi, 0, 0)).b;\n"
		"    float D = YH - YL;\n"
		"    float t = D > 0.0 ? (y - YL) / D : 0.0;\n"
		"    float LL = Tab.Load(int3(Lo, 0, 0)).r, LH = Tab.Load(int3(Hi, 0, 0)).r;\n"
		"    return LL + (LH - LL) * t;\n"
		"}\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    float4 SA = Sum.Load(int3(Pos.xy, 0));\n"
		"    float3 V = SA.rgb * K.x;\n"
		"    if (K.y > 0.5)\n"
		"    {\n"
		"        float M = max(V.r, max(V.g, V.b));\n"
		"        float S = 1.0;\n"
		"        if (K.y < 1.5 && M > 1.0) S = 1.0 / M;\n"
		"        else if (K.y > 1.5 && M > 0.0) S = Unboost(M) / M;\n"
		"        V *= S;\n"
		"    }\n"
		"    V = clamp(V, 0.0, 1.0);\n"
		"    return float4(pow(V, 1.0 / K.z), K.w > 0.5 ? clamp(SA.a * K.x, 0.0, 1.0) : 1.0);\n"
		"}\n";

	// MM_GpuBlur.cpp's FSVel: each pixel's motion since the pass's last
	// picture, in its pixels, rows top-down (z its distance, w its kind).
	// The layer is read as OpenGL's (rows bottom-up), its depth turned
	// into the distance by MMD3D11's projection (n NF.x, f NF.y, the world
	// in depth 0.1-1). FL.x: the picture's height.
	static const char* PSVelCode =
		"cbuffer VelConstants { float4 CO, CX, CY, CZ, PO, PX, PY, PZ, CV, PV, Pr, S, NF, FL; };\n"
		"Texture2D<float> Lay : register(t0);\n"
		"Texture2D<float> Dep : register(t1);\n"
		"Texture2D Act : register(t2);\n"
		"Texture2D Aux : register(t3);\n"
		"Texture2D Corn : register(t4);\n"
		"Texture2D HudA : register(t5);\n"
		"Texture2D HudB : register(t6);\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    int2 o = int2(int(Pos.x), int(FL.x) - 1 - int(Pos.y));\n"
		"    int2 l = clamp(int2((float2(o) + 0.5) * S.xy), int2(0, 0), int2(S.zw) - 1);\n"
		"    int Code = int(Lay.Load(int3(l, 0)) + 0.5);\n"
		"    float D = Dep.Load(int3(l, 0));\n"
		"    int Kind = Code & 7;\n"
		"    if (NF.w > 0.0)\n"
		"    {\n"
		"        float3 h = abs(HudA.Load(int3(l, 0)).rgb - HudB.Load(int3(l, 0)).rgb);\n"
		"        if (max(h.r, max(h.g, h.b)) > NF.w) Kind = 3;\n"
		"    }\n"
		"    if (Kind == 3) return float4(0.0, 0.0, 1.0, 3.0);\n"
		"    float2 p = float2(l) + 0.5;\n"
		"    float2 ndc = (p - CV.xy) / CV.zw * 2.0 - 1.0;\n"
		"    float3 Dir = CX.xyz * (ndc.x * Pr.x) + CY.xyz * (-ndc.y * Pr.y * Pr.x) + CZ.xyz;\n"
		"    float3 Q;\n"
		"    float Z;\n"
		"    if (Kind == 0 || Kind == 4 || D >= 1.0)\n"
		"    {\n"
		"        Q = float3(dot(Dir, PX.xyz), dot(Dir, PY.xyz), dot(Dir, PZ.xyz));\n"
		"        Z = 1.0e6;\n"
		"    }\n"
		"    else\n"
		"    {\n"
		"        float n = NF.x, f = NF.y;\n"
		"        float Nd = saturate((D - 0.1) / 0.9);\n"
		"        Z = f * n / (f - Nd * (f - n));\n"
		"        float3 P = CO.xyz + Dir * Z;\n"
		"        if (Kind == 2)\n"
		"        {\n"
		"            bool Done = false;\n"
		"            if (NF.z > 0.5)\n"
		"            {\n"
		"                float4 T = Aux.Load(int3(l, 0));\n"
		"                int t = int(T.x + 0.5) - 1;\n"
		"                if (t >= 0 && float(t) < NF.z && abs(T.w - float(Code)) < 0.5)\n"
		"                {\n"
		"                    int2 b = int2((t % 1024) * 3, t / 1024);\n"
		"                    float4 A0 = Corn.Load(int3(b, 0)), A1 = Corn.Load(int3(b + int2(1, 0), 0)), A2 = Corn.Load(int3(b + int2(2, 0), 0));\n"
		"                    if (A0.w > 0.5)\n"
		"                    {\n"
		"                        P = A0.xyz * (1.0 - T.y - T.z) + A1.xyz * T.y + A2.xyz * T.z;\n"
		"                        Done = true;\n"
		"                    }\n"
		"                }\n"
		"            }\n"
		"            if (!Done)\n"
		"            {\n"
		"                int id = Code >> 3;\n"
		"                float4 R0 = Act.Load(int3(0, id, 0)), R1 = Act.Load(int3(1, id, 0)), R2 = Act.Load(int3(2, id, 0));\n"
		"                P = float3(dot(R0.xyz, P) + R0.w, dot(R1.xyz, P) + R1.w, dot(R2.xyz, P) + R2.w);\n"
		"            }\n"
		"        }\n"
		"        float3 d = P - PO.xyz;\n"
		"        Q = float3(dot(d, PX.xyz), dot(d, PY.xyz), dot(d, PZ.xyz));\n"
		"    }\n"
		"    if (Q.z < 0.01) return float4(0.0, 0.0, Z, float(Kind));\n"
		"    float2 ndc2 = float2(Q.x / (Pr.z * Q.z), -Q.y / (Pr.w * Pr.z * Q.z));\n"
		"    float2 p2 = PV.xy + (ndc2 + 1.0) * 0.5 * PV.zw;\n"
		"    float2 v = (p - p2) / S.xy;\n"
		"    return float4(v.x, -v.y, Z, float(Kind));\n"
		"}\n";

	// FSTile: the strongest motion in each block (K.x the share halved, K.y
	// the block, K.zw the picture's size); z the strongest as it is.
	static const char* PSTileCode =
		"cbuffer TileConstants { float4 K; };\n"
		"Texture2D Vel : register(t0);\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    int T = int(K.y);\n"
		"    int2 b = int2(Pos.xy) * T;\n"
		"    int2 e = min(b + T, int2(K.zw));\n"
		"    float2 Best = float2(0.0, 0.0);\n"
		"    float BL = 0.0, RL = 0.0;\n"
		"    for (int y = b.y; y < e.y; y++)\n"
		"        for (int x = b.x; x < e.x; x++)\n"
		"        {\n"
		"            float2 r = Vel.Load(int3(x, y, 0)).xy;\n"
		"            float2 v = r * K.x;\n"
		"            float L = dot(v, v);\n"
		"            if (L > BL) { BL = L; Best = v; }\n"
		"            RL = max(RL, dot(r, r));\n"
		"        }\n"
		"    float L = sqrt(BL);\n"
		"    if (L > K.y) Best *= K.y / L;\n"
		"    return float4(Best, sqrt(RL), 0.0);\n"
		"}\n";

	// FSNbr: the strongest of a block and its eight neighbours (K.xy the blocks).
	static const char* PSNbrCode =
		"cbuffer NbrConstants { float4 K; };\n"
		"Texture2D Tiles : register(t0);\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    int2 t = int2(Pos.xy);\n"
		"    float2 Best = float2(0.0, 0.0);\n"
		"    float BL = 0.0;\n"
		"    for (int y = -1; y <= 1; y++)\n"
		"        for (int x = -1; x <= 1; x++)\n"
		"        {\n"
		"            int2 q = t + int2(x, y);\n"
		"            if (q.x < 0 || q.y < 0 || q.x >= int(K.x) || q.y >= int(K.y)) continue;\n"
		"            float2 v = Tiles.Load(int3(q, 0)).xy;\n"
		"            float L = dot(v, v);\n"
		"            if (L > BL) { BL = L; Best = v; }\n"
		"        }\n"
		"    return float4(Best, 0.0, 0.0);\n"
		"}\n";

	// FSFill: the picture smeared and added (as PSAdd). K.x the weight, K.y
	// 1 with the bright trails, K.z the share halved, K.w the block; Sz:
	// the size, z 1 the alpha added up too, w 1 the picture's rows
	// bottom-up (a layer's: the motion read the other way up).
	static const char* PSFillCode =
		"cbuffer FillConstants { float4 K; float4 Sz; };\n"
		"Texture2D Src : register(t0);\n"
		"Texture2D Tab : register(t1);\n"
		"Texture2D Vel : register(t2);\n"
		"Texture2D Nbr : register(t3);\n"
		"int Idx(float v) { return clamp(int(v * 255.0 + 0.5), 0, 255); }\n"
		"float3 Light(int2 q)\n"
		"{\n"
		"    float3 c = Src.Load(int3(q, 0)).rgb;\n"
		"    int3 i = int3(Idx(c.r), Idx(c.g), Idx(c.b));\n"
		"    float3 L = float3(Tab.Load(int3(i.r, 0, 0)).r, Tab.Load(int3(i.g, 0, 0)).r, Tab.Load(int3(i.b, 0, 0)).r);\n"
		"    if (K.y > 0.5)\n"
		"        L *= Tab.Load(int3(max(i.r, max(i.g, i.b)), 0, 0)).g;\n"
		"    return L;\n"
		"}\n"
		"float4 VelAt(int2 q)\n"
		"{\n"
		"    if (Sz.w < 0.5) return Vel.Load(int3(q, 0));\n"
		"    float4 v = Vel.Load(int3(q.x, int(Sz.y) - 1 - q.y, 0));\n"
		"    v.y = -v.y;\n"
		"    return v;\n"
		"}\n"
		"float2 NbrAt(int2 q)\n"
		"{\n"
		"    int2 r = Sz.w < 0.5 ? q : int2(q.x, int(Sz.y) - 1 - q.y);\n"
		"    float2 v = Nbr.Load(int3(r / int(K.w), 0)).xy;\n"
		"    if (Sz.w > 0.5) v.y = -v.y;\n"
		"    return v;\n"
		"}\n"
		"float2 Lim(float2 v) { float L = length(v); return L > K.w ? v * (K.w / L) : v; }\n"
		"float Cone(float d, float L) { return clamp(1.0 - d / L, 0.0, 1.0); }\n"
		"float Cyl(float d, float L) { return 1.0 - smoothstep(0.95 * L, 1.05 * L, d); }\n"
		"float4 main(float4 Pos : SV_Position) : SV_Target\n"
		"{\n"
		"    int2 X = int2(Pos.xy);\n"
		"    int2 Size = int2(Sz.xy);\n"
		"    float2 vn = NbrAt(X);\n"
		"    float ln = length(vn);\n"
		"    float3 cX = Light(X);\n"
		"    float aX = Sz.z > 0.5 ? Src.Load(int3(X, 0)).a : 0.0;\n"
		"    if (ln < 0.5) return float4(cX * K.x, aX * K.x);\n"
		"    float4 VX = VelAt(X);\n"
		"    float lx = max(length(Lim(VX.xy * K.z)), 0.5);\n"
		"    int S = clamp(int(ceil(ln * 2.0)) + 1, 3, 2 * int(K.w) + 1);\n"
		"    if ((S & 1) == 0) S++;\n"
		"    float W = 1.0 / lx;\n"
		"    float3 Sum = cX * W;\n"
		"    float SumA = aX * W;\n"
		"    for (int i = 0; i < S; i++)\n"
		"    {\n"
		"        if (i == S / 2) continue;\n"
		"        float t = -1.0 + 2.0 * (float(i) + 0.5) / float(S);\n"
		"        float2 off = vn * t;\n"
		"        int2 Y = clamp(int2(floor(Pos.xy + off)), int2(0, 0), Size - 1);\n"
		"        float4 VY = VelAt(Y);\n"
		"        float ly = max(length(Lim(VY.xy * K.z)), 0.5);\n"
		"        float d = length(off);\n"
		"        float Ext = max(4.0, 0.02 * min(VX.z, VY.z));\n"
		"        float f = clamp(1.0 - (VY.z - VX.z) / Ext, 0.0, 1.0);\n"
		"        float b = clamp(1.0 - (VX.z - VY.z) / Ext, 0.0, 1.0);\n"
		"        float w = f * Cone(d, ly) + b * Cone(d, lx) + Cyl(d, ly) * Cyl(d, lx) * 2.0;\n"
		"        Sum += Light(Y) * w;\n"
		"        if (Sz.z > 0.5) SumA += Src.Load(int3(Y, 0)).a * w;\n"
		"        W += w;\n"
		"    }\n"
		"    return float4(Sum / W * K.x, SumA / W * K.x);\n"
		"}\n";

	static ID3DBlob* Compile(const char* Code, const char* Target)
	{
		ID3DBlob* Blob = nullptr;
		ID3DBlob* Errors = nullptr;
		const HRESULT R = D3DCompile(Code, strlen(Code), "MMBlur", nullptr, nullptr, "main", Target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &Blob, &Errors);
		if (FAILED(R) && Errors)
		{
			std::string Msg((const char*)Errors->GetBufferPointer(), Errors->GetBufferSize());
			debugf(TEXT("MMD3D11: motion blur shader failed: %ls"), appFromAnsi(Msg.c_str()));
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
		if (PSAvg)
			return 1;
		if (Failed || !GMMD3D11 || !GMMD3D11->Device)
			return 0;
		Failed = 1;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3DBlob* B = Compile(VSCode, "vs_5_0");
		if (B)
		{
			Dev->CreateVertexShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &VS);
			B->Release();
		}
		B = Compile(PSAddCode, "ps_5_0");
		if (B)
		{
			Dev->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &PSAdd);
			B->Release();
		}
		B = Compile(PSAvgCode, "ps_5_0");
		if (B)
		{
			Dev->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, &PSAvg);
			B->Release();
		}
		UBOOL Ok = VS && PSAdd && PSAvg;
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
			D3D11_TEXTURE2D_DESC Desc = {};
			Desc.Width = 256;
			Desc.Height = 1;
			Desc.MipLevels = 1;
			Desc.ArraySize = 1;
			Desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			Desc.SampleDesc.Count = 1;
			Desc.Usage = D3D11_USAGE_DEFAULT;
			Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			Ok = SUCCEEDED(Dev->CreateTexture2D(&Desc, nullptr, &TabTex)) && SUCCEEDED(Dev->CreateShaderResourceView(TabTex, nullptr, &TabSrv));
		}
		if (Ok)
		{
			D3D11_BLEND_DESC Desc = {};
			Desc.RenderTarget[0].BlendEnable = TRUE;
			Desc.RenderTarget[0].SrcBlend = Desc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
			Desc.RenderTarget[0].SrcBlendAlpha = Desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
			Desc.RenderTarget[0].BlendOp = Desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			Desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			Ok = SUCCEEDED(Dev->CreateBlendState(&Desc, &Add));
			Desc.RenderTarget[0].BlendEnable = FALSE;
			Ok = Ok && SUCCEEDED(Dev->CreateBlendState(&Desc, &Opaque));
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
			debugf(TEXT("MMD3D11: motion blur on the graphics card could not be set up; it is added up on the processor"));
			return 0;
		}
		Failed = 0;
		return 1;
	}

	static void UploadTables(const float* ToLinear, const float* Boost, const float* Y)
	{
		float T[256 * 4];
		for (INT k = 0; k < 256; k++)
		{
			T[k * 4 + 0] = ToLinear[k];
			T[k * 4 + 1] = Boost ? Boost[k] : 1.0f;
			T[k * 4 + 2] = Y ? Y[k] : ToLinear[k];
			T[k * 4 + 3] = 0.0f;
		}
		GMMD3D11->Context->UpdateSubresource(TabTex, 0, nullptr, T, sizeof(T), 0);
	}

	static FSum* Find(const TCHAR* Pass, UBOOL bMake)
	{
		for (INT s = 0; s < NumSums; s++)
			if (appStricmp(Sums[s].Pass, Pass) == 0)
				return &Sums[s];
		if (!bMake || NumSums >= 16)
			return nullptr;
		FSum& S = Sums[NumSums++];
		appMemzero(&S, sizeof(S));
		appStrncpy(S.Pass, Pass, 64);
		return &S;
	}

	// A full-screen pass into Rtv (W x H) with PS, the constants C (8 floats).
	static void FullPass(ID3D11PixelShader* PS, ID3D11RenderTargetView* Rtv, INT W, INT H, const FLOAT* C, ID3D11ShaderResourceView* Src, ID3D11BlendState* Blend)
	{
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;
		Ctx->UpdateSubresource(CB, 0, nullptr, C, 0, 0);
		Ctx->OMSetRenderTargets(1, &Rtv, nullptr);
		D3D11_VIEWPORT Vp = {};
		Vp.Width = (FLOAT)W;
		Vp.Height = (FLOAT)H;
		Vp.MaxDepth = 1.0f;
		Ctx->RSSetViewports(1, &Vp);
		Ctx->IASetInputLayout(nullptr);
		Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		Ctx->VSSetShader(VS, nullptr, 0);
		Ctx->PSSetShader(PS, nullptr, 0);
		Ctx->PSSetConstantBuffers(0, 1, &CB);
		ID3D11ShaderResourceView* Views[2] = { Src ? Src : TabSrv, TabSrv };
		Ctx->PSSetShaderResources(0, 2, Views);
		Ctx->RSSetState(Raster);
		Ctx->OMSetBlendState(Blend, nullptr, 0xffffffff);
		Ctx->OMSetDepthStencilState(NoDepth, 0);
		Ctx->Draw(3, 0);
		ID3D11ShaderResourceView* None[2] = {};
		Ctx->PSSetShaderResources(0, 2, None);
	}

	// A full-screen pass with the fill's constants (Floats of them) and
	// up to seven pictures, written over.
	static void FillPassTo(ID3D11PixelShader* PS, ID3D11RenderTargetView* Rtv, INT W, INT H, const FLOAT* C, INT Floats,
		ID3D11ShaderResourceView* const* Views, INT NumViews, ID3D11BlendState* Blend)
	{
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;
		FLOAT All[56] = {};
		appMemcpy(All, C, Min(Floats, 56) * sizeof(FLOAT));
		Ctx->UpdateSubresource(FillCB, 0, nullptr, All, 0, 0);
		Ctx->OMSetRenderTargets(1, &Rtv, nullptr);
		D3D11_VIEWPORT Vp = {};
		Vp.Width = (FLOAT)W;
		Vp.Height = (FLOAT)H;
		Vp.MaxDepth = 1.0f;
		Ctx->RSSetViewports(1, &Vp);
		Ctx->IASetInputLayout(nullptr);
		Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		Ctx->VSSetShader(VS, nullptr, 0);
		Ctx->GSSetShader(nullptr, nullptr, 0);
		Ctx->PSSetShader(PS, nullptr, 0);
		Ctx->PSSetConstantBuffers(0, 1, &FillCB);
		ID3D11ShaderResourceView* V[7] = {};
		for (INT i = 0; i < NumViews && i < 7; i++)
			V[i] = Views[i];
		Ctx->PSSetShaderResources(0, 7, V);
		Ctx->RSSetState(Raster);
		Ctx->OMSetBlendState(Blend, nullptr, 0xffffffff);
		Ctx->OMSetDepthStencilState(NoDepth, 0);
		Ctx->Draw(3, 0);
		ID3D11ShaderResourceView* None[7] = {};
		Ctx->PSSetShaderResources(0, 7, None);
	}

	static UBOOL MakeT(FTarget& T, INT W, INT H)
	{
		Rel(T.Tex); Rel(T.Rtv); Rel(T.Srv);
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		ID3D11Device* Dev = GMMD3D11->Device;
		if (FAILED(Dev->CreateTexture2D(&Desc, nullptr, &T.Tex)) || FAILED(Dev->CreateRenderTargetView(T.Tex, nullptr, &T.Rtv))
			|| FAILED(Dev->CreateShaderResourceView(T.Tex, nullptr, &T.Srv)))
		{
			Rel(T.Tex); Rel(T.Rtv); Rel(T.Srv);
			return 0;
		}
		return 1;
	}

	// A float table (Cols x Rows texels, RGBA) up to date: made again when
	// its size changes.
	static UBOOL Table(ID3D11Texture2D*& Tex, ID3D11ShaderResourceView*& Srv, INT& HadRows, INT Cols, INT Rows, const float* Data)
	{
		ID3D11Device* Dev = GMMD3D11->Device;
		if (!Tex || HadRows != Rows)
		{
			Rel(Tex);
			Rel(Srv);
			D3D11_TEXTURE2D_DESC Desc = {};
			Desc.Width = Cols;
			Desc.Height = Rows;
			Desc.MipLevels = 1;
			Desc.ArraySize = 1;
			Desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			Desc.SampleDesc.Count = 1;
			Desc.Usage = D3D11_USAGE_DEFAULT;
			Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			if (FAILED(Dev->CreateTexture2D(&Desc, nullptr, &Tex)) || FAILED(Dev->CreateShaderResourceView(Tex, nullptr, &Srv)))
			{
				Rel(Tex);
				Rel(Srv);
				HadRows = 0;
				return 0;
			}
			HadRows = Rows;
		}
		GMMD3D11->Context->UpdateSubresource(Tex, 0, nullptr, Data, Cols * 4 * sizeof(float), 0);
		return 1;
	}

	static UBOOL FillSetup()
	{
		if (PSFill)
			return 1;
		if (FillFailed || !Setup())
			return 0;
		FillFailed = 1;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3D11PixelShader** Out[4] = { &PSVel, &PSTile, &PSNbr, &PSFill };
		const char* Codes[4] = { PSVelCode, PSTileCode, PSNbrCode, PSFillCode };
		for (INT i = 0; i < 4; i++)
		{
			ID3DBlob* B = Compile(Codes[i], "ps_5_0");
			if (B)
			{
				Dev->CreatePixelShader(B->GetBufferPointer(), B->GetBufferSize(), nullptr, Out[i]);
				B->Release();
			}
		}
		D3D11_BUFFER_DESC Desc = {};
		Desc.ByteWidth = 56 * sizeof(FLOAT);
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		if (!PSVel || !PSTile || !PSNbr || !PSFill || FAILED(Dev->CreateBuffer(&Desc, nullptr, &FillCB)))
		{
			Rel(PSVel); Rel(PSTile); Rel(PSNbr); Rel(PSFill); Rel(FillCB);
			debugf(TEXT("MMD3D11: the motion blur's fill is not available on this graphics card"));
			return 0;
		}
		FillFailed = 0;
		return 1;
	}

	static UBOOL MakeStaging(ID3D11Texture2D*& Staging, ID3D11Texture2D* Like);

	// The pass's strongest motion: the last one asked for read now (it is a
	// picture old), and this picture's blocks asked for.
	static void ReadMotion(const TCHAR* Key)
	{
		FMotionRead* R = nullptr;
		for (INT i = 0; i < NumReads; i++)
			if (appStricmp(Reads[i].Key, Key) == 0)
				R = &Reads[i];
		if (!R)
		{
			if (NumReads >= 16)
				return;
			R = &Reads[NumReads++];
			appMemzero(R, sizeof(*R));
			appStrncpy(R->Key, Key, 64);
			R->Last = -1.0f;
		}
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;
		if (R->Pending && R->Staging && R->N > 0)
		{
			D3D11_MAPPED_SUBRESOURCE M = {};
			if (SUCCEEDED(Ctx->Map(R->Staging, 0, D3D11_MAP_READ, 0, &M)) && M.pData)
			{
				// the strongest, leaving out the top half percent
				TArray<FLOAT> L;
				for (INT y = 0; y < R->SH; y++)
				{
					const float* Row = (const float*)((const uint8_t*)M.pData + (size_t)y * M.RowPitch);
					for (INT x = 0; x < R->SW; x++)
						L.AddItem(Row[x * 4 + 2]);
				}
				Ctx->Unmap(R->Staging, 0);
				const INT Skip = L.Num() / 200;
				FLOAT Best = 0.0f;
				for (INT k = 0; k <= Skip; k++)
				{
					INT m = -1;
					for (INT b = 0; b < L.Num(); b++)
						if (m < 0 || L(b) > L(m))
							m = b;
					if (m < 0)
						break;
					Best = L(m);
					L(m) = -1.0f;
				}
				R->Last = Best;
				R->LastGap = R->Gap;
			}
			R->Pending = 0;
		}
		if (TileW <= 0 || TileH <= 0 || !Tiles.Tex)
			return;
		if (!R->Staging || R->SW != TileW || R->SH != TileH)
		{
			Rel(R->Staging);
			if (!MakeStaging(R->Staging, Tiles.Tex))
				return;
			R->SW = TileW;
			R->SH = TileH;
		}
		Ctx->CopyResource(R->Staging, Tiles.Tex);
		R->N = TileW * TileH;
		R->Pending = 1;
		R->Gap = GMMFillGap;
	}

	// Rows from a mapped staging texture into Out (W x H RGBA), bottom-up;
	// BGRA turned to RGBA.
	static UBOOL ReadRows(ID3D11Texture2D* Staging, uint8_t* Out, INT W, INT H, UBOOL bTopDown, UBOOL bBGRA)
	{
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;
		D3D11_MAPPED_SUBRESOURCE M = {};
		if (FAILED(Ctx->Map(Staging, 0, D3D11_MAP_READ, 0, &M)) || !M.pData)
			return 0;
		const size_t Row = (size_t)W * 4;
		for (INT y = 0; y < H; y++)
			memcpy(Out + (size_t)(bTopDown ? H - 1 - y : y) * Row, (const uint8_t*)M.pData + (size_t)y * M.RowPitch, Row);
		Ctx->Unmap(Staging, 0);
		if (bBGRA)
			for (size_t p = 0; p < (size_t)W * H; p++)
			{
				const uint8_t B = Out[p * 4];
				Out[p * 4] = Out[p * 4 + 2];
				Out[p * 4 + 2] = B;
			}
		return 1;
	}

	static UBOOL MakeStaging(ID3D11Texture2D*& Staging, ID3D11Texture2D* Like)
	{
		D3D11_TEXTURE2D_DESC Desc = {};
		Like->GetDesc(&Desc);
		if (Staging)
		{
			D3D11_TEXTURE2D_DESC Had = {};
			Staging->GetDesc(&Had);
			if (Had.Width == Desc.Width && Had.Height == Desc.Height && Had.Format == Desc.Format)
				return 1;
			Rel(Staging);
		}
		Desc.Usage = D3D11_USAGE_STAGING;
		Desc.BindFlags = 0;
		Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		Desc.MiscFlags = 0;
		return SUCCEEDED(GMMD3D11->Device->CreateTexture2D(&Desc, nullptr, &Staging));
	}

	// Under Wine, the work of a frame that is not shown (most frames of a take)
	// was seen to run late, reading the frame's picture as it is by then: a
	// read of one texel of the sum, right after each add, has it run now.
	static ID3D11Texture2D* Settle = nullptr;
	static INT OnWine = -1;
	static void SettleOnWine(ID3D11Texture2D* Tex)
	{
		if (OnWine < 0)
		{
			HMODULE Nt = GetModuleHandleW(L"ntdll.dll");
			OnWine = (Nt && GetProcAddress(Nt, "wine_get_version")) ? 1 : 0;
		}
		if (!OnWine || !Tex)
			return;
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;
		if (!Settle)
		{
			D3D11_TEXTURE2D_DESC Desc = {};
			Tex->GetDesc(&Desc);
			Desc.Width = 1;
			Desc.Height = 1;
			Desc.Usage = D3D11_USAGE_STAGING;
			Desc.BindFlags = 0;
			Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			Desc.MiscFlags = 0;
			if (FAILED(GMMD3D11->Device->CreateTexture2D(&Desc, nullptr, &Settle)))
				return;
		}
		const D3D11_BOX Box = { 0, 0, 0, 1, 1, 1 };
		Ctx->CopySubresourceRegion(Settle, 0, 0, 0, 0, Tex, 0, &Box);
		D3D11_MAPPED_SUBRESOURCE M = {};
		if (SUCCEEDED(Ctx->Map(Settle, 0, D3D11_MAP_READ, 0, &M)))
			Ctx->Unmap(Settle, 0);
	}

	// A picture added to Pass's sum: Src (W x H), or the colour Col all over.
	static UBOOL AddTo(const TCHAR* Pass, ID3D11ShaderResourceView* Src, INT W, INT H, UBOOL bTopDown, UBOOL bConst, const FPlane& Col,
		FLOAT Weight, const float* ToLinear, const float* Boost, UBOOL bAlpha)
	{
		FSum* S = Find(Pass, 1);
		if (!S || W <= 0 || H <= 0)
			return 0;
		ID3D11Device* Dev = GMMD3D11->Device;
		ID3D11DeviceContext* Ctx = GMMD3D11->Context;
		if (!S->Tex || S->W != W || S->H != H)
		{
			Rel(S->Tex); Rel(S->Rtv); Rel(S->Srv);
			D3D11_TEXTURE2D_DESC Desc = {};
			Desc.Width = W;
			Desc.Height = H;
			Desc.MipLevels = 1;
			Desc.ArraySize = 1;
			Desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			Desc.SampleDesc.Count = 1;
			Desc.Usage = D3D11_USAGE_DEFAULT;
			Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
			if (FAILED(Dev->CreateTexture2D(&Desc, nullptr, &S->Tex)) || FAILED(Dev->CreateRenderTargetView(S->Tex, nullptr, &S->Rtv))
				|| FAILED(Dev->CreateShaderResourceView(S->Tex, nullptr, &S->Srv)))
			{
				Rel(S->Tex); Rel(S->Rtv); Rel(S->Srv);
				return 0;
			}
			S->W = W;
			S->H = H;
			S->N = 0;
			S->WSum = 0.0f;
		}
		GMMD3D11->MMFlushIfLocked();
		UploadTables(ToLinear, Boost, nullptr);
		// (the first picture is written over what the sum held, not added
		// to a cleared one)
		const UBOOL bFirst = S->N == 0;
		if (bFirst)
			S->WSum = 0.0f;
		ID3D11BlendState* How = bFirst ? Opaque : Add;
		Weight = Clamp(Weight, 0.0f, 1000.0f);
		if (FillOn && !bConst && W == VelW && H == VelH && PSFill)
		{
			// smeared along its motion (the fill, MM_Fill.cpp)
			const FLOAT C[8] = { Weight, Boost ? 1.0f : 0.0f, FillHalf, (FLOAT)Tile, (FLOAT)W, (FLOAT)H, bAlpha ? 1.0f : 0.0f, bTopDown ? 0.0f : 1.0f };
			ID3D11ShaderResourceView* V[4] = { Src, TabSrv, Vel.Srv, Nbr.Srv };
			FillPassTo(PSFill, S->Rtv, W, H, C, 8, V, 4, How);
		}
		else
		{
			const FLOAT C[8] = { Weight, Boost ? 1.0f : 0.0f, bAlpha ? 1.0f : 0.0f, Col.W, Col.X, Col.Y, Col.Z, bConst ? 1.0f : 0.0f };
			FullPass(PSAdd, S->Rtv, W, H, C, bConst ? nullptr : Src, How);
		}
		GMMD3D11->MMRestoreScenePass();
		SettleOnWine(S->Tex);
		S->N++;
		S->WSum += Weight;
		S->Alpha = bAlpha;
		if (!bConst)
			S->TopDown = bTopDown;
		return 1;
	}
}

using namespace MMBlurD3D;

// The motion of the frame just made (W x H, the picture's size) worked out
// from the motion layer, for the fill of the adds that follow until
// MMGpuFillOff (MM_Fill.cpp's MMFillPrepare).
UBOOL MMGpuFillResolve(const TCHAR* Key, const FMMFillCam& Cur, const FMMFillCam& Prev, const float* Rows, INT NumRows,
	const float* Corners, INT NumTris, FLOAT HudT, INT W, INT H, FLOAT Ratio)
{
	FillOn = 0;
	FMMFillViews L = {};
	if (!FillSetup() || W <= 0 || H <= 0 || NumRows <= 0 || !MMFillViews(L) || L.W <= 0 || L.H <= 0)
		return 0;
	UMMD3D11RenderDevice* D = GMMD3D11;
	if (!Vel.Tex || VelW != W || VelH != H)
	{
		TileW = (W + Tile - 1) / Tile;
		TileH = (H + Tile - 1) / Tile;
		if (!MakeT(Vel, W, H) || !MakeT(Tiles, TileW, TileH) || !MakeT(Nbr, TileW, TileH))
		{
			VelW = VelH = 0;
			return 0;
		}
		VelW = W;
		VelH = H;
	}
	D->MMFlushIfLocked();
	// the actors' moves, the mesh triangles' corners in the pass's last picture
	if (!Table(ActTex, ActSrv, ActRows, 3, NumRows, Rows))
		return 0;
	if (NumTris > 0 && !Table(CornTex, CornSrv, CornRows, 1024 * 3, (NumTris + 1023) / 1024, Corners))
		NumTris = 0;
	if (!L.HudA || !L.HudB)
		HudT = 0.0f;
	// each pixel's motion
	const FLOAT C[56] =
	{
		Cur.O.X, Cur.O.Y, Cur.O.Z, 0,  Cur.X.X, Cur.X.Y, Cur.X.Z, 0,  Cur.Y.X, Cur.Y.Y, Cur.Y.Z, 0,  Cur.Z.X, Cur.Z.Y, Cur.Z.Z, 0,
		Prev.O.X, Prev.O.Y, Prev.O.Z, 0,  Prev.X.X, Prev.X.Y, Prev.X.Z, 0,  Prev.Y.X, Prev.Y.Y, Prev.Y.Z, 0,  Prev.Z.X, Prev.Z.Y, Prev.Z.Z, 0,
		Cur.V[0], Cur.V[1], Cur.V[2], Cur.V[3],  Prev.V[0], Prev.V[1], Prev.V[2], Prev.V[3],
		Cur.R, Cur.A, Prev.R, Prev.A,
		(FLOAT)L.W / W, (FLOAT)L.H / H, (FLOAT)L.W, (FLOAT)L.H,
		1.0f, 32768.0f, (FLOAT)NumTris, HudT,
		(FLOAT)H, 0, 0, 0
	};
	ID3D11ShaderResourceView* V[7] = { L.Code, L.Depth, ActSrv, L.Aux, NumTris > 0 ? CornSrv : nullptr, HudT > 0.0f ? L.HudA : nullptr, HudT > 0.0f ? L.HudB : nullptr };
	FillPassTo(PSVel, Vel.Rtv, W, H, C, 56, V, 7, Opaque);
	// the strongest in each block, and near it
	FillHalf = 0.5f * Ratio;
	const FLOAT KT[4] = { FillHalf, (FLOAT)Tile, (FLOAT)W, (FLOAT)H };
	FillPassTo(PSTile, Tiles.Rtv, TileW, TileH, KT, 4, &Vel.Srv, 1, Opaque);
	const FLOAT KN[4] = { (FLOAT)TileW, (FLOAT)TileH, 0.0f, 0.0f };
	FillPassTo(PSNbr, Nbr.Rtv, TileW, TileH, KN, 4, &Tiles.Srv, 1, Opaque);
	D->MMRestoreScenePass();
	ReadMotion(Key);
	FillOn = 1;
	return 1;
}

// How far a recent picture of the pass with the fill moved since the one
// before it, in the picture's pixels (with its GAP=), or -1 not known.
FLOAT MMGpuFillMotion(const TCHAR* Key, FLOAT* Gap)
{
	for (INT i = 0; i < NumReads; i++)
		if (appStricmp(Reads[i].Key, Key) == 0)
		{
			if (Gap)
				*Gap = Reads[i].LastGap;
			return Reads[i].Last;
		}
	return -1.0f;
}

void MMGpuFillMotionReset()
{
	for (INT i = 0; i < NumReads; i++)
		Rel(Reads[i].Staging);
	NumReads = 0;
}

void MMGpuFillOff()
{
	FillOn = 0;
}

UBOOL MMGpuBlurOn()
{
	return Setup();
}

// The frame just made (the back buffer, or with MOVIERES MMResPresent's), kept
// for the take's next MOVIEACCUM / MOVIESHOT.
void MMGpuBlurTake(INT W, INT H)
{
	if (!Setup() || W <= 0 || H <= 0)
		return;
	UMMD3D11RenderDevice* D = GMMD3D11;
	ID3D11Texture2D* Src = (D->MMResDrawn && D->MMResTex) ? D->MMResTex.get() : D->BackBuffer.get();
	if (!Src)
		return;
	D3D11_TEXTURE2D_DESC Desc = {};
	Src->GetDesc(&Desc);
	if ((INT)Desc.Width != W || (INT)Desc.Height != H || Desc.SampleDesc.Count != 1)
	{
		LastValid = 0;
		return;
	}
	if (!LastTex || LastW != W || LastH != H || LastFormat != Desc.Format)
	{
		Rel(LastTex);
		Rel(LastSrv);
		Rel(LastStaging);
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		Desc.CPUAccessFlags = 0;
		Desc.MiscFlags = 0;
		if (FAILED(D->Device->CreateTexture2D(&Desc, nullptr, &LastTex)) || FAILED(D->Device->CreateShaderResourceView(LastTex, nullptr, &LastSrv)))
		{
			Rel(LastTex);
			Rel(LastSrv);
			LastValid = 0;
			return;
		}
		LastW = W;
		LastH = H;
		LastFormat = Desc.Format;
	}
	D->Context->CopyResource(LastTex, Src);
	LastValid = 1;
}

// The frame MMGpuBlurTake kept, read back now into Out (W x H RGBA, rows
// bottom-up): for a frame not read back as it was made (GMMReadSkip).
UBOOL MMGpuBlurReadLast(uint8_t* Out, INT W, INT H)
{
	if (!LastValid || !LastTex || LastW != W || LastH != H || !MakeStaging(LastStaging, LastTex))
		return 0;
	GMMD3D11->Context->CopyResource(LastStaging, LastTex);
	return ReadRows(LastStaging, Out, W, H, 1, LastFormat == DXGI_FORMAT_B8G8R8A8_UNORM);
}

INT MMGpuBlurCount(const TCHAR* Pass)
{
	FSum* S = Find(Pass, 0);
	return S ? S->N : 0;
}

// A picture added to Pass's sum: the frame just made, or - with bConst - the
// colour Col all over (W x H).
UBOOL MMGpuBlurAdd(const TCHAR* Pass, INT, INT W, INT H, UBOOL bConst, const FPlane& Col, FLOAT Weight,
	const float* ToLinear, const float* Boost, UBOOL bAlpha)
{
	if (!Setup())
		return 0;
	if (bConst)
		return AddTo(Pass, nullptr, W, H, 0, 1, Col, Weight, ToLinear, Boost, bAlpha);
	if (!LastValid)
		return 0;
	return AddTo(Pass, LastSrv, LastW, LastH, 1, 0, Col, Weight, ToLinear, Boost, bAlpha);
}

// Layer L's picture of the frame just made added to Pass's sum.
UBOOL MMGpuBlurAddLayer(const TCHAR* Pass, INT Layer, FLOAT Weight, const float* ToLinear, const float* Boost, UBOOL bAlpha)
{
	if (!Setup())
		return 0;
	INT W = 0, H = 0;
	ID3D11ShaderResourceView* Src = MMBgSource(Layer, W, H);
	if (!Src)
		return 0;
	return AddTo(Pass, Src, W, H, 0, 0, FPlane(0, 0, 0, 0), Weight, ToLinear, Boost, bAlpha);
}

// Pass's sum averaged and read back as RGBA (rows bottom-up), and emptied
// for the next frame. Mode: the trails' end; Gamma 2.2 (as light) or 1.
uint8_t* MMGpuBlurResolve(const TCHAR* Pass, INT& OutW2, INT& OutH2, FLOAT Gamma, INT Mode,
	const float* ToLinear, const float* Boost, const float* Y)
{
	FSum* S = Find(Pass, 0);
	if (!S || !S->N || !Setup())
		return nullptr;
	UMMD3D11RenderDevice* D = GMMD3D11;
	const INT W = S->W, H = S->H;
	if (!OutTex || OutW != W || OutH != H)
	{
		Rel(OutTex); Rel(OutRtv); Rel(OutStaging);
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (FAILED(D->Device->CreateTexture2D(&Desc, nullptr, &OutTex)) || FAILED(D->Device->CreateRenderTargetView(OutTex, nullptr, &OutRtv)))
		{
			Rel(OutTex); Rel(OutRtv);
			return nullptr;
		}
		OutW = W;
		OutH = H;
	}
	if (!MakeStaging(OutStaging, OutTex))
		return nullptr;
	D->MMFlushIfLocked();
	UploadTables(ToLinear, Boost, Y);
	const FLOAT C[8] = { 1.0f / (S->WSum > 0.0f ? S->WSum : 1.0f), (FLOAT)Mode, Gamma, S->Alpha ? 1.0f : 0.0f, 0, 0, 0, 0 };
	FullPass(PSAvg, OutRtv, W, H, C, S->Srv, Opaque);
	D->MMRestoreScenePass();
	D->Context->CopyResource(OutStaging, OutTex);
	uint8_t* Pixels = MMCap::NewFrame((size_t)W * H * 4);
	if (Pixels && !ReadRows(OutStaging, Pixels, W, H, S->TopDown, 0))
	{
		MMCap::FreeFrame(Pixels);
		Pixels = nullptr;
	}
	S->N = 0;
	S->WSum = 0.0f;
	OutW2 = W;
	OutH2 = H;
	return Pixels;
}

// A take begins or ends: nothing left over.
void MMGpuBlurReset()
{
	for (INT s = 0; s < NumSums; s++)
	{
		Sums[s].N = 0;
		Sums[s].WSum = 0.0f;
	}
	LastValid = 0;
	FillOn = 0;
}

void MMGpuBlurFree()
{
	for (INT s = 0; s < NumSums; s++)
	{
		Rel(Sums[s].Tex); Rel(Sums[s].Rtv); Rel(Sums[s].Srv);
	}
	NumSums = 0;
	Rel(VS); Rel(PSAdd); Rel(PSAvg); Rel(CB); Rel(TabTex); Rel(TabSrv);
	Rel(Add); Rel(Opaque); Rel(Raster); Rel(NoDepth);
	Rel(LastTex);
	Rel(LastSrv);
	Rel(LastStaging);
	Rel(Settle);
	Rel(OutTex); Rel(OutRtv); Rel(OutStaging);
	LastW = LastH = OutW = OutH = 0;
	LastValid = 0;
	Failed = 0;
	MMGpuFillMotionReset();
	Rel(PSVel); Rel(PSTile); Rel(PSNbr); Rel(PSFill); Rel(FillCB);
	FTarget* T[3] = { &Vel, &Tiles, &Nbr };
	for (INT i = 0; i < 3; i++)
	{
		Rel(T[i]->Tex); Rel(T[i]->Rtv); Rel(T[i]->Srv);
	}
	Rel(ActTex); Rel(ActSrv); Rel(CornTex); Rel(CornSrv);
	VelW = VelH = TileW = TileH = ActRows = CornRows = 0;
	FillOn = FillFailed = 0;
}
