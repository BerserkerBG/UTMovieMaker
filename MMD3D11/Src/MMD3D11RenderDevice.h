#pragma once

#include "vec.h"
#include "mat.h"
#include "ComPtr.h"
#include "CycleTimer.h"
#include <set>
#include <string>

#include "TextureManager.h"
#include "UploadManager.h"
#include "CachedTexture.h"

struct SceneVertex
{
	uint32_t Flags;
	vec3 Position;
	vec2 TexCoord;
	vec2 TexCoord2;
	vec2 TexCoord3;
	vec2 TexCoord4;
	vec4 Color;
};

struct ScenePushConstants
{
	mat4 ObjectToProjection;
	vec4 NearClip;
	int HitIndex;
	int Padding1, Padding2, Padding3;
};

struct PresentPushConstants
{
	vec4 GammaCorrection;
	vec4 GradeA;   // MMD3D11: MMOpenGL's colour grade (MM_Grade.cpp): exposure, contrast, saturation, on
	vec4 GradeB;   // white balance and filter gains R, G, B
	vec4 GradeC;   // -, -, vibrance
};

#include "../../MMOpenGL/Inc/MM_Capture.h"   // MMD3D11: MMCap's types (MMOpenGL's capture code, built in)
struct FMMFillCam;   // MMD3D11: the motion layer's camera (MMShared.h)

#if defined(OLDUNREAL469SDK)
class UMMD3D11RenderDevice : public URenderDeviceOldUnreal469
{
public:
	DECLARE_CLASS(UMMD3D11RenderDevice, URenderDeviceOldUnreal469, CLASS_Config, MMD3D11)
#else
class UMMD3D11RenderDevice : public URenderDevice
{
public:
	DECLARE_CLASS(UMMD3D11RenderDevice, URenderDevice, CLASS_Config)
#endif

	UMMD3D11RenderDevice();
	void StaticConstructor();

	UBOOL Init(UViewport* InViewport, INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen) override;
	UBOOL SetRes(INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen) override;
	void Exit() override;
#if defined(UNREALGOLD)
	void Flush() override;
#else
	void Flush(UBOOL AllowPrecache) override;
#endif
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);

	// MMD3D11: MMOpenGL's MM_Time.cpp, shared
	void  MMTimeSetup();
	void  MMTimeTexture();
	void  MMPresentFrame();
	void  MMTimePace();
	void  MMTimeExit();
	UBOOL MMTimeExec(const TCHAR* Cmd, FOutputDevice& Ar);
	void  MMGpuFinish();
	ComPtr<ID3D11Query> MMFinishQuery;

	// MMD3D11: MMOpenGL's MM_Capture.cpp, shared: takes and live recordings
	UBOOL MMHudHidden();
	void  MMCaptureFrame();
	UBOOL MMCaptureShot(const TCHAR* Pass, INT FrameNo, FString& Error, UBOOL bDepth, FLOAT Weight, UBOOL bMatte, UBOOL bNoSave, UBOOL bWire);
	void  MMCaptureDepthSave(INT FrameNo);
	UBOOL MMCaptureAccum(const TCHAR* Pass, FString& Error, FLOAT Weight, UBOOL bMatte, UBOOL bNoSave, UBOOL bWire);
	UBOOL MMCaptureBegin(FString& Reply, const TCHAR* Options);
	UBOOL MMCaptureEnd(FString& Reply);
	void  MMCaptureExit();
	UBOOL MMLiveAdvance(UBOOL bWait, FString& Error);
	void  MMLiveFrame(INT SizeX, INT SizeY);
	UBOOL MMLiveStart(const TCHAR* Options, FString& Reply);
	void  MMLiveStop(const TCHAR* Why, FString& Reply, UBOOL bNote);
	UBOOL MMLiveExec(const TCHAR* Cmd, FOutputDevice& Ar);
	UBOOL MMCaptureExec(const TCHAR* Cmd, FOutputDevice& Ar);
	UBOOL MMNoteExec(const TCHAR* Cmd, FOutputDevice& Ar);   // MOVIENOTE (MM_Note.cpp, drawn by MMD3D11Note.cpp)
	void  MMNoteDraw();
	void  MMNoteFree();

