
#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include "CachedTexture.h"
#include "UTF16.h"
#include "FileResource.h"
#include "halffloat.h"

#ifdef USE_SSE2
// Unfortunately this code is slower than what the compiler generates on its own ;(
//#undef USE_SSE2
#endif

IMPLEMENT_CLASS(UMMD3D11RenderDevice);

#include <initguid.h>
DEFINE_GUID(WKPDID_D3DDebugObjectName, 0x429b8c22, 0x9188, 0x4b0c, 0x87, 0x42, 0xac, 0xb0, 0xbf, 0x85, 0xc2, 0x00);

UMMD3D11RenderDevice::UMMD3D11RenderDevice()
{
}

void UMMD3D11RenderDevice::StaticConstructor()
{
	guard(UMMD3D11RenderDevice::StaticConstructor);

	SpanBased = 0;
	FullscreenOnly = 0;
	SupportsFogMaps = 1;
	SupportsDistanceFog = 0;
	SupportsTC = 1;
	SupportsLazyTextures = 0;
	PrefersDeferredLoad = 0;
	SwapInterval = 1;
	AntiAliasingMode = 0;
	NumAASamples = 4;
	UsePrecache = 1;
	Coronas = 1;
	ShinySurfaces = 1;
#if !defined(UNREALGOLD)
	DetailTextures = 1;
	DetailMax = 1;
	MaxAnisotropy = 16;
#endif
	HighDetailActors = 1;
	VolumetricLighting = 1;

#if defined(OLDUNREAL469SDK)
	UseLightmapAtlas = 0; // Note: do not turn this on. It does not work and generates broken fogmaps.
	SupportsUpdateTextureRect = 1;
	SupportsDrawTileList = 1;
	MaxTextureSize = 4096;
	NeedsMaskedFonts = 0;
	DescFlags |= RDDESCF_Certified;
#endif

	GammaMode = 2;        // MMD3D11: Balanced, as MMOpenGL
	GammaOffset = 0.25f; // MMD3D11: MMOpenGL's default
	GammaOffsetRed = 0.0f;
	GammaOffsetGreen = 0.0f;
	GammaOffsetBlue = 0.0f;

#if !defined(OLDUNREAL469SDK)
	OccludeLines = 0;
#endif
	LODBias = 0.0f;
	OneXBlending = 0;
	PawnBrightness = 1.0f;
	MeshDetail = 0;
	FrameLimit = 0.0f;
	TexturesFollowGameSpeed = 1;
	ScreenFlashes = 0;
	DemoPauseMouse = 1;
	NoteOn = 1;
	NoteScale = 0.75f;
	NoteTop = 5.0f;
	BloomOn = 0;
	BloomBlend = 0;
	Bloom2Blend = 0;
	Bloom3Blend = 0;
	BloomSource = 0;
	Bloom2Source = 2;
	Bloom3Source = 3;
	Bloom1On = 1;
	Bloom2On = 0;
	Bloom3On = 0;
	BloomIntensity = 1.0f;
	BloomThreshold = 0.9f;
	BloomSoftness = 0.2f;
	BloomRadius = 0.4f;
	BloomAnamorphic = 0.0f;
	BloomRolloff = 0.0f;
	BloomTintR = 255.0f;
	BloomTintG = 255.0f;
	BloomTintB = 255.0f;
	Bloom2Intensity = 0.6f;
	Bloom2Threshold = 0.85f;
	Bloom2Softness = 0.15f;
	Bloom2Radius = 0.4f;
	Bloom2Anamorphic = 0.0f;
	Bloom2TintR = 255.0f;
	Bloom2TintG = 255.0f;
	Bloom2TintB = 255.0f;
	Bloom3Intensity = 0.8f;
	Bloom3Threshold = 0.95f;
	Bloom3Softness = 0.25f;
	Bloom3Radius = 0.35f;
	Bloom3Anamorphic = 0.0f;
	Bloom3TintR = 255.0f;
	Bloom3TintG = 255.0f;
	Bloom3TintB = 255.0f;
	GradeExposure = 0.0f;
	GradeContrast = 1.0f;
	GradeSaturation = 1.0f;
	GradeVibrance = 0.0f;
	GradeTemperature = 0.0f;
	GradeTint = 0.0f;
	GradeFilterR = GradeFilterG = GradeFilterB = 255.0f;
	CaptureFormat = 0;
	CaptureQuality = 92;
	CaptureThreads = 0;
	CaptureQueue = 24;
	CaptureMinFreeMB = 1024;
	CaptureDepthRange = 4096.0f;
	RefreshRate = 0;

	GammaCorrectScreenshots = 1;
	UseDebugLayer = 0;

	// MMD3D11: no UseLightmapAtlas setting (it stays off, see above)

	// MMD3D11: MMOpenGL's SwapInterval (0 = off, n = every n refreshes, up to 4)
	new(GetClass(), TEXT("SwapInterval"), RF_Public) UIntProperty(CPP_PROPERTY(SwapInterval), TEXT("Display"), CPF_Config);
	// MMD3D11: MMOpenGL's DetailMax (detail texture layers, 1-3) and
	// MaxAnisotropy (texture filtering, 1-16)
	new(GetClass(), TEXT("DetailMax"), RF_Public) UIntProperty(CPP_PROPERTY(DetailMax), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("MaxAnisotropy"), RF_Public) UIntProperty(CPP_PROPERTY(MaxAnisotropy), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("UsePrecache"), RF_Public) UBoolProperty(CPP_PROPERTY(UsePrecache), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GammaCorrectScreenshots"), RF_Public) UBoolProperty(CPP_PROPERTY(GammaCorrectScreenshots), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("UseDebugLayer"), RF_Public) UBoolProperty(CPP_PROPERTY(UseDebugLayer), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GammaOffset"), RF_Public) UFloatProperty(CPP_PROPERTY(GammaOffset), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GammaOffsetRed"), RF_Public) UFloatProperty(CPP_PROPERTY(GammaOffsetRed), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GammaOffsetGreen"), RF_Public) UFloatProperty(CPP_PROPERTY(GammaOffsetGreen), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GammaOffsetBlue"), RF_Public) UFloatProperty(CPP_PROPERTY(GammaOffsetBlue), TEXT("Display"), CPF_Config);
#if !defined(OLDUNREAL469SDK)
	new(GetClass(), TEXT("OccludeLines"), RF_Public) UBoolProperty(CPP_PROPERTY(OccludeLines), TEXT("Display"), CPF_Config);
#endif
	new(GetClass(), TEXT("LODBias"), RF_Public) UFloatProperty(CPP_PROPERTY(LODBias), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("RefreshRate"), RF_Public) UIntProperty(CPP_PROPERTY(RefreshRate), TEXT("Display"), CPF_Config);

	// as MMOpenGL's (AntiAliasingMode, NumAASamples), so the mod sets both
	// the same way; MMOpenGL's CMAA2 is not here
	UEnum* AntiAliasingModes = new(GetClass(), TEXT("AntiAliasingModes"))UEnum(nullptr);
	new(AntiAliasingModes->Names)FName(TEXT("Disabled"));
	new(AntiAliasingModes->Names)FName(TEXT("MSAA"));
	new(GetClass(), TEXT("AntiAliasingMode"), RF_Public) UByteProperty(CPP_PROPERTY(AntiAliasingMode), TEXT("Display"), CPF_Config, AntiAliasingModes);
	new(GetClass(), TEXT("NumAASamples"), RF_Public) UIntProperty(CPP_PROPERTY(NumAASamples), TEXT("Display"), CPF_Config);

	// MMD3D11: MMOpenGL's gamma modes (D3D9 = Competitive, XOpenGL = OpenGL,
	// and Balanced between them; see GetPresentPushConstants)
	UEnum* GammaModes = new(GetClass(), TEXT("GammaModes"))UEnum(nullptr);
	new(GammaModes->Names)FName(TEXT("Competitive"));
	new(GammaModes->Names)FName(TEXT("OpenGL"));
	new(GammaModes->Names)FName(TEXT("Balanced"));
	new(GetClass(), TEXT("GammaMode"), RF_Public) UByteProperty(CPP_PROPERTY(GammaMode), TEXT("Display"), CPF_Config, GammaModes);

	// MMD3D11: MMOpenGL's OneXBlending (lightmaps at 1x), PawnBrightness
	// (Brighter Pawns, 1-3) and MeshDetail (0-2) replace D3D11Drv's LightMode
	new(GetClass(), TEXT("OneXBlending"), RF_Public) UBoolProperty(CPP_PROPERTY(OneXBlending), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("PawnBrightness"), RF_Public) UFloatProperty(CPP_PROPERTY(PawnBrightness), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("MeshDetail"), RF_Public) UIntProperty(CPP_PROPERTY(MeshDetail), TEXT("Display"), CPF_Config);
	// MMD3D11: MMOpenGL's FrameLimit and TexturesFollowGameSpeed (MM_Time.cpp)
	new(GetClass(), TEXT("FrameLimit"), RF_Public) UFloatProperty(CPP_PROPERTY(FrameLimit), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("TexturesFollowGameSpeed"), RF_Public) UIntProperty(CPP_PROPERTY(TexturesFollowGameSpeed), TEXT("Display"), CPF_Config);

	// MMD3D11: MMOpenGL's ScreenFlashes, DemoPauseMouse and colour grade
	new(GetClass(), TEXT("ScreenFlashes"), RF_Public) UBoolProperty(CPP_PROPERTY(ScreenFlashes), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("DemoPauseMouse"), RF_Public) UBoolProperty(CPP_PROPERTY(DemoPauseMouse), TEXT("Display"), CPF_Config);
	// MMD3D11: MMOpenGL's bloom (MMD3D11Bloom.cpp)
	new(GetClass(), TEXT("BloomOn"), RF_Public) UIntProperty(CPP_PROPERTY(BloomOn), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomBlend"), RF_Public) UIntProperty(CPP_PROPERTY(BloomBlend), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Blend"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom2Blend), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Blend"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom3Blend), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomSource"), RF_Public) UIntProperty(CPP_PROPERTY(BloomSource), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Source"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom2Source), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Source"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom3Source), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom1On"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom1On), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2On"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom2On), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3On"), RF_Public) UIntProperty(CPP_PROPERTY(Bloom3On), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomIntensity"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomIntensity), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomThreshold"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomThreshold), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomSoftness"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomSoftness), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomRadius"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomRadius), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomAnamorphic"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomAnamorphic), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomRolloff"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomRolloff), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomTintR"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomTintR), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomTintG"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomTintG), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("BloomTintB"), RF_Public) UFloatProperty(CPP_PROPERTY(BloomTintB), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Intensity"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2Intensity), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Threshold"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2Threshold), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Softness"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2Softness), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Radius"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2Radius), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2Anamorphic"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2Anamorphic), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2TintR"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2TintR), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2TintG"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2TintG), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom2TintB"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom2TintB), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Intensity"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3Intensity), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Threshold"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3Threshold), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Softness"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3Softness), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Radius"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3Radius), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3Anamorphic"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3Anamorphic), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3TintR"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3TintR), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3TintG"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3TintG), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("Bloom3TintB"), RF_Public) UFloatProperty(CPP_PROPERTY(Bloom3TintB), TEXT("Display"), CPF_Config);
	// MMD3D11: the notes (MM_Note.cpp), set by UTMovieMaker
	new(GetClass(), TEXT("NoteOn"), RF_Public) UBoolProperty(CPP_PROPERTY(NoteOn), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("NoteScale"), RF_Public) UFloatProperty(CPP_PROPERTY(NoteScale), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("NoteTop"), RF_Public) UFloatProperty(CPP_PROPERTY(NoteTop), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeExposure"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeExposure), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeContrast"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeContrast), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeSaturation"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeSaturation), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeVibrance"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeVibrance), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeTemperature"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeTemperature), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeTint"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeTint), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeFilterR"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeFilterR), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeFilterG"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeFilterG), TEXT("Display"), CPF_Config);
	new(GetClass(), TEXT("GradeFilterB"), RF_Public) UFloatProperty(CPP_PROPERTY(GradeFilterB), TEXT("Display"), CPF_Config);

	// MMD3D11: MMOpenGL's capture settings (MM_Capture.cpp), set by UTMovieMaker
	CapturePath = TEXT("..\\MovieRecording");
	new(GetClass(), TEXT("CapturePath"), RF_Public) UStrProperty(CPP_PROPERTY(CapturePath), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("LiveOptions"), RF_Public) UStrProperty(CPP_PROPERTY(LiveOptions), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("DemoRecordCommand"), RF_Public) UStrProperty(CPP_PROPERTY(DemoRecordCommand), TEXT("Options"), CPF_Config);
	{
		static const TCHAR* Formats[] = { TEXT("PNG"), TEXT("QOI"), TEXT("JPG"), TEXT("TGA"), TEXT("BMP"), TEXT("MagicYUV"), TEXT("UTVideo"),
			TEXT("FFV1"), TEXT("ProRes"), TEXT("DNxHR"), TEXT("H264_NVENC"), TEXT("HEVC_NVENC"), TEXT("AV1_NVENC"), TEXT("MPEG4"),
			TEXT("H264_MF"), TEXT("HEVC_MF"), TEXT("H264_AMF"), TEXT("HEVC_AMF"), TEXT("AV1_AMF") };
		UEnum* CaptureFormats = new(GetClass(), TEXT("CaptureFormat")) UEnum(nullptr);
		for (INT i = 0; i < ARRAY_COUNT(Formats); i++)
			new(CaptureFormats->Names) FName(Formats[i]);
		new(GetClass(), TEXT("CaptureFormat"), RF_Public) UByteProperty(CPP_PROPERTY(CaptureFormat), TEXT("Options"), CPF_Config, CaptureFormats);
	}
	new(GetClass(), TEXT("CaptureQuality"), RF_Public) UIntProperty(CPP_PROPERTY(CaptureQuality), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("CaptureThreads"), RF_Public) UIntProperty(CPP_PROPERTY(CaptureThreads), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("CaptureQueue"), RF_Public) UIntProperty(CPP_PROPERTY(CaptureQueue), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("CaptureMinFreeMB"), RF_Public) UIntProperty(CPP_PROPERTY(CaptureMinFreeMB), TEXT("Options"), CPF_Config);
	new(GetClass(), TEXT("CaptureDepthRange"), RF_Public) UFloatProperty(CPP_PROPERTY(CaptureDepthRange), TEXT("Options"), CPF_Config);

	unguard;
}

int UMMD3D11RenderDevice::GetSettingsMultisample()
{
	if (AntiAliasingMode != 1 || !Device)
		return 0;
	// NumAASamples as a power of two (2-16), down to what the card makes
	// for every scene target
	static INT AskedFor = -1, Got = 0;
	if (NumAASamples == AskedFor)
		return Got;
	AskedFor = NumAASamples;
	INT N = 2;
	while (N < 16 && N * 2 <= NumAASamples)
		N *= 2;
	static const DXGI_FORMAT Formats[] = { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R24G8_TYPELESS };
	for (; N > 1; N /= 2)
	{
		UBOOL bAll = 1;
		for (INT i = 0; i < 3 && bAll; i++)
		{
			UINT Levels = 0;
			bAll = SUCCEEDED(Device->CheckMultisampleQualityLevels(Formats[i], N, &Levels)) && Levels > 0;
		}
		if (bAll)
			break;
	}
	Got = N > 1 ? N : 0;
	return Got;
}

UBOOL UMMD3D11RenderDevice::Init(UViewport* InViewport, INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen)
{
	guard(UMMD3D11RenderDevice::Init);

	Viewport = InViewport;
	GMMD3D11 = this;   // MMD3D11: for the frames read back (MMD3D11Capture.cpp)
	BufferCount = SwapInterval != 0 ? 2 : 3;

	HDC screenDC = GetDC(0);
	DesktopResolution.Width = GetDeviceCaps(screenDC, HORZRES);
	DesktopResolution.Height = GetDeviceCaps(screenDC, VERTRES);
	ReleaseDC(0, screenDC);

	try
	{
		std::vector<D3D_FEATURE_LEVEL> featurelevels =
		{
			D3D_FEATURE_LEVEL_11_1,
			D3D_FEATURE_LEVEL_11_0,
			D3D_FEATURE_LEVEL_10_1,
			D3D_FEATURE_LEVEL_10_0
		};

		UINT deviceFlags = D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_BGRA_SUPPORT;
		if (UseDebugLayer)
			deviceFlags |= D3D11_CREATE_DEVICE_DEBUG;

		// First try use a more recent way of creating the device and swap chain
		HRESULT result = D3D11CreateDevice(
			nullptr,
			D3D_DRIVER_TYPE_HARDWARE,
			0,
			deviceFlags,
			featurelevels.data(), (UINT)featurelevels.size(),
			D3D11_SDK_VERSION,
			Device.TypedInitPtr(),
			&FeatureLevel,
			Context.TypedInitPtr());
		if (FAILED(result))
			debugf(TEXT("MMD3D11: Could not create a modern D3D11 device"));

		// Wonderful API you got here, Microsoft. Good job.
		ComPtr<IDXGIDevice2> dxgiDevice;
		ComPtr<IDXGIAdapter> dxgiAdapter;
		ComPtr<IDXGIFactory2> dxgiFactory;

		if (SUCCEEDED(result))
			result = Device->QueryInterface(dxgiDevice.GetIID(), dxgiDevice.InitPtr());
		else
			debugf(TEXT("MMD3D11: Could not get IDXGIDevice2 interface for the D3D11 device"));

		if (SUCCEEDED(result))
			result = dxgiDevice->GetParent(dxgiAdapter.GetIID(), dxgiAdapter.InitPtr());
		else
			debugf(TEXT("MMD3D11: Could not get IDXGIAdapter interface for the D3D11 device"));

		if (SUCCEEDED(result))
			result = dxgiAdapter->GetParent(dxgiFactory.GetIID(), dxgiFactory.InitPtr());
		else
			debugf(TEXT("MMD3D11: Could not get IDXGIFactory2 interface for the D3D11 device"));

		if (SUCCEEDED(result))
		{
			ComPtr<IDXGIFactory5> dxgiFactory5;
			result = dxgiFactory->QueryInterface(dxgiFactory5.GetIID(), dxgiFactory5.InitPtr());
			if (SUCCEEDED(result))
			{
				INT support = 0;
				result = dxgiFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &support, sizeof(INT));
				if (SUCCEEDED(result))
				{
					DxgiSwapChainAllowTearing = support != 0;
				}
				else
				{
					debugf(TEXT("MMD3D11: Device does not support DXGI_FEATURE_PRESENT_ALLOW_TEARING"));
				}
			}
			else
			{
				debugf(TEXT("MMD3D11: Could not get IDXGIFactory5 interface for the D3D11 device"));
			}

			UINT swapChainFlags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
			if (DxgiSwapChainAllowTearing)
				swapChainFlags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

			DXGI_SWAP_CHAIN_DESC1 swapDesc = {};
			swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			swapDesc.Width = NewX;
			swapDesc.Height = NewY;
			swapDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			swapDesc.BufferCount = BufferCount;
			swapDesc.SampleDesc.Count = 1;
			swapDesc.Scaling = DXGI_SCALING_STRETCH;
			swapDesc.SwapEffect = GIsEditor ? DXGI_SWAP_EFFECT_DISCARD : DXGI_SWAP_EFFECT_FLIP_DISCARD;
			swapDesc.Flags = swapChainFlags;
			swapDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
			result = dxgiFactory->CreateSwapChainForHwnd(Device, (HWND)Viewport->GetWindow(), &swapDesc, nullptr, nullptr, SwapChain1.TypedInitPtr());
			if (SUCCEEDED(result))
			{
				dxgiFactory->MakeWindowAssociation((HWND)Viewport->GetWindow(), DXGI_MWA_NO_ALT_ENTER);
			}
			else
			{
				debugf(TEXT("MMD3D11: CreateSwapChainForHwnd failed"));
				DxgiSwapChainAllowTearing = false;
			}
		}
		if (SUCCEEDED(result))
		{
			result = SwapChain1->QueryInterface(SwapChain.GetIID(), SwapChain.InitPtr());
			if (FAILED(result))
				SwapChain1.reset();
		}
		else
		{
			Context.reset();
			Device.reset();
		}
		dxgiFactory.reset();
		dxgiAdapter.reset();
		dxgiDevice.reset();

		// We still don't have a swap chain. Let's try the older Windows 7 API
		if (!SwapChain)
		{
			debugf(TEXT("MMD3D11: Modern D3D11 device creation failed. Falling back to Windows 7"));

			DXGI_SWAP_CHAIN_DESC swapDesc = {};
			swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			swapDesc.BufferDesc.Width = NewX;
			swapDesc.BufferDesc.Height = NewY;
			swapDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			swapDesc.BufferCount = BufferCount;
			swapDesc.SampleDesc.Count = 1;
			swapDesc.OutputWindow = (HWND)Viewport->GetWindow();
			swapDesc.Windowed = TRUE;
			swapDesc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
			if (RefreshRate != 0)
			{
				swapDesc.BufferDesc.RefreshRate.Numerator = RefreshRate;
				swapDesc.BufferDesc.RefreshRate.Denominator = 1;
			}
			else
			{
				DEVMODE devmode = {};
				devmode.dmSize = sizeof(DEVMODE);
				if (EnumDisplaySettings(nullptr, ENUM_CURRENT_SETTINGS, &devmode) && devmode.dmDisplayFrequency > 1)
				{
					swapDesc.BufferDesc.RefreshRate.Numerator = devmode.dmDisplayFrequency;
					swapDesc.BufferDesc.RefreshRate.Denominator = 1;
				}
			}

			// First try create a swap chain for Windows 8 and newer. If that fails, try the old for Windows 7
			HRESULT result = E_FAIL;
			for (DXGI_SWAP_EFFECT swapeffect : { GIsEditor ? DXGI_SWAP_EFFECT_DISCARD : DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_SWAP_EFFECT_DISCARD })
			{
				swapDesc.SwapEffect = swapeffect;

				result = D3D11CreateDeviceAndSwapChain(
					nullptr,
					D3D_DRIVER_TYPE_HARDWARE,
					0,
					deviceFlags,
					featurelevels.data(), (UINT)featurelevels.size(),
					D3D11_SDK_VERSION,
					&swapDesc,
					SwapChain.TypedInitPtr(),
					Device.TypedInitPtr(),
					&FeatureLevel,
					Context.TypedInitPtr());
				if (SUCCEEDED(result))
					break;

				debugf(TEXT("MMD3D11: Could not use DXGI_SWAP_EFFECT_FLIP_DISCARD. Falling back to DXGI_SWAP_EFFECT_DISCARD"));
			}
			ThrowIfFailed(result, "D3D11CreateDeviceAndSwapChain failed");
		}

		if (UseDebugLayer)
		{
			result = Device->QueryInterface(DebugLayer.GetIID(), DebugLayer.InitPtr());
			if (SUCCEEDED(result))
			{
				result = DebugLayer->QueryInterface(InfoQueue.GetIID(), InfoQueue.InitPtr());
				if (SUCCEEDED(result))
				{
					std::initializer_list<D3D11_MESSAGE_ID> denyList =
					{
						D3D11_MESSAGE_ID_SETPRIVATEDATA_CHANGINGPARAMS
					};
					D3D11_INFO_QUEUE_FILTER filter = {};
					filter.DenyList.NumIDs = (UINT)denyList.size();
					filter.DenyList.pIDList = const_cast<D3D11_MESSAGE_ID*>(denyList.begin());
					result = InfoQueue->AddStorageFilterEntries(&filter);

					// result = InfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, TRUE);
					// result = InfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
				}
			}
			else
			{
				debugf(TEXT("MMD3D11: Could not get ID3D11Debug interface"));
			}
		}

		SetDebugName(Device, "MMD3D11.Device");
		SetDebugName(Context, "MMD3D11.Context");


		CreateScenePass();
		CreatePresentPass();

		Textures.reset(new TextureManager(this));
		Uploads.reset(new UploadManager(this));
	}
	catch (_com_error error)
	{
		debugf(TEXT("Could not create d3d11 renderer: [_com_error] %s"), error.ErrorMessage());
		Exit();
		return 0;
	}
	catch (const std::exception& e)
	{
		debugf(TEXT("Could not create d3d11 renderer: %s"), to_utf16(e.what()).c_str());
		Exit();
		return 0;
	}

	if (!SetRes(NewX, NewY, NewColorBytes, Fullscreen))
	{
		Exit();
		return 0;
	}

	return 1;
	unguard;
}

