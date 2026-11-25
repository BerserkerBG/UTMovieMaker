/*=============================================================================
	MM_LiveAudio.cpp: the game's own sound, recorded as it is heard, for a
	live recording (MM_Live.cpp) - nothing added between the game and the
	speakers, so no delay.

	Windows 10 2004 and later: WASAPI's process loopback - the sound of this
	process alone (not Discord, not the browser), as Windows mixes it. Where
	Windows (or Wine) has no process loopback: the loopback of the default
	speakers, everything the computer plays (How says so).
	Linux: PulseAudio's monitor of one stream (pa_stream_set_monitor_stream),
	the game's own, found by its process id; PipeWire answers the same
	calls. libpulse is loaded when a recording starts, so the renderer needs
	nothing more to run.

	The samples go to the video file's sound track (MMVidAudioPush), 48 kHz
	float stereo. The track is kept as long as the recording's wall-clock
	time: a stretch with no packets (nothing playing) is filled with silence,
	so sound and picture stay together.
=============================================================================*/

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <chrono>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#define MMV_IMPORT extern "C" __declspec(dllexport)
#else
#include <dlfcn.h>
#include <unistd.h>
#include <pulse/pulseaudio.h>
#define MMV_IMPORT extern "C" __attribute__((visibility("default")))
#endif

MMV_IMPORT void MMVidAudioPush(const float* Samples, int Frames);
MMV_IMPORT int  MMVidAudioBegin(int Rate);

namespace MMLiveAudio
{
	static const int Rate = 48000;

	static std::thread       Worker;
	static std::atomic<bool> Quit(false);
	static std::mutex        Lock;
	static std::wstring      Error;
	static std::wstring      HowSaid;         // what is recorded, when not the game alone
	static long long         Pushed = 0;      // frames handed on
	static std::chrono::steady_clock::time_point Start;

	// Silence up to the wall clock, less a little: the packets come every
	// few milliseconds, and a gap is only filled once it is plainly one.
	static void Pad()
	{
		const double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
		const long long Want = (long long)(Secs * Rate) - Rate / 10;
		if (Want <= Pushed)
			return;
		std::vector<float> Zero((size_t)(Want - Pushed) * 2, 0.0f);
		MMVidAudioPush(Zero.data(), (int)(Want - Pushed));
		Pushed = Want;
	}

	static void Push(const float* S, int Frames)
	{
		if (Frames <= 0)
			return;
		MMVidAudioPush(S, Frames);
		Pushed += Frames;
	}

#ifdef _WIN32
	// ActivateAudioInterfaceAsync's answer.
	class FActivated : public IActivateAudioInterfaceCompletionHandler, public IAgileObject
	{
	public:
		LONG         Refs = 1;
		HANDLE       Done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		HRESULT      Result = E_FAIL;
		IAudioClient* Client = nullptr;

