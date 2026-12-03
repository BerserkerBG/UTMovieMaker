/*=============================================================================
	MM_Present.cpp: frames to the screen through a DXGI swap chain (Windows).

	DXGIPresent=True: the finished frame is not shown with SwapBuffers. The
	final blits draw into a GL stage buffer (GMMPresentFBO) the size of the
	window. At the swap the stage is blitted, upside down, into a D3D11
	texture shared with GL through WGL_NV_DX_interop2, which is copied into
	the back buffer of a flip-model swap chain (FLIP_DISCARD, tearing allowed
	with SwapInterval 0) and presented. (Sharing the back buffer itself was
	tried: on NVIDIA the frames then go through DWM composition and stall for
	300 ms every few frames, and the game hangs on exit.) Windows can then
	hand the frame straight to the display (independent flip) while overlays,
	capture tools and alt-tab still see it, without the driver's "layered on
	DXGI swap chain" setting.

	The frame queue: the swap chain is waitable. After each Present the game
	waits on its frame-latency object (MaxFramesQueued 1 or 2 frames, 0 = 3)
	before the next frame starts, so the wait comes before input is read
	instead of inside the next Present (MMPresentWait, from MM_Time.cpp's
	MMQueueAfterSwap; MMOpenGL's own fence is not used while DXGI presents).

	Each step of the present is timed for MOVIESTATS.

	Anything that fails is logged once and the device goes back to
	SwapBuffers for the rest of the session. Sharing is tried on a small
	texture before the swap chain is made, so a driver that cannot share
	leaves the window as it was.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

GLuint GMMPresentFBO = 0;

// The present's steps, per frame, for MOVIESTATS.
namespace MMPresentTime
{
	enum { Before, Queue, Lock, Blit, Unlock, Copy, Present, Steps };
	static const TCHAR* Names[Steps] = { TEXT("frame work"), TEXT("queue wait"), TEXT("interop lock"), TEXT("blit"), TEXT("interop unlock"), TEXT("copy"), TEXT("Present") };
	static const INT Rows = 1200;
	static FLOAT  T[Rows][Steps];
	static INT    Count = 0, Head = 0;
	static DOUBLE LastEnd = 0.0;

	static void Add(const FLOAT* Row)
	{
		for (INT i = 0; i < Steps; i++)
			T[Head][i] = Row[i];
		Head = (Head + 1) % Rows;
		Count = Min(Count + 1, Rows);
	}
}

void MMPresentStatsReset()
{
	MMPresentTime::Count = MMPresentTime::Head = 0;
	MMPresentTime::LastEnd = 0.0;
}

static int MMCmpFloat(const void* A, const void* B)
{
	const FLOAT X = *(const FLOAT*)A, Y = *(const FLOAT*)B;
	return X < Y ? -1 : X > Y ? 1 : 0;
}

void MMPresentStats(FOutputDevice& Ar)
{
	using namespace MMPresentTime;
	if (Count < 10)
		return;
	static FLOAT V[Rows];
	FString Line = FString::Printf(TEXT("MMOpenGL: DXGI present steps, last %d frames, ms mean/50%%/99%%/longest:"), Count);
	for (INT k = 0; k < Steps; k++)
	{
		DOUBLE Sum = 0.0;
		for (INT i = 0; i < Count; i++)
		{
			V[i] = T[i][k];
			Sum += V[i];
		}
		qsort(V, Count, sizeof(FLOAT), MMCmpFloat);
		Line += FString::Printf(TEXT(" %s %.3f/%.3f/%.3f/%.3f;"), Names[k], Sum / Count, V[Count / 2], V[Count * 99 / 100], V[Count - 1]);
	}
	Ar.Log(*Line);
	if (&Ar != GLog)
		GLog->Log(*Line);
}

#if __WIN32__
#include <dxgi1_5.h>

namespace MMDxgi
{
	// IIDs kept here so no GUID library is needed.
	static const IID IidDxgiDevice  = { 0x54ec77fa, 0x1377, 0x44e6, { 0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c } };
	static const IID IidFactory2    = { 0x50c83a1c, 0xe072, 0x4c48, { 0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0xa6, 0xd0 } };
	static const IID IidFactory5    = { 0x7632e1f5, 0xee65, 0x4dca, { 0x87, 0xfd, 0x84, 0xcd, 0x75, 0xf8, 0x83, 0x8d } };
	static const IID IidSwapChain2  = { 0xa8be2ac4, 0x199f, 0x4946, { 0xb3, 0x31, 0x79, 0x59, 0x9f, 0xb9, 0x8d, 0xe7 } };
	static const IID IidTexture2D   = { 0x6f15aaf2, 0xd208, 0x4e89, { 0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c } };

	static UBOOL Failed = 0;             // given up for this session
	static UBOOL On = 0;                 // swap chain up, frames go through it
	static HWND  Wnd = NULL;
	static HGLRC Ctx = NULL;             // the GL context the objects below belong to
	static INT   W = 0, H = 0;
	static UBOOL Tearing = 0;
	static UINT  ChainFlags = 0;
	static INT   Latency = -1;
	static HANDLE Waitable = NULL;
	static UBOOL GLShown = 0;            // frames already went through SwapBuffers this session
	static INT   Stuck = 0, Nudges = 0;  // frame-latency waits timed out in a row; window nudges so far

	static ID3D11Device*        Dev = nullptr;
	static ID3D11DeviceContext* Imm = nullptr;
	static IDXGIFactory2*       Factory = nullptr;
	static IDXGISwapChain1*     Chain = nullptr;
	static IDXGISwapChain2*     Chain2 = nullptr;
	static ID3D11Texture2D*     Target = nullptr;   // the shared texture
	static HANDLE               InteropDev = NULL;
	static HANDLE               InteropTarget = NULL;
	static GLuint               TargetTex = 0, TargetRB = 0, TargetFBO = 0;
	static GLuint               StageRB = 0, StageFBO = 0;
	static UBOOL                StageFromWindow = 0;   // this frame drew straight into the window's framebuffer

	template<class T> static void DxRelease(T*& P) { if (P) { P->lpVtbl->Release(P); P = nullptr; } }

	static void ReleaseSized(UBOOL GLAlive)
	{
		if (InteropTarget && InteropDev && GLAlive)
			FOpenGLBase::wglDXUnregisterObjectNV(InteropDev, InteropTarget);
		InteropTarget = NULL;
		if (GLAlive)
		{
			if (TargetFBO) FOpenGLBase::glDeleteFramebuffers(1, &TargetFBO);
			if (TargetTex) FOpenGLBase::glDeleteTextures(1, &TargetTex);
			if (TargetRB)  FOpenGLBase::glDeleteRenderbuffers(1, &TargetRB);
			if (StageFBO)  FOpenGLBase::glDeleteFramebuffers(1, &StageFBO);
			if (StageRB)   FOpenGLBase::glDeleteRenderbuffers(1, &StageRB);
		}
		TargetFBO = TargetTex = TargetRB = StageFBO = StageRB = 0;
		DxRelease(Target);
	}

	static void ReleaseAll(UBOOL GLAlive)
	{
		ReleaseSized(GLAlive);
		if (InteropDev && GLAlive)
			FOpenGLBase::wglDXCloseDeviceNV(InteropDev);
		InteropDev = NULL;
		if (Waitable)
			CloseHandle(Waitable);
		Waitable = NULL;
		DxRelease(Chain2);
		DxRelease(Chain);
		DxRelease(Factory);
		if (Imm)
		{
			Imm->lpVtbl->ClearState(Imm);
			Imm->lpVtbl->Flush(Imm);
		}
		DxRelease(Imm);
		DxRelease(Dev);
		On = 0;
		Wnd = NULL;
		Ctx = NULL;
		W = H = 0;
		Latency = -1;
		GMMPresentFBO = 0;
	}

	static void GiveUp(const TCHAR* Why, HRESULT Hr)
	{
		debugf(NAME_Init, TEXT("MMOpenGL: DXGI presentation unavailable (%s, 0x%08X); frames go through SwapBuffers"), Why, (DWORD)Hr);
		ReleaseAll(wglGetCurrentContext() == Ctx);
		Failed = 1;
	}

	static ID3D11Texture2D* NewTexture(INT TW, INT TH)
	{
		D3D11_TEXTURE2D_DESC D = {};
		D.Width = TW;
		D.Height = TH;
		D.MipLevels = 1;
		D.ArraySize = 1;
		D.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		D.SampleDesc.Count = 1;
		D.Usage = D3D11_USAGE_DEFAULT;
		D.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		ID3D11Texture2D* T = nullptr;
		if (FAILED(Dev->lpVtbl->CreateTexture2D(Dev, &D, nullptr, &T)))
			return nullptr;
		return T;
	}

	// Registers Target with GL (as a renderbuffer, else as a texture) and
	// attaches it to TargetFBO. Leaves nothing behind on failure.
	static UBOOL ShareTarget()
	{
		GLint PrevFB = 0, PrevRB = 0;
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevFB);
		FOpenGLBase::glGetIntegerv(GL_RENDERBUFFER_BINDING, &PrevRB);

		FOpenGLBase::glGenRenderbuffers(1, &TargetRB);
		InteropTarget = FOpenGLBase::wglDXRegisterObjectNV(InteropDev, Target, TargetRB, GL_RENDERBUFFER, WGL_ACCESS_WRITE_DISCARD_NV);
		if (!InteropTarget)
		{
			FOpenGLBase::glDeleteRenderbuffers(1, &TargetRB);
			TargetRB = 0;
			FOpenGLBase::glGenTextures(1, &TargetTex);
			InteropTarget = FOpenGLBase::wglDXRegisterObjectNV(InteropDev, Target, TargetTex, GL_TEXTURE_2D, WGL_ACCESS_WRITE_DISCARD_NV);
			if (!InteropTarget)
			{
				FOpenGLBase::glDeleteTextures(1, &TargetTex);
				TargetTex = 0;
				return 0;
			}
		}

		UBOOL Ok = 0;
		FOpenGLBase::glGenFramebuffers(1, &TargetFBO);
		if (FOpenGLBase::wglDXLockObjectsNV(InteropDev, 1, &InteropTarget))
		{
			FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, TargetFBO);
			if (TargetRB)
				FOpenGLBase::glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, TargetRB);
			else
				FOpenGLBase::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, TargetTex, 0);
			Ok = FOpenGLBase::glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE;
			FOpenGLBase::wglDXUnlockObjectsNV(InteropDev, 1, &InteropTarget);
		}
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevFB);
		FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)PrevRB);
		if (!Ok)
		{
			FOpenGLBase::wglDXUnregisterObjectNV(InteropDev, InteropTarget);
			InteropTarget = NULL;
			FOpenGLBase::glDeleteFramebuffers(1, &TargetFBO);
			if (TargetRB) FOpenGLBase::glDeleteRenderbuffers(1, &TargetRB);
			if (TargetTex) FOpenGLBase::glDeleteTextures(1, &TargetTex);
			TargetFBO = TargetRB = TargetTex = 0;
		}
		return Ok;
	}

	// The stage and the shared texture, at W x H.
	static UBOOL MakeSized(INT NewW, INT NewH)
	{
		Target = NewTexture(NewW, NewH);
		if (!Target) { GiveUp(TEXT("shared texture"), 0); return 0; }
		if (!ShareTarget()) { GiveUp(TEXT("wglDXRegisterObjectNV"), (HRESULT)GetLastError()); return 0; }

		GLint PrevFB = 0, PrevRB = 0;
		FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevFB);
		FOpenGLBase::glGetIntegerv(GL_RENDERBUFFER_BINDING, &PrevRB);
		FOpenGLBase::glGenRenderbuffers(1, &StageRB);
		FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER, StageRB);
		FOpenGLBase::glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, NewW, NewH);
		FOpenGLBase::glGenFramebuffers(1, &StageFBO);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, StageFBO);
		FOpenGLBase::glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, StageRB);
		const UBOOL Ok = FOpenGLBase::glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE;
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevFB);
		FOpenGLBase::glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)PrevRB);
		if (!Ok) { GiveUp(TEXT("stage framebuffer incomplete"), 0); return 0; }

		W = NewW;
		H = NewH;
		return 1;
	}

	// Whether GL and this D3D11 device can share at all, on a small texture,
	// before anything is done to the window.
	static UBOOL Probe()
	{
		Target = NewTexture(16, 16);
		if (!Target)
			return 0;
		const UBOOL Ok = ShareTarget();
		ReleaseSized(1);
		return Ok;
	}

	static void ClientSize(HWND Hw, INT& X, INT& Y)
	{
		RECT R = {};
		GetClientRect(Hw, &R);
		X = R.right - R.left;
		Y = R.bottom - R.top;
	}

	static UBOOL Create(HWND Hw, INT CW, INT CH)
	{
		Ctx = wglGetCurrentContext();
		HRESULT Hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
			nullptr, 0, D3D11_SDK_VERSION, &Dev, nullptr, &Imm);
		if (FAILED(Hr)) { GiveUp(TEXT("D3D11CreateDevice"), Hr); return 0; }

		IDXGIDevice* DxDev = nullptr;
		IDXGIAdapter* Adapter = nullptr;
		DXGI_ADAPTER_DESC AD = {};
		Hr = Dev->lpVtbl->QueryInterface(Dev, IidDxgiDevice, (void**)&DxDev);
		if (SUCCEEDED(Hr))
			Hr = DxDev->lpVtbl->GetAdapter(DxDev, &Adapter);
		if (SUCCEEDED(Hr))
		{
			Adapter->lpVtbl->GetDesc(Adapter, &AD);
			Hr = Adapter->lpVtbl->GetParent(Adapter, IidFactory2, (void**)&Factory);
		}
		DxRelease(Adapter);
		DxRelease(DxDev);
		if (FAILED(Hr)) { GiveUp(TEXT("DXGI factory"), Hr); return 0; }

		InteropDev = FOpenGLBase::wglDXOpenDeviceNV(Dev);
		if (!InteropDev) { GiveUp(TEXT("wglDXOpenDeviceNV: the OpenGL driver cannot share with this D3D11 device"), (HRESULT)GetLastError()); return 0; }
		if (!Probe()) { GiveUp(TEXT("the OpenGL driver cannot share a D3D11 texture"), (HRESULT)GetLastError()); return 0; }

		Tearing = 0;
		{
			IDXGIFactory5* F5 = nullptr;
			if (SUCCEEDED(Factory->lpVtbl->QueryInterface(Factory, IidFactory5, (void**)&F5)))
			{
				BOOL Allow = FALSE;
				if (SUCCEEDED(F5->lpVtbl->CheckFeatureSupport(F5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &Allow, sizeof(Allow))))
					Tearing = Allow ? 1 : 0;
				DxRelease(F5);
			}
		}
		ChainFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (Tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);

		DXGI_SWAP_CHAIN_DESC1 SD = {};
		SD.Width = CW;
		SD.Height = CH;
		SD.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		SD.SampleDesc.Count = 1;
		SD.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		SD.BufferCount = 2;
		SD.Scaling = DXGI_SCALING_NONE;
		SD.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
		SD.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
		SD.Flags = ChainFlags;
		Hr = Factory->lpVtbl->CreateSwapChainForHwnd(Factory, (IUnknown*)Dev, Hw, &SD, nullptr, nullptr, &Chain);
		if (FAILED(Hr))
		{
			SD.Scaling = DXGI_SCALING_STRETCH;
			Hr = Factory->lpVtbl->CreateSwapChainForHwnd(Factory, (IUnknown*)Dev, Hw, &SD, nullptr, nullptr, &Chain);
		}
		if (FAILED(Hr)) { GiveUp(TEXT("CreateSwapChainForHwnd: the window may already have a swap chain, e.g. from the driver's layered presentation"), Hr); return 0; }
		Factory->lpVtbl->MakeWindowAssociation(Factory, Hw, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);

		Hr = Chain->lpVtbl->QueryInterface(Chain, IidSwapChain2, (void**)&Chain2);
		if (FAILED(Hr)) { GiveUp(TEXT("IDXGISwapChain2"), Hr); return 0; }
		Waitable = Chain2->lpVtbl->GetFrameLatencyWaitableObject(Chain2);
		if (!Waitable) { GiveUp(TEXT("frame latency waitable object"), 0); return 0; }

		if (!MakeSized(CW, CH))
			return 0;

		Wnd = Hw;
		On = 1;
		Stuck = Nudges = 0;
		debugf(NAME_Init, TEXT("MMOpenGL: DXGI presentation on: flip model, %dx%d, waitable, tearing %s, on %s"),
			CW, CH, Tearing ? TEXT("allowed") : TEXT("not supported"), AD.Description);
		return 1;
	}

	static void SetLatency(INT Frames)
	{
		if (Frames == Latency || !Chain2)
			return;
		Latency = Frames;
		Chain2->lpVtbl->SetMaximumFrameLatency(Chain2, Frames);
	}
}

UBOOL MMPresentDXGI()
{
	return MMDxgi::On;
}

// Switched on during a session, after frames went through SwapBuffers, the
// screen keeps showing the last GL frame until the game loses focus once (a
// click on another monitor or alt-tab: the screen goes black for a moment and
// then shows the swap chain). The focus is bounced the same way: a 1x1
// window of ours over the game's corner takes the focus for a moment and
// hands it back. Done from a short-lived thread: from the render thread, the
// window messages would come back into the renderer in the middle of a frame;
// from another thread they wait for the game's message loop.
static LRESULT CALLBACK MMPresentFocusProc(HWND Hw, UINT Msg, WPARAM W, LPARAM L)
{
	return DefWindowProcW(Hw, Msg, W, L);
}

static void MMPresentPump(DWORD Ms)
{
	const DWORD End = GetTickCount() + Ms;
	while ((LONG)(End - GetTickCount()) > 0)
	{
		MSG M;
		while (PeekMessageW(&M, NULL, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&M);
			DispatchMessageW(&M);
		}
		Sleep(10);
	}
}

static DWORD WINAPI MMPresentNudgeThread(LPVOID Param)
{
	const HWND Game = (HWND)Param;
	HINSTANCE Inst = GetModuleHandleW(NULL);
	WNDCLASSW Wc = {};
	Wc.lpfnWndProc = MMPresentFocusProc;
	Wc.hInstance = Inst;
	Wc.lpszClassName = L"MMOpenGLFocus";
	RegisterClassW(&Wc);   // fails harmlessly when already registered

	RECT R = {};
	GetWindowRect(Game, &R);
	HWND Tmp = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MMOpenGLFocus", L"", WS_POPUP,
		R.left, R.top, 1, 1, NULL, NULL, Inst, NULL);
	if (!Tmp)
		return 0;
	ShowWindow(Tmp, SW_SHOW);
	SetForegroundWindow(Tmp);
	MMPresentPump(150);
	SetForegroundWindow(Game);
	DestroyWindow(Tmp);
	MMPresentPump(20);
	return 0;
}

static void MMPresentNudge()
{
	using namespace MMDxgi;
	if (!Wnd)
		return;
	AllowSetForegroundWindow(ASFW_ANY);
	HANDLE T = CreateThread(NULL, 0, MMPresentNudgeThread, (LPVOID)Wnd, 0, NULL);
	if (T)
		CloseHandle(T);
	Nudges++;
	debugf(NAME_Init, TEXT("MMOpenGL: DXGI presentation: focus bounced (%d) so the screen takes the swap chain's frames"), Nudges);
}

// After the swap: the wait for the swap chain's frame latency, before the
// next frame starts. Returns the seconds waited.
DOUBLE MMPresentWait()
{
	using namespace MMDxgi;
	if (!On || !Waitable)
		return 0.0;
	const DOUBLE T0 = appSecondsNew();
	if (WaitForSingleObjectEx(Waitable, 100, TRUE) == WAIT_TIMEOUT)
	{
		if (++Stuck >= 2 && Nudges < 2)
		{
			MMPresentNudge();
			Stuck = 0;
		}
	}
	else
		Stuck = 0;
	return appSecondsNew() - T0;
}

// Wine: its ntdll has wine_get_version, Windows' never does. Logged once.
// DXGI presentation is not tried under Wine (its OpenGL cannot share with
// D3D11 the way this needs).
static UBOOL MMUnderWine()
{
	static INT Wine = -1;
	if (Wine < 0)
	{
		typedef const char* (CDECL* FWineVersion)();
		HMODULE Nt = GetModuleHandleW(L"ntdll.dll");
		FWineVersion Ver = Nt ? (FWineVersion)GetProcAddress(Nt, "wine_get_version") : nullptr;
		Wine = Ver ? 1 : 0;
		if (Wine)
		{
			const char* V = Ver();
			debugf(NAME_Init, TEXT("MMOpenGL: running under Wine %s; frames go through SwapBuffers"), V ? appFromAnsi(V) : TEXT("?"));
		}
	}
	return Wine;
}

// Whether the frame must end in a blit (into the stage), checked when the
// main framebuffer is set up.
UBOOL UOpenGLRenderDevice::MMPresentWanted()
{
	return !MMUnderWine() && DXGIPresent && !GIsEditor && !MMDxgi::Failed
		&& FOpenGLBase::SUPPORTS_WGL_NV_DX_interop2 && FOpenGLBase::wglDXOpenDeviceNV;
}

// Before the final blit: the swap chain made or fitted to the window, and the
// blit pointed at the stage.
void UOpenGLRenderDevice::MMPresentPrepare()
{
	using namespace MMDxgi;
	guard(UOpenGLRenderDevice::MMPresentPrepare);
	GMMPresentFBO = 0;
	StageFromWindow = 0;
	if (!MMPresentWanted() || !Viewport)
	{
		if (On)
			ReleaseAll(wglGetCurrentContext() == Ctx);
		return;
	}

	HWND Hw = (HWND)Viewport->GetWindow();
	if (!Hw)
		return;
	if (On && (Hw != Wnd || wglGetCurrentContext() != Ctx))
	{
		debugf(NAME_Init, TEXT("MMOpenGL: DXGI presentation: new window or context, swap chain made again"));
		ReleaseAll(wglGetCurrentContext() == Ctx);
	}

	INT CW, CH;
	ClientSize(Hw, CW, CH);
	if (!On)
	{
		if (CW <= 0 || CH <= 0 || !Create(Hw, CW, CH))
			return;
	}
	else if (CW > 0 && CH > 0 && (CW != W || CH != H))
	{
		ReleaseSized(1);
		HRESULT Hr = Chain->lpVtbl->ResizeBuffers(Chain, 0, CW, CH, DXGI_FORMAT_UNKNOWN, ChainFlags);
		if (FAILED(Hr)) { GiveUp(TEXT("ResizeBuffers"), Hr); return; }
		if (!MakeSized(CW, CH))
			return;
	}

	const INT Q = Clamp(MaxFramesQueued, 0, 2);
	SetLatency(Q > 0 ? Q : 3);

	// A frame drawn without the offscreen framebuffer is already in the
	// window's own buffer; it is copied to the stage at the swap.
	StageFromWindow = (PrimaryRenderTarget == RENDERTARGET_System);
	if (StageFromWindow)
		return;

	GMMPresentFBO = StageFBO;

	// Black first: the blit can leave borders (MOVIERES letterbox).
	GLint PrevDraw = 0, Mask[4], Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_COLOR_WRITEMASK, Mask);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, StageFBO);
	FOpenGLBase::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	FOpenGLBase::glDisable(GL_SCISSOR_TEST);
	FOpenGLBase::glClearColor(0.f, 0.f, 0.f, 1.f);   // Lock sets it again next frame
	FOpenGLBase::glClear(GL_COLOR_BUFFER_BIT);
	if (Scissor)
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	FOpenGLBase::glColorMask(Mask[0], Mask[1], Mask[2], Mask[3]);
	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
	unguard;
}

// At the swap. Returns whether the frame went out through DXGI; if not, the
// caller swaps the GL window's buffers (the stage was copied there).
UBOOL UOpenGLRenderDevice::MMPresentShow()
{
	using namespace MMDxgi;
	guard(UOpenGLRenderDevice::MMPresentShow);
	if (!On)
	{
		GLShown = 1;
		return 0;
	}

	FLOAT Row[MMPresentTime::Steps] = {};
	DOUBLE T0 = appSecondsNew();
	if (MMPresentTime::LastEnd > 0.0)
		Row[MMPresentTime::Before] = (FLOAT)((T0 - MMPresentTime::LastEnd - GMMQueueLastWait) * 1000.0);
	Row[MMPresentTime::Queue] = (FLOAT)(GMMQueueLastWait * 1000.0);
	auto Mark = [&](INT Step) { const DOUBLE T1 = appSecondsNew(); Row[Step] = (FLOAT)((T1 - T0) * 1000.0); T0 = T1; };

	GLint PrevDraw = 0, PrevRead = 0, Scissor = 0;
	FOpenGLBase::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &PrevDraw);
	FOpenGLBase::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &PrevRead);
	FOpenGLBase::glGetIntegerv(GL_SCISSOR_TEST, &Scissor);
	FOpenGLBase::glDisable(GL_SCISSOR_TEST);

	if (StageFromWindow)
	{
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, 0);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, StageFBO);
		FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}

	UBOOL Shown = 0;
	const UBOOL Locked = FOpenGLBase::wglDXLockObjectsNV(InteropDev, 1, &InteropTarget);
	Mark(MMPresentTime::Lock);
	if (Locked)
	{
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, StageFBO);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, TargetFBO);
		FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, H, W, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		Mark(MMPresentTime::Blit);
		FOpenGLBase::wglDXUnlockObjectsNV(InteropDev, 1, &InteropTarget);
		Mark(MMPresentTime::Unlock);

		ID3D11Texture2D* Back = nullptr;
		HRESULT Hr = Chain->lpVtbl->GetBuffer(Chain, 0, IidTexture2D, (void**)&Back);
		if (SUCCEEDED(Hr))
		{
			Imm->lpVtbl->CopyResource(Imm, (ID3D11Resource*)Back, (ID3D11Resource*)Target);
			DxRelease(Back);
		}
		Mark(MMPresentTime::Copy);
		if (SUCCEEDED(Hr))
		{
			const UINT Sync = SwapInterval != 0 ? (UINT)Clamp(Abs(SwapInterval), 1, 4) : 0;
			const UINT Flags = (Sync == 0 && Tearing) ? DXGI_PRESENT_ALLOW_TEARING : 0;
			Hr = Chain->lpVtbl->Present(Chain, Sync, Flags);
			Mark(MMPresentTime::Present);
		}
		if (SUCCEEDED(Hr))
			Shown = 1;
		else
			GiveUp(TEXT("Present"), Hr);
	}
	else
		GiveUp(TEXT("wglDXLockObjectsNV"), (HRESULT)GetLastError());

	if (!Shown && StageFBO)
	{
		// Last frame through the window's own buffers.
		FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, StageFBO);
		FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, 0);
		FOpenGLBase::glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}

	FOpenGLBase::glBindFramebuffer(GL_DRAW_FRAMEBUFFER_EXT, (GLuint)PrevDraw);
	FOpenGLBase::glBindFramebuffer(GL_READ_FRAMEBUFFER_EXT, (GLuint)PrevRead);
	if (Scissor)
		FOpenGLBase::glEnable(GL_SCISSOR_TEST);
	if (Shown)
	{
		MMPresentTime::LastEnd = appSecondsNew();
		MMPresentTime::Add(Row);
		// The first frame after switching on during a session.
		if (GLShown && Nudges == 0)
			MMPresentNudge();
	}
	return Shown;
	unguard;
}

void UOpenGLRenderDevice::MMPresentStop()
{
	using namespace MMDxgi;
	if (Dev || On)
		ReleaseAll(wglGetCurrentContext() == Ctx);
}

#else

UBOOL MMPresentDXGI() { return 0; }
DOUBLE MMPresentWait() { return 0.0; }
UBOOL UOpenGLRenderDevice::MMPresentWanted() { return 0; }
void  UOpenGLRenderDevice::MMPresentPrepare() {}
UBOOL UOpenGLRenderDevice::MMPresentShow() { return 0; }
void  UOpenGLRenderDevice::MMPresentStop() {}

#endif