void UMMD3D11RenderDevice::PrintDebugLayerMessages()
{
	if (InfoQueue)
	{
		UINT64 count = InfoQueue->GetNumStoredMessages();
		for (UINT64 i = 0; i < count; i++)
		{
			SIZE_T msgLength = 0;
			HRESULT result = InfoQueue->GetMessage(i, nullptr, &msgLength);
			if (msgLength >= sizeof(D3D11_MESSAGE))
			{
				std::vector<uint8_t> buffer(msgLength);
				D3D11_MESSAGE* msg = (D3D11_MESSAGE*)buffer.data();
				result = InfoQueue->GetMessage(i, msg, &msgLength);
				if (SUCCEEDED(result))
				{
					std::string description = msg->pDescription;
					bool found = SeenDebugMessages.find(description) != SeenDebugMessages.end();
					if (!found)
					{
						if (TotalSeenDebugMessages < 20)
						{
							TotalSeenDebugMessages++;
							SeenDebugMessages.insert(description);

							const char* severitystr = "unknown";
							switch (msg->Severity)
							{
							case D3D11_MESSAGE_SEVERITY_CORRUPTION: severitystr = "corruption"; break;
							case D3D11_MESSAGE_SEVERITY_ERROR: severitystr = "error"; break;
							case D3D11_MESSAGE_SEVERITY_WARNING: severitystr = "warning"; break;
							case D3D11_MESSAGE_SEVERITY_INFO: severitystr = "info"; break;
							case D3D11_MESSAGE_SEVERITY_MESSAGE: severitystr = "message"; break;
							}
							debugf(TEXT("MMD3D11: [%s] %s"), to_utf16(severitystr).c_str(), to_utf16(msg->pDescription).c_str());
						}
					}
				}
			}
		}
		InfoQueue->ClearStoredMessages();
	}
}

class SetResCallLock
{
public:
	SetResCallLock(bool &value) : value(value)
	{
		value = true;
	}
	~SetResCallLock()
	{
		value = false;
	}
	bool& value;
};