	// MMD3D11: shared with MMOpenGL
	void  MMPauseMouseFrame();                          // MM_Time.cpp
	void  MMGradeParams(FPlane& A, FPlane& B, FPlane& C);   // MM_Grade.cpp
	void  MMHudOnTop(INT Kind);                         // the HUD over a gun poking through the near plane
	void  MMRestoreScenePass();
	void  MMLockResolution(BYTE* InHitData);           // MOVIERES (MM_Frame.cpp)
	void  MMHudLockFrame();                             // the HUD lock (MM_Frame.cpp)
	UBOOL MMHudScaled(FLOAT Z);
	DWORD MMHudFlags(DWORD PolyFlags);
	DWORD MMHudTextFlags(DWORD PolyFlags);
	DWORD MMHudTileFlags(DWORD& PolyFlags);             // the shader's crisp or text-edge flag for a HUD draw
	void  MMResPresent();                               // a take with MOVIERES: the finished picture into MMResTex, at the recording size
	ComPtr<ID3D11ShaderResourceView> MMDepthSRV;        // the scene's depth buffer, read (MMD3D11Depth.cpp)
	void  MMDepthPoint();                               // depth maps and the depth view (MM_Capture.cpp, MMD3D11Depth.cpp)
	void  MMCaptureDepth();
	void  MMCaptureDepthCommit();
	MMCap::FDepthParams MMDepthParams();
	UBOOL MMDepthWeapon();
	void  MMDepthView();
	void  MMDepthExit();
	FLOAT CaptureDepthRange;                            // MMD3D11: depth maps' far end by default (MM_Capture.cpp)
	ComPtr<ID3D11Texture2D> MMResTex;                   // a take: the finished picture (MOVIERES: at the recording size)
	ComPtr<ID3D11RenderTargetView> MMResView;
	INT   MMResW = 0, MMResH = 0;
	UBOOL MMResDrawn = 0;                               // this frame's picture is in MMResTex (a take with MOVIERES)
	UBOOL MMBloomWanted();                              // MMD3D11Bloom.cpp
	void  MMBloomScene();
	void  MMBloomExit();
	UBOOL MMHudMeshSeen = 0;
	INT   MMDrawBegin(INT Kind, DWORD PolyFlags, const FTextureInfo* Info = nullptr);   // how a draw is made (MMD3D11Passes.cpp)
	INT   MMDrawMain(INT Kind, DWORD PolyFlags);
	INT   MMHowNow = 1, MMKindNow = 0, MMWireKindNow = 0;   // (MMDRAW_LAYERS: what MMDrawBegin decided)
	DWORD MMFlagsNow = 0;
	void  MMPassesFrame(BYTE* InHitData);
	void  MMPassesCreate();
	void  MMWireColor(const vec4& C);
	void  MMWireColorSend(const vec4& C);
	vec4  MMPreGamma(const FPlane& C);
	ComPtr<ID3D11Buffer> MMWireBuffer;                  // the scene shader's WireColor (b1)
	void  MMPassesFree();
	// the stencil: tags of what drew each pixel (bloom's sources, X-ray), X-ray's marks
	enum { MMST_NONE, MMST_TAG, MMST_TAGBRIGHT, MMST_XMARK, MMST_XMARKHIDE, MMST_XOUT };
	void  MMStencil(INT Mode, INT Ref);
	static UBOOL MMStencilColour(INT Mode) { return Mode != MMST_TAGBRIGHT && Mode != MMST_XMARKHIDE; }
	ID3D11DepthStencilState* MMStencilState(ID3D11DepthStencilState* Base, INT Mode);
	ID3D11BlendState* MMNoColourState();
	void  MMTagBright(UBOOL bOn);
	// What MMDrawBegin says besides 0 (skipped) and 1 (drawn as set):
	//   MMDRAW_TAG    a translucent draw, then again tagging only where it
	//                 is bright, with no colour (MMOpenGL's MMBloomTagPre)
	//   MMDRAW_TWICE  a wireframe mesh filled, then again as lines
	//   MMDRAW_AND    drawn, then Extra (a map polygon's outline collected,
	//                 or a mesh's quads drawn as lines)
	//   MMDRAW_ONLY   only Extra
	// Draw draws again through the caller, as set now (MMDrawRepeat).
	//   MMDRAW_LAYERS the frame's draw as decided (MMHowNow), then the same
	//                 into the layers behind the scenes (MMD3D11Layers.cpp)
	enum { MMDRAW_TAG = 2, MMDRAW_TWICE, MMDRAW_AND, MMDRAW_ONLY, MMDRAW_LAYERS };
	template<class FDraw, class FExtra> void MMDrawOther(INT How, FDraw Draw, FExtra Extra)
	{
		MMDrawRepeat++;
		if (How == MMDRAW_TAG)
		{
			Draw();
			MMTagBright(1);
			Draw();
			MMTagBright(0);
		}
		else if (How == MMDRAW_TWICE)
		{
			Draw();
			MMWireSecond();
			Draw();
		}
		else if (How == MMDRAW_AND)
		{
			Draw();
			Extra();
		}
		else if (How == MMDRAW_ONLY)
			Extra();
		else if (How == MMDRAW_LAYERS)
		{
			const INT Main = MMHowNow, Kind = MMKindNow, WKind = MMWireKindNow;
			const DWORD Flags = MMFlagsNow;
			if (Main == 1)
				Draw();
			else if (Main)
			{
				MMDrawRepeat--;
				MMDrawOther(Main, Draw, Extra);
				MMDrawRepeat++;
			}
			// the matte layer: by the matte's rules
			if (MMMatteBgWant(Kind == 4 ? 1 : Kind, Flags))
			{
				MMMatteBgBegin();
				Draw();
				MMMatteBgEnd();
			}
			// the motion layer: an opaque map surface or triangle list into
			// its batch, anything else drawn (MM_Fill.cpp)
			if (GMMBg[MM_BG_FILL].Now)
			{
				const UBOOL bCanQueue = !(Flags & PF_Masked) && (Kind == 0 ? MMFillFacet != nullptr : (Kind != 2 && GMMFillTriPts != nullptr));
				const INT Fill = MMFillBgBegin(Kind == 0 ? 0 : Kind == 2 ? 2 : Kind == 3 ? 3 : 1, Flags, bCanQueue);
				if (Fill == 2)
				{
					if (Kind == 0)
						MMFillQueueFacet(*MMFillFacet);
					else
						MMFillQueueTris(Flags);
				}
				else if (Fill)
				{
					Draw();
					MMFillBgEnd();
				}
			}
			// the wire layer: as a wireframe frame draws it (MMDrawBegin's)
			if (Kind != 3 && MMWireBgBegin())
			{
				const INT W2 = MMWireDecide(WKind, Flags);
				const UBOOL Quads = GMMWireQuads && WKind != 3;
				if (W2 == 1)
					Draw();
				else if (W2 == 2)
				{
					Draw();
					if (Quads)
						Extra();
					else
					{
						MMWireSecond();
						Draw();
					}
				}
				else if (W2 == 3)
				{
					Draw();
					Extra();
				}
				else if (W2 == 5)
				{
					if (Quads)
						Extra();
					else
						Draw();
				}
				else if (W2 == 6)
					Extra();
				MMWireBgEnd();
			}
		}
		MMDrawRepeat--;
	}
	// MMD3D11Layers.cpp: the layers behind the scenes (MOVIEMATTEBG, MOVIEWIREBG)
	UBOOL MMMatteBgWant(INT Kind, DWORD PolyFlags);     // MM_Matte.cpp
	void  MMMatteBgBegin();
	void  MMMatteBgEnd();
	UBOOL MMWireBgBegin();
	void  MMWireBgEnd();
	UBOOL MMBgBind(INT L);
	// MM_Fill.cpp, shared: the motion layer
	INT   MMFillBgBegin(INT Kind, DWORD PolyFlags, UBOOL bCanQueue);
	void  MMFillQueueFacet(FSurfaceFacet& Facet);
	void  MMFillQueueTris(DWORD PolyFlags);
	void  MMFillFlush();
	void  MMFillHudCopy(INT i);
	void  MMFillBgEnd();
	FSurfaceFacet* MMFillFacet = nullptr;             // the map surface being drawn (DrawComplexSurface)
	void  MMBgUnbind();
	void  MMBgTarget(INT Layer);                        // DrawEntry: the batch's target bound
	void  MMBgClearZ();
	void  MMBgWireFlush();
	void  MMCaptureBg();
	void  MMBgFree();
	// (MMD3D11Fill.cpp, MMD3D11Layers.cpp, MMD3D11Blur.cpp: the motion layer's drawing, with the scene's state)
	friend UBOOL MMFillBindBoth();
	friend void  MMFillDrawQueue(const float* V, INT Floats, const float* Proj);
	friend UBOOL MMFillCopyFrame(INT i, INT& W, INT& H);
	friend UBOOL MMFillClipped();
	friend const float* MMFillProjection();
	friend UBOOL MMGpuFillResolve(const TCHAR* Key, const FMMFillCam& Cur, const FMMFillCam& Prev, const float* Rows, INT NumRows,
		const float* Corners, INT NumTris, FLOAT HudT, INT W, INT H, FLOAT Ratio);
	void  MMFlushIfLocked();                            // what is batched drawn, in a frame (MMD3D11Blur.cpp)
	INT   MMBoundTarget = 0;                            // 0 the scene, 1 + layer
	UBOOL MMTagOn = 0;
	INT   MMDrawRepeat = 0;
	INT   MMTagRefNow = 0;
	UBOOL MMBloomSources();
	UBOOL MMXRayExec(const TCHAR* Cmd, FOutputDevice& Ar);
	// MMOpenGL's MM_Wire.cpp, shared: wireframe frames (MOVIEWIRE)
	INT   MMMeshKind(const FTextureInfo& Info);
	INT   MMWireDecide(INT Kind, DWORD PolyFlags);
	void  MMWireCollect(FSceneNode* Frame, FSurfaceInfo& Surface, FSurfaceFacet& Facet);
	void  MMWireFlush();
	void  MMWireMeshLines(const FSceneNode* Frame, const FTransTexture* Pts, INT NumPts, UBOOL bTriangles, const FTextureInfo* Info = nullptr);
	void  MMWireSecond();
	void  MMWireSet(UBOOL bLine, INT Colour, UBOOL bOffset);   // MMD3D11Passes.cpp
	void  MMWireEnd();
	void  MMWireFrameBegin();
	ComPtr<ID3D11RasterizerState> MMOffsetRaster[2];   // the wireframe's fill, pushed back
	// the wireframe's lines as wide as MMOpenGL's: what is drawn while the
	// lines are on is held here and drawn as bands (MMBandUse)
	std::vector<SceneVertex> MMBandV;
	std::vector<uint32_t> MMBandI;
	UBOOL MMBandHeld = 0, MMBandLines = 0;
	void  MMBandUse(size_t vcount, size_t icount);
	void  MMBand(const SceneVertex& A, const SceneVertex& B, FLOAT W, const vec4& Px, const vec4& Py);
	UBOOL MMInRestore = 0;                              // MMRestoreScenePass's SetSceneNode: not a new scene node
	struct DrawBatchEntry;
	void  MMWireStateSend(const DrawBatchEntry& entry);
	void  MMFullPass(ID3D11DepthStencilState* State, UINT Ref);
	ComPtr<ID3D11ShaderResourceView> MMStencilSRV;      // the scene's stencil, read (MMD3D11Bloom.cpp)
	vec4  MMWireSent = vec4(0.0f);
	vec4  MMGammaNow = vec4(1.0f);                      // the present pass's GammaCorrection this frame
	void Lock(FPlane FlashScale, FPlane FlashFog, FPlane ScreenClear, DWORD RenderLockFlags, BYTE* HitData, INT* HitSize) override;
	void Unlock(UBOOL Blit) override;
	void DrawComplexSurface(FSceneNode* Frame, FSurfaceInfo& Surface, FSurfaceFacet& Facet) override;
	void DrawGouraudPolygon(FSceneNode* Frame, FTextureInfo& Info, FTransTexture** Pts, int NumPts, DWORD PolyFlags, FSpanBuffer* Span) override;
	void DrawTile(FSceneNode* Frame, FTextureInfo& Info, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, class FSpanBuffer* Span, FLOAT Z, FPlane Color, FPlane Fog, DWORD PolyFlags) override;
	void Draw3DLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector OrigP, FVector OrigQ);
	void Draw2DClippedLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector P1, FVector P2);
	void Draw2DLine(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FVector P1, FVector P2) override;
	void Draw2DPoint(FSceneNode* Frame, FPlane Color, DWORD LineFlags, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z) override;
	void ClearZ(FSceneNode* Frame) override;
	void PushHit(const BYTE* Data, INT Count) override;
	void PopHit(INT Count, UBOOL bForce) override;
	void GetStats(TCHAR* Result) override;
	void ReadPixels(FColor* Pixels) override;
	void EndFlash() override;
	void SetSceneNode(FSceneNode* Frame) override;
	void PrecacheTexture(FTextureInfo& Info, DWORD PolyFlags) override;
	void DrawStats(FSceneNode* Frame) override;

	void SetHitLocation();