		STDMETHODIMP QueryInterface(REFIID Id, void** Out) override
		{
			if (Id == __uuidof(IUnknown) || Id == __uuidof(IActivateAudioInterfaceCompletionHandler))
				*Out = static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
			else if (Id == __uuidof(IAgileObject))
				*Out = static_cast<IAgileObject*>(this);
			else
			{
				*Out = nullptr;
				return E_NOINTERFACE;
			}
			AddRef();
			return S_OK;
		}
		STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&Refs); }
		STDMETHODIMP_(ULONG) Release() override
		{
			const LONG R = InterlockedDecrement(&Refs);
			if (!R)
			{
				CloseHandle(Done);
				delete this;
			}
			return R;
		}
		STDMETHODIMP ActivateCompleted(IActivateAudioInterfaceAsyncOperation* Op) override
		{
			HRESULT Hr = E_FAIL;
			IUnknown* Got = nullptr;
			if (SUCCEEDED(Op->GetActivateResult(&Hr, &Got)) && SUCCEEDED(Hr) && Got)
				Hr = Got->QueryInterface(__uuidof(IAudioClient), (void**)&Client);
			if (Got)
				Got->Release();
			Result = Hr;
			SetEvent(Done);
			return S_OK;
		}
	};

	typedef HRESULT (WINAPI *FActivateFn)(LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**);

	static std::wstring Hex(HRESULT Hr)
	{
		wchar_t B[32];
		swprintf(B, 32, L"0x%08X", (unsigned)Hr);
		return B;
	}

	// The capture, on its own thread (COM is set up there). Ready is told
	// once it records or has failed.
	static void Run(std::atomic<int>* Ready)
	{
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		IAudioClient* Client = nullptr;
		IAudioCaptureClient* Capture = nullptr;
		HANDLE Event = nullptr;
		std::wstring Why;
		do
		{
			HMODULE Mmdev = LoadLibraryW(L"Mmdevapi.dll");
			FActivateFn Activate = Mmdev ? (FActivateFn)GetProcAddress(Mmdev, "ActivateAudioInterfaceAsync") : nullptr;
			if (!Activate)
			{
				Why = L"this Windows cannot record one program's sound (Windows 10 version 2004 or later can)";
				break;
			}
			AUDIOCLIENT_ACTIVATION_PARAMS P = {};
			P.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
			P.ProcessLoopbackParams.TargetProcessId = GetCurrentProcessId();
			P.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
			PROPVARIANT V = {};
			V.vt = VT_BLOB;
			V.blob.cbSize = sizeof(P);
			V.blob.pBlobData = (BYTE*)&P;
			FActivated* Handler = new FActivated();
			IActivateAudioInterfaceAsyncOperation* Op = nullptr;
			HRESULT Hr = Activate(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &V, Handler, &Op);
			if (SUCCEEDED(Hr) && WaitForSingleObject(Handler->Done, 5000) == WAIT_OBJECT_0)
				Hr = Handler->Result;
			else if (SUCCEEDED(Hr))
				Hr = E_FAIL;
			Client = SUCCEEDED(Hr) ? Handler->Client : nullptr;
			if (Op)
				Op->Release();
			Handler->Release();
			if (!Client)
			{
				// everything the default speakers play, then
				IMMDeviceEnumerator* En = nullptr;
				IMMDevice* Dev = nullptr;
				HRESULT H2 = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&En);
				if (SUCCEEDED(H2))
					H2 = En->GetDefaultAudioEndpoint(eRender, eConsole, &Dev);
				if (SUCCEEDED(H2))
					H2 = Dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&Client);
				if (Dev)
					Dev->Release();
				if (En)
					En->Release();
				if (FAILED(H2))
					Client = nullptr;
				if (!Client)
				{
					Why = L"Windows would not record the game's sound (" + Hex(Hr) + L", " + Hex(H2) + L")";
					break;
				}
				std::lock_guard<std::mutex> L(Lock);
				HowSaid = L"everything the computer plays (this Windows cannot record the game alone)";
			}
			WAVEFORMATEX F = {};
			F.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
			F.nChannels = 2;
			F.nSamplesPerSec = Rate;
			F.wBitsPerSample = 32;
			F.nBlockAlign = 8;
			F.nAvgBytesPerSec = Rate * 8;
			Hr = Client->Initialize(AUDCLNT_SHAREMODE_SHARED,
				AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
				200000, 0, &F, nullptr);
			Event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
			if (SUCCEEDED(Hr))
				Hr = Client->SetEventHandle(Event);
			if (SUCCEEDED(Hr))
				Hr = Client->GetService(__uuidof(IAudioCaptureClient), (void**)&Capture);
			if (SUCCEEDED(Hr))
				Hr = Client->Start();
			if (FAILED(Hr))
			{
				Why = (HowSaid.empty() ? L"the game's sound could not be recorded (" : L"the computer's sound could not be recorded (") + Hex(Hr) + L")";
				break;
			}
		}
		while (false);

		if (!Why.empty())
		{
			{
				std::lock_guard<std::mutex> L(Lock);
				Error = Why;
			}
			*Ready = -1;
		}
		else
		{
			Start = std::chrono::steady_clock::now();
			*Ready = 1;
			while (!Quit)
			{
				WaitForSingleObject(Event, 50);
				UINT32 Next = 0;
				while (SUCCEEDED(Capture->GetNextPacketSize(&Next)) && Next > 0)
				{
					BYTE* Data = nullptr;
					UINT32 Frames = 0;
					DWORD Flags = 0;
					if (FAILED(Capture->GetBuffer(&Data, &Frames, &Flags, nullptr, nullptr)))
						break;
					if (Flags & AUDCLNT_BUFFERFLAGS_SILENT)
					{
						std::vector<float> Zero((size_t)Frames * 2, 0.0f);
						Push(Zero.data(), (int)Frames);
					}
					else
						Push((const float*)Data, (int)Frames);
					Capture->ReleaseBuffer(Frames);
				}
				Pad();
			}
			Client->Stop();
		}
		if (Capture)
			Capture->Release();
		if (Client)
			Client->Release();
		if (Event)
			CloseHandle(Event);
		CoUninitialize();
	}