UBOOL UMMD3D11RenderDevice::SetRes(INT NewX, INT NewY, INT NewColorBytes, UBOOL Fullscreen)
{
	guard(UMMD3D11RenderDevice::SetRes);

	debugf(TEXT("MMD3D11: SetRes(%d, %d, %d, %d) called"), NewX, NewY, NewColorBytes, Fullscreen);

	if (InSetResCall)
	{
		debugf(TEXT("MMD3D11: Ignoring recursive SetRes(%d, %d, %d, %d) call"), NewX, NewY, NewColorBytes, Fullscreen);
		return TRUE;
	}
	SetResCallLock lock(InSetResCall);

	ReleaseSwapChainResources();

	// Resize the swap chain buffers before doing the mode switch. Shouldn't really make any difference but you never know!
	if (Fullscreen)
	{
		UINT flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
		if (DxgiSwapChainAllowTearing)
			flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
		SwapChain->ResizeBuffers(SwapInterval != 0 ? 2 : 3, NewX, NewY, DXGI_FORMAT_R8G8B8A8_UNORM, flags);
	}

	HRESULT result;

	DXGI_MODE_DESC modeDesc = {};
	modeDesc.Width = NewX;
	modeDesc.Height = NewY;
	modeDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	if (RefreshRate != 0)
	{
		modeDesc.RefreshRate.Numerator = RefreshRate;
		modeDesc.RefreshRate.Denominator = 1;
	}
	else
	{
		DEVMODE devmode = {};
		devmode.dmSize = sizeof(DEVMODE);
		if (EnumDisplaySettings(nullptr, ENUM_CURRENT_SETTINGS, &devmode) && devmode.dmDisplayFrequency > 1)
		{
			modeDesc.RefreshRate.Numerator = devmode.dmDisplayFrequency;
			modeDesc.RefreshRate.Denominator = 1;
		}
	}

	if (Fullscreen)
	{
		IDXGIOutput* output = nullptr;
		result = SwapChain->GetContainingOutput(&output);
		if (SUCCEEDED(result))
		{
			DXGI_MODE_DESC modeToMatch = modeDesc;
			DXGI_MODE_DESC modeFound = {};
			result = output->FindClosestMatchingMode(&modeToMatch, &modeFound, Device);
			if (SUCCEEDED(result))
			{
				if (modeToMatch.Width == modeFound.Width && modeToMatch.Height == modeFound.Height)
				{
					modeDesc = modeFound;
				}
				else
				{
					debugf(TEXT("FindClosestMatchingMode could not find a mode with the specified resolution (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
				}
			}
			else
			{
				debugf(TEXT("FindClosestMatchingMode failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
			}
			NewX = modeDesc.Width;
			NewY = modeDesc.Height;
			output->Release();
		}
		else
		{
			debugf(TEXT("GetContainingOutput failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
		}

		debugf(TEXT("MMD3D11: Calling Viewport->ResizeViewport(BLIT_Fullscreen | BLIT_Direct3D, %d, %d, %d)"), NewX, NewY, NewColorBytes);

		// If we are going fullscreen we want to resize the window *prior* to entering fullscreen.
		if (!Viewport->ResizeViewport(BLIT_Fullscreen | BLIT_Direct3D, NewX, NewY, NewColorBytes))
		{
			debugf(TEXT("Viewport.ResizeViewport failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
			return FALSE;
		}

		result = SwapChain->SetFullscreenState(TRUE, nullptr);
		if (FAILED(result))
		{
			debugf(TEXT("SwapChain.SetFullscreenState failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
			// Don't fail this as it can happen if the application isn't the foreground process
		}

		result = SwapChain->ResizeTarget(&modeDesc);
		if (FAILED(result))
		{
			debugf(TEXT("SwapChain.ResizeTarget failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
		}
	}
	else
	{
		if (CurrentFullscreen)
		{
			result = SwapChain->SetFullscreenState(FALSE, nullptr);
			if (FAILED(result))
			{
				debugf(TEXT("SwapChain.SetFullscreenState failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
				// Don't fail this as it can happen if the application isn't the foreground process
			}

			result = SwapChain->ResizeTarget(&modeDesc);
			if (FAILED(result))
			{
				debugf(TEXT("SwapChain.ResizeTarget failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
			}
		}

		debugf(TEXT("MMD3D11: Calling Viewport->ResizeViewport(BLIT_HardwarePaint | BLIT_Direct3D, %d, %d, %d)"), NewX, NewY, NewColorBytes);

		// If we exiting fullscreen, we want to resize/reposition the window *after* exiting fullscreen
		if (!Viewport->ResizeViewport(BLIT_HardwarePaint | BLIT_Direct3D, NewX, NewY, NewColorBytes))
		{
			debugf(TEXT("Viewport.ResizeViewport failed (%d, %d, %d, %d)"), NewX, NewY, NewColorBytes, (INT)Fullscreen);
			return FALSE;
		}
	}

	CurrentSizeX = NewX;
	CurrentSizeY = NewY;
	CurrentFullscreen = Fullscreen;

	BufferCount = SwapInterval != 0 ? 2 : 3;
	if (!UpdateSwapChain())
		return FALSE;

	SaveConfig();

#if defined(UNREALGOLD)
	Flush();
#else
	Flush(1);
#endif

	return 1;
	unguard;
}

void UMMD3D11RenderDevice::ReleaseSwapChainResources()
{
	BackBuffer.reset();
	BackBufferView.reset();
}

bool UMMD3D11RenderDevice::UpdateSwapChain()
{
	UINT flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
	if (DxgiSwapChainAllowTearing)
		flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

	debugf(TEXT("MMD3D11: Updating SwapChain size to %d x %d"), CurrentSizeX, CurrentSizeY);

	HRESULT result = SwapChain->ResizeBuffers(BufferCount, CurrentSizeX, CurrentSizeY, DXGI_FORMAT_R8G8B8A8_UNORM, flags);
	if (FAILED(result))
	{
		return false;
	}


	if (CurrentSizeX && CurrentSizeY)
	{
		try
		{
			debugf(TEXT("MMD3D11: Resizing scene buffers to %d x %d"), CurrentSizeX, CurrentSizeY);

			ResizeSceneBuffers(CurrentSizeX, CurrentSizeY, GetSettingsMultisample());
		}
		catch (const std::exception& e)
		{
			debugf(TEXT("Could not resize scene buffers: %s"), to_utf16(e.what()).c_str());
			return false;
		}
	}

	result = SwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&BackBuffer);
	if (FAILED(result))
		return false;
	SetDebugName(BackBuffer, "BackBuffer");

	result = Device->CreateRenderTargetView(BackBuffer, nullptr, BackBufferView.TypedInitPtr());
	if (FAILED(result))
		return false;
	SetDebugName(BackBufferView, "BackBufferView");

	return true;
}

// MMD3D11: the scene pass's targets and state, as Lock sets them (Lock, and
// after a pass of MMD3D11's own drawn in the middle of the scene: bloom).
void UMMD3D11RenderDevice::MMRestoreScenePass()
{
	ID3D11RenderTargetView* views[2] = { SceneBuffers.ColorBufferView, SceneBuffers.HitBufferView };
	Context->OMSetRenderTargets(2, views, SceneBuffers.DepthBufferView);

	UINT stride = sizeof(SceneVertex);
	UINT offset = 0;
	ID3D11Buffer* vertexBuffers[1] = { ScenePass.VertexBuffer.get() };
	ID3D11Buffer* cbs[1] = { ScenePass.ConstantBuffer.get() };
	Context->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);
	Context->IASetIndexBuffer(ScenePass.IndexBuffer, DXGI_FORMAT_R32_UINT, 0);
	Context->IASetInputLayout(ScenePass.InputLayout);
	Context->VSSetShader(ScenePass.VertexShader, nullptr, 0);
	Context->VSSetConstantBuffers(0, 1, cbs);
	ID3D11Buffer* wirecb[1] = { MMWireBuffer.get() };
	Context->PSSetConstantBuffers(1, 1, wirecb);
	Context->RSSetState(ScenePass.RasterizerState[SceneBuffers.Multisample > 1]);

	D3D11_RECT box = {};
	box.right = SceneBuffers.Width;
	box.bottom = SceneBuffers.Height;
	Context->RSSetScissorRects(1, &box);

	MMBoundTarget = 0;
	if (IsLocked && CurrentFrame)
	{
		MMInRestore = 1;
		SetSceneNode(CurrentFrame);
		MMInRestore = 0;
	}
}

// MMD3D11: MOVIERES while a take or live recording runs: the present pass
// drawn again into MMResTex, at the recording size (MMOpenGL's GMMResFBO).
// Its state is the present pass's, set just before.
void UMMD3D11RenderDevice::MMResPresent()
{
	const INT W = SceneBuffers.Width, H = SceneBuffers.Height;
	MMResDrawn = 0;
	if (!MMCaptureOn() || GMMResW <= 0 || W <= 0 || H <= 0)
		return;
	if (!MMResTex || MMResW != W || MMResH != H)
	{
		MMResView.reset();
		MMResTex.reset();
		D3D11_TEXTURE2D_DESC Desc = {};
		Desc.Width = W;
		Desc.Height = H;
		Desc.MipLevels = 1;
		Desc.ArraySize = 1;
		Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		Desc.SampleDesc.Count = 1;
		Desc.Usage = D3D11_USAGE_DEFAULT;
		Desc.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (FAILED(Device->CreateTexture2D(&Desc, nullptr, MMResTex.TypedInitPtr()))
			|| FAILED(Device->CreateRenderTargetView(MMResTex, nullptr, MMResView.TypedInitPtr())))
		{
			MMResView.reset();
			MMResTex.reset();
			MMResW = MMResH = 0;
			return;
		}
		MMResW = W;
		MMResH = H;
	}
	ID3D11RenderTargetView* Rtv = MMResView.get();
	Context->OMSetRenderTargets(1, &Rtv, nullptr);
	D3D11_VIEWPORT Vp = {};
	Vp.Width = (FLOAT)W;
	Vp.Height = (FLOAT)H;
	Vp.MaxDepth = 1.0f;
	Context->RSSetViewports(1, &Vp);
	Context->Draw(6, 0);
	ID3D11RenderTargetView* Back = BackBufferView.get();
	Context->OMSetRenderTargets(1, &Back, nullptr);
	MMResDrawn = 1;
}

// MMD3D11: no development switches (MMOpenGL's MM_Dev.cpp)
UBOOL MMDevFlag(const wchar_t*) { return 0; }

// MMD3D11: wait until the graphics card has done everything sent so far
// (the paced limiter holds the finished picture, as MMOpenGL's glFinish).
void UMMD3D11RenderDevice::MMGpuFinish()
{
	if (!Device || !Context)
		return;
	if (!MMFinishQuery)
	{
		D3D11_QUERY_DESC Desc = {};
		Desc.Query = D3D11_QUERY_EVENT;
		if (FAILED(Device->CreateQuery(&Desc, MMFinishQuery.TypedInitPtr())))
			return;
	}
	Context->End(MMFinishQuery);
	const DOUBLE Until = appSecondsNew() + 0.1;   // 100 ms at most
	BOOL Done = FALSE;
	while (Context->GetData(MMFinishQuery, &Done, sizeof(Done), 0) == S_FALSE && appSecondsNew() < Until)
		YieldProcessor();
}

void UMMD3D11RenderDevice::Exit()
{
	guard(UMMD3D11RenderDevice::Exit);

	debugf(TEXT("MMD3D11: exit called"));

	// MMD3D11: the engine's tick, UTexture::Tick, Render.dll's clock and its
	// DrawMesh calls put back as they were (MM_Time.cpp)
	MMTimeExit();
	// MMD3D11: a take or live recording finished, its buffers let go (MM_Capture.cpp)
	MMCaptureExit();
	MMNoteFree();
	MMBloomExit();
	MMDepthExit();
	MMBgFree();
	MMGpuBlurFree();
	MMFillFree();
	MMResView.reset();
	MMResTex.reset();
	MMFinishQuery.reset();

	UnmapVertices();

	ReleaseSwapChainResources();
	if (CurrentFullscreen && SwapChain)
		SwapChain->SetFullscreenState(FALSE, nullptr);

	PrintDebugLayerMessages();

	if (Context)
		Context->ClearState();

	Uploads.reset();
	Textures.reset();
	ReleasePresentPass();
	ReleaseScenePass();
	ReleaseSceneBuffers();
	BackBufferView.reset();
	BackBuffer.reset();
	SwapChain.reset();
	SwapChain1.reset();
	Context.reset();
	if (GMMD3D11 == this)
		GMMD3D11 = nullptr;

	if (DebugLayer)
	{
		DebugLayer->ReportLiveDeviceObjects(/*D3D11_RLDO_SUMMARY |*/ D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);
		PrintDebugLayerMessages();
	}

	InfoQueue.reset();
	DebugLayer.reset();

	if (Device)
	{
		Device->AddRef();
		int count = Device->Release();
		Device.reset();
		debugf(TEXT("MMD3D11: device refcount is now %d"), count - 1);
	}

	unguard;
}

void UMMD3D11RenderDevice::ResizeSceneBuffers(int width, int height, int multisample)
{
	multisample = std::max(multisample, 1);

	if (SceneBuffers.Width == width && SceneBuffers.Height == height && multisample == SceneBuffers.Multisample && SceneBuffers.ColorBuffer && SceneBuffers.HitBuffer && SceneBuffers.PPHitBuffer && SceneBuffers.StagingHitBuffer && SceneBuffers.DepthBuffer && SceneBuffers.PPImage[0] && SceneBuffers.PPImage[1])
		return;

	SceneBuffers.ColorBufferView.reset();
	SceneBuffers.HitBufferView.reset();
	SceneBuffers.HitBufferShaderView.reset();
	SceneBuffers.PPHitBufferView.reset();
	SceneBuffers.DepthBufferView.reset();
	MMDepthSRV.reset();
	MMStencilSRV.reset();
	for (int i = 0; i < 2; i++)
	{
		SceneBuffers.PPImageShaderView[i].reset();
		SceneBuffers.PPImageView[i].reset();
		SceneBuffers.PPImage[i].reset();
	}
	SceneBuffers.ColorBuffer.reset();
	SceneBuffers.StagingHitBuffer.reset();
	SceneBuffers.PPHitBuffer.reset();
	SceneBuffers.HitBuffer.reset();
	SceneBuffers.DepthBuffer.reset();


	SceneBuffers.Width = width;
	SceneBuffers.Height = height;
	SceneBuffers.Multisample = multisample;

	D3D11_TEXTURE2D_DESC texDesc = {};
	texDesc.Usage = D3D11_USAGE_DEFAULT;
	texDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
	texDesc.Width = SceneBuffers.Width;
	texDesc.Height = SceneBuffers.Height;
	texDesc.MipLevels = 1;
	texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	texDesc.SampleDesc.Count = SceneBuffers.Multisample;
	texDesc.SampleDesc.Quality = SceneBuffers.Multisample > 1 ? D3D11_STANDARD_MULTISAMPLE_PATTERN : 0;
	HRESULT result = Device->CreateTexture2D(&texDesc, nullptr, SceneBuffers.ColorBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateTexture2D(ColorBuffer) failed");
	SetDebugName(SceneBuffers.ColorBuffer, "SceneBuffers.ColorBuffer");

	texDesc = {};
	texDesc.Usage = D3D11_USAGE_DEFAULT;
	texDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	texDesc.Width = SceneBuffers.Width;
	texDesc.Height = SceneBuffers.Height;
	texDesc.MipLevels = 1;
	texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R32_UINT;
	texDesc.SampleDesc.Count = SceneBuffers.Multisample;
	texDesc.SampleDesc.Quality = SceneBuffers.Multisample > 1 ? D3D11_STANDARD_MULTISAMPLE_PATTERN : 0;
	result = Device->CreateTexture2D(&texDesc, nullptr, SceneBuffers.HitBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateTexture2D(HitBuffer) failed");
	SetDebugName(SceneBuffers.HitBuffer, "SceneBuffers.HitBuffer");

	texDesc = {};
	texDesc.Usage = D3D11_USAGE_DEFAULT;
	texDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
	texDesc.Width = SceneBuffers.Width;
	texDesc.Height = SceneBuffers.Height;
	texDesc.MipLevels = 1;
	texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R32_UINT;
	texDesc.SampleDesc.Count = 1;
	texDesc.SampleDesc.Quality = 0;
	result = Device->CreateTexture2D(&texDesc, nullptr, SceneBuffers.PPHitBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateTexture2D(PPHitBuffer) failed");
	SetDebugName(SceneBuffers.PPHitBuffer, "SceneBuffers.PPHitBuffer");

	texDesc = {};
	texDesc.Usage = D3D11_USAGE_STAGING;
	texDesc.BindFlags = 0;
	texDesc.Width = SceneBuffers.Width;
	texDesc.Height = SceneBuffers.Height;
	texDesc.MipLevels = 1;
	texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R32_UINT;
	texDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	texDesc.SampleDesc.Count = 1;
	texDesc.SampleDesc.Quality = 0;
	result = Device->CreateTexture2D(&texDesc, nullptr, SceneBuffers.StagingHitBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateTexture2D(StagingHitBuffer) failed");
	SetDebugName(SceneBuffers.StagingHitBuffer, "SceneBuffers.StagingHitBuffer");

	texDesc = {};
	texDesc.Usage = D3D11_USAGE_DEFAULT;
	// MMD3D11: read too, for depth maps and the depth view (MMD3D11Depth.cpp);
	// 24-bit depth with a stencil, as MMOpenGL's: the stencil tags what drew
	// each pixel, for bloom's sources and X-ray (MMD3D11Passes.cpp)
	texDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
	texDesc.Width = SceneBuffers.Width;
	texDesc.Height = SceneBuffers.Height;
	texDesc.MipLevels = 1;
	texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	texDesc.SampleDesc.Count = SceneBuffers.Multisample;
	texDesc.SampleDesc.Quality = SceneBuffers.Multisample > 1 ? D3D11_STANDARD_MULTISAMPLE_PATTERN : 0;
	result = Device->CreateTexture2D(&texDesc, nullptr, SceneBuffers.DepthBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateTexture2D(DepthBuffer) failed");
	SetDebugName(SceneBuffers.DepthBuffer, "SceneBuffers.DepthBuffer");

	for (int i = 0; i < 2; i++)
	{
		texDesc = {};
		texDesc.Usage = D3D11_USAGE_DEFAULT;
		texDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		texDesc.Width = SceneBuffers.Width;
		texDesc.Height = SceneBuffers.Height;
		texDesc.MipLevels = 1;
		texDesc.ArraySize = 1;
		texDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
		texDesc.SampleDesc.Count = 1;
		texDesc.SampleDesc.Quality = 0;
		result = Device->CreateTexture2D(&texDesc, nullptr, SceneBuffers.PPImage[i].TypedInitPtr());
		ThrowIfFailed(result, "CreateTexture2D(PPImage) failed");
		SetDebugName(SceneBuffers.PPImage[i], "SceneBuffers.PPImage");
	}

	result = Device->CreateRenderTargetView(SceneBuffers.ColorBuffer, nullptr, SceneBuffers.ColorBufferView.TypedInitPtr());
	ThrowIfFailed(result, "CreateRenderTargetView(ColorBuffer) failed");
	SetDebugName(SceneBuffers.ColorBufferView, "SceneBuffers.ColorBufferView");

	result = Device->CreateRenderTargetView(SceneBuffers.HitBuffer, nullptr, SceneBuffers.HitBufferView.TypedInitPtr());
	ThrowIfFailed(result, "CreateRenderTargetView(HitBuffer) failed");
	SetDebugName(SceneBuffers.HitBufferView, "SceneBuffers.HitBufferView");

	result = Device->CreateShaderResourceView(SceneBuffers.HitBuffer, nullptr, SceneBuffers.HitBufferShaderView.TypedInitPtr());
	ThrowIfFailed(result, "CreateShaderResourceView(HitBuffer) failed");
	SetDebugName(SceneBuffers.HitBufferShaderView, "SceneBuffers.HitBufferShaderView");

	result = Device->CreateRenderTargetView(SceneBuffers.PPHitBuffer, nullptr, SceneBuffers.PPHitBufferView.TypedInitPtr());
	ThrowIfFailed(result, "CreateRenderTargetView(PPHitBuffer) failed");
	SetDebugName(SceneBuffers.PPHitBufferView, "SceneBuffers.PPHitBufferView");

	{
		D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
		dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		dsvDesc.ViewDimension = SceneBuffers.Multisample > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
		result = Device->CreateDepthStencilView(SceneBuffers.DepthBuffer, &dsvDesc, SceneBuffers.DepthBufferView.TypedInitPtr());
	}
	ThrowIfFailed(result, "CreateDepthStencilView(DepthBuffer) failed");
	SetDebugName(SceneBuffers.DepthBufferView, "SceneBuffers.DepthBufferView");
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
		srvDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		srvDesc.ViewDimension = SceneBuffers.Multisample > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
		srvDesc.Texture2D.MipLevels = 1;
		if (FAILED(Device->CreateShaderResourceView(SceneBuffers.DepthBuffer, &srvDesc, MMDepthSRV.TypedInitPtr())))
			MMDepthSRV.reset();
		srvDesc.Format = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
		if (FAILED(Device->CreateShaderResourceView(SceneBuffers.DepthBuffer, &srvDesc, MMStencilSRV.TypedInitPtr())))
			MMStencilSRV.reset();
	}

	for (int i = 0; i < 2; i++)
	{
		result = Device->CreateRenderTargetView(SceneBuffers.PPImage[i], nullptr, SceneBuffers.PPImageView[i].TypedInitPtr());
		ThrowIfFailed(result, "CreateRenderTargetView(PPImage) failed");
		SetDebugName(SceneBuffers.PPImageView[i], "SceneBuffers.PPImageView");

		result = Device->CreateShaderResourceView(SceneBuffers.PPImage[i], nullptr, SceneBuffers.PPImageShaderView[i].TypedInitPtr());
		ThrowIfFailed(result, "CreateShaderResourceView(PPImage) failed");
		SetDebugName(SceneBuffers.PPImageShaderView[i], "SceneBuffers.PPImageShaderView");
	}

}

void UMMD3D11RenderDevice::CreateScenePass()
{
	std::vector<D3D11_INPUT_ELEMENT_DESC> elements =
	{
		{ "AttrFlags", 0, DXGI_FORMAT_R32_UINT, 0, offsetof(SceneVertex, Flags), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "AttrPos", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(SceneVertex, Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "AttrTexCoordOne", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SceneVertex, TexCoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "AttrTexCoordTwo", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SceneVertex, TexCoord2), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "AttrTexCoordThree", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SceneVertex, TexCoord3), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "AttrTexCoordFour", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SceneVertex, TexCoord4), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "AttrColor", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(SceneVertex, Color), D3D11_INPUT_PER_VERTEX_DATA, 0 }
	};

	CreateVertexShader(ScenePass.VertexShader, "ScenePass.VertexShader", ScenePass.InputLayout, "ScenePass.InputLayout", elements, "shaders/Scene.vert");
	// MMD3D11: DetailMax layers of detail texture (MMOpenGL's)
	std::vector<std::string> detailDefines;
	if (DetailMax >= 3) detailDefines.push_back("DETAIL_LAYERS_3");
	else if (DetailMax == 2) detailDefines.push_back("DETAIL_LAYERS_2");
	std::vector<std::string> alphaTestDefines = detailDefines;
	alphaTestDefines.push_back("ALPHATEST");
	CreatePixelShader(ScenePass.PixelShader, "ScenePass.PixelShader", "shaders/Scene.frag", detailDefines);
	CreatePixelShader(ScenePass.PixelShaderAlphaTest, "ScenePass.PixelShaderAlphaTest", "shaders/Scene.frag", alphaTestDefines);

	CreateSceneSamplers();

	for (int i = 0; i < 2; i++)
	{
		D3D11_RASTERIZER_DESC rasterizerDesc = {};
		rasterizerDesc.FillMode = D3D11_FILL_SOLID;
		rasterizerDesc.CullMode = D3D11_CULL_NONE;
		rasterizerDesc.FrontCounterClockwise = FALSE;
		rasterizerDesc.DepthClipEnable = FALSE; // Avoid clipping the weapon. The UE1 engine clips the geometry anyway.
		rasterizerDesc.MultisampleEnable = i == 1 ? TRUE : FALSE;
		HRESULT result = Device->CreateRasterizerState(&rasterizerDesc, ScenePass.RasterizerState[i].TypedInitPtr());
		ThrowIfFailed(result, "CreateRasterizerState(ScenePass.Pipelines.RasterizerState) failed");
		SetDebugName(ScenePass.RasterizerState[i], "ScenePass.RasterizerState");
	}

	for (int i = 0; i < 32; i++)
	{
		D3D11_BLEND_DESC blendDesc = {};
		blendDesc.IndependentBlendEnable = TRUE;
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		switch (i & 3)
		{
		case 0: // PF_Translucent
			blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
			blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
			blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_COLOR;
			blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
			break;
		case 1: // PF_Modulated
			blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
			blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_DEST_ALPHA;
			blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_SRC_COLOR;
			blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_SRC_ALPHA;
			break;
		case 2: // PF_Highlighted
			blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
			blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
			blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
			blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
			break;
		case 3: // Hmm, is it faster to keep the blend mode enabled or to toggle it?
			blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
			blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
			blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
			blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
			break;
		}
		if (i & 4) // PF_Invisible
			blendDesc.RenderTarget[0].RenderTargetWriteMask = 0;
		else
			blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		blendDesc.RenderTarget[1].BlendEnable = FALSE;
		blendDesc.RenderTarget[1].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		HRESULT result = Device->CreateBlendState(&blendDesc, ScenePass.Pipelines[i].BlendState.TypedInitPtr());
		ThrowIfFailed(result, "CreateBlendState(ScenePass.Pipelines.BlendState) failed");
		SetDebugName(ScenePass.Pipelines[i].BlendState, "ScenePass.Pipelines.BlendState");

		D3D11_DEPTH_STENCIL_DESC depthStencilDesc = {};
		depthStencilDesc.DepthEnable = TRUE;
		depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
		if (i & 8) // PF_Occlude
			depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		else
			depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		result = Device->CreateDepthStencilState(&depthStencilDesc, ScenePass.Pipelines[i].DepthStencilState.TypedInitPtr());
		ThrowIfFailed(result, "CreateDepthStencilState(ScenePass.Pipelines.DepthStencilState) failed");
		SetDebugName(ScenePass.Pipelines[i].DepthStencilState, "ScenePass.Pipelines.DepthStencilState");

		if (i & 16) // PF_Masked
			ScenePass.Pipelines[i].PixelShader = ScenePass.PixelShaderAlphaTest;
		else
			ScenePass.Pipelines[i].PixelShader = ScenePass.PixelShader;

		ScenePass.Pipelines[i].PrimitiveTopology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	}

	// Line pipeline
	for (int i = 0; i < 2; i++)
	{
		D3D11_BLEND_DESC blendDesc = {};
		blendDesc.IndependentBlendEnable = TRUE;
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		blendDesc.RenderTarget[1].BlendEnable = FALSE;
		blendDesc.RenderTarget[1].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		HRESULT result = Device->CreateBlendState(&blendDesc, ScenePass.LinePipeline[i].BlendState.TypedInitPtr());
		ThrowIfFailed(result, "CreateBlendState(ScenePass.LinePipeline.BlendState) failed");
		SetDebugName(ScenePass.LinePipeline[i].BlendState, "ScenePass.LinePipeline.BlendState");

		D3D11_DEPTH_STENCIL_DESC depthStencilDesc = {};
		depthStencilDesc.DepthEnable = TRUE;
		depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
		depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		result = Device->CreateDepthStencilState(&depthStencilDesc, ScenePass.LinePipeline[i].DepthStencilState.TypedInitPtr());
		ThrowIfFailed(result, "CreateDepthStencilState(ScenePass.LinePipeline.DepthStencilState) failed");
		SetDebugName(ScenePass.LinePipeline[i].DepthStencilState, "ScenePass.LinePipeline.DepthStencilState");

		ScenePass.LinePipeline[i].PixelShader = ScenePass.PixelShader;
		ScenePass.LinePipeline[i].PrimitiveTopology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;

		if (i == 0)
		{
			ScenePass.LinePipeline[i].MinDepth = 0.0f;
			ScenePass.LinePipeline[i].MaxDepth = 0.1f;
		}
	}

	// Point pipeline
	for (int i = 0; i < 2; i++)
	{
		D3D11_BLEND_DESC blendDesc = {};
		blendDesc.IndependentBlendEnable = TRUE;
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		blendDesc.RenderTarget[1].BlendEnable = FALSE;
		blendDesc.RenderTarget[1].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		HRESULT result = Device->CreateBlendState(&blendDesc, ScenePass.PointPipeline[i].BlendState.TypedInitPtr());
		ThrowIfFailed(result, "CreateBlendState(ScenePass.LinePipeline.BlendState) failed");
		SetDebugName(ScenePass.PointPipeline[i].BlendState, "ScenePass.PointPipeline.BlendState");

		D3D11_DEPTH_STENCIL_DESC depthStencilDesc = {};
		depthStencilDesc.DepthEnable = TRUE;
		depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
		depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		result = Device->CreateDepthStencilState(&depthStencilDesc, ScenePass.PointPipeline[i].DepthStencilState.TypedInitPtr());
		ThrowIfFailed(result, "CreateDepthStencilState(ScenePass.PointPipeline.DepthStencilState) failed");
		SetDebugName(ScenePass.PointPipeline[i].DepthStencilState, "ScenePass.PointPipeline.DepthStencilState");

		ScenePass.PointPipeline[i].PixelShader = ScenePass.PixelShader;
		ScenePass.PointPipeline[i].PrimitiveTopology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;

		if (i == 0)
		{
			ScenePass.PointPipeline[i].MinDepth = 0.0f;
			ScenePass.PointPipeline[i].MaxDepth = 0.1f;
		}
	}

	D3D11_BUFFER_DESC bufDesc = {};
	bufDesc.Usage = D3D11_USAGE_DYNAMIC;
	bufDesc.ByteWidth = SceneVertexBufferSize * sizeof(SceneVertex);
	bufDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bufDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	HRESULT result = Device->CreateBuffer(&bufDesc, nullptr, ScenePass.VertexBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateBuffer(ScenePass.VertexBuffer) failed");
	SetDebugName(ScenePass.VertexBuffer, "ScenePass.VertexBuffer");

	bufDesc = {};
	bufDesc.Usage = D3D11_USAGE_DYNAMIC;
	bufDesc.ByteWidth = SceneIndexBufferSize * sizeof(uint32_t);
	bufDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	bufDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	result = Device->CreateBuffer(&bufDesc, nullptr, ScenePass.IndexBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateBuffer(ScenePass.IndexBuffer) failed");
	SetDebugName(ScenePass.IndexBuffer, "ScenePass.IndexBuffer");

	bufDesc = {};
	bufDesc.Usage = D3D11_USAGE_DEFAULT;
	bufDesc.ByteWidth = sizeof(ScenePushConstants);
	bufDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	result = Device->CreateBuffer(&bufDesc, nullptr, ScenePass.ConstantBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateBuffer(ScenePass.ConstantBuffer) failed");
	SetDebugName(ScenePass.ConstantBuffer, "ScenePass.ConstantBuffer");

	MMPassesCreate();
}

void UMMD3D11RenderDevice::CreateSceneSamplers()
{
	for (int i = 0; i < 16; i++)
	{
		int dummyMipmapCount = (i >> 2) & 3;
		D3D11_FILTER filter = (i & 1) ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_ANISOTROPIC;
		D3D11_TEXTURE_ADDRESS_MODE addressmode = (i & 2) ? D3D11_TEXTURE_ADDRESS_MIRROR_ONCE : D3D11_TEXTURE_ADDRESS_WRAP;
		D3D11_SAMPLER_DESC samplerDesc = {};
		samplerDesc.MinLOD = dummyMipmapCount;
		samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
		samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
		samplerDesc.BorderColor[0] = 1.0f;
		samplerDesc.BorderColor[1] = 1.0f;
		samplerDesc.BorderColor[2] = 1.0f;
		samplerDesc.BorderColor[3] = 1.0f;
		samplerDesc.MaxAnisotropy = Clamp(MaxAnisotropy, 1, 16);
		samplerDesc.MipLODBias = (float)dummyMipmapCount + LODBias;
		samplerDesc.Filter = filter;
		samplerDesc.AddressU = addressmode;
		samplerDesc.AddressV = addressmode;
		samplerDesc.AddressW = addressmode;
		HRESULT result = Device->CreateSamplerState(&samplerDesc, ScenePass.Samplers[i].TypedInitPtr());
		ThrowIfFailed(result, "CreateSamplerState(ScenePass.Samplers) failed");
		SetDebugName(ScenePass.Samplers[i], "ScenePass.Samplers");
	}

	ScenePass.LODBias = LODBias;
}

void UMMD3D11RenderDevice::ReleaseSceneSamplers()
{
	for (auto& sampler : ScenePass.Samplers)
	{
		sampler.reset();
	}
	ScenePass.LODBias = 0.0f;
}

void UMMD3D11RenderDevice::UpdateLODBias()
{
	if (ScenePass.LODBias != LODBias)
	{
		ReleaseSceneSamplers();
		CreateSceneSamplers();
	}
}

void UMMD3D11RenderDevice::ReleaseScenePass()
{
	ScenePass.VertexShader.reset();
	ScenePass.InputLayout.reset();
	ScenePass.VertexBuffer.reset();
	ScenePass.IndexBuffer.reset();
	ScenePass.ConstantBuffer.reset();
	MMWireBuffer.reset();
	MMOffsetRaster[0].reset();
	MMOffsetRaster[1].reset();
	MMPassesFree();
	ScenePass.RasterizerState[0].reset();
	ScenePass.RasterizerState[1].reset();
	ScenePass.PixelShader.reset();
	ScenePass.PixelShaderAlphaTest.reset();
	ReleaseSceneSamplers();
	for (auto& pipeline : ScenePass.Pipelines)
	{
		pipeline.BlendState.reset();
		pipeline.DepthStencilState.reset();
	}
	for (int i = 0; i < 2; i++)
	{
		ScenePass.LinePipeline[i].BlendState.reset();
		ScenePass.LinePipeline[i].DepthStencilState.reset();
		ScenePass.PointPipeline[i].BlendState.reset();
		ScenePass.PointPipeline[i].DepthStencilState.reset();
	}
}

void UMMD3D11RenderDevice::ReleasePresentPass()
{
	PresentPass.PPStepLayout.reset();
	PresentPass.PPStep.reset();
	PresentPass.PPStepVertexBuffer.reset();
	PresentPass.HitResolve.reset();
	for (auto& shader : PresentPass.Present) shader.reset();
	PresentPass.PresentConstantBuffer.reset();
	PresentPass.BlendState.reset();
	PresentPass.DepthStencilState.reset();
	PresentPass.RasterizerState.reset();
}

void UMMD3D11RenderDevice::ReleaseSceneBuffers()
{
	SceneBuffers.ColorBufferView.reset();
	SceneBuffers.HitBufferView.reset();
	SceneBuffers.HitBufferShaderView.reset();
	SceneBuffers.PPHitBufferView.reset();
	SceneBuffers.DepthBufferView.reset();
	MMDepthSRV.reset();
	MMStencilSRV.reset();
	for (int i = 0; i < 2; i++)
	{
		SceneBuffers.PPImageShaderView[i].reset();
		SceneBuffers.PPImageView[i].reset();
		SceneBuffers.PPImage[i].reset();
	}
	SceneBuffers.ColorBuffer.reset();
	SceneBuffers.StagingHitBuffer.reset();
	SceneBuffers.PPHitBuffer.reset();
	SceneBuffers.HitBuffer.reset();
	SceneBuffers.DepthBuffer.reset();
}

UMMD3D11RenderDevice::ScenePipelineState* UMMD3D11RenderDevice::GetPipeline(DWORD PolyFlags)
{
	int index;
	if (PolyFlags & PF_Translucent)
	{
		index = 0;
	}
	else if (PolyFlags & PF_Modulated)
	{
		index = 1;
	}
	else if (PolyFlags & PF_Highlighted)
	{
		index = 2;
	}
	else
	{
		index = 3;
	}

	if (PolyFlags & PF_Invisible)
	{
		index |= 4;
	}
	if (PolyFlags & PF_Occlude)
	{
		index |= 8;
	}
	if (PolyFlags & PF_Masked)
	{
		index |= 16;
	}

	return &ScenePass.Pipelines[index];
}

void UMMD3D11RenderDevice::CreatePresentPass()
{
	std::vector<vec2> positions =
	{
		vec2(-1.0, -1.0),
		vec2( 1.0, -1.0),
		vec2(-1.0,  1.0),
		vec2(-1.0,  1.0),
		vec2( 1.0, -1.0),
		vec2( 1.0,  1.0)
	};

	D3D11_BUFFER_DESC bufDesc = {};
	bufDesc.Usage = D3D11_USAGE_IMMUTABLE;
	bufDesc.ByteWidth = positions.size() * sizeof(vec2);
	bufDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

	D3D11_SUBRESOURCE_DATA initData = {};
	initData.pSysMem = positions.data();

	HRESULT result = Device->CreateBuffer(&bufDesc, &initData, PresentPass.PPStepVertexBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateBuffer(PresentPass.PPStepVertexBuffer) failed");
	SetDebugName(PresentPass.PPStepVertexBuffer, "PresentPass.PPStepVertexBuffer");

	bufDesc = {};
	bufDesc.Usage = D3D11_USAGE_DEFAULT;
	bufDesc.ByteWidth = sizeof(PresentPushConstants);
	bufDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	result = Device->CreateBuffer(&bufDesc, nullptr, PresentPass.PresentConstantBuffer.TypedInitPtr());
	ThrowIfFailed(result, "CreateBuffer(PresentPass.PresentConstantBuffer) failed");
	SetDebugName(PresentPass.PresentConstantBuffer, "PresentPass.PresentConstantBuffer");

	std::vector<D3D11_INPUT_ELEMENT_DESC> elements =
	{
		{ "AttrPos", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }
	};

	CreateVertexShader(PresentPass.PPStep, "PresentPass.PPStep", PresentPass.PPStepLayout, "PresentPass.PPStepLayout", elements, "shaders/PPStep.vert");

	// MMD3D11: 0 Competitive, 1 OpenGL and Balanced (the lift in GammaCorrection.w)
	CreatePixelShader(PresentPass.Present[0], "PresentPass.Present", "shaders/Present.frag", { "GAMMA_MODE_D3D9" });
	CreatePixelShader(PresentPass.Present[1], "PresentPass.Present", "shaders/Present.frag", { "GAMMA_MODE_XOPENGL" });

	CreatePixelShader(PresentPass.HitResolve, "PresentPass.HitResolve", "shaders/HitResolve.frag");


	D3D11_BLEND_DESC blendDesc = {};
	blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	result = Device->CreateBlendState(&blendDesc, PresentPass.BlendState.TypedInitPtr());
	ThrowIfFailed(result, "CreateBlendState(PresentPass.BlendState) failed");
	SetDebugName(PresentPass.BlendState, "PresentPass.BlendState");

	D3D11_DEPTH_STENCIL_DESC depthStencilDesc = {};
	depthStencilDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
	result = Device->CreateDepthStencilState(&depthStencilDesc, PresentPass.DepthStencilState.TypedInitPtr());
	ThrowIfFailed(result, "CreateDepthStencilState(PresentPass.DepthStencilState) failed");
	SetDebugName(PresentPass.DepthStencilState, "PresentPass.DepthStencilState");

	D3D11_RASTERIZER_DESC rasterizerDesc = {};
	rasterizerDesc.FillMode = D3D11_FILL_SOLID;
	rasterizerDesc.CullMode = D3D11_CULL_NONE;
	result = Device->CreateRasterizerState(&rasterizerDesc, PresentPass.RasterizerState.TypedInitPtr());
	ThrowIfFailed(result, "CreateRasterizerState(PresentPass.RasterizerState) failed");
	SetDebugName(PresentPass.RasterizerState, "PresentPass.RasterizerState");
}

#if defined(UNREALGOLD)

void UMMD3D11RenderDevice::Flush()
{
	guard(UMMD3D11RenderDevice::Flush);

	DrawBatches();
	ClearTextureCache();

	if (UsePrecache && !GIsEditor)
		PrecacheOnFlip = 1;

	unguard;
}

#else

void UMMD3D11RenderDevice::Flush(UBOOL AllowPrecache)
{
	guard(UMMD3D11RenderDevice::Flush);

	DrawBatches();
	ClearTextureCache();

	if (AllowPrecache && UsePrecache && !GIsEditor)
		PrecacheOnFlip = 1;

	unguard;
}

#endif

UBOOL UMMD3D11RenderDevice::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UMMD3D11RenderDevice::Exec);

	// MMD3D11: MOVIECLOCK, MOVIEPACE, MOVIETEXRATE, MOVIESTATS, MOVIELIMIT (MM_Time.cpp)
	if (MMTimeExec(Cmd, Ar))
		return 1;
	// MMD3D11: MOVIEFLUSH, as MMOpenGL's: the cached textures dropped and
	// made again on next use (the matte swaps textures), without FLUSH's
	// reload of every texture of the level
	if (ParseCommand(&Cmd, TEXT("MOVIEFLUSH")))
	{
		if (Context)
		{
			DrawBatches();
			ClearTextureCache();
			Ar.Log(TEXT("MMD3D11: textures flushed"));
		}
		else
			Ar.Log(TEXT("MMD3D11: no device to flush"));
		return 1;
	}
	// MMD3D11: the demo lock - the film commands only while a demo plays (MM_Time.cpp)
	if (MMFilmCommand(Cmd) && !MMDemoPlaying(Viewport))
	{
		Ar.Log(TEXT("MMD3D11: only while a demo plays"));
		return 1;
	}
	// MMD3D11: MOVIEDETAIL (MM_ActorHook.cpp)
	if (MMDetailExec(Cmd, Ar, MeshDetail))
		return 1;
	// MMD3D11: MOVIECAPTURE, MOVIESHOT, MOVIEACCUM, MOVIELIVE, MOVIEREC... (MM_Capture.cpp)
	if (MMCaptureExec(Cmd, Ar))
		return 1;
	if (MMNoteExec(Cmd, Ar))
		return 1;
	if (MMXRayExec(Cmd, Ar))   // MMD3D11: MOVIEXRAYZ, MOVIEXRAYMASK (MMD3D11Passes.cpp)
		return 1;

	if (ParseCommand(&Cmd, TEXT("DGL")))
	{
		if (ParseCommand(&Cmd, TEXT("BUFFERTRIS")))
		{
			return 1;
		}
		else if (ParseCommand(&Cmd, TEXT("BUILD")))
		{
			return 1;
		}
		else if (ParseCommand(&Cmd, TEXT("AA")))
		{
			return 1;
		}
		return 0;
	}
	else if (ParseCommand(&Cmd, TEXT("GetRes")))
	{
		struct Resolution
		{
			int X;
			int Y;

			// For sorting highest resolution first
			bool operator<(const Resolution& other) const { if (X != other.X) return X > other.X; else return Y > other.Y; }
		};

		std::set<Resolution> resolutions;

		// Always include what the monitor is currently using
		resolutions.insert({ DesktopResolution.Width, DesktopResolution.Height });

		IDXGIOutput* output = nullptr;
		HRESULT result = SwapChain->GetContainingOutput(&output);
		if (SUCCEEDED(result))
		{
			UINT numModes = 0;
			result = output->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &numModes, nullptr);
			if (SUCCEEDED(result))
			{
				std::vector<DXGI_MODE_DESC> descs(numModes);
				result = output->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &numModes, descs.data());
				if (SUCCEEDED(result))
				{
					for (const DXGI_MODE_DESC& desc : descs)
					{
						resolutions.insert({ (int)desc.Width, (int)desc.Height });
					}
				}
			}
			output->Release();
		}

		FString Str;
		for (const Resolution& resolution : resolutions)
		{
			Str += FString::Printf(TEXT("%ix%i "), (INT)resolution.X, (INT)resolution.Y);
		}
		Ar.Log(*Str.LeftChop(1));
		return 1;
	}
	else
	{
#if !defined(UNREALGOLD)
		return URenderDevice::Exec(Cmd, Ar);
#else
		return 0;
#endif
	}

	unguard;
}

void UMMD3D11RenderDevice::MapVertices(bool nextBuffer)
{
	if (!SceneVertices)
	{
		D3D11_MAPPED_SUBRESOURCE mappedVertexBuffer = {};
		HRESULT result = Context->Map(ScenePass.VertexBuffer, 0, nextBuffer ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &mappedVertexBuffer);
		if (SUCCEEDED(result))
		{
			SceneVertices = (SceneVertex*)mappedVertexBuffer.pData;
		}
	}

	if (!SceneIndexes)
	{
		D3D11_MAPPED_SUBRESOURCE mappedIndexBuffer = {};
		HRESULT result = Context->Map(ScenePass.IndexBuffer, 0, nextBuffer ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &mappedIndexBuffer);
		if (SUCCEEDED(result))
		{
			SceneIndexes = (uint32_t*)mappedIndexBuffer.pData;
		}
	}
}

void UMMD3D11RenderDevice::UnmapVertices()
{
	if (SceneVertices)
	{
		Context->Unmap(ScenePass.VertexBuffer, 0);
		SceneVertices = nullptr;
	}

	if (SceneIndexes)
	{
		Context->Unmap(ScenePass.IndexBuffer, 0);
		SceneIndexes = nullptr;
	}
}

void UMMD3D11RenderDevice::Lock(FPlane InFlashScaleArg, FPlane InFlashFogArg, FPlane ScreenClearArg, DWORD RenderLockFlags, BYTE* InHitData, INT* InHitSize)
{
	// MMD3D11: animated textures follow the texture clock (MM_Time.cpp)
	MMTimeTexture();
	MMProfMark(MMPROF_LOCK);

	guard(UMMD3D11RenderDevice::Lock);
	// MMD3D11: MOVIERES - the game renders at the recording size (MM_Frame.cpp)
	MMLockResolution(InHitData);
	FPlane InFlashScale = MMArg(InFlashScaleArg);
	FPlane InFlashFog = MMArg(InFlashFogArg);
	FPlane ScreenClear = MMArg(ScreenClearArg);

	Timers.DrawBatches.Reset();
	Timers.DrawComplexSurface.Reset();
	Timers.DrawGouraudPolygon.Reset();
	Timers.DrawTile.Reset();
	Timers.DrawGouraudTriangles.Reset();
	Timers.TextureCache.Reset();
	Timers.TextureUpload.Reset();

	nulltex = Textures->GetNullTexture();

	// MMD3D11: the present test and the log line on how frames are shown (MM_Time.cpp)
	MMPresentFrame();
	// the tag (MOVIEFRAMETAG) this frame carries into a take (MM_Capture.cpp)
	GMMFrameTagDraw = GMMFrameTag;

	// MMD3D11: the demo lock (MM_Device.cpp's): outside a demo what is for
	// films only is switched off
	if (!GMMInDemo)
	{
		GMMResW = GMMResH = 0;
		GMMDetailForce = 0;
		GMMDepthView = 0;
		GMMMatte = 0;
		GMMClean = 0;
		GMMXRayFrames = 0;
		GMMWire = 0;
		for (INT L = 0; L < MM_BG_LAYERS; L++)
			GMMBg[L].On = 0;
	}
	// MMD3D11: the depth view this frame, the depth not read yet (MM_Capture.cpp)
	GMMDepthViewNow = GMMDepthView && !GIsEditor && !InHitData;
	GMMDepthGot = 0;
	GMMDepthViewShown = 0;
	// MMD3D11: MeshDetail or MOVIEDETAIL (MM_ActorHook.cpp), as MMOpenGL
	{
		const INT Want = Max(Clamp(MeshDetail, 0, 2), GMMInDemo ? GMMDetailForce : 0);
		UEngine* Engine = Viewport && Viewport->GetOuterUClient() ? Viewport->GetOuterUClient()->Engine : nullptr;
		MMMeshDetailFrame(Engine ? Engine->Render : nullptr, GIsEditor ? 0 : Want, Viewport && Viewport->Actor ? Viewport->Actor->XLevel : nullptr);
		GMMMeshTrisLast = GMMMeshTris;
		GMMMeshTris = 0;
	}
	MMPauseMouseFrame();   // MMD3D11: DemoPauseMouse (MM_Time.cpp)
	GMMWorldDone = 0;      // MMD3D11: set at EndFlash; the HUD follows (MOVIEHUD, MMHudOnTop)
	MMHudMeshSeen = 0;
	MMPassesFrame(InHitData);   // MMD3D11: the matte, the tags, the wireframe this frame (MMD3D11Passes.cpp)

	int wantedBufferCount = SwapInterval != 0 ? 2 : 3;
	if (BufferCount != wantedBufferCount)
	{
		BufferCount = wantedBufferCount;
		ReleaseSwapChainResources();
		UpdateSwapChain();
	}

	if (CurrentSizeX && CurrentSizeY)
	{
		try
		{
			// MMD3D11: at the recording size with MOVIERES
			if (GMMResActive)
				ResizeSceneBuffers(Viewport->SizeX, Viewport->SizeY, GetSettingsMultisample());
			else
				ResizeSceneBuffers(CurrentSizeX, CurrentSizeY, GetSettingsMultisample());
		}
		catch (const std::exception& e)
		{
			debugf(TEXT("Could not resize scene buffers: %s"), to_utf16(e.what()).c_str());
			return;
		}
	}

	HitData = InHitData;
	HitSize = InHitSize;

	FlashScale = InFlashScale;
	FlashFog = InFlashFog;

	FLOAT color[4] = { ScreenClear.X, ScreenClear.Y, ScreenClear.Z, ScreenClear.W };
	FLOAT zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	Context->ClearRenderTargetView(SceneBuffers.ColorBufferView, color);
	Context->ClearRenderTargetView(SceneBuffers.HitBufferView, zero);
	Context->ClearDepthStencilView(SceneBuffers.DepthBufferView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
	MMRestoreScenePass();

	// a new frame's vertices in a fresh buffer (DISCARD), whatever was
	// left mapped
	UnmapVertices();
	MapVertices(true);

	SceneConstants.HitIndex = 0;
	ForceHitIndex = -1;

	IsLocked = true;

	unguard;
}

void UMMD3D11RenderDevice::DrawStats(FSceneNode* Frame)
{
	Super::DrawStats(Frame);

	CycleTimer::SetActive(true);

#if defined(OLDUNREAL469SDK)
	GRender->ShowStat(
		CurrentFrame,
		TEXT("D3D11: Draw calls: %d, Complex surfaces: %d, Gouraud polygons: %d, Tiles: %d; Uploads: %d, Rect Uploads: %d, Buffers Used: %d\r\n"),
		Stats.DrawCalls,
		Stats.ComplexSurfaces,
		Stats.GouraudPolygons,
		Stats.Tiles,
		Stats.Uploads,
		Stats.RectUploads,
		Stats.BuffersUsed);

	GRender->ShowStat(
		CurrentFrame,
		TEXT("D3D11: DrawBatches: %f ms, Complex surfaces: %f ms, Polygons: %f ms, Tiles: %f ms, Cache %f ms, Upload %f ms\r\n"),
		Timers.DrawBatches.TimeMS(),
		Timers.DrawComplexSurface.TimeMS(),
		Timers.DrawGouraudPolygon.TimeMS() + Timers.DrawGouraudTriangles.TimeMS(),
		Timers.DrawTile.TimeMS(),
		Timers.TextureCache.TimeMS(),
		Timers.TextureUpload.TimeMS());
#endif

	Stats.DrawCalls = 0;
	Stats.ComplexSurfaces = 0;
	Stats.GouraudPolygons = 0;
	Stats.Tiles = 0;
	Stats.Uploads = 0;
	Stats.RectUploads = 0;
	Stats.BuffersUsed = 1;
}

PresentPushConstants UMMD3D11RenderDevice::GetPresentPushConstants()
{
	PresentPushConstants pushconstants;
	if (Viewport->IsOrtho())
	{
		pushconstants.GammaCorrection = { 1.0f };
	}
	else
	{
		float brightness = Clamp(Viewport->GetOuterUClient()->Brightness * 2.0, 0.05, 2.99);

		if (GammaMode == 0)
		{
			float invGammaRed = 1.0f / Max(brightness + GammaOffset + GammaOffsetRed, 0.001f);
			float invGammaGreen = 1.0f / Max(brightness + GammaOffset + GammaOffsetGreen, 0.001f);
			float invGammaBlue = 1.0f / Max(brightness + GammaOffset + GammaOffsetBlue, 0.001f);
			pushconstants.GammaCorrection = vec4(invGammaRed, invGammaGreen, invGammaBlue, 0.0f);
		}
		else if (GammaMode == 2)
		{
			// MMD3D11: Balanced, as MMOpenGL: half the OpenGL lift and half
			// the Competitive curve, offsets on the curve
			float lift = 1.0f + 0.5f * (brightness - 1.0f);
			float invGammaRed = 1.0f / Max(lift + GammaOffset + GammaOffsetRed, 0.001f);
			float invGammaGreen = 1.0f / Max(lift + GammaOffset + GammaOffsetGreen, 0.001f);
			float invGammaBlue = 1.0f / Max(lift + GammaOffset + GammaOffsetBlue, 0.001f);
			pushconstants.GammaCorrection = vec4(invGammaRed, invGammaGreen, invGammaBlue, lift);
		}
		else
		{
			// MMD3D11: OpenGL, as MMOpenGL (whose stock call hands the green
			// offset to blue and the blue to green; kept, for the same look)
			float invGammaRed = (GammaOffset + GammaOffsetRed + 2.0f) > 0.0f ? 1.0f / (GammaOffset + GammaOffsetRed + 1.0f) : 1.0f;
			float invGammaGreen = (GammaOffset + GammaOffsetBlue + 2.0f) > 0.0f ? 1.0f / (GammaOffset + GammaOffsetBlue + 1.0f) : 1.0f;
			float invGammaBlue = (GammaOffset + GammaOffsetGreen + 2.0f) > 0.0f ? 1.0f / (GammaOffset + GammaOffsetGreen + 1.0f) : 1.0f;
			pushconstants.GammaCorrection = vec4(invGammaRed, invGammaGreen, invGammaBlue, brightness);
		}
	}
	// MMD3D11: MMOpenGL's colour grade (MM_Grade.cpp), after brightness and gamma
	FPlane A, B, C;
	MMGradeParams(A, B, C);
	if (Viewport->IsOrtho())
		A.W = 0.0f;
	pushconstants.GradeA = vec4(A.X, A.Y, A.Z, A.W);
	pushconstants.GradeB = vec4(B.X, B.Y, B.Z, B.W);
	// (C.X, C.W: the split view of MOVIEVIEW 2 - the left half before the grade)
	pushconstants.GradeC = vec4((FLOAT)SceneBuffers.Width, C.Y, C.Z, GMMView == 2 ? 1.0f : 0.0f);
	return pushconstants;
}

void UMMD3D11RenderDevice::Unlock(UBOOL Blit)
{
	guard(UMMD3D11RenderDevice::Unlock);

	if (!IsLocked) // Don't trust the engine.
		return;

	MMProfMark(MMPROF_UNLOCK);   // MMD3D11: a take's time per frame (MM_Capture.cpp)
	if (GMMWireNow)
		MMWireEnd();             // MMD3D11: a frame with no EndFlash (MM_Wire.cpp)
	if (Blit)
		MMCaptureDepthCommit();  // MMD3D11: the depth read at EndFlash belongs to this frame
	MMFillHudCopy(1);            // MMD3D11: the frame with the weapon and HUD on (MM_Fill.cpp)

	DrawBatches();
	UnmapVertices();

	Batch.SceneIndexStart = 0;
	SceneVertexPos = 0;
	SceneIndexPos = 0;

	if (Blit)
	{
		if (SceneBuffers.Multisample > 1)
		{
			Context->ResolveSubresource(SceneBuffers.PPImage[0], 0, SceneBuffers.ColorBuffer, 0, DXGI_FORMAT_R16G16B16A16_FLOAT);
		}
		else
		{
			Context->CopyResource(SceneBuffers.PPImage[0], SceneBuffers.ColorBuffer);
		}

		ID3D11RenderTargetView* rtvs[1] = { BackBufferView.get() };
		Context->OMSetRenderTargets(1, rtvs, nullptr);

		D3D11_VIEWPORT viewport = {};
		viewport.Width = CurrentSizeX;
		viewport.Height = CurrentSizeY;
		viewport.MaxDepth = 1.0f;
		// MMD3D11: MOVIERES - the picture letterboxed in the window, on black
		if (GMMResActive && SceneBuffers.Width > 0 && SceneBuffers.Height > 0)
		{
			const FLOAT Black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
			Context->ClearRenderTargetView(BackBufferView, Black);
			const FLOAT S = Min((FLOAT)CurrentSizeX / SceneBuffers.Width, (FLOAT)CurrentSizeY / SceneBuffers.Height);
			const INT VW = Max(1, appRound(SceneBuffers.Width * S)), VH = Max(1, appRound(SceneBuffers.Height * S));
			viewport.TopLeftX = (FLOAT)((CurrentSizeX - VW) / 2);
			viewport.TopLeftY = (FLOAT)((CurrentSizeY - VH) / 2);
			viewport.Width = (FLOAT)VW;
			viewport.Height = (FLOAT)VH;
		}
		Context->RSSetViewports(1, &viewport);

		PresentPushConstants pushconstants = GetPresentPushConstants();

		// Select present shader based on what the user is actually using
		int presentShader = 0;
		if (GammaMode != 0) presentShader = 1;

		UINT stride = sizeof(vec2);
		UINT offset = 0;
		ID3D11Buffer* vertexBuffers[1] = { PresentPass.PPStepVertexBuffer.get()};
		ID3D11ShaderResourceView* psResources[] = { SceneBuffers.PPImageShaderView[0] };
		ID3D11Buffer* cbs[1] = { PresentPass.PresentConstantBuffer.get() };
		Context->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);
		Context->IASetInputLayout(PresentPass.PPStepLayout);
		Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		Context->VSSetShader(PresentPass.PPStep, nullptr, 0);
		Context->RSSetState(PresentPass.RasterizerState);
		Context->PSSetShader(PresentPass.Present[presentShader], nullptr, 0);
		Context->PSSetConstantBuffers(0, 1, cbs);
		Context->PSSetShaderResources(0, 1, psResources);
		Context->OMSetDepthStencilState(PresentPass.DepthStencilState, 0);
		Context->OMSetBlendState(PresentPass.BlendState, nullptr, 0xffffffff);
		Context->UpdateSubresource(PresentPass.PresentConstantBuffer, 0, nullptr, &pushconstants, 0, 0);
		Context->Draw(6, 0);

		// MMD3D11: in a take the same once more into a picture of our own,
		// where the take reads it (MMRead, MMD3D11Blur.cpp): at the
		// recording size with MOVIERES.
		MMResPresent();

		// MMD3D11: the finished picture copied for a take or a live recording
		// (MM_Capture.cpp)
		MMCaptureFrame();
		MMProfMark(MMPROF_CAPTURED);
		// MMD3D11: the notes on the window, never in a take (MM_Note.cpp)
		MMNoteDraw();

		// MMD3D11: the paced limiter (FrameLimit) and the take pace; does nothing
		// while both are off (MM_Time.cpp)
		MMTimePace();

		// MMD3D11: not shown with MOVIESWAP 0, and most frames of a take that
		// runs as fast as it can are not (MM_Capture.cpp)
		const UBOOL bShow = MMShowThisFrame();
		if (bShow && SwapChain1)
		{
			UINT flags = 0;
			if (SwapInterval == 0 && !CurrentFullscreen && DxgiSwapChainAllowTearing)
				flags |= DXGI_PRESENT_ALLOW_TEARING;

			DXGI_PRESENT_PARAMETERS presentParams = {};
			SwapChain1->Present1(Clamp(Abs(SwapInterval), 0, 4), flags, &presentParams);
		}
		else if (bShow)
		{
			SwapChain->Present(Clamp(Abs(SwapInterval), 0, 4), 0);
		}

		Batch.Pipeline = nullptr;
		Batch.Tex = nullptr;
		Batch.Lightmap = nullptr;
		Batch.Detailtex = nullptr;
		Batch.Macrotex = nullptr;
		Batch.Fogmap = nullptr;
		Batch.SceneIndexStart = 0;

		UpdateLODBias();
	}

	if (HitData)
	{
		D3D11_BOX box = {};
		box.left = Viewport->HitX;
		box.right = Viewport->HitX + Viewport->HitXL;
		box.top = SceneBuffers.Height - Viewport->HitY - Viewport->HitYL;
		box.bottom = SceneBuffers.Height - Viewport->HitY;
		box.front = 0;
		box.back = 1;

		// Resolve multisampling
		if (SceneBuffers.Multisample > 1)
		{
			ID3D11RenderTargetView* rtvs[1] = { SceneBuffers.PPHitBufferView.get() };
			Context->OMSetRenderTargets(1, rtvs, nullptr);

			D3D11_VIEWPORT viewport = {};
			viewport.TopLeftX = box.left;
			viewport.TopLeftY = box.top;
			viewport.Width = box.right - box.left;
			viewport.Height = box.bottom - box.top;
			viewport.MaxDepth = 1.0f;
			Context->RSSetViewports(1, &viewport);

			UINT stride = sizeof(vec2);
			UINT offset = 0;
			ID3D11Buffer* vertexBuffers[1] = { PresentPass.PPStepVertexBuffer.get() };
			ID3D11ShaderResourceView* srvs[1] = { SceneBuffers.HitBufferShaderView.get() };
			Context->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);
			Context->IASetInputLayout(PresentPass.PPStepLayout);
			Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			Context->VSSetShader(PresentPass.PPStep, nullptr, 0);
			Context->RSSetState(PresentPass.RasterizerState);
			Context->PSSetShader(PresentPass.HitResolve, nullptr, 0);
			Context->PSSetShaderResources(0, 1, srvs);
			Context->OMSetDepthStencilState(PresentPass.DepthStencilState, 0);
			Context->OMSetBlendState(PresentPass.BlendState, nullptr, 0xffffffff);

			Context->Draw(6, 0);
		}
		else
		{
			Context->CopySubresourceRegion(SceneBuffers.PPHitBuffer, 0, box.left, box.top, 0, SceneBuffers.HitBuffer, 0, &box);
		}

		// Copy the hit buffer to a mappable texture, but only the part we want to examine
		Context->CopySubresourceRegion(SceneBuffers.StagingHitBuffer, 0, 0, 0, 0, SceneBuffers.PPHitBuffer, 0, &box);

		// Lock the buffer and look for the last hit
		int hit = 0;
		D3D11_MAPPED_SUBRESOURCE mapping = {};
		HRESULT result = Context->Map(SceneBuffers.StagingHitBuffer, 0, D3D11_MAP_READ, 0, &mapping);
		if (SUCCEEDED(result))
		{
			int width = Viewport->HitXL;
			int height = Viewport->HitYL;
			for (int y = 0; y < height; y++)
			{
				const INT* line = (const INT*)(((const char*)mapping.pData) + y * mapping.RowPitch);
				for (int x = 0; x < width; x++)
				{
					hit = std::max(hit, line[x]);
				}
			}
			Context->Unmap(SceneBuffers.StagingHitBuffer, 0);
		}
		hit--;

		hit = std::max(hit, ForceHitIndex);

		if (hit >= 0 && hit < (int)HitQueries.size())
		{
			const HitQuery& query = HitQueries[hit];
			memcpy(HitData, HitBuffer.data() + query.Start, query.Count);
			*HitSize = query.Count;
		}
		else
		{
			*HitSize = 0;
		}
	}

	Context->OMSetRenderTargets(0, nullptr, nullptr);

	HitQueryStack.clear();
	HitQueries.clear();
	HitBuffer.clear();
	HitData = nullptr;
	HitSize = nullptr;

	IsLocked = false;
	MMProfMark(MMPROF_END);   // MMD3D11 (MM_Capture.cpp)

	PrintDebugLayerMessages();

	unguard;
}

void UMMD3D11RenderDevice::PushHit(const BYTE* Data, INT Count)
{
	guard(UMMD3D11RenderDevice::PushHit);

	if (Count <= 0) return;
	HitQueryStack.insert(HitQueryStack.end(), Data, Data + Count);

	SetHitLocation();

	unguard;
}

void UMMD3D11RenderDevice::PopHit(INT Count, UBOOL bForce)
{
	guard(UMMD3D11RenderDevice::PopHit);

	if (bForce) // Force hit what we are popping
		ForceHitIndex = HitQueries.size() - 1;

	HitQueryStack.resize(HitQueryStack.size() - Count);

	SetHitLocation();

	unguard;
}

void UMMD3D11RenderDevice::SetHitLocation()
{
	DrawBatches();

	if (!HitQueryStack.empty())
	{
		INT index = HitQueries.size();

		HitQuery query;
		query.Start = HitBuffer.size();
		query.Count = HitQueryStack.size();
		HitQueries.push_back(query);

		HitBuffer.insert(HitBuffer.end(), HitQueryStack.begin(), HitQueryStack.end());

		SceneConstants.HitIndex = index + 1;
	}
	else
	{
		SceneConstants.HitIndex = 0;
	}

	Context->UpdateSubresource(ScenePass.ConstantBuffer, 0, nullptr, &SceneConstants, 0, 0);
}

#if defined(OLDUNREAL469SDK)

UBOOL UMMD3D11RenderDevice::SupportsTextureFormat(ETextureFormat Format)
{
	guard(UMMD3D11RenderDevice::SupportsTextureFormat);

	return Uploads->SupportsTextureFormat(Format) ? TRUE : FALSE;

	unguard;
}

void UMMD3D11RenderDevice::UpdateTextureRect(FTextureInfo& Info, INT U, INT V, INT UL, INT VL)
{
	guardSlow(UMMD3D11RenderDevice::UpdateTextureRect);

	Textures->UpdateTextureRect(&Info, U, V, UL, VL);

	unguardSlow;
}

#endif

static void SetLayerUV(float* pan, float* mult, const FTextureInfo& Info, float Center)
{
	pan[0] = Info.Pan.X - Center * Info.UScale;
	pan[1] = Info.Pan.Y - Center * Info.VScale;
	mult[0] = 1.0f / (Info.UScale * Info.USize);
	mult[1] = 1.0f / (Info.VScale * Info.VSize);
}

void UMMD3D11RenderDevice::DrawComplexSurface(FSceneNode* Frame, FSurfaceInfo& Surface, FSurfaceFacet& Facet)
{
	guardSlow(UMMD3D11RenderDevice::DrawComplexSurface);

	// MMD3D11: the matte, the stencil's tags, the wireframe (MMD3D11Passes.cpp)
	const INT MMHow = MMDrawBegin(0, Surface.PolyFlags);
	if (MMHow != 1)
	{
		MMFillFacet = &Facet;   // (the motion layer's batch takes its polygons: MM_Fill.cpp)
		MMDrawOther(MMHow, [&]() { DrawComplexSurface(Frame, Surface, Facet); }, [&]() { MMWireCollect(Frame, Surface, Facet); });
		MMFillFacet = nullptr;
		return;
	}

	Timers.DrawComplexSurface.Clock();
	ActiveTimer = &Timers.DrawComplexSurface;

	// (a wireframe's fill and lines: flat colours, no blending)
	DWORD PolyFlags = ApplyPrecedenceRules(GMMWireStrip ? (Surface.PolyFlags & ~(MMWireBlend | PF_Invisible)) : Surface.PolyFlags);

	ComplexSurfaceInfo info = {};
	info.facet = &Facet;
	info.tex = Textures->GetTexture(Surface.Texture, (PolyFlags & PF_Masked) || 
		(Surface.Texture->Texture && (Surface.Texture->Texture->PolyFlags & PF_Masked)));
	info.lightmap = Textures->GetTexture(Surface.LightMap, false);
	info.macrotex = Textures->GetTexture(Surface.MacroTexture, false);
	info.detailtex = Textures->GetTexture(Surface.DetailTexture, false);
	info.fogmap = (Surface.FogMap && Surface.FogMap->Mips[0] && Surface.FogMap->Mips[0]->DataPtr) ?
		Textures->GetTexture(Surface.FogMap, false) : nulltex;
	info.editorcolor = nullptr;

	if (!DetailTextures) info.detailtex = nulltex;

	SetLayerUV(info.pan, info.mult, *Surface.Texture, 0.0f);
	if (info.lightmap != nulltex)
		SetLayerUV(info.pan + 2, info.mult + 2, *Surface.LightMap, 0.5f);
	if (info.macrotex != nulltex)
		SetLayerUV(info.pan + 4, info.mult + 4, *Surface.MacroTexture, 0.0f);

	// MMD3D11: the fog map has a texture slot of its own and is drawn over
	// the detail texture, as MMOpenGL does (D3D11Drv dropped the detail
	// texture there). The engine maps the fog map as the lightmap, so it
	// takes the lightmap's UVs; if it ever does not, it takes the detail
	// UVs and the detail texture goes, as before.
	info.fogAtLightmapUV = false;
	if (info.fogmap != nulltex)
	{
		float fogpan[2], fogmult[2];
		SetLayerUV(fogpan, fogmult, *Surface.FogMap, 0.5f);
		auto same = [](float a, float b) { return Abs(a - b) <= 0.0001f * Max(1.0f, Max(Abs(a), Abs(b))); };
		info.fogAtLightmapUV = info.lightmap != nulltex &&
			same(fogpan[0], info.pan[2]) && same(fogpan[1], info.pan[3]) &&
			same(fogmult[0], info.mult[2]) && same(fogmult[1], info.mult[3]);
		if (!info.fogAtLightmapUV)
		{
			info.detailtex = nulltex;
			info.pan[6] = fogpan[0]; info.pan[7] = fogpan[1];
			info.mult[6] = fogmult[0]; info.mult[7] = fogmult[1];
		}
	}
	if (info.detailtex != nulltex)
		SetLayerUV(info.pan + 6, info.mult + 6, *Surface.DetailTexture, 0.0f);

	SetPipeline(PolyFlags);
	SetDescriptorSet(PolyFlags, info);

	DrawComplexSurfaceFaces(info);

	Stats.ComplexSurfaces++;
	Timers.DrawComplexSurface.Unclock();
	ActiveTimer = nullptr;

	if (!GIsEditor || (PolyFlags & (PF_Selected | PF_FlatShaded)) == 0)
		return;

	// Editor highlight surface (so stupid this is delegated to the renderdev as the engine could just issue a second call):

	SetPipeline(PF_Highlighted);
	SetDescriptorSet(PF_Highlighted);

	vec4 editorcolor;
	if (PolyFlags & PF_FlatShaded)
	{
		editorcolor.x = Surface.FlatColor.R / 255.0f;
		editorcolor.y = Surface.FlatColor.G / 255.0f;
		editorcolor.z = Surface.FlatColor.B / 255.0f;
		editorcolor.w = 0.85f;
		if (PolyFlags & PF_Selected)
		{
			editorcolor.x *= 1.5f;
			editorcolor.y *= 1.5f;
			editorcolor.z *= 1.5f;
			editorcolor.w = 1.0f;
		}
	}
	else
	{
		editorcolor = vec4(0.0f, 0.0f, 0.05f, 0.20f);
	}
	info.editorcolor = &editorcolor;

	DrawComplexSurfaceFaces(info);

	unguardSlow;
}

#ifdef USE_SSE2

// Calculates dot(vec4, vec4). All elements will hold the result.
inline __m128 sse_dot4(__m128 v0, __m128 v1)
{
	v0 = _mm_mul_ps(v0, v1);

	v1 = _mm_shuffle_ps(v0, v0, _MM_SHUFFLE(2, 3, 0, 1));
	v0 = _mm_add_ps(v0, v1);
	v1 = _mm_shuffle_ps(v0, v0, _MM_SHUFFLE(0, 1, 2, 3));
	v0 = _mm_add_ps(v0, v1);

	return v0;
}

void UMMD3D11RenderDevice::DrawComplexSurfaceFaces(const ComplexSurfaceInfo& info)
{
	uint32_t flags = 0;
	if (info.lightmap != nulltex) flags |= 1;
	if (info.macrotex != nulltex) flags |= 2;
	if (info.detailtex != nulltex) flags |= 4;
	if (info.fogmap != nulltex) flags |= info.fogAtLightmapUV ? (8 | 128) : 8;
	if (OneXBlending) flags |= 64;

	__m128 mflags = _mm_castsi128_ps(_mm_cvtsi32_si128(flags));
	__m128 maskClearW = _mm_castsi128_ps(_mm_setr_epi32(0xffffffff, 0xffffffff, 0xffffffff, 0));
	__m128 xaxis = _mm_and_ps(_mm_loadu_ps((float*)&info.facet->MapCoords.XAxis), maskClearW);
	__m128 yaxis = _mm_and_ps(_mm_loadu_ps((float*)&info.facet->MapCoords.YAxis), maskClearW);
	__m128 origin = _mm_and_ps(_mm_loadu_ps((float*)&info.facet->MapCoords.Origin), maskClearW);

	__m128 UDot = sse_dot4(xaxis, origin);
	__m128 VDot = sse_dot4(yaxis, origin);
	__m128 UVDot = _mm_shuffle_ps(UDot, VDot, _MM_SHUFFLE(0, 0, 0, 0));
	UVDot = _mm_shuffle_ps(UVDot, UVDot, _MM_SHUFFLE(2, 0, 2, 0));

	__m128 pan0 = _mm_add_ps(UVDot, _mm_loadu_ps(info.pan));
	__m128 pan1 = _mm_add_ps(UVDot, _mm_loadu_ps(info.pan + 4));
	__m128 mult0 = _mm_loadu_ps(info.mult);
	__m128 mult1 = _mm_loadu_ps(info.mult + 4);

	__m128 color = info.editorcolor ? _mm_loadu_ps(&info.editorcolor->x) : _mm_set_ps1(1.0f);

	for (FSavedPoly* Poly = info.facet->Polys; Poly; Poly = Poly->Next)
	{
		auto pts = Poly->Pts;
		uint32_t vcount = Poly->NumPts;
		if (vcount < 3) continue;

		uint32_t icount = (vcount - 2) * 3;
		auto alloc = ReserveVertices(vcount, icount);
		if (alloc.vptr)
		{
			SceneVertex* vptr = alloc.vptr;
			uint32_t* iptr = alloc.iptr;
			uint32_t vpos = alloc.vpos;

			for (uint32_t i = 0; i < vcount; i++)
			{
				__m128 point = _mm_and_ps(_mm_loadu_ps((float*)&pts[i]->Point), maskClearW);
				__m128 u = sse_dot4(xaxis, point);
				__m128 v = sse_dot4(yaxis, point);
				__m128 uv = _mm_shuffle_ps(u, v, _MM_SHUFFLE(0, 0, 0, 0));
				uv = _mm_shuffle_ps(uv, uv, _MM_SHUFFLE(2, 0, 2, 0));

				__m128 pos = _mm_or_ps(_mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 1, 0, 3)), mflags);
				__m128 uv0 = _mm_mul_ps(_mm_sub_ps(uv, pan0), mult0);
				__m128 uv1 = _mm_mul_ps(_mm_sub_ps(uv, pan1), mult1);

				_mm_store_ps((float*)vptr, pos);
				_mm_store_ps((float*)vptr + 4, uv0);
				_mm_store_ps((float*)vptr + 8, uv1);
				_mm_store_ps((float*)vptr + 12, color);
				vptr++;
			}

			for (uint32_t i = vpos + 2; i < vpos + vcount; i++)
			{
				*(iptr++) = vpos;
				*(iptr++) = i - 1;
				*(iptr++) = i;
			}

			UseVertices(vcount, icount);
		}
	}
}

#else

void UMMD3D11RenderDevice::DrawComplexSurfaceFaces(const ComplexSurfaceInfo& info)
{
	uint32_t flags = 0;
	if (info.lightmap != nulltex) flags |= 1;
	if (info.macrotex != nulltex) flags |= 2;
	if (info.detailtex != nulltex) flags |= 4;
	if (info.fogmap != nulltex) flags |= info.fogAtLightmapUV ? (8 | 128) : 8;
	if (OneXBlending) flags |= 64;

	FVector xaxis = info.facet->MapCoords.XAxis;
	FVector yaxis = info.facet->MapCoords.YAxis;
	float UDot = xaxis | info.facet->MapCoords.Origin;
	float VDot = yaxis | info.facet->MapCoords.Origin;

	float UPan = UDot + info.pan[0];
	float VPan = VDot + info.pan[1];
	float LMUPan = UDot + info.pan[2];
	float LMVPan = VDot + info.pan[3];
	float MacroUPan = UDot + info.pan[4];
	float MacroVPan = VDot + info.pan[5];
	float DetailUPan = UDot + info.pan[6];
	float DetailVPan = VDot + info.pan[7];

	float UMult = info.mult[0];
	float VMult = info.mult[1];
	float LMUMult = info.mult[2];
	float LMVMult = info.mult[3];
	float MacroUMult = info.mult[4];
	float MacroVMult = info.mult[5];
	float DetailUMult = info.mult[6];
	float DetailVMult = info.mult[7];

	vec4 color = info.editorcolor ? *info.editorcolor : vec4(1.0f);

	for (FSavedPoly* Poly = info.facet->Polys; Poly; Poly = Poly->Next)
	{
		auto pts = Poly->Pts;
		uint32_t vcount = Poly->NumPts;
		if (vcount < 3) continue;

		uint32_t icount = (vcount - 2) * 3;
		auto alloc = ReserveVertices(vcount, icount);
		if (alloc.vptr)
		{
			SceneVertex* vptr = alloc.vptr;
			uint32_t* iptr = alloc.iptr;
			uint32_t vpos = alloc.vpos;

			for (uint32_t i = 0; i < vcount; i++)
			{
				FVector point = pts[i]->Point;
				FLOAT u = xaxis | point;
				FLOAT v = yaxis | point;

				vptr->Flags = flags;
				vptr->Position.x = point.X;
				vptr->Position.y = point.Y;
				vptr->Position.z = point.Z;
				vptr->TexCoord.s = (u - UPan) * UMult;
				vptr->TexCoord.t = (v - VPan) * VMult;
				vptr->TexCoord2.s = (u - LMUPan) * LMUMult;
				vptr->TexCoord2.t = (v - LMVPan) * LMVMult;
				vptr->TexCoord3.s = (u - MacroUPan) * MacroUMult;
				vptr->TexCoord3.t = (v - MacroVPan) * MacroVMult;
				vptr->TexCoord4.s = (u - DetailUPan) * DetailUMult;
				vptr->TexCoord4.t = (v - DetailVPan) * DetailVMult;
				vptr->Color = color;
				vptr++;
			}

			for (uint32_t i = vpos + 2; i < vpos + vcount; i++)
			{
				*(iptr++) = vpos;
				*(iptr++) = i - 1;
				*(iptr++) = i;
			}

			UseVertices(vcount, icount);
		}
	}
}

#endif

void UMMD3D11RenderDevice::DrawGouraudPolygon(FSceneNode* Frame, FTextureInfo& Info, FTransTexture** Pts, int NumPts, DWORD PolyFlags, FSpanBuffer* Span)
{
	guardSlow(UMMD3D11RenderDevice::DrawGouraudPolygon);

	if (NumPts < 3) return; // This can apparently happen!!
	if (MMHudHidden()) return;   // MMD3D11: MOVIEHUD 0 (MM_Capture.cpp)
	MMHudOnTop((GUglyHackFlags & HACKFLAGS_NoNearZ) ? 3 : 1);
	// MMD3D11: the first-person weapon - the depth read before it unless
	// wanted, and not in the depth view (MM_Capture.cpp)
	if ((GUglyHackFlags & HACKFLAGS_NoNearZ) && !MMDepthWeapon())
	{
		if (!GMMDepthGot)
			MMDepthPoint();
		if (GMMDepthViewNow)
			return;
	}
	// MMD3D11: the clean plate, the matte, the stencil's tags, the wireframe (MMD3D11Passes.cpp)
	const INT MMHow = MMDrawBegin(MMMeshKind(Info), PolyFlags, &Info);
	if (MMHow != 1)
	{
		MMDrawOther(MMHow, [&]() { DrawGouraudPolygon(Frame, Info, Pts, NumPts, PolyFlags, Span); },
			[&]()
			{
				FTransTexture Tmp[32];
				const INT n = Min(NumPts, 32);
				for (INT i = 0; i < n; i++)
					Tmp[i] = *Pts[i];
				MMWireMeshLines(Frame, Tmp, n, 0, &Info);
			});
		return;
	}
	if (GMMWireStrip)
		PolyFlags &= ~MMWireBlend;

	// MMD3D11: Brighter Pawns (MM_ActorHook.cpp)
	Pts = MMPawnLightPoly(Pts, NumPts, PolyFlags, PawnBrightness);
	GMMMeshTris += NumPts - 2;

	Timers.DrawGouraudPolygon.Clock();
	ActiveTimer = &Timers.DrawGouraudPolygon;

	PolyFlags = ApplyPrecedenceRules(PolyFlags);

	CachedTexture* tex = Textures->GetTexture(&Info, !!(PolyFlags & PF_Masked));

	SetPipeline(PolyFlags);
	SetDescriptorSet(PolyFlags, tex);

	float UMult = tex->UMult;
	float VMult = tex->VMult;

	int flags = (PolyFlags & (PF_RenderFog | PF_Translucent | PF_Modulated)) == PF_RenderFog ? 16 : 0;

#ifdef USE_SSE2
	__m128 mflags = _mm_castsi128_ps(_mm_cvtsi32_si128(flags));
	__m128 maskClearW = _mm_castsi128_ps(_mm_setr_epi32(0xffffffff, 0xffffffff, 0xffffffff, 0));
#endif

	auto alloc = ReserveVertices(NumPts, (NumPts - 2) * 3);
	if (alloc.vptr)
	{
		SceneVertex* vptr = alloc.vptr;
		uint32_t* iptr = alloc.iptr;
		uint32_t vpos = alloc.vpos;

#ifdef USE_SSE2
		if (PolyFlags & PF_Modulated)
		{
			SceneVertex* vertex = vptr;
			__m128 color = _mm_set_ps1(1.0f);
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = Pts[i];

				__m128 point = _mm_and_ps(_mm_loadu_ps((float*)&P->Point), maskClearW);
				__m128 fog = _mm_loadu_ps((float*)&P->Fog);
				__m128 pos = _mm_or_ps(_mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 1, 0, 3)), mflags);
				__m128 uvzero = _mm_setr_ps(P->U * UMult, P->V * VMult, 0.0f, 0.0f);
				__m128 uv0 = _mm_shuffle_ps(uvzero, fog, _MM_SHUFFLE(1, 0, 1, 0));
				__m128 uv1 = _mm_shuffle_ps(fog, uvzero, _MM_SHUFFLE(1, 0, 1, 0));

				_mm_store_ps((float*)vertex, pos);
				_mm_store_ps((float*)vertex + 4, uv0);
				_mm_store_ps((float*)vertex + 8, uv1);
				_mm_store_ps((float*)vertex + 12, color);
				vertex++;
			}
		}
		else
		{
			SceneVertex* vertex = vptr;
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = Pts[i];

				__m128 point = _mm_and_ps(_mm_loadu_ps((float*)&P->Point), maskClearW);
				__m128 fog = _mm_loadu_ps((float*)&P->Fog);
				__m128 pos = _mm_or_ps(_mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 1, 0, 3)), mflags);
				__m128 uvzero = _mm_setr_ps(P->U * UMult, P->V * VMult, 0.0f, 0.0f);
				__m128 uv0 = _mm_shuffle_ps(uvzero, fog, _MM_SHUFFLE(1, 0, 1, 0));
				__m128 uv1 = _mm_shuffle_ps(fog, uvzero, _MM_SHUFFLE(1, 0, 1, 0));
				__m128 color = _mm_and_ps(_mm_loadu_ps((float*)&P->Light), maskClearW);
				color = _mm_or_ps(color, _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f));

				_mm_store_ps((float*)vertex, pos);
				_mm_store_ps((float*)vertex + 4, uv0);
				_mm_store_ps((float*)vertex + 8, uv1);
				_mm_store_ps((float*)vertex + 12, color);
				vertex++;
			}
		}
#else
		if (PolyFlags & PF_Modulated)
		{
			SceneVertex* vertex = vptr;

			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = Pts[i];
				vertex->Flags = flags;
				vertex->Position.x = P->Point.X;
				vertex->Position.y = P->Point.Y;
				vertex->Position.z = P->Point.Z;
				vertex->TexCoord.s = P->U * UMult;
				vertex->TexCoord.t = P->V * VMult;
				vertex->TexCoord2.s = P->Fog.X;
				vertex->TexCoord2.t = P->Fog.Y;
				vertex->TexCoord3.s = P->Fog.Z;
				vertex->TexCoord3.t = P->Fog.W;
				vertex->TexCoord4.s = 0.0f;
				vertex->TexCoord4.t = 0.0f;
				vertex->Color.r = 1.0f;
				vertex->Color.g = 1.0f;
				vertex->Color.b = 1.0f;
				vertex->Color.a = 1.0f;
				vertex++;
			}
		}
		else
		{
			SceneVertex* vertex = vptr;
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = Pts[i];
				vertex->Flags = flags;
				vertex->Position.x = P->Point.X;
				vertex->Position.y = P->Point.Y;
				vertex->Position.z = P->Point.Z;
				vertex->TexCoord.s = P->U * UMult;
				vertex->TexCoord.t = P->V * VMult;
				vertex->TexCoord2.s = P->Fog.X;
				vertex->TexCoord2.t = P->Fog.Y;
				vertex->TexCoord3.s = P->Fog.Z;
				vertex->TexCoord3.t = P->Fog.W;
				vertex->TexCoord4.s = 0.0f;
				vertex->TexCoord4.t = 0.0f;
				vertex->Color.r = P->Light.X;
				vertex->Color.g = P->Light.Y;
				vertex->Color.b = P->Light.Z;
				vertex->Color.a = 1.0f;
				vertex++;
			}
		}
#endif

		uint32_t vstart = vpos;
		uint32_t vcount = NumPts;
		for (uint32_t i = vstart + 2; i < vstart + vcount; i++)
		{
			*(iptr++) = vstart;
			*(iptr++) = i - 1;
			*(iptr++) = i;
		}

		UseVertices(NumPts, (NumPts - 2) * 3);
	}

	Stats.GouraudPolygons++;
	Timers.DrawGouraudPolygon.Unclock();
	ActiveTimer = nullptr;

	unguardSlow;
}

#if defined(OLDUNREAL469SDK)

static void EnviroMap(const FSceneNode* Frame, FTransTexture& P, FLOAT UScale, FLOAT VScale)
{
	FVector T = P.Point.UnsafeNormal().MirrorByVector(P.Normal).TransformVectorBy(Frame->Uncoords);
	P.U = (T.X + 1.0f) * 0.5f * 256.0f * UScale;
	P.V = (T.Y + 1.0f) * 0.5f * 256.0f * VScale;
}

void UMMD3D11RenderDevice::DrawGouraudTriangles(const FSceneNode* Frame, const FTextureInfo& Info, FTransTexture* const InPts, INT NumPts, DWORD PolyFlags, DWORD DataFlags, FSpanBuffer* Span)
{
	guardSlow(UMMD3D11RenderDevice::DrawGouraudTriangles);

	if (MMHudHidden()) return;   // MMD3D11: MOVIEHUD 0 (MM_Capture.cpp)
	MMHudOnTop((GUglyHackFlags & HACKFLAGS_NoNearZ) ? 3 : 1);
	// MMD3D11: the first-person weapon - the depth read before it unless
	// wanted, and not in the depth view (MM_Capture.cpp)
	if ((GUglyHackFlags & HACKFLAGS_NoNearZ) && !MMDepthWeapon())
	{
		if (!GMMDepthGot)
			MMDepthPoint();
		if (GMMDepthViewNow)
			return;
	}
	// MMD3D11: the clean plate, the matte, the stencil's tags, the wireframe (MMD3D11Passes.cpp)
	const INT MMHow = MMDrawBegin(MMMeshKind(Info), PolyFlags, &Info);
	if (MMHow != 1)
	{
		// (the motion layer's batch takes the triangles: MM_Fill.cpp)
		GMMFillTriFrame = Frame;
		GMMFillTriPts = InPts;
		GMMFillTriNum = NumPts;
		MMDrawOther(MMHow, [&]() { DrawGouraudTriangles(Frame, Info, InPts, NumPts, PolyFlags, DataFlags, Span); },
			[&]() { MMWireMeshLines(Frame, InPts, NumPts, 1, &Info); });
		GMMFillTriPts = nullptr;
		return;
	}
	if (GMMWireStrip)
		PolyFlags &= ~MMWireBlend;

	FTransTexture* Pts = InPts;
	constexpr INT SceneLimit = (SceneIndexBufferSize/3)*3 + 2;
	constexpr INT PtsMax = SceneVertexBufferSize < SceneLimit ? SceneVertexBufferSize : SceneLimit;
	constexpr INT PtsLimit = (PtsMax/3)*3; // Ensure we not split triangle by partial draw!
	while (NumPts > PtsLimit)
	{
		DrawGouraudTriangles(Frame, Info, Pts, PtsLimit, PolyFlags, DataFlags, Span);
		NumPts -= PtsLimit;
		Pts += PtsLimit;
	}

	if (NumPts < 3) return; // This can apparently happen!!

	// MMD3D11: Brighter Pawns (MM_ActorHook.cpp)
	Pts = MMPawnLightTris(Pts, NumPts, PolyFlags, PawnBrightness);
	GMMMeshTris += NumPts / 3;

	Timers.DrawGouraudTriangles.Clock();
	ActiveTimer = &Timers.DrawGouraudTriangles;

	PolyFlags = ApplyPrecedenceRules(PolyFlags);

	if (PolyFlags & PF_Environment)
	{
		FLOAT UScale = Info.UScale * Info.USize * (1.0f / 256.0f);
		FLOAT VScale = Info.VScale * Info.VSize * (1.0f / 256.0f);

		for (INT i = 0; i < NumPts; i++)
			::EnviroMap(Frame, Pts[i], UScale, VScale);
	}

	CachedTexture* tex = Textures->GetTexture(const_cast<FTextureInfo*>(&Info), !!(PolyFlags & PF_Masked));

	SetPipeline(PolyFlags);
	SetDescriptorSet(PolyFlags, tex);

	float UMult = tex->UMult;
	float VMult = tex->VMult;
	int flags = (PolyFlags & (PF_RenderFog | PF_Translucent | PF_Modulated)) == PF_RenderFog ? 16 : 0;

#ifdef USE_SSE2
	__m128 mflags = _mm_castsi128_ps(_mm_cvtsi32_si128(flags));
	__m128 maskClearW = _mm_castsi128_ps(_mm_setr_epi32(0xffffffff, 0xffffffff, 0xffffffff, 0));
#endif

	auto alloc = ReserveVertices(NumPts, ((NumPts - 2)/3)*3);
	if (alloc.vptr)
	{
		SceneVertex* vptr = alloc.vptr;
		uint32_t* iptr = alloc.iptr;
		uint32_t vpos = alloc.vpos;

#ifdef USE_SSE2
		if (PolyFlags & PF_Modulated)
		{
			SceneVertex* vertex = vptr;
			__m128 color = _mm_set_ps1(1.0f);
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = &Pts[i];

				__m128 point = _mm_and_ps(_mm_loadu_ps((float*)&P->Point), maskClearW);
				__m128 fog = _mm_loadu_ps((float*)&P->Fog);
				__m128 pos = _mm_or_ps(_mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 1, 0, 3)), mflags);
				__m128 uvzero = _mm_setr_ps(P->U * UMult, P->V * VMult, 0.0f, 0.0f);
				__m128 uv0 = _mm_shuffle_ps(uvzero, fog, _MM_SHUFFLE(1, 0, 1, 0));
				__m128 uv1 = _mm_shuffle_ps(fog, uvzero, _MM_SHUFFLE(1, 0, 1, 0));

				_mm_store_ps((float*)vertex, pos);
				_mm_store_ps((float*)vertex + 4, uv0);
				_mm_store_ps((float*)vertex + 8, uv1);
				_mm_store_ps((float*)vertex + 12, color);
				vertex++;
			}
		}
		else
		{
			SceneVertex* vertex = vptr;
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = &Pts[i];

				__m128 point = _mm_and_ps(_mm_loadu_ps((float*)&P->Point), maskClearW);
				__m128 fog = _mm_loadu_ps((float*)&P->Fog);
				__m128 pos = _mm_or_ps(_mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 1, 0, 3)), mflags);
				__m128 uvzero = _mm_setr_ps(P->U * UMult, P->V * VMult, 0.0f, 0.0f);
				__m128 uv0 = _mm_shuffle_ps(uvzero, fog, _MM_SHUFFLE(1, 0, 1, 0));
				__m128 uv1 = _mm_shuffle_ps(fog, uvzero, _MM_SHUFFLE(1, 0, 1, 0));
				__m128 color = _mm_and_ps(_mm_loadu_ps((float*)&P->Light), maskClearW);
				color = _mm_or_ps(color, _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f));

				_mm_store_ps((float*)vertex, pos);
				_mm_store_ps((float*)vertex + 4, uv0);
				_mm_store_ps((float*)vertex + 8, uv1);
				_mm_store_ps((float*)vertex + 12, color);
				vertex++;
			}
		}