#if defined(OLDUNREAL469SDK)
	// URenderDeviceOldUnreal469 extensions
	void DrawGouraudTriangles(const FSceneNode* Frame, const FTextureInfo& Info, FTransTexture* const Pts, INT NumPts, DWORD PolyFlags, DWORD DataFlags, FSpanBuffer* Span) override;
	UBOOL SupportsTextureFormat(ETextureFormat Format) override;
	void UpdateTextureRect(FTextureInfo& Info, INT U, INT V, INT UL, INT VL) override;
	void DrawTileList(const FSceneNode* Frame, const FTextureInfo& Info, const FTileRect* Tiles, INT NumTiles, FSpanBuffer* Span, FLOAT Z, FPlane Color, FPlane Fog, DWORD PolyFlags) override;
#endif

	void SetDebugName(ID3D11Device* obj, const char* name);
	void SetDebugName(ID3D11DeviceChild* obj, const char* name);

	int InterfacePadding[64]; // For allowing URenderDeviceOldUnreal469 interface to add things

	HWND WindowHandle = 0;
	ComPtr<ID3D11Device> Device;
	D3D_FEATURE_LEVEL FeatureLevel = {};
	ComPtr<ID3D11DeviceContext> Context;
	ComPtr<IDXGISwapChain> SwapChain;
	ComPtr<IDXGISwapChain1> SwapChain1;
	ComPtr<ID3D11Debug> DebugLayer;
	ComPtr<ID3D11InfoQueue> InfoQueue;
	ComPtr<ID3D11Texture2D> BackBuffer;
	ComPtr<ID3D11RenderTargetView> BackBufferView;
	bool DxgiSwapChainAllowTearing = false;
	int BufferCount = 2;
	std::set<std::string> SeenDebugMessages;
	int TotalSeenDebugMessages = 0;


	struct
	{
		ComPtr<ID3D11Texture2D> ColorBuffer;
		ComPtr<ID3D11Texture2D> HitBuffer;
		ComPtr<ID3D11Texture2D> DepthBuffer;
		ComPtr<ID3D11Texture2D> PPImage[2];
		ComPtr<ID3D11Texture2D> PPHitBuffer;
		ComPtr<ID3D11Texture2D> StagingHitBuffer;
		ComPtr<ID3D11RenderTargetView> ColorBufferView;
		ComPtr<ID3D11RenderTargetView> HitBufferView;
		ComPtr<ID3D11DepthStencilView> DepthBufferView;
		ComPtr<ID3D11RenderTargetView> PPHitBufferView;
		ComPtr<ID3D11RenderTargetView> PPImageView[2];
		ComPtr<ID3D11ShaderResourceView> HitBufferShaderView;
		ComPtr<ID3D11ShaderResourceView> PPImageShaderView[2];
		int Width = 0;
		int Height = 0;
		int Multisample = 0;
	} SceneBuffers;

	struct ScenePipelineState
	{
		D3D11_PRIMITIVE_TOPOLOGY PrimitiveTopology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		ID3D11PixelShader* PixelShader = nullptr;
		ComPtr<ID3D11BlendState> BlendState;
		ComPtr<ID3D11DepthStencilState> DepthStencilState;
		float MinDepth = 0.1f;
		float MaxDepth = 1.0f;
	};

	struct
	{
		ComPtr<ID3D11VertexShader> VertexShader;
		ComPtr<ID3D11InputLayout> InputLayout;
		ComPtr<ID3D11Buffer> VertexBuffer;
		ComPtr<ID3D11Buffer> IndexBuffer;
		ComPtr<ID3D11Buffer> ConstantBuffer;
		ComPtr<ID3D11RasterizerState> RasterizerState[2];
		ComPtr<ID3D11PixelShader> PixelShader;
		ComPtr<ID3D11PixelShader> PixelShaderAlphaTest;
		ComPtr<ID3D11SamplerState> Samplers[16];
		ScenePipelineState Pipelines[32];
		ScenePipelineState LinePipeline[2];
		ScenePipelineState PointPipeline[2];
		FLOAT LODBias = 0.0f;
	} ScenePass;

	static const int SceneVertexBufferSize = 16 * 1024;
	static const int SceneIndexBufferSize = 32 * 1024;

	struct DrawBatchEntry
	{
		size_t SceneIndexStart = 0;
		size_t SceneIndexEnd = 0;
		ScenePipelineState* Pipeline = nullptr;
		CachedTexture* Tex = nullptr;
		CachedTexture* Lightmap = nullptr;
		CachedTexture* Detailtex = nullptr;
		CachedTexture* Macrotex = nullptr;
		CachedTexture* Fogmap = nullptr; // MMD3D11: own slot, so detail textures stay on fogged surfaces
		vec4 WireColor = vec4(0.0f);     // MMD3D11: the scene shader's flat colour (MMD3D11Passes.cpp)
		uint8_t MMStencilMode = 0;       // MMD3D11: the stencil's use (MMST_..., MMD3D11Passes.cpp)
		uint8_t MMStencilRef = 0;
		uint8_t MMLine = 0;              // MMD3D11: the wireframe's lines (MMWireSet)
		uint8_t MMOffset = 0;            // MMD3D11: the wireframe's fill, pushed back
		uint8_t MMLayer = 0;             // MMD3D11: 0 the scene, 1 + a layer behind the scenes (MMD3D11Layers.cpp)
		uint32_t TexSamplerMode = 0;
		uint32_t DetailtexSamplerMode = 0;
		uint32_t MacrotexSamplerMode = 0;
	} Batch;
	std::vector<DrawBatchEntry> QueuedBatches;
	CachedTexture* nulltex = nullptr;

	SceneVertex* SceneVertices = nullptr;
	size_t SceneVertexPos = 0;

	uint32_t* SceneIndexes = nullptr;
	size_t SceneIndexPos = 0;

	struct
	{
		ComPtr<ID3D11VertexShader> PPStep;
		ComPtr<ID3D11InputLayout> PPStepLayout;
		ComPtr<ID3D11Buffer> PPStepVertexBuffer;
		ComPtr<ID3D11PixelShader> HitResolve;
		ComPtr<ID3D11PixelShader> Present[2];
		ComPtr<ID3D11Buffer> PresentConstantBuffer;
		ComPtr<ID3D11BlendState> BlendState;
		ComPtr<ID3D11DepthStencilState> DepthStencilState;
		ComPtr<ID3D11RasterizerState> RasterizerState;
	} PresentPass;


	std::unique_ptr<TextureManager> Textures;
	std::unique_ptr<UploadManager> Uploads;

	// Configuration.
	INT SwapInterval;
	FLOAT GammaOffset;
	FLOAT GammaOffsetRed;
	FLOAT GammaOffsetGreen;
	FLOAT GammaOffsetBlue;