#else
	// libpulse, by name, when a recording starts.
	#define MMPA_FUNCS(X) \
		X(pa_threaded_mainloop_new) X(pa_threaded_mainloop_free) X(pa_threaded_mainloop_start) X(pa_threaded_mainloop_stop) \
		X(pa_threaded_mainloop_lock) X(pa_threaded_mainloop_unlock) X(pa_threaded_mainloop_get_api) \
		X(pa_context_new) X(pa_context_connect) X(pa_context_get_state) X(pa_context_disconnect) X(pa_context_unref) \
		X(pa_context_get_sink_input_info_list) X(pa_context_get_sink_info_by_index) \
		X(pa_operation_get_state) X(pa_operation_unref) X(pa_proplist_gets) \
		X(pa_stream_new) X(pa_stream_set_monitor_stream) X(pa_stream_connect_record) X(pa_stream_get_state) \
		X(pa_stream_peek) X(pa_stream_drop) X(pa_stream_disconnect) X(pa_stream_unref)
	struct FPulse
	{
		#define MMPA_PTR(N) decltype(&::N) N = nullptr;
		MMPA_FUNCS(MMPA_PTR)
		#undef MMPA_PTR
	};
	static FPulse Pa;
	static void* PaLib = nullptr;

	static bool LoadPulse(std::wstring& Why)
	{
		if (PaLib)
			return true;
		void* L = dlopen("libpulse.so.0", RTLD_NOW | RTLD_LOCAL);
		if (!L)
		{
			Why = L"no PulseAudio or PipeWire sound server library (libpulse.so.0) to record the game's sound with";
			return false;
		}
		#define MMPA_GET(N) Pa.N = (decltype(Pa.N))dlsym(L, #N); if (!Pa.N) { Why = L"libpulse.so.0 is too old (no " #N ")"; dlclose(L); return false; }
		MMPA_FUNCS(MMPA_GET)
		#undef MMPA_GET
		PaLib = L;
		return true;
	}

	struct FFind
	{
		uint32_t Input = PA_INVALID_INDEX, Sink = PA_INVALID_INDEX;
		std::string Monitor;
	};

	static void OnInput(pa_context*, const pa_sink_input_info* I, int Eol, void* User)
	{
		FFind* F = (FFind*)User;
		if (Eol > 0 || !I || F->Input != PA_INVALID_INDEX)
			return;
		const char* Pid = Pa.pa_proplist_gets(I->proplist, PA_PROP_APPLICATION_PROCESS_ID);
		if (Pid && atoi(Pid) == (int)getpid())
		{
			F->Input = I->index;
			F->Sink = I->sink;
		}
	}

	static void OnSink(pa_context*, const pa_sink_info* I, int Eol, void* User)
	{
		if (Eol > 0 || !I || !I->monitor_source_name)
			return;
		((FFind*)User)->Monitor = I->monitor_source_name;
	}

	static bool Wait(pa_threaded_mainloop* M, pa_operation* Op)
	{
		if (!Op)
			return false;
		while (Pa.pa_operation_get_state(Op) == PA_OPERATION_RUNNING)
		{
			Pa.pa_threaded_mainloop_unlock(M);
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
			Pa.pa_threaded_mainloop_lock(M);
		}
		Pa.pa_operation_unref(Op);
		return true;
	}

	static void Run(std::atomic<int>* Ready)
	{
		std::wstring Why;
		pa_threaded_mainloop* M = nullptr;
		pa_context* C = nullptr;
		pa_stream* S = nullptr;
		do
		{
			if (!LoadPulse(Why))
				break;
			M = Pa.pa_threaded_mainloop_new();
			C = M ? Pa.pa_context_new(Pa.pa_threaded_mainloop_get_api(M), "MMOpenGL live sound") : nullptr;
			if (!C || Pa.pa_context_connect(C, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0 || Pa.pa_threaded_mainloop_start(M) < 0)
			{
				Why = L"no sound server to record the game's sound from";
				break;
			}
			Pa.pa_threaded_mainloop_lock(M);
			for (int t = 0; t < 2500; t++)
			{
				const pa_context_state_t St = Pa.pa_context_get_state(C);
				if (St == PA_CONTEXT_READY || !PA_CONTEXT_IS_GOOD(St))
					break;
				Pa.pa_threaded_mainloop_unlock(M);
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
				Pa.pa_threaded_mainloop_lock(M);
			}
			FFind F;
			if (Pa.pa_context_get_state(C) == PA_CONTEXT_READY)
			{
				Wait(M, Pa.pa_context_get_sink_input_info_list(C, OnInput, &F));
				if (F.Sink != PA_INVALID_INDEX)
					Wait(M, Pa.pa_context_get_sink_info_by_index(C, F.Sink, OnSink, &F));
			}
			if (F.Input == PA_INVALID_INDEX || F.Monitor.empty())
			{
				Pa.pa_threaded_mainloop_unlock(M);
				Why = (Pa.pa_context_get_state(C) == PA_CONTEXT_READY)
					? L"the sound server has no sound of the game's to record (its audio device plays elsewhere)"
					: L"could not reach the sound server";
				break;
			}
			pa_sample_spec Spec = { PA_SAMPLE_FLOAT32LE, (uint32_t)Rate, 2 };
			S = Pa.pa_stream_new(C, "UT live recording", &Spec, nullptr);
			bool Ok = S && Pa.pa_stream_set_monitor_stream(S, F.Input) == 0;
			pa_buffer_attr A = { (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)(Rate / 100 * 8) };
			Ok = Ok && Pa.pa_stream_connect_record(S, F.Monitor.c_str(), &A, PA_STREAM_ADJUST_LATENCY) == 0;
			Pa.pa_threaded_mainloop_unlock(M);
			if (!Ok)
			{
				Why = L"the sound server would not record the game's sound";
				break;
			}
		}
		while (false);

		if (!Why.empty())
		{
			{
				std::lock_guard<std::mutex> L(Lock);
				Error = Why;
			}
			*Ready = -1;
		}
		else
		{
			Start = std::chrono::steady_clock::now();
			*Ready = 1;
			while (!Quit)
			{
				Pa.pa_threaded_mainloop_lock(M);
				for (;;)
				{
					const void* Data = nullptr;
					size_t Bytes = 0;
					if (Pa.pa_stream_peek(S, &Data, &Bytes) < 0 || Bytes == 0)
						break;
					if (Data)
						Push((const float*)Data, (int)(Bytes / 8));
					else
					{
						std::vector<float> Zero(Bytes / 4, 0.0f);   // a hole in the stream
						Push(Zero.data(), (int)(Bytes / 8));
					}
					Pa.pa_stream_drop(S);
				}
				Pa.pa_threaded_mainloop_unlock(M);
				Pad();
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		}
		if (M)
		{
			Pa.pa_threaded_mainloop_lock(M);
			if (S)
			{
				Pa.pa_stream_disconnect(S);
				Pa.pa_stream_unref(S);
			}
			if (C)
				Pa.pa_context_disconnect(C);
			Pa.pa_threaded_mainloop_unlock(M);
			Pa.pa_threaded_mainloop_stop(M);
			if (C)
				Pa.pa_context_unref(C);
			Pa.pa_threaded_mainloop_free(M);
		}
	}
#endif
}

// Starts recording the game's sound into the recording's video file. False:
// Why says why not. How: what is recorded, when it is more than the game
// (else empty). Plain buffers: the engine's side allocates with its own heap.
static void Put(wchar_t* Out, int Len, const std::wstring& S)
{
	if (!Out || Len <= 0)
		return;
	wcsncpy(Out, S.c_str(), Len - 1);
	Out[Len - 1] = 0;
}

bool MMLiveAudioBegin(wchar_t* Why, wchar_t* How, int Len)
{
	using namespace MMLiveAudio;
	Put(Why, Len, L"");
	Put(How, Len, L"");
	if (Worker.joinable())
		return true;
	if (!MMVidAudioBegin(Rate))
	{
		Put(Why, Len, L"the recording writes no video file to put sound in");
		return false;
	}
	Quit = false;
	Pushed = 0;
	Error.clear();
	HowSaid.clear();
	static std::atomic<int> Ready;
	Ready = 0;
	Worker = std::thread(Run, &Ready);
	for (int t = 0; t < 600 && Ready == 0; t++)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	if (Ready != 1)
	{
		Quit = true;
		Worker.join();
		std::lock_guard<std::mutex> L(Lock);
		Put(Why, Len, Error.empty() ? std::wstring(L"the game's sound could not be recorded in time") : Error);
		return false;
	}
	std::lock_guard<std::mutex> L(Lock);
	Put(How, Len, HowSaid);
	return true;
}

void MMLiveAudioEnd()
{
	using namespace MMLiveAudio;
	if (!Worker.joinable())
		return;
	Quit = true;
	Worker.join();
}