#else
		if (PolyFlags & PF_Modulated)
		{
			SceneVertex* vertex = vptr;
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = &Pts[i];
				vertex->Flags = flags;
				vertex->Position.x = P->Point.X;
				vertex->Position.y = P->Point.Y;
				vertex->Position.z = P->Point.Z;
				vertex->TexCoord.s = P->U * UMult;
				vertex->TexCoord.t = P->V * VMult;
				vertex->TexCoord2.s = P->Fog.X;
				vertex->TexCoord2.t = P->Fog.Y;
				vertex->TexCoord3.s = P->Fog.Z;
				vertex->TexCoord3.t = P->Fog.W;
				vertex->TexCoord4.s = 0.0f;
				vertex->TexCoord4.t = 0.0f;
				vertex->Color.r = 1.0f;
				vertex->Color.g = 1.0f;
				vertex->Color.b = 1.0f;
				vertex->Color.a = 1.0f;
				vertex++;
			}
		}
		else
		{
			SceneVertex* vertex = vptr;
			for (INT i = 0; i < NumPts; i++)
			{
				FTransTexture* P = &Pts[i];
				vertex->Flags = flags;
				vertex->Position.x = P->Point.X;
				vertex->Position.y = P->Point.Y;
				vertex->Position.z = P->Point.Z;
				vertex->TexCoord.s = P->U * UMult;
				vertex->TexCoord.t = P->V * VMult;
				vertex->TexCoord2.s = P->Fog.X;
				vertex->TexCoord2.t = P->Fog.Y;
				vertex->TexCoord3.s = P->Fog.Z;
				vertex->TexCoord3.t = P->Fog.W;
				vertex->TexCoord4.s = 0.0f;
				vertex->TexCoord4.t = 0.0f;
				vertex->Color.r = P->Light.X;
				vertex->Color.g = P->Light.Y;
				vertex->Color.b = P->Light.Z;
				vertex->Color.a = 1.0f;
				vertex++;
			}
		}