#if !defined(OLDUNREAL469SDK)
	BITFIELD OccludeLines;
#endif
	FLOAT LODBias;
	BYTE AntiAliasingMode;
	INT NumAASamples;
	BYTE GammaMode;
	INT DetailMax;
	INT MaxAnisotropy;
	BITFIELD OneXBlending;
	FLOAT PawnBrightness;
	INT MeshDetail;
	FLOAT FrameLimit;               // MMD3D11: paced frame limiter, frames per second, 0 off (MM_Time.cpp)
	INT TexturesFollowGameSpeed;    // MMD3D11: animated textures follow game speed outside takes too (MM_Time.cpp)
	BITFIELD ScreenFlashes;         // MMD3D11: the view's flashes and zone colour over the world (EndFlash), as MMOpenGL
	BITFIELD DemoPauseMouse;        // MMD3D11: in a window, the mouse stays with a paused demo (MM_Time.cpp)
	BITFIELD NoteOn;                // MMD3D11: the notes on the window (MM_Note.cpp), set by UTMovieMaker
	FLOAT NoteScale, NoteTop;
	FLOAT GradeExposure, GradeContrast, GradeSaturation, GradeVibrance, GradeTemperature, GradeTint;   // MMD3D11: colour grade (MM_Grade.cpp)
	FLOAT GradeFilterR, GradeFilterG, GradeFilterB;
	// MMD3D11: MMOpenGL's bloom settings (MMD3D11Bloom.cpp)
	INT BloomOn, BloomBlend, Bloom2Blend, Bloom3Blend, BloomSource, Bloom2Source, Bloom3Source, Bloom1On, Bloom2On, Bloom3On;
	FLOAT BloomIntensity, BloomThreshold, BloomSoftness, BloomRadius, BloomAnamorphic, BloomRolloff, BloomTintR, BloomTintG, BloomTintB;
	FLOAT Bloom2Intensity, Bloom2Threshold, Bloom2Softness, Bloom2Radius, Bloom2Anamorphic, Bloom2TintR, Bloom2TintG, Bloom2TintB;
	FLOAT Bloom3Intensity, Bloom3Threshold, Bloom3Softness, Bloom3Radius, Bloom3Anamorphic, Bloom3TintR, Bloom3TintG, Bloom3TintB;
	// MMD3D11: MMOpenGL's capture settings (MM_Capture.cpp), set by UTMovieMaker
	FStringNoInit CapturePath;      // takes go to CapturePath\CaptureN
	FStringNoInit LiveOptions;      // MOVIEREC's and MOVIELIVE's options
	FStringNoInit DemoRecordCommand;   // MOVIEREC while a demo plays
	BYTE CaptureFormat;             // MMCap::EFormat
	INT CaptureQuality;             // JPG quality 1-100
	INT CaptureThreads;             // encoder threads, 0 = cores - 1
	INT CaptureQueue;               // frames queued before MOVIESHOT blocks
	INT CaptureMinFreeMB;           // stop the take below this much free disk
	INT RefreshRate;
	BITFIELD GammaCorrectScreenshots;
	BITFIELD UseDebugLayer;

	struct
	{
		int ComplexSurfaces = 0;
		int GouraudPolygons = 0;
		int Tiles = 0;
		int DrawCalls = 0;
		int Uploads = 0;
		int RectUploads = 0;
		int BuffersUsed = 0;
	} Stats;

	struct
	{
		CycleTimer DrawBatches;
		CycleTimer DrawComplexSurface;
		CycleTimer DrawGouraudPolygon;
		CycleTimer DrawTile;
		CycleTimer DrawGouraudTriangles;
		CycleTimer TextureUpload;
		CycleTimer TextureCache;
	} Timers;

	CycleTimer* ActiveTimer = nullptr;