#endif

		bool mirror = (Frame->Mirror == -1.0);

		size_t vstart = vpos;
		size_t vcount = NumPts;
		size_t icount = 0;

		if (PolyFlags & PF_TwoSided)
		{
			for (uint32_t i = 2; i < vcount; i += 3)
			{
				// If outcoded, skip it.
				if (Pts[i - 2].Flags & Pts[i - 1].Flags & Pts[i].Flags)
					continue;

				*(iptr++) = vstart + i;
				*(iptr++) = vstart + i - 1;
				*(iptr++) = vstart + i - 2;
				icount += 3;
			}
		}
		else
		{
			for (uint32_t i = 2; i < vcount; i += 3)
			{
				// If outcoded, skip it.
				if (Pts[i - 2].Flags & Pts[i - 1].Flags & Pts[i].Flags)
					continue;

				bool backface = FTriple(Pts[i - 2].Point, Pts[i - 1].Point, Pts[i].Point) <= 0.0;
				if (mirror == backface)
				{
					*(iptr++) = vstart + i - 2;
					*(iptr++) = vstart + i - 1;
					*(iptr++) = vstart + i;
					icount += 3;
				}
			}
		}

		UseVertices(vcount, icount);
	}

	Stats.GouraudPolygons++;
	Timers.DrawGouraudTriangles.Unclock();
	ActiveTimer = nullptr;

	unguardSlow;
}

#endif

#if defined(OLDUNREAL469SDK)

void UMMD3D11RenderDevice::DrawTileList(const FSceneNode* Frame, const FTextureInfo& Info, const FTileRect* Tiles, INT NumTiles, FSpanBuffer* Span, FLOAT Z, FPlane ColorArg, FPlane FogArg, DWORD PolyFlags)
{
	guardSlow(UMMD3D11RenderDevice::DrawTileList);
	FPlane Color = MMArg(ColorArg);
	FPlane Fog = MMArg(FogArg);
	if (MMHudHidden()) return;   // MMD3D11: MOVIEHUD 0 (MM_Capture.cpp)
	MMHudOnTop(2);
	// MMD3D11: the matte, the stencil's tags (MMD3D11Passes.cpp)
	const INT MMHow = MMDrawBegin(2, PolyFlags);
	if (MMHow != 1)
	{
		MMDrawOther(MMHow, [&]() { DrawTileList(Frame, Info, Tiles, NumTiles, Span, Z, Color, Fog, PolyFlags); }, []() {});
		return;
	}
	// MMD3D11: HUD lock - the HUD's tiles scaled up (MM_Frame.cpp)
	static TArray<FTileRect> HudTiles;
	if (MMHudScaled(Z) && NumTiles > 0)
	{
		HudTiles.SetSize(NumTiles);
		for (INT t = 0; t < NumTiles; t++)
		{
			FTileRect& T = HudTiles(t);
			T = Tiles[t];
			MMHudSpan(T.X, T.XL);
			MMHudSpan(T.Y, T.YL);
		}
		Tiles = &HudTiles(0);
		PolyFlags = MMHudTextFlags(PolyFlags);
	}
	const DWORD MMTileFlags = MMHudTileFlags(PolyFlags);

	Timers.DrawTile.Clock();
	ActiveTimer = &Timers.DrawTile;

	// stijn: fix for invisible actor icons in ortho viewports
	if (GIsEditor && Frame->Viewport->Actor && (Frame->Viewport->IsOrtho() || Abs(Z) <= SMALL_NUMBER))
	{
		Z = 1.f;
	}

	PolyFlags = ApplyPrecedenceRules(PolyFlags);

	CachedTexture* tex = Textures->GetTexture(const_cast<FTextureInfo*>(&Info), (PolyFlags & PF_Masked) || 
		(Info.Texture && (Info.Texture->PolyFlags & PF_Masked)));
	float UMult = tex->UMult;
	float VMult = tex->VMult;
	int curclampmode = -1;

	SetPipeline(PolyFlags);

	float r, g, b, a;
	if (PolyFlags & PF_Modulated)
	{
		r = 1.0f;
		g = 1.0f;
		b = 1.0f;
	}
	else
	{
		r = Color.X;
		g = Color.Y;
		b = Color.Z;
	}
	a = 1.0f;

	float rfx2z = RFX2 * Z;
	float rfy2z = RFY2 * Z;

	for (INT i = 0; i < NumTiles; i++)
	{
		auto alloc = ReserveVertices(4, 6);
		if (!alloc.vptr)
			break;

		SceneVertex* vptr = alloc.vptr;
		uint32_t* iptr = alloc.iptr;
		uint32_t vpos = alloc.vpos;

		FLOAT X = Tiles[i].X;
		FLOAT Y = Tiles[i].Y;
		FLOAT XL = Tiles[i].XL;
		FLOAT YL = Tiles[i].YL;
		FLOAT U = Tiles[i].U;
		FLOAT V = Tiles[i].V;
		FLOAT UL = Tiles[i].UL;
		FLOAT VL = Tiles[i].VL;

		float u0 = U * UMult;
		float v0 = V * VMult;
		float u1 = (U + UL) * UMult;
		float v1 = (V + VL) * VMult;
		int clamp = (u0 >= 0.0f && u1 <= 1.00001f && v0 >= 0.0f && v1 <= 1.00001f);
		if (clamp != curclampmode)
		{
			SetDescriptorSet(PolyFlags, tex, clamp);
			curclampmode = clamp;
		}

		if (SceneBuffers.Multisample > 1)
		{
			XL = std::floor(X + XL + 0.5f);
			YL = std::floor(Y + YL + 0.5f);
			X = std::floor(X + 0.5f);
			Y = std::floor(Y + 0.5f);
			XL = XL - X;
			YL = YL - Y;
		}

		X -= Frame->FX2;
		Y -= Frame->FY2;
		XL += X;
		YL += Y;
		U *= UMult;
		UL = U + UL * UMult;
		V *= VMult;
		VL = V + VL * VMult;

		vptr[0].Flags = MMTileFlags;
		vptr[0].Position.x = rfx2z * X;
		vptr[0].Position.y = rfy2z * Y;
		vptr[0].Position.z = Z;
		vptr[0].TexCoord.s = U;
		vptr[0].TexCoord.t = V;
		vptr[0].TexCoord2.s = 0.0f;
		vptr[0].TexCoord2.t = 0.0f;
		vptr[0].TexCoord3.s = 0.0f;
		vptr[0].TexCoord3.t = 0.0f;
		vptr[0].TexCoord4.s = 0.0f;
		vptr[0].TexCoord4.t = 0.0f;
		vptr[0].Color.r = r;
		vptr[0].Color.g = g;
		vptr[0].Color.b = b;
		vptr[0].Color.a = a;

		vptr[1].Flags = MMTileFlags;
		vptr[1].Position.x = rfx2z * XL;
		vptr[1].Position.y = rfy2z * Y;
		vptr[1].Position.z = Z;
		vptr[1].TexCoord.s = UL;
		vptr[1].TexCoord.t = V;
		vptr[1].TexCoord2.s = 0.0f;
		vptr[1].TexCoord2.t = 0.0f;
		vptr[1].TexCoord3.s = 0.0f;
		vptr[1].TexCoord3.t = 0.0f;
		vptr[1].TexCoord4.s = 0.0f;
		vptr[1].TexCoord4.t = 0.0f;
		vptr[1].Color.r = r;
		vptr[1].Color.g = g;
		vptr[1].Color.b = b;
		vptr[1].Color.a = a;

		vptr[2].Flags = MMTileFlags;
		vptr[2].Position.x = rfx2z * XL;
		vptr[2].Position.y = rfy2z * YL;
		vptr[2].Position.z = Z;
		vptr[2].TexCoord.s = UL;
		vptr[2].TexCoord.t = VL;
		vptr[2].TexCoord2.s = 0.0f;
		vptr[2].TexCoord2.t = 0.0f;
		vptr[2].TexCoord3.s = 0.0f;
		vptr[2].TexCoord3.t = 0.0f;
		vptr[2].TexCoord4.s = 0.0f;
		vptr[2].TexCoord4.t = 0.0f;
		vptr[2].Color.r = r;
		vptr[2].Color.g = g;
		vptr[2].Color.b = b;
		vptr[2].Color.a = a;

		vptr[3].Flags = MMTileFlags;
		vptr[3].Position.x = rfx2z * X;
		vptr[3].Position.y = rfy2z * YL;
		vptr[3].Position.z = Z;
		vptr[3].TexCoord.s = U;
		vptr[3].TexCoord.t = VL;
		vptr[3].TexCoord2.s = 0.0f;
		vptr[3].TexCoord2.t = 0.0f;
		vptr[3].TexCoord3.s = 0.0f;
		vptr[3].TexCoord3.t = 0.0f;
		vptr[3].TexCoord4.s = 0.0f;
		vptr[3].TexCoord4.t = 0.0f;
		vptr[3].Color.r = r;
		vptr[3].Color.g = g;
		vptr[3].Color.b = b;
		vptr[3].Color.a = a;

		iptr[0] = vpos;
		iptr[1] = vpos + 1;
		iptr[2] = vpos + 2;
		iptr[3] = vpos;
		iptr[4] = vpos + 2;
		iptr[5] = vpos + 3;

		UseVertices(4, 6);
	}

	Stats.Tiles++;
	Timers.DrawTile.Unclock();
	ActiveTimer = nullptr;

	unguardSlow;
}