private:
	struct ComplexSurfaceInfo
	{
		FSurfaceFacet* facet;
		CachedTexture* tex;
		CachedTexture* lightmap;
		CachedTexture* macrotex;
		CachedTexture* detailtex;
		CachedTexture* fogmap;
		bool fogAtLightmapUV; // MMD3D11: the fog map is mapped as the lightmap (uses its UVs)
		vec4* editorcolor;
		// U,V pairs for tex, lightmap, macrotex, detail/fogmap. Taken from each layer's FTextureInfo:
		// layers sharing a CacheID share one CachedTexture, whose Pan/Mult only hold the last lookup.
		float pan[8];
		float mult[8];
	};
	void DrawComplexSurfaceFaces(const ComplexSurfaceInfo& info);

	void ReleaseSwapChainResources();
	bool UpdateSwapChain();
	void ResizeSceneBuffers(int width, int height, int multisample);
	void ClearTextureCache();

	void CreatePresentPass();
	void CreateScenePass();
	void ReleaseScenePass();
	void ReleasePresentPass();

	void CreateSceneSamplers();
	void ReleaseSceneSamplers();
	void UpdateLODBias();

	void ReleaseSceneBuffers();


	void SetPipeline(ScenePipelineState* pipeline);
	void SetPipeline(DWORD polyflags);
	void SetDescriptorSet(DWORD polyflags, CachedTexture* tex = nullptr, bool clamp = false);
	void SetDescriptorSet(DWORD polyflags, const ComplexSurfaceInfo& info);

	void AddDrawBatch();
	void DrawBatches(bool nextBuffer = false);
	void DrawEntry(const DrawBatchEntry& entry);

	void PrintDebugLayerMessages();

	struct VertexReserveInfo
	{
		SceneVertex* vptr;
		uint32_t* iptr;
		uint32_t vpos;
	};

	VertexReserveInfo ReserveVertices(size_t vcount, size_t icount)
	{
		// MMD3D11: a wireframe's lines, held to be drawn as bands (MMD3D11Passes.cpp)
		if (Batch.MMLine)
		{
			MMBandV.resize(vcount);
			MMBandI.resize(icount);
			MMBandHeld = 1;
			return { MMBandV.data(), MMBandI.data(), 0 };
		}
		return ReserveVerticesRaw(vcount, icount);
	}

	VertexReserveInfo ReserveVerticesRaw(size_t vcount, size_t icount)
	{
		if (!SceneVertices || !SceneIndexes)
			return { nullptr, nullptr, 0 };

		// If buffers are full, flush and wait for room.
		if (SceneVertexPos + vcount > (size_t)SceneVertexBufferSize || SceneIndexPos + icount > (size_t)SceneIndexBufferSize)
		{
			// If the request is larger than our buffers we can't draw this.
			if (vcount > (size_t)SceneVertexBufferSize || icount > (size_t)SceneIndexBufferSize)
				return { nullptr, nullptr, 0 };

			DrawBatches(true);
		}

		return { SceneVertices + SceneVertexPos, SceneIndexes + SceneIndexPos, (uint32_t)SceneVertexPos };
	}

	void UseVertices(size_t vcount, size_t icount)
	{
		if (MMBandHeld)
		{
			MMBandUse(vcount, icount);
			return;
		}
		SceneVertexPos += vcount;
		SceneIndexPos += icount;
	}

	int GetSettingsMultisample();

	ScenePipelineState* GetPipeline(DWORD PolyFlags);

	void CreateVertexShader(ComPtr<ID3D11VertexShader>& outShader, const std::string& shaderName, ComPtr<ID3D11InputLayout>& outInputLayout, const std::string& inputLayoutName, const std::vector<D3D11_INPUT_ELEMENT_DESC>& elements, const std::string& filename, const std::vector<std::string> defines = {});
	void CreatePixelShader(ComPtr<ID3D11PixelShader>& outShader, const std::string& shaderName, const std::string& filename, const std::vector<std::string> defines = {});
	std::vector<uint8_t> CompileHlsl(const std::string& filename, const std::string& shadertype, const std::vector<std::string> defines = {});

	vec4 ApplyInverseGamma(vec4 color);

	PresentPushConstants GetPresentPushConstants();

	bool VerticesMapped() const { return SceneVertices && SceneIndexes; }
	void MapVertices(bool nextBuffer);
	void UnmapVertices();

	UBOOL UsePrecache;
	FPlane FlashScale;
	FPlane FlashFog;
	FSceneNode* CurrentFrame = nullptr;
	float Aspect;
	float RProjZ;
	float RFX2;
	float RFY2;
	ScenePushConstants SceneConstants = {};
	D3D11_VIEWPORT SceneViewport = {};
	bool DepthCuedActive = false;

	struct HitQuery
	{
		INT Start = 0;
		INT Count = 0;
	};

	BYTE* HitData = nullptr;
	INT* HitSize = nullptr;
	std::vector<BYTE> HitQueryStack;
	std::vector<HitQuery> HitQueries;
	std::vector<BYTE> HitBuffer;

	int ForceHitIndex = -1;
	HitQuery ForceHit;

	bool IsLocked = false;

	struct
	{
		int Width = 0;
		int Height = 0;
	} DesktopResolution;

	bool InSetResCall = false;
	UBOOL CurrentFullscreen = 0;
	int CurrentSizeX = 0;
	int CurrentSizeY = 0;

	struct DestructorLog
	{
		~DestructorLog() { debugf(TEXT("MMD3D11: destroying instance")); }
	} logDestruction;
};