#endif

void UMMD3D11RenderDevice::DrawTile(FSceneNode* Frame, FTextureInfo& Info, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, class FSpanBuffer* Span, FLOAT Z, FPlane ColorArg, FPlane FogArg, DWORD PolyFlags)
{
	guardSlow(UMMD3D11RenderDevice::DrawTile);
	FPlane Color = MMArg(ColorArg);
	FPlane Fog = MMArg(FogArg);
	if (MMHudHidden()) return;   // MMD3D11: MOVIEHUD 0 (MM_Capture.cpp)
	MMHudOnTop(2);
	// MMD3D11: the matte, the stencil's tags (MMD3D11Passes.cpp)
	const INT MMHow = MMDrawBegin(2, PolyFlags);
	if (MMHow != 1)
	{
		MMDrawOther(MMHow, [&]() { DrawTile(Frame, Info, X, Y, XL, YL, U, V, UL, VL, Span, Z, Color, Fog, PolyFlags); }, []() {});
		return;
	}
	// MMD3D11: HUD lock - the HUD's draws scaled up (MM_Frame.cpp)
	if (MMHudScaled(Z))
	{
		MMHudSpan(X, XL);
		MMHudSpan(Y, YL);
		PolyFlags = MMHudFlags(PolyFlags);
	}
	const DWORD MMTileFlags = MMHudTileFlags(PolyFlags);

	Timers.DrawTile.Clock();
	ActiveTimer = &Timers.DrawTile;

	// stijn: fix for invisible actor icons in ortho viewports
	if (GIsEditor && Frame->Viewport->Actor && (Frame->Viewport->IsOrtho() || Abs(Z) <= SMALL_NUMBER))
	{
		Z = 1.f;
	}

	PolyFlags = ApplyPrecedenceRules(PolyFlags);

	CachedTexture* tex = Textures->GetTexture(&Info, (PolyFlags & PF_Masked) || 
		(Info.Texture && (Info.Texture->PolyFlags & PF_Masked)));
	float UMult = tex->UMult;
	float VMult = tex->VMult;
	float u0 = U * UMult;
	float v0 = V * VMult;
	float u1 = (U + UL) * UMult;
	float v1 = (V + VL) * VMult;
	bool clamp = (u0 >= 0.0f && u1 <= 1.00001f && v0 >= 0.0f && v1 <= 1.00001f);

	SetPipeline(PolyFlags);
	SetDescriptorSet(PolyFlags, tex, clamp);

	if (SceneBuffers.Multisample > 1)
	{
		XL = std::floor(X + XL + 0.5f);
		YL = std::floor(Y + YL + 0.5f);
		X = std::floor(X + 0.5f);
		Y = std::floor(Y + 0.5f);
		XL = XL - X;
		YL = YL - Y;
	}

	auto alloc = ReserveVertices(4, 6);
	if (alloc.vptr)
	{
		SceneVertex* vptr = alloc.vptr;
		uint32_t* iptr = alloc.iptr;
		uint32_t vpos = alloc.vpos;

		float r, g, b, a;
		if (PolyFlags & PF_Modulated)
		{
			r = 1.0f;
			g = 1.0f;
			b = 1.0f;
		}
		else
		{
			r = Color.X;
			g = Color.Y;
			b = Color.Z;
		}
		a = 1.0f;

		float rfx2z = RFX2 * Z;
		float rfy2z = RFY2 * Z;
		X -= Frame->FX2;
		Y -= Frame->FY2;
		XL += X;
		YL += Y;
		U *= UMult;
		UL = U + UL * UMult;
		V *= VMult;
		VL = V + VL * VMult;

		vptr[0].Flags = MMTileFlags;
		vptr[0].Position.x = rfx2z * X;
		vptr[0].Position.y = rfy2z * Y;
		vptr[0].Position.z = Z;
		vptr[0].TexCoord.s = U;
		vptr[0].TexCoord.t = V;
		vptr[0].TexCoord2.s = 0.0f;
		vptr[0].TexCoord2.t = 0.0f;
		vptr[0].TexCoord3.s = 0.0f;
		vptr[0].TexCoord3.t = 0.0f;
		vptr[0].TexCoord4.s = 0.0f;
		vptr[0].TexCoord4.t = 0.0f;
		vptr[0].Color.r = r;
		vptr[0].Color.g = g;
		vptr[0].Color.b = b;
		vptr[0].Color.a = a;

		vptr[1].Flags = MMTileFlags;
		vptr[1].Position.x = rfx2z * XL;
		vptr[1].Position.y = rfy2z * Y;
		vptr[1].Position.z = Z;
		vptr[1].TexCoord.s = UL;
		vptr[1].TexCoord.t = V;
		vptr[1].TexCoord2.s = 0.0f;
		vptr[1].TexCoord2.t = 0.0f;
		vptr[1].TexCoord3.s = 0.0f;
		vptr[1].TexCoord3.t = 0.0f;
		vptr[1].TexCoord4.s = 0.0f;
		vptr[1].TexCoord4.t = 0.0f;
		vptr[1].Color.r = r;
		vptr[1].Color.g = g;
		vptr[1].Color.b = b;
		vptr[1].Color.a = a;

		vptr[2].Flags = MMTileFlags;
		vptr[2].Position.x = rfx2z * XL;
		vptr[2].Position.y = rfy2z * YL;
		vptr[2].Position.z = Z;
		vptr[2].TexCoord.s = UL;
		vptr[2].TexCoord.t = VL;
		vptr[2].TexCoord2.s = 0.0f;
		vptr[2].TexCoord2.t = 0.0f;
		vptr[2].TexCoord3.s = 0.0f;
		vptr[2].TexCoord3.t = 0.0f;
		vptr[2].TexCoord4.s = 0.0f;
		vptr[2].TexCoord4.t = 0.0f;
		vptr[2].Color.r = r;
		vptr[2].Color.g = g;
		vptr[2].Color.b = b;
		vptr[2].Color.a = a;

		vptr[3].Flags = MMTileFlags;
		vptr[3].Position.x = rfx2z * X;
		vptr[3].Position.y = rfy2z * YL;
		vptr[3].Position.z = Z;
		vptr[3].TexCoord.s = U;
		vptr[3].TexCoord.t = VL;
		vptr[3].TexCoord2.s = 0.0f;
		vptr[3].TexCoord2.t = 0.0f;
		vptr[3].TexCoord3.s = 0.0f;
		vptr[3].TexCoord3.t = 0.0f;
		vptr[3].TexCoord4.s = 0.0f;
		vptr[3].TexCoord4.t = 0.0f;
		vptr[3].Color.r = r;
		vptr[3].Color.g = g;
		vptr[3].Color.b = b;
		vptr[3].Color.a = a;

		iptr[0] = vpos;
		iptr[1] = vpos + 1;
		iptr[2] = vpos + 2;
		iptr[3] = vpos;
		iptr[4] = vpos + 2;
		iptr[5] = vpos + 3;

		UseVertices(4, 6);
	}

	Stats.Tiles++;
	Timers.DrawTile.Unclock();
	ActiveTimer = nullptr;

	unguardSlow;
}

vec4 UMMD3D11RenderDevice::ApplyInverseGamma(vec4 color)
{
	if (Viewport->IsOrtho())
		return color;
	float brightness = Clamp(Viewport->GetOuterUClient()->Brightness * 2.0, 0.05, 2.99);
	float gammaRed = Max(brightness + GammaOffset + GammaOffsetRed, 0.001f);
	float gammaGreen = Max(brightness + GammaOffset + GammaOffsetGreen, 0.001f);
	float gammaBlue = Max(brightness + GammaOffset + GammaOffsetBlue, 0.001f);
	return vec4(pow(color.r, gammaRed), pow(color.g, gammaGreen), pow(color.b, gammaBlue), color.a);
}