inline void ThrowIfFailed(HRESULT result, const char* msg) { if (FAILED(result)) throw std::runtime_error(msg); }

inline float GetUMult(const FTextureInfo& Info) { return 1.0f / (Info.UScale * Info.USize); }
inline float GetVMult(const FTextureInfo& Info) { return 1.0f / (Info.VScale * Info.VSize); }

inline void UMMD3D11RenderDevice::SetPipeline(ScenePipelineState* pipeline)
{
	if (pipeline != Batch.Pipeline)
	{
		AddDrawBatch();
		Batch.Pipeline = pipeline;
	}
}

inline void UMMD3D11RenderDevice::SetPipeline(DWORD PolyFlags)
{
	auto pipeline = GetPipeline(PolyFlags);
	if (pipeline != Batch.Pipeline)
	{
		AddDrawBatch();
		Batch.Pipeline = pipeline;
	}
}

inline void UMMD3D11RenderDevice::SetDescriptorSet(DWORD PolyFlags, CachedTexture* tex, bool clamp)
{
	if (!tex) tex = nulltex;

	uint32_t samplermode = 0;
	if (PolyFlags & PF_NoSmooth) samplermode |= 1;
	if (clamp) samplermode |= 2;
	samplermode |= (tex->DummyMipmapCount << 2);

	if (Batch.Tex != tex || Batch.TexSamplerMode != samplermode || Batch.Lightmap != nulltex || Batch.Fogmap != nulltex || Batch.Detailtex != nulltex || Batch.DetailtexSamplerMode != 0 || Batch.Macrotex != nulltex || Batch.MacrotexSamplerMode != 0)
	{
		AddDrawBatch();
		Batch.Tex = tex;
		Batch.Lightmap = nulltex;
		Batch.Detailtex = nulltex;
		Batch.Macrotex = nulltex;
		Batch.Fogmap = nulltex;
		Batch.TexSamplerMode = samplermode;
		Batch.DetailtexSamplerMode = 0;
		Batch.MacrotexSamplerMode = 0;
	}
}

inline void UMMD3D11RenderDevice::SetDescriptorSet(DWORD PolyFlags, const ComplexSurfaceInfo& info)
{
	uint32_t samplermode = 0;
	if (PolyFlags & PF_NoSmooth) samplermode |= 1;
	samplermode |= (info.tex->DummyMipmapCount << 2);

	int detailsamplermode = info.detailtex->DummyMipmapCount << 2;
	int macrosamplermode = info.macrotex->DummyMipmapCount << 2;

	if (Batch.Tex != info.tex || Batch.TexSamplerMode != samplermode || Batch.Lightmap != info.lightmap || Batch.Fogmap != info.fogmap || Batch.Detailtex != info.detailtex || Batch.DetailtexSamplerMode != detailsamplermode || Batch.Macrotex != info.macrotex || Batch.MacrotexSamplerMode != macrosamplermode)
	{
		AddDrawBatch();
		Batch.Tex = info.tex;
		Batch.Lightmap = info.lightmap;
		Batch.Detailtex = info.detailtex;
		Batch.Macrotex = info.macrotex;
		Batch.Fogmap = info.fogmap;
		Batch.TexSamplerMode = samplermode;
		Batch.DetailtexSamplerMode = detailsamplermode;
		Batch.MacrotexSamplerMode = macrosamplermode;
	}
}

inline DWORD ApplyPrecedenceRules(DWORD PolyFlags)
{
	// Adjust PolyFlags according to Unreal's precedence rules.
	if (!(PolyFlags & (PF_Translucent | PF_Modulated)))
		PolyFlags |= PF_Occlude;
	else if (PolyFlags & PF_Translucent)
		PolyFlags &= ~PF_Masked;
	return PolyFlags;
}