void UMMD3D11RenderDevice::Draw3DLine(FSceneNode* Frame, FPlane ColorArg, DWORD LineFlags, FVector P1Arg, FVector P2Arg)
{
	guard(UMMD3D11RenderDevice::Draw3DLine);
	FPlane Color = MMArg(ColorArg);
	FVector P1 = MMArg(P1Arg);
	FVector P2 = MMArg(P2Arg);

	P1 = P1.TransformPointBy(Frame->Coords);
	P2 = P2.TransformPointBy(Frame->Coords);
	if (Frame->Viewport->IsOrtho())
	{
		P1.X = (P1.X) / Frame->Zoom + Frame->FX2;
		P1.Y = (P1.Y) / Frame->Zoom + Frame->FY2;
		P1.Z = 1;
		P2.X = (P2.X) / Frame->Zoom + Frame->FX2;
		P2.Y = (P2.Y) / Frame->Zoom + Frame->FY2;
		P2.Z = 1;

		if (Abs(P2.X - P1.X) + Abs(P2.Y - P1.Y) >= 0.2)
		{
			Draw2DLine(Frame, Color, LineFlags, P1, P2);
		}
		else if (Frame->Viewport->Actor->OrthoZoom < ORTHO_LOW_DETAIL)
		{
			Draw2DPoint(Frame, Color, LINE_None, P1.X - 1, P1.Y - 1, P1.X + 1, P1.Y + 1, P1.Z);
		}
	}
	else
	{
#if defined(OLDUNREAL469SDK)
		bool occlude = !!(LineFlags & LINE_DepthCued);
#else
		bool occlude = OccludeLines;
#endif
		// (MMD3D11: a wireframe's lines are drawn as bands, triangles: MMBandUse)
		if (Batch.MMLine)
		{
			SetPipeline(GetPipeline(PF_Highlighted | PF_Occlude));
			MMBandLines = 1;
		}
		else
			SetPipeline(&ScenePass.LinePipeline[occlude]);
		SetDescriptorSet(PF_Highlighted);
		// (MMD3D11: a wireframe's outlines in their colours as the picture's, as MMOpenGL)
		vec4 color = GMMWireNow ? vec4(Color.X, Color.Y, Color.Z, 1.0f) : ApplyInverseGamma(vec4(Color.X, Color.Y, Color.Z, 1.0f));

		auto alloc = ReserveVertices(2, 2);
		if (alloc.vptr)
		{
			SceneVertex* vptr = alloc.vptr;
			uint32_t* iptr = alloc.iptr;
			uint32_t vpos = alloc.vpos;

			vptr[0] = { 0, vec3(P1.X, P1.Y, P1.Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };
			vptr[1] = { 0, vec3(P2.X, P2.Y, P2.Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };

			iptr[0] = vpos;
			iptr[1] = vpos + 1;

			UseVertices(2, 2);
		}
	}

	unguard;
}

void UMMD3D11RenderDevice::Draw2DClippedLine(FSceneNode* Frame, FPlane ColorArg, DWORD LineFlags, FVector P1Arg, FVector P2Arg)
{
	guard(UMMD3D11RenderDevice::Draw2DClippedLine);
	FPlane Color = MMArg(ColorArg);
	FVector P1 = MMArg(P1Arg);
	FVector P2 = MMArg(P2Arg);
	URenderDevice::Draw2DClippedLine(Frame, Color, LineFlags, P1, P2);
	unguard;
}

void UMMD3D11RenderDevice::Draw2DLine(FSceneNode* Frame, FPlane ColorArg, DWORD LineFlags, FVector P1Arg, FVector P2Arg)
{
	guard(UMMD3D11RenderDevice::Draw2DLine);
	FPlane Color = MMArg(ColorArg);
	FVector P1 = MMArg(P1Arg);
	FVector P2 = MMArg(P2Arg);
	if (MMHudHidden()) return;   // MMD3D11: MOVIEHUD 0 (MM_Capture.cpp)
	// MMD3D11: HUD lock - the HUD's lines scaled up (MM_Frame.cpp)
	if (MMHudScaled(P1.Z))
	{
		P1.X *= GMMHudScale;
		P1.Y *= GMMHudScale;
		P2.X *= GMMHudScale;
		P2.Y *= GMMHudScale;
	}

#if defined(OLDUNREAL469SDK)
	bool occlude = !!(LineFlags & LINE_DepthCued);
#else
	bool occlude = OccludeLines;
#endif
	SetPipeline(&ScenePass.LinePipeline[occlude]);
	SetDescriptorSet(PF_Highlighted);
	vec4 color = ApplyInverseGamma(vec4(Color.X, Color.Y, Color.Z, 1.0f));

	auto alloc = ReserveVertices(2, 2);
	if (alloc.vptr)
	{
		SceneVertex* vptr = alloc.vptr;
		uint32_t* iptr = alloc.iptr;
		uint32_t vpos = alloc.vpos;

		vptr[0] = { 0, vec3(RFX2 * P1.Z * (P1.X - Frame->FX2), RFY2 * P1.Z * (P1.Y - Frame->FY2), P1.Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };
		vptr[1] = { 0, vec3(RFX2 * P2.Z * (P2.X - Frame->FX2), RFY2 * P2.Z * (P2.Y - Frame->FY2), P2.Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };

		iptr[0] = vpos;
		iptr[1] = vpos + 1;

		UseVertices(2, 2);
	}

	unguard;
}

void UMMD3D11RenderDevice::Draw2DPoint(FSceneNode* Frame, FPlane ColorArg, DWORD LineFlags, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z)
{
	guard(UMMD3D11RenderDevice::Draw2DPoint);
	FPlane Color = MMArg(ColorArg);
	if (MMHudHidden()) return;   // MMD3D11: MOVIEHUD 0 (MM_Capture.cpp)

	// Hack to fix UED selection problem with selection brush
	if (GIsEditor) Z = 1.0f;

#if defined(OLDUNREAL469SDK)
	bool occlude = !!(LineFlags & LINE_DepthCued);
#else
	bool occlude = OccludeLines;
#endif
	SetPipeline(&ScenePass.PointPipeline[occlude]);
	SetDescriptorSet(PF_Highlighted);
	vec4 color = ApplyInverseGamma(vec4(Color.X, Color.Y, Color.Z, 1.0f));

	auto alloc = ReserveVertices(4, 6);
	if (alloc.vptr)
	{
		SceneVertex* vptr = alloc.vptr;
		uint32_t* iptr = alloc.iptr;
		uint32_t vpos = alloc.vpos;

		vptr[0] = { 0, vec3(RFX2 * Z * (X1 - Frame->FX2 - 0.5f), RFY2 * Z * (Y1 - Frame->FY2 - 0.5f), Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };
		vptr[1] = { 0, vec3(RFX2 * Z * (X2 - Frame->FX2 + 0.5f), RFY2 * Z * (Y1 - Frame->FY2 - 0.5f), Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };
		vptr[2] = { 0, vec3(RFX2 * Z * (X2 - Frame->FX2 + 0.5f), RFY2 * Z * (Y2 - Frame->FY2 + 0.5f), Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };
		vptr[3] = { 0, vec3(RFX2 * Z * (X1 - Frame->FX2 - 0.5f), RFY2 * Z * (Y2 - Frame->FY2 + 0.5f), Z), vec2(0.0f), vec2(0.0f), vec2(0.0f), vec2(0.0f), color };

		iptr[0] = vpos;
		iptr[1] = vpos + 1;
		iptr[2] = vpos + 2;
		iptr[3] = vpos;
		iptr[4] = vpos + 2;
		iptr[5] = vpos + 3;

		UseVertices(4, 6);
	}

	unguard;
}

void UMMD3D11RenderDevice::ClearZ(FSceneNode* Frame)
{
	guard(UMMD3D11RenderDevice::ClearZ);

	DrawBatches();

	Context->ClearDepthStencilView(SceneBuffers.DepthBufferView, D3D11_CLEAR_DEPTH, 1.0f, 0);
	MMBgClearZ();   // MMD3D11: the layers behind the scenes too (MMD3D11Layers.cpp)

	unguard;
}

void UMMD3D11RenderDevice::GetStats(TCHAR* Result)
{
	guard(UMMD3D11RenderDevice::GetStats);
	Result[0] = 0;
	unguard;
}

void UMMD3D11RenderDevice::ReadPixels(FColor* Pixels)
{
	guard(UMMD3D11RenderDevice::ReadPixels);

	UnmapVertices();

	ID3D11Texture2D* stagingTexture = nullptr;

	D3D11_TEXTURE2D_DESC texDesc = {};
	texDesc.Usage = D3D11_USAGE_STAGING;
	texDesc.BindFlags = 0;
	texDesc.Width = SceneBuffers.Width;
	texDesc.Height = SceneBuffers.Height;
	texDesc.MipLevels = 1;
	texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	texDesc.SampleDesc.Count = 1;
	texDesc.SampleDesc.Quality = 0;
	texDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	HRESULT result = Device->CreateTexture2D(&texDesc, nullptr, &stagingTexture);
	if (FAILED(result))
		return;
	SetDebugName(stagingTexture, "ReadPixels.StagingTexture");

	if (GammaCorrectScreenshots)
	{
		ID3D11RenderTargetView* rtvs[1] = { SceneBuffers.PPImageView[1].get() };
		Context->OMSetRenderTargets(1, rtvs, nullptr);

		D3D11_VIEWPORT viewport = {};
		viewport.Width = CurrentSizeX;
		viewport.Height = CurrentSizeY;
		viewport.MaxDepth = 1.0f;
		Context->RSSetViewports(1, &viewport);

		PresentPushConstants pushconstants = GetPresentPushConstants();

		// Select present shader based on what the user is actually using
		int presentShader = 0;
		if (GammaMode != 0) presentShader = 1;

		UINT stride = sizeof(vec2);
		UINT offset = 0;
		ID3D11Buffer* vertexBuffers[1] = { PresentPass.PPStepVertexBuffer.get() };
		ID3D11Buffer* cbs[1] = { PresentPass.PresentConstantBuffer.get() };
		ID3D11ShaderResourceView* psResources[] = { SceneBuffers.PPImageShaderView[0] };
		Context->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);
		Context->IASetInputLayout(PresentPass.PPStepLayout);
		Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		Context->VSSetShader(PresentPass.PPStep, nullptr, 0);
		Context->RSSetState(PresentPass.RasterizerState);
		Context->PSSetShader(PresentPass.Present[presentShader], nullptr, 0);
		Context->PSSetConstantBuffers(0, 1, cbs);
		Context->PSSetShaderResources(0, 1, psResources);
		Context->OMSetDepthStencilState(PresentPass.DepthStencilState, 0);
		Context->OMSetBlendState(PresentPass.BlendState, nullptr, 0xffffffff);
		Context->UpdateSubresource(PresentPass.PresentConstantBuffer, 0, nullptr, &pushconstants, 0, 0);
		Context->Draw(6, 0);

		Context->CopyResource(stagingTexture, SceneBuffers.PPImage[1]);
	}
	else
	{
		Context->CopyResource(stagingTexture, SceneBuffers.PPImage[0]);
	}

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	result = Context->Map(stagingTexture, 0, D3D11_MAP_READ, 0, &mapped);
	if (SUCCEEDED(result))
	{
		uint8_t* srcpixels = (uint8_t*)mapped.pData;
		int w = CurrentSizeX;
		int h = CurrentSizeY;
		void* data = Pixels;

		for (int y = 0; y < h; y++)
		{
			int desty = GammaCorrectScreenshots ? y : (h - y - 1);
			uint8_t* dest = (uint8_t*)data + desty * w * 4;
			uint16_t* src = (uint16_t*)(srcpixels + y * mapped.RowPitch);
			for (int x = 0; x < w; x++)
			{
				float red = halfToFloatSimple(*(src++));
				float green = halfToFloatSimple(*(src++));
				float blue = halfToFloatSimple(*(src++));
				float alpha = halfToFloatSimple(*(src++));

				dest[0] = (int)clamp(std::round(blue * 255.0f), 0.0f, 255.0f);
				dest[1] = (int)clamp(std::round(green * 255.0f), 0.0f, 255.0f);
				dest[2] = (int)clamp(std::round(red * 255.0f), 0.0f, 255.0f);
				dest[3] = (int)clamp(std::round(alpha * 255.0f), 0.0f, 255.0f);
				dest += 4;
			}
		}

		Context->Unmap(stagingTexture, 0);
	}

	stagingTexture->Release();

	if (IsLocked)
		MapVertices(false);

	unguard;
}

void UMMD3D11RenderDevice::EndFlash()
{
	guard(UMMD3D11RenderDevice::EndFlash);
	// MMD3D11: the depth for a depth map and the depth view, the world drawn
	// (MM_Capture.cpp); then bloom on it, before the flash and the HUD
	if (GMMWireNow)
		MMWireEnd();           // MMD3D11: the wireframe's outlines; the weapon and HUD as ever
	else
		MMBgWireFlush();       // MMD3D11: the wire layer's (MMD3D11Layers.cpp)
	MMFillFlush();             // MMD3D11: the motion layer's batch (MM_Fill.cpp)
	MMDepthPoint();
	MMWireColor(vec4(0.0f));   // MMD3D11: what follows the world draws normally (a matte frame)
	MMStencil(0, 0);           // MMD3D11: the world's tags are done
	MMBloomScene();
	// MMD3D11: only with ScreenFlashes, as MMOpenGL (off by default)
	if (ScreenFlashes && !GMMMatte && (FlashScale != FPlane(0.5f, 0.5f, 0.5f, 0.0f) || FlashFog != FPlane(0.0f, 0.0f, 0.0f, 0.0f)))
	{
		DrawBatches();

		vec4 color(FlashFog.X, FlashFog.Y, FlashFog.Z, 1.0f - Min(FlashScale.X * 2.0f, 1.0f));
		vec2 zero2(0.0f);

		SceneConstants.ObjectToProjection = mat4::identity();
		SceneConstants.NearClip = vec4(0.0f, 0.0f, 0.0f, 1.0f);
		Context->UpdateSubresource(ScenePass.ConstantBuffer, 0, nullptr, &SceneConstants, 0, 0);

		SetPipeline(PF_Highlighted);
		SetDescriptorSet(0);

		auto alloc = ReserveVertices(4, 6);
		if (alloc.vptr)
		{
			SceneVertex* vptr = alloc.vptr;
			uint32_t* iptr = alloc.iptr;
			uint32_t vpos = alloc.vpos;

			vptr[0] = { 0, vec3(-1.0f, -1.0f, 0.0f), zero2, zero2, zero2, zero2, color };
			vptr[1] = { 0, vec3(1.0f, -1.0f, 0.0f), zero2, zero2, zero2, zero2, color };
			vptr[2] = { 0, vec3(1.0f,  1.0f, 0.0f), zero2, zero2, zero2, zero2, color };
			vptr[3] = { 0, vec3(-1.0f,  1.0f, 0.0f), zero2, zero2, zero2, zero2, color };

			iptr[0] = vpos;
			iptr[1] = vpos + 1;
			iptr[2] = vpos + 2;
			iptr[3] = vpos;
			iptr[4] = vpos + 2;
			iptr[5] = vpos + 3;

			UseVertices(4, 6);
		}

		DrawBatches();
		if (CurrentFrame)
			SetSceneNode(CurrentFrame);
	}
	GMMWorldDone = 1;   // MMD3D11: the world is done; the weapon and HUD follow
	MMHudLockFrame();   // MMD3D11: the HUD laid out as on the screen (MM_Frame.cpp)
	MMFillHudCopy(0);   // MMD3D11: the frame before the weapon and HUD (MM_Fill.cpp)
	unguard;
}

// MMD3D11: the scene shader's flag for a HUD draw scaled by the HUD lock -
// 256 crisp (sharp bilinear), 512 text with smoothed edges - with
// MMOpenGL's marks taken off the PolyFlags.
DWORD UMMD3D11RenderDevice::MMHudTileFlags(DWORD& PolyFlags)
{
	DWORD Flags = 0;
	if (PolyFlags & PF_HudCrisp)
		Flags = 256;
	if (PolyFlags & PF_HudText)
		Flags = 512;
	PolyFlags &= ~(PF_HudCrisp | PF_HudText);
	return Flags;
}

// MMD3D11: after the world a mesh was drawn (the gun in first person) and no
// tile since. The gun is drawn with a depth of its own (ClearZ), and the
// HUD's tiles are depth-tested: where a gun pokes through the near plane its
// depth beats the tiles and it is drawn over the HUD. So the first tile
// after such a mesh clears the depth, as MMOpenGL does (MM_Device.cpp).
// Kind: 1 mesh, 2 tile, 3 first-person weapon.
void UMMD3D11RenderDevice::MMHudOnTop(INT Kind)
{
	if (!GMMWorldDone)
		return;
	if (Kind == 1 || Kind == 3)
		MMHudMeshSeen = 1;
	else if (Kind == 2 && MMHudMeshSeen)
	{
		DrawBatches();
		Context->ClearDepthStencilView(SceneBuffers.DepthBufferView, D3D11_CLEAR_DEPTH, 1.0f, 0);
		MMHudMeshSeen = 0;
	}
}

void UMMD3D11RenderDevice::SetSceneNode(FSceneNode* Frame)
{
	guardSlow(UMMD3D11RenderDevice::SetSceneNode);

	// MMD3D11: a wireframe frame's outlines so far drawn with the scene
	// node they belong to; nothing seen through a child node (sky, mirror)
	// is in it (MM_Wire.cpp)
	if (!MMInRestore)
	{
		if (GMMWireNow)
			MMWireFlush();
		else
			MMBgWireFlush();   // the wire layer's (MMD3D11Layers.cpp)
		MMFillFlush();         // the motion layer's batch, with its scene node's view (MM_Fill.cpp)
		GMMWireChild = Frame && Frame->Parent != nullptr;
	}

	DrawBatches();

	CurrentFrame = Frame;
	Aspect = Frame->FY / Frame->FX;
	RProjZ = (float)appTan(radians(Viewport->Actor->FovAngle) * 0.5);
	RFX2 = 2.0f * RProjZ / Frame->FX;
	RFY2 = 2.0f * RProjZ * Aspect / Frame->FY;

	SceneViewport = {};
	SceneViewport.TopLeftX = Frame->XB;
	SceneViewport.TopLeftY = SceneBuffers.Height - Frame->YB - Frame->Y;
	SceneViewport.Width = Frame->X;
	SceneViewport.Height = Frame->Y;
	SceneViewport.MinDepth = 0.1f;
	SceneViewport.MaxDepth = 1.0f;
	Context->RSSetViewports(1, &SceneViewport);

	SceneConstants.ObjectToProjection = mat4::frustum(-RProjZ, RProjZ, -Aspect * RProjZ, Aspect * RProjZ, 1.0f, 32768.0f, handedness::left, clipzrange::zero_positive_w);
	SceneConstants.NearClip = vec4(Frame->NearClip.X, Frame->NearClip.Y, Frame->NearClip.Z, -Frame->NearClip.W);

	Context->UpdateSubresource(ScenePass.ConstantBuffer, 0, nullptr, &SceneConstants, 0, 0);

	// MMD3D11: a wireframe frame starts here (MMD3D11Passes.cpp); the main
	// view's camera, for the motion layer (MM_Fill.cpp)
	if (GMMWirePending && !MMInRestore)
		MMWireFrameBegin();
	if (GMMBg[MM_BG_FILL].Now && !MMInRestore && Frame && !Frame->Parent && !Frame->Viewport->IsOrtho())
		MMFillCamera(Frame->Coords, RProjZ, Aspect, (FLOAT)Frame->XB, (FLOAT)(SceneBuffers.Height - Frame->Y - Frame->YB), (FLOAT)Frame->X, (FLOAT)Frame->Y);

	unguardSlow;
}

void UMMD3D11RenderDevice::PrecacheTexture(FTextureInfo& Info, DWORD PolyFlags)
{
	guard(UMMD3D11RenderDevice::PrecacheTexture);
	PolyFlags = ApplyPrecedenceRules(PolyFlags);
	Textures->GetTexture(&Info, !!(PolyFlags & PF_Masked));
	unguard;
}

void UMMD3D11RenderDevice::ClearTextureCache()
{
	Textures->ClearCache();
}

void UMMD3D11RenderDevice::AddDrawBatch()
{
	if (Batch.SceneIndexStart != SceneIndexPos)
	{
		Batch.SceneIndexEnd = SceneIndexPos;
		QueuedBatches.push_back(Batch);
		Batch.SceneIndexStart = SceneIndexPos;
	}
}

void UMMD3D11RenderDevice::DrawBatches(bool nextBuffer)
{
	AddDrawBatch();

	if (ActiveTimer)
		ActiveTimer->Unclock();
	Timers.DrawBatches.Clock();

	UnmapVertices();

	for (const DrawBatchEntry& entry : QueuedBatches)
		DrawEntry(entry);
	QueuedBatches.clear();

	MapVertices(nextBuffer);

	if (nextBuffer)
	{
		SceneVertexPos = 0;
		SceneIndexPos = 0;
		Stats.BuffersUsed++;
	}

	Batch.SceneIndexStart = SceneIndexPos;

	Timers.DrawBatches.Unclock();
	if (ActiveTimer)
		ActiveTimer->Clock();
}

void UMMD3D11RenderDevice::DrawEntry(const DrawBatchEntry& entry)
{
	size_t icount = entry.SceneIndexEnd - entry.SceneIndexStart;

	ID3D11ShaderResourceView* views[5] =
	{
		entry.Tex->View,
		entry.Lightmap->View,
		entry.Macrotex->View,
		entry.Detailtex->View,
		entry.Fogmap->View
	};

	ID3D11SamplerState* samplers[5] =
	{
		ScenePass.Samplers[entry.TexSamplerMode],
		ScenePass.Samplers[0],
		ScenePass.Samplers[entry.MacrotexSamplerMode],
		ScenePass.Samplers[entry.DetailtexSamplerMode],
		ScenePass.Samplers[0]
	};

	if (SceneViewport.MinDepth != entry.Pipeline->MinDepth || SceneViewport.MaxDepth != entry.Pipeline->MaxDepth)
	{
		SceneViewport.MinDepth = entry.Pipeline->MinDepth;
		SceneViewport.MaxDepth = entry.Pipeline->MaxDepth;
		Context->RSSetViewports(1, &SceneViewport);
	}

	Context->PSSetSamplers(0, 5, samplers);
	Context->PSSetShaderResources(0, 5, views);
	Context->PSSetShader(entry.Pipeline->PixelShader, nullptr, 0);
	MMWireColorSend(entry.WireColor);
	MMWireStateSend(entry);
	if (entry.MMLayer != MMBoundTarget)
		MMBgTarget(entry.MMLayer);

	// MMD3D11: the stencil's tags and X-ray's marks (MMD3D11Passes.cpp)
	if (entry.MMStencilMode)
	{
		Context->OMSetBlendState(MMStencilColour(entry.MMStencilMode) ? entry.Pipeline->BlendState.get() : MMNoColourState(), nullptr, 0xffffffff);
		Context->OMSetDepthStencilState(MMStencilState(entry.Pipeline->DepthStencilState, entry.MMStencilMode), entry.MMStencilRef);
	}
	else
	{
		Context->OMSetBlendState(entry.Pipeline->BlendState, nullptr, 0xffffffff);
		Context->OMSetDepthStencilState(entry.Pipeline->DepthStencilState, 0);
	}

	Context->IASetPrimitiveTopology(entry.Pipeline->PrimitiveTopology);

	Context->DrawIndexed(icount, entry.SceneIndexStart, 0);
	Stats.DrawCalls++;
}

void UMMD3D11RenderDevice::CreateVertexShader(ComPtr<ID3D11VertexShader>& outShader, const std::string& shaderName, ComPtr<ID3D11InputLayout>& outInputLayout, const std::string& inputLayoutName, const std::vector<D3D11_INPUT_ELEMENT_DESC>& elements, const std::string& filename, const std::vector<std::string> defines)
{
	std::vector<uint8_t> bytecode = CompileHlsl(filename, "vs", defines);
	HRESULT result = Device->CreateVertexShader(bytecode.data(), bytecode.size(), nullptr, outShader.TypedInitPtr());
	ThrowIfFailed(result, ("CreateVertexShader(" + shaderName + ") failed").c_str());
	SetDebugName(outShader, shaderName.c_str());

	result = Device->CreateInputLayout(elements.data(), (UINT)elements.size(), bytecode.data(), bytecode.size(), outInputLayout.TypedInitPtr());
	ThrowIfFailed(result, ("CreateInputLayout(" + inputLayoutName + ") failed").c_str());
	SetDebugName(outInputLayout, inputLayoutName.c_str());
}

void UMMD3D11RenderDevice::CreatePixelShader(ComPtr<ID3D11PixelShader>& outShader, const std::string& shaderName, const std::string& filename, const std::vector<std::string> defines)
{
	std::vector<uint8_t> bytecode = CompileHlsl(filename, "ps", defines);
	HRESULT result = Device->CreatePixelShader(bytecode.data(), bytecode.size(), nullptr, outShader.TypedInitPtr());
	ThrowIfFailed(result, ("CreatePixelShader(" + shaderName + ") failed").c_str());
	SetDebugName(outShader, shaderName.c_str());
}

void UMMD3D11RenderDevice::SetDebugName(ID3D11Device* obj, const char* name)
{
	if (UseDebugLayer)
		obj->SetPrivateData(WKPDID_D3DDebugObjectName, strlen(name), name);
}

void UMMD3D11RenderDevice::SetDebugName(ID3D11DeviceChild* obj, const char* name)
{
	if (UseDebugLayer)
		obj->SetPrivateData(WKPDID_D3DDebugObjectName, strlen(name), name);
}

std::vector<uint8_t> UMMD3D11RenderDevice::CompileHlsl(const std::string& filename, const std::string& shadertype, const std::vector<std::string> defines)
{
	std::string code = FileResource::readAllText(filename);

	std::string target;
	switch (FeatureLevel)
	{
	default:
	case D3D_FEATURE_LEVEL_11_1: target = shadertype + "_5_0"; break;
	case D3D_FEATURE_LEVEL_11_0: target = shadertype + "_5_0"; break;
	case D3D_FEATURE_LEVEL_10_1: target = shadertype + "_4_1"; break;
	case D3D_FEATURE_LEVEL_10_0: target = shadertype + "_4_0"; break;
	}

	std::vector<D3D_SHADER_MACRO> macros;
	for (const std::string& define : defines)
	{
		D3D_SHADER_MACRO macro = {};
		macro.Name = define.c_str();
		macro.Definition = "1";
		macros.push_back(macro);
	}
	macros.push_back({});

	ComPtr<ID3DBlob> blob;
	ComPtr<ID3DBlob> errors;
	HRESULT result = D3DCompile(code.data(), code.size(), filename.c_str(), macros.data(), nullptr, "main", target.c_str(), D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blob.TypedInitPtr(), errors.TypedInitPtr());
	if (FAILED(result))
	{
		std::string msg((const char*)errors->GetBufferPointer(), errors->GetBufferSize());
		if (!msg.empty() && msg.back() == 0) msg.pop_back();
		throw std::runtime_error("Could not compile shader '" + filename + "':" + msg);
	}
	ThrowIfFailed(result, "D3DCompile failed");

	std::vector<uint8_t> bytecode;
	bytecode.resize(blob->GetBufferSize());
	memcpy(bytecode.data(), blob->GetBufferPointer(), bytecode.size());
	return bytecode;
}
