/*=============================================================================
	MM_AudioCapture.cpp: take audio mixed on the take clock.

	Takes do not run in real time, so while a take records, nothing goes to
	the speakers: the game's sound is mixed by OpenAL Soft into a loopback
	device (ALC_SOFT_loopback), which renders exactly the samples requested.
	The take reports how far its movie has got and exactly that much is
	mixed, so the sound matches the video frame for frame at any take speed.
	Everything else (3D, Doppler, reverb, ambient sounds, music, volumes) is
	the stock driver's.

	Commands (sent by UTMovieMaker):
	  MOVIEAUDIO BEGIN [FILE=<path.wav>] [RATE=48000] [NOWAV] [NOVIDEO] [LIVE] [MUSICAT=<ms>]
	      switch to the loopback device; take time starts at 0. NOWAV: no
	      .wav, the mix only feeds the take's video file; NOVIDEO: the .wav
	      only, the video file gets no sound. LIVE: the mix is also played
	      on the speakers as it is made (MMMonitor below). MUSICAT: the
	      song (a module) starts the take that far into it, counted from
	      where the level starts it (its song section), wrapped round at
	      its end; without it the song goes on from where it was.
	  MOVIEAUDIO TO <seconds> | TO FRAME=<n> SUB=<part> FPS=<rate>
	      mix up to that take time; sent before each step moves the world,
	      so a sound starts on the frame that first shows its cause
	  MOVIEAUDIO LEFT [MAX=<seconds>]
	      answer how many seconds until the last one-shot sound playing now is
	      out, of those that end within MAX (10): a take that stops with the
	      demo goes on that long, so the announcer's last sentence is whole
	  MOVIEAUDIO END
	      finish the file and switch back to the output device
	  MOVIEAUDIO HEAR NAME=<player> | HEAR OFF
	      lend the window's viewport to the demo's recording player during
	      the take's demo read, as udemo does in its own playback; the engine
	      only plays sounds sent to a player that has a viewport
	  MOVIEAUDIO APPLY
	      start the sound again with the settings as they are now (stereo
	      mix, HRTF set, music, reverb) - the Audio tab, after a change; not
	      while a take records
	  MOVIEAUDIO
	      report whether the driver is present and recording

	BEGIN, TO and HEAR are refused in a net game (client or host) while no
	demo plays: takes are of demos and offline games, and HEAR hands the
	viewport to another player.
=============================================================================*/

#include "ALAudio.h"
#ifndef _WIN32
#include <dlfcn.h>
#include <unistd.h>
#endif
#include "MM_Audio.h"
#include <vector>

// An export of the renderer (MMOpenGL), when it is the one running: the
// take's video file takes the sound through these. Null otherwise.
static void* MMRendererSym(const char* Name)
{
#ifdef _WIN32
	HMODULE Gl = GetModuleHandleW(L"MMOpenGL.dll");
	return Gl ? (void*)GetProcAddress(Gl, Name) : nullptr;
#else
	void* Gl = dlopen("MMOpenGL.so", RTLD_NOW | RTLD_NOLOAD);
	if (!Gl)
		return dlsym(RTLD_DEFAULT, Name);
	void* Sym = dlsym(Gl, Name);
	dlclose(Gl);   // (NOLOAD took a reference)
	return Sym;
#endif
}

DOUBLE  GMMAudioClock = -1.0;
FString GMMMusicResumeTitle;
INT     GMMMusicResumeMs = 0;
static INT   GMMMusicAtMs = -1;        // BEGIN's MUSICAT (-1: none)
static UBOOL GMMMusicFromSection = 0;  // GMMMusicResumeMs counts from the song section's start

extern UBOOL GFilterExtensionLoaded;
extern UBOOL GEffectsExtensionLoaded;

namespace MMAudio
{
	static UBOOL    bOn = 0;            // a take is recording its sound
	static FArchive* File = nullptr;
	static FString  FileName;
	static INT      Rate = 48000;
	static QWORD    Done = 0;           // samples (frames of 2 channels) written
	static DOUBLE   Base = 0.0;         // the real clock when the take began
	static INT      DataAt = 0;         // where the data chunk's size goes
	static LPALCRENDERSAMPLESSOFT Render = nullptr;
	// MMOpenGL's video writer, when the take writes video: the sound
	// goes into the take's first video file as well (MM_Video.cpp there).
	typedef int  (*FVidBegin)(int Rate);
	typedef void (*FVidPush)(const float* Samples, int Frames);
	static FVidPush VidPush = nullptr;

	static void Put32(FArchive& Ar, DWORD V) { Ar.Serialize(&V, 4); }
	static void Put16(FArchive& Ar, _WORD V) { Ar.Serialize(&V, 2); }

	// A 32-bit float stereo WAV's header, its sizes filled in at the end.
	static void Header(FArchive& Ar, QWORD Frames)
	{
		const DWORD DataBytes = (DWORD)Min<QWORD>(Frames * 8, 0xFFFFFFF0ull);
		Ar.Serialize((void*)"RIFF", 4);
		Put32(Ar, 4 + (8 + 18) + (8 + 4) + (8 + DataBytes));
		Ar.Serialize((void*)"WAVE", 4);
		Ar.Serialize((void*)"fmt ", 4);
		Put32(Ar, 18);
		Put16(Ar, 3);                   // IEEE float
		Put16(Ar, 2);                   // stereo
		Put32(Ar, Rate);
		Put32(Ar, Rate * 8);            // bytes a second
		Put16(Ar, 8);                   // bytes a sample frame
		Put16(Ar, 32);                  // bits
		Put16(Ar, 0);
		Ar.Serialize((void*)"fact", 4);
		Put32(Ar, 4);
		Put32(Ar, (DWORD)Min<QWORD>(Frames, 0xFFFFFFFFull));
		Ar.Serialize((void*)"data", 4);
		Put32(Ar, DataBytes);
	}
}

// The take's mix on the speakers as well, as it is made: a copy of what goes
// into the file, through a device and context of its own, so the take's own
// mix is the same with it or without it. Its AL calls are made with that
// context set for this thread only (ALC_EXT_thread_local_context), and the
// thread is given back to the take's context after each. Sound reaches the
// speakers about Lead behind the take; a take slower than real time leaves
// gaps, and what would put it more than Most behind is dropped. Anything
// that fails turns it off; the take records as ever.
namespace MMMonitor
{
	static ALCdevice*  Dev = nullptr;
	static ALCcontext* Ctx = nullptr;
	static ALuint      Src = 0;
	static ALuint      Bufs[32];
	static std::vector<ALuint> Free;      // buffers not queued
	static std::vector<FLOAT>  Pending;   // samples (stereo pairs) not queued yet
	static INT         Rate = 48000;
	static INT         Chunk = 960;       // frames a buffer: 20 ms
	static PFNALCSETTHREADCONTEXTPROC SetThread = nullptr;
	static const DOUBLE Lead = 0.10;      // queued before it starts playing
	static const DOUBLE Most = 0.40;      // queued and waiting, at most

	static UBOOL On() { return Ctx != nullptr; }

	static void Close()
	{
		if ( !Ctx )
			return;
		if ( SetThread && SetThread(Ctx) )
		{
			alSourceStop(Src);
			alSourcei(Src, AL_BUFFER, 0);
			alDeleteSources(1, &Src);
			alDeleteBuffers(ARRAY_COUNT(Bufs), Bufs);
			alGetError();
			SetThread(nullptr);
		}
		alcDestroyContext(Ctx);
		if ( Dev )
			alcCloseDevice(Dev);
		Ctx = nullptr;
		Dev = nullptr;
		Src = 0;
		Free.clear();
		Pending.clear();
	}

	static UBOOL Open(const FString& DeviceName, INT InRate)
	{
		Close();
		if ( !alcIsExtensionPresent(nullptr, "ALC_EXT_thread_local_context") )
			return 0;
		SetThread = (PFNALCSETTHREADCONTEXTPROC)alcGetProcAddress(nullptr, "alcSetThreadContext");
		if ( !SetThread )
			return 0;
		Rate = InRate;
		Chunk = Max(Rate / 50, 64);
		if ( DeviceName != TEXT("") )
			Dev = alcOpenDevice(*appToMultiByte(*DeviceName, STRENCODING_UTF8));
		if ( !Dev )
			Dev = alcOpenDevice(nullptr);
		if ( !Dev )
			return 0;
		const ALCint Attr[] = { ALC_FREQUENCY, Rate, 0 };
		Ctx = alcCreateContext(Dev, Attr);
		if ( !Ctx || !SetThread(Ctx) )
		{
			if ( Ctx )
				alcDestroyContext(Ctx);
			alcCloseDevice(Dev);
			Ctx = nullptr;
			Dev = nullptr;
			return 0;
		}
		alGetError();
		alGenSources(1, &Src);
		alGenBuffers(ARRAY_COUNT(Bufs), Bufs);
		// the mix's own left and right, straight to the speakers
		alSourcei(Src, AL_SOURCE_RELATIVE, AL_TRUE);
		alSourcei(Src, AL_DIRECT_CHANNELS_SOFT, AL_TRUE);
		const UBOOL Ok = alGetError() == AL_NO_ERROR;
		SetThread(nullptr);
		if ( !Ok )
		{
			Close();
			return 0;
		}
		Free.assign(Bufs, Bufs + ARRAY_COUNT(Bufs));
		Pending.reserve((size_t)(Rate * Most) * 2 + 2 * Chunk);
		return 1;
	}

	// N frames of the take's mix, just made.
	static void Push(const FLOAT* Samples, INT N)
	{
		if ( Ctx )
			Pending.insert(Pending.end(), Samples, Samples + 2 * N);
	}

	// What has been made, queued on the speakers' source.
	static void Service()
	{
		if ( !Ctx || !SetThread(Ctx) )
			return;
		ALint Processed = 0, Queued = 0, State = AL_STOPPED;
		alGetSourcei(Src, AL_BUFFERS_PROCESSED, &Processed);
		while ( Processed-- > 0 )
		{
			ALuint B = 0;
			alSourceUnqueueBuffers(Src, 1, &B);
			if ( B )
				Free.push_back(B);
		}
		alGetSourcei(Src, AL_BUFFERS_QUEUED, &Queued);
		// more than Most waiting (a take faster than real time): the oldest
		// of what is not queued yet goes
		const INT MostFrames = (INT)(Rate * Most);
		const INT Waiting = Queued * Chunk + (INT)(Pending.size() / 2);
		if ( Waiting > MostFrames )
		{
			const INT Drop = Min<INT>(Waiting - MostFrames, (INT)(Pending.size() / 2));
			Pending.erase(Pending.begin(), Pending.begin() + 2 * Drop);
		}
		while ( (INT)(Pending.size() / 2) >= Chunk && !Free.empty() )
		{
			const ALuint B = Free.back();
			Free.pop_back();
			alBufferData(B, AL_FORMAT_STEREO_FLOAT32, Pending.data(), Chunk * 2 * sizeof(FLOAT), Rate);
			alSourceQueueBuffers(Src, 1, &B);
			Pending.erase(Pending.begin(), Pending.begin() + 2 * Chunk);
			Queued++;
		}
		// started (again, after running dry) once Lead is queued
		alGetSourcei(Src, AL_SOURCE_STATE, &State);
		if ( State != AL_PLAYING && Queued * Chunk >= (INT)(Rate * Lead) )
			alSourcePlay(Src);
		if ( alGetError() != AL_NO_ERROR )
		{
			static INT Told = 0;
			if ( Told++ < 3 )
				debugf(TEXT("MMOpenAL: the speakers' copy of the take's sound had an error"));
		}
		SetThread(nullptr);
	}
}

// Mix the take's sound up to Seconds of the take into the file.
void UALAudioSubsystem::MMRenderTo(DOUBLE Seconds)
{
	using namespace MMAudio;
	if ( !bOn || (!File && !VidPush) || !Render || !Device )
		return;
	if ( Seconds < 0.0 )
		Seconds = 0.0;
	GMMAudioClock = Base + Seconds;
	const QWORD Target = (QWORD)(Seconds * Rate + 0.5);
	static FLOAT Buf[2 * 256];
	while ( Done < Target )
	{
		const INT n = (INT)Min<QWORD>(Target - Done, 256);
		// the music streamed on before each piece: it can never run dry
		{
			std::lock_guard<std::mutex> Lock(GMMMusicLock);
#if !RUNE_CLASSIC
			UMusic* Songs[2] = { MTo, MFrom };
			for ( INT i = 0; i < 2; i++ )
			{
				ALAudioMusicHandle* H = Songs[i] ? (ALAudioMusicHandle*)Songs[i]->Handle : nullptr;
				if ( H && H->IsPlaying && !H->EndPlaying && H->musicsource )
					MMRefillMusic(H);
			}
#endif
		}
		Render(Device, Buf, n);
		if ( File )
			File->Serialize(Buf, n * 2 * sizeof(FLOAT));
		if ( VidPush )
			VidPush(Buf, n);
		MMMonitor::Push(Buf, n);
		Done += n;
	}
	MMMonitor::Service();
}

// From the speakers' device to the mixing-only one (bLoopback), or back.
// Everything that belongs to a device - the sounds' buffers, the playing
// sources, the music's stream, the reverb - is let go and made anew on the
// other one (the sounds as they are next played).
UBOOL UALAudioSubsystem::MMSwitchDevice(UBOOL bLoopback, INT InRate)
{
	guard(UALAudioSubsystem::MMSwitchDevice);
	if ( !Initialized || !context_id )
		return 0;

	for ( INT i = 0; i < EffectsChannels; i++ )
		StopSound(i);
#if !RUNE_CLASSIC
	// Where the song is, as heard: what the player has made, less what is
	// still queued to be played. It goes on from there on the other device.
	GMMMusicResumeTitle = TEXT("");
	GMMMusicResumeMs = 0;
	{
		ALAudioMusicHandle* H = MTo ? (ALAudioMusicHandle*)MTo->Handle : nullptr;
		if ( H && H->IsPlaying && !H->IsOgg && H->xmpcontext && H->musicsource && H->SampleRate > 0 )
		{
			std::lock_guard<std::mutex> Lock(GMMMusicLock);
			xmp_frame_info Fi;
			xmp_get_frame_info(H->xmpcontext, &Fi);
			ALint Queued = 0, Played = 0, Offset = 0;
			alGetSourcei(H->musicsource, AL_BUFFERS_QUEUED, &Queued);
			alGetSourcei(H->musicsource, AL_BUFFERS_PROCESSED, &Played);
			alGetSourcei(H->musicsource, AL_SAMPLE_OFFSET, &Offset);
			const INT Ahead = Queued * (MUSIC_BUFFER_SIZE / 4) - Offset;   // (16-bit stereo; the offset counts from the queue's first buffer, played ones too)
			GMMMusicResumeMs = Max(Fi.time - (INT)((DOUBLE)Max(Ahead, 0) * 1000.0 / H->SampleRate), 1);
			GMMMusicResumeTitle = H->MusicTitle;
			// a take with its music on a clock: from there instead
			if ( bLoopback && GMMMusicAtMs >= 0 )
			{
				GMMMusicResumeMs = GMMMusicAtMs;
				GMMMusicFromSection = 1;
			}
		}
		GMMMusicAtMs = -1;
		debugf(TEXT("MMOpenAL: switching device; song %s at %.2f s"), H ? *H->MusicTitle : TEXT("none"), GMMMusicResumeMs / 1000.0);
	}
	for ( TObjectIterator<UMusic> MusicIt; MusicIt; ++MusicIt )
		if ( MusicIt->Handle )
			StopMusic(*MusicIt);
	MFrom = NULL;
	MTo = NULL;
#endif
	Transiting = FALSE;
	for ( TObjectIterator<USound> SoundIt; SoundIt; ++SoundIt )
		if ( SoundIt->Handle )
			UnregisterSound(*SoundIt);
#ifdef EFX
	if ( GEffectsExtensionLoaded && alIsAuxiliaryEffectSlot && alIsAuxiliaryEffectSlot(iEffectSlot) )
		alDeleteAuxiliaryEffectSlots(1, &iEffectSlot);
	GEffectsExtensionLoaded = 0;
#endif
	GFilterExtensionLoaded = 0;
	OldAssignedZone = NULL;

	alcMakeContextCurrent(NULL);
	alcDestroyContext(context_id);
	alcCloseDevice(Device);
	context_id = NULL;
	Device = NULL;
	Initialized = 0;   // (Init's own setup checks it: nothing to load into yet)

	bMMOpenLoopback = bLoopback;
	MMLoopbackRate = InRate;
	UBOOL Ok = Init();
	if ( !Ok && bLoopback )
	{
		// no mixing-only device: back to the speakers
		bMMOpenLoopback = 0;
		Ok = Init();
		Ok = 0;
	}
	// the music starts again as the level has it
	if ( Viewport && Viewport->Actor && Viewport->Actor->Song )
		Viewport->Actor->Transition = MTRAN_Instant;
	return Ok;
	unguard;
}

static INT MMLogLevel();

// A net game - client or host - with no demo playing.
static UBOOL MMNetGame(UViewport* V)
{
	if ( !V || !V->Actor || !V->Actor->XLevel )
		return 0;
	ULevel* L = V->Actor->XLevel;
	UDemoRecDriver* D = L->DemoRecDriver ? Cast<UDemoRecDriver>(L->DemoRecDriver) : nullptr;
	if ( D && D->ServerConnection )
		return 0;
	return L->NetDriver != nullptr;
}
UBOOL UALAudioSubsystem::MMExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UALAudioSubsystem::MMExec);
	using namespace MMAudio;
	const TCHAR* Str = Cmd;
	if ( !ParseCommand(&Str, TEXT("MOVIEAUDIO")) )
		return 0;

	if ( ParseCommand(&Str, TEXT("APPLY")) )
	{
		if ( bOn )
		{
			Ar.Log(TEXT("MMOpenAL: not while a take records"));
			return 1;
		}
		Ar.Log(MMSwitchDevice(0, 0) ? TEXT("MMOpenAL: applied") : TEXT("MMOpenAL: could not start the sound again"));
		return 1;
	}
	if ( MMNetGame(Viewport) && (ParseCommand(&Str, TEXT("TO")) || ParseCommand(&Str, TEXT("HEAR")) || ParseCommand(&Str, TEXT("BEGIN"))) )
	{
		Ar.Log(TEXT("MMOpenAL: not in a net game"));
		return 1;
	}
	if ( ParseCommand(&Str, TEXT("TO")) )
	{
		// TO <seconds>, or TO FRAME=<n> SUB=<part of a frame> FPS=<rate>:
		// worked out here in full precision (script has only floats)
		const TCHAR* F = appStrfind(Str, TEXT("FRAME="));
		const TCHAR* P = appStrfind(Str, TEXT("FPS="));
		if ( F && P )
		{
			const TCHAR* Sb = appStrfind(Str, TEXT("SUB="));
			const DOUBLE Frame = wcstod(F + 6, nullptr);
			const DOUBLE Sub = Sb ? wcstod(Sb + 4, nullptr) : 0.0;
			const DOUBLE Fps = wcstod(P + 4, nullptr);
			if ( Fps > 0.0 )
				MMRenderTo((Frame + Sub) / Fps);
		}
		else
			MMRenderTo(wcstod(Str, nullptr));
		return 1;
	}
	if ( ParseCommand(&Str, TEXT("LEFT")) )
	{
		// loops (ambient sounds, a held trigger's) have no end of their own
		FLOAT Most = 10.0f, Left = 0.0f;
		Parse(Str, TEXT("MAX="), Most);
		for ( INT i = 0; i < EffectsChannels; i++ )
		{
			ALAudioSoundInstance& P = PlayingSounds[i];
			if ( !P.Sound || (P.SoundFlags & SF_Loop) || !P.IsPlaying() )
				continue;
			// out of hearing: its end is not missed
			if ( !(P.SoundFlags & SF_No3D) && FDistSquared(LastRenderCoords.Origin, P.Location) > Square(P.Radius) )
				continue;
			FLOAT T = MMRemaining(P);
			if ( T < 0.0f )   // none of it mixed yet
				T = P.GetHandle()->Duration;
			if ( P.Pitch > 0.01f )
				T /= P.Pitch;
			if ( T <= Most )
				Left = Max(Left, T);
		}
		Ar.Logf(TEXT("%.3f"), Left);
		return 1;
	}
	if ( ParseCommand(&Str, TEXT("HEAR")) )
	{
		// The player currently lent the viewport, and its previous Player.
		static APlayerPawn* Lent = nullptr;
		static UPlayer* Had = nullptr;
		if ( Lent )
		{
			// always give it back first; only touch the actor if it still
			// exists in the current level
			if ( Viewport && Viewport->Actor && Viewport->Actor->XLevel )
			{
				ULevel* L = Viewport->Actor->XLevel;
				for ( INT i = 0; i < L->Actors.Num(); i++ )
					if ( L->Actors(i) == Lent )
					{
						if ( Lent->Player == Viewport )
							Lent->Player = Had;
						break;
					}
			}
			Lent = nullptr;
			Had = nullptr;
		}
		FString Name;
		if ( MMLogLevel() >= 3 )
			debugf(TEXT("MMSND HEAR %s"), Str);
		if ( !Parse(Str, TEXT("NAME="), Name) || !Viewport || !Viewport->Actor || !Viewport->Actor->XLevel )
			return 1;
		ULevel* L = Viewport->Actor->XLevel;
		for ( INT i = 0; i < L->Actors.Num(); i++ )
		{
			AActor* A = L->Actors(i);
			if ( A && !A->bDeleteMe && A->IsA(APlayerPawn::StaticClass()) && appStricmp(A->GetName(), *Name) == 0 )
			{
				APlayerPawn* P = (APlayerPawn*)A;
				// only a player without a viewport (the demo's recorder),
				// never the viewer
				if ( P != Viewport->Actor && (!P->Player || !P->Player->IsA(UViewport::StaticClass())) )
				{
					Lent = P;
					Had = P->Player;
					P->Player = Viewport;
					static INT Told = 0;
					if ( MMLogLevel() >= 2 && Told++ < 3 )
						debugf(TEXT("MMSND HEAR lent the window to %s (had %s)"), P->GetName(), Had ? Had->GetName() : TEXT("none"));
				}
				break;
			}
		}
		return 1;
	}
	if ( ParseCommand(&Str, TEXT("BEGIN")) )
	{
		if ( bOn )
		{
			Ar.Logf(TEXT("MMOpenAL: already recording sound to %s"), *FileName);
			return 1;
		}
		TCHAR Path[1024] = TEXT("");
		if ( !Parse(Str, TEXT("FILE="), Path, ARRAY_COUNT(Path)) || !Path[0] )
		{
			Ar.Logf(TEXT("MMOpenAL: no FILE= given"));
			return 1;
		}
#ifndef _WIN32
		// the mod writes its paths with backslashes
		for ( TCHAR* C = Path; *C; C++ )
			if ( *C == '\\' )
				*C = '/';
		// UT's file writer puts a relative path under the home folder
		// (~/.utpg/System); the take's frames are next to the game's System
		// folder, so the .wav is given the same, made absolute
		if ( Path[0] != '/' )
		{
			ANSICHAR Cwd[2048];
			if ( getcwd(Cwd, sizeof(Cwd)) )
			{
				const FString Abs = FString(appFromAnsi(Cwd)) + TEXT("/") + Path;
				appStrncpy(Path, *Abs, ARRAY_COUNT(Path));
			}
		}
#endif
		INT NewRate = 48000;
		Parse(Str, TEXT("RATE="), NewRate);
		const INT Rates[] = { 44100, 48000, 96000 };
		UBOOL RateOk = 0;
		for ( INT i = 0; i < ARRAY_COUNT(Rates); i++ )
			RateOk |= (NewRate == Rates[i]);
		Rate = RateOk ? NewRate : 48000;

		// NOWAV: the sound only into the take's video file (no .wav of its own)
		const UBOOL bNoWav = appStrfind(Str, TEXT("NOWAV")) != nullptr;
		// NOVIDEO: the .wav only, the take's video file left silent
		const UBOOL bNoVideo = appStrfind(Str, TEXT("NOVIDEO")) != nullptr;
		UBOOL bVideoReady = 0;
		{
			typedef int (*FVidHas)();
			FVidHas VidHas = (FVidHas)MMRendererSym("MMVidAudioWanted");
			bVideoReady = VidHas ? VidHas() : (MMRendererSym("MMVidAudioBegin") != nullptr);
		}
		if ( bNoWav && !bVideoReady )
		{
			Ar.Logf(TEXT("MMOpenAL: no video file to put the sound in, and no .wav asked for; no sound for this take"));
			return 1;
		}
		File = nullptr;
		if ( !bNoWav )
		{
			File = GFileManager->CreateFileWriter(Path, FILEWRITE_EvenIfReadOnly);
			if ( !File )
			{
				Ar.Logf(TEXT("MMOpenAL: could not write %s"), Path);
				return 1;
			}
			Header(*File, 0);
		}
		FileName = Path;
		GMMMusicAtMs = -1;
		{
			INT At = -1;
			if ( Parse(Str, TEXT("MUSICAT="), At) && At >= 0 )
				GMMMusicAtMs = At;
		}
		if ( !MMSwitchDevice(1, Rate) )
		{
			if ( File )
			{
				delete File;
				File = nullptr;
				GFileManager->Delete(Path);
			}
			Ar.Logf(TEXT("MMOpenAL: no mixing-only device (OpenAL Soft's loopback); no sound for this take"));
			return 1;
		}
		Render = (LPALCRENDERSAMPLESSOFT)alcGetProcAddress(Device, "alcRenderSamplesSOFT");
		if ( !Render )
		{
			MMSwitchDevice(0, Rate);
			if ( File )
			{
				delete File;
				File = nullptr;
				GFileManager->Delete(Path);
			}
			Ar.Logf(TEXT("MMOpenAL: alcRenderSamplesSOFT missing; no sound for this take"));
			return 1;
		}
		// the take's video file, if MMOpenGL writes one
		VidPush = nullptr;
		UBOOL bVideo = 0;
		{
			FVidBegin VidBegin = (FVidBegin)MMRendererSym("MMVidAudioBegin");
			if ( !bNoVideo && VidBegin && VidBegin(Rate) )
			{
				VidPush = (FVidPush)MMRendererSym("MMVidAudioPush");
				bVideo = VidPush != nullptr;
			}
		}
		if ( !File && !bVideo )
		{
			// (the video file would not take it: nothing to record into)
			MMSwitchDevice(0, Rate);
			Render = nullptr;
			Ar.Logf(TEXT("MMOpenAL: the video file cannot take the sound, and no .wav asked for; no sound for this take"));
			return 1;
		}
		Done = 0;
		Base = appSecondsAudio();
		GMMAudioClock = Base;
		GMMMusicManual = 1;
		bOn = 1;
		// LIVE: heard on the speakers too (MMMonitor)
		const TCHAR* Live = TEXT("");
		if ( appStrfind(Str, TEXT("LIVE")) )
		{
			if ( MMMonitor::Open(PreferredDevice, Rate) )
			{
				Live = TEXT(", heard live");
				debugf(TEXT("MMOpenAL: the take's sound is heard live as well"));
			}
			else
			{
				Live = TEXT(", not heard live (the speakers could not be opened beside the take)");
				debugf(TEXT("MMOpenAL: no speakers' copy of the take's sound"));
			}
		}
		if ( File )
			Ar.Logf(TEXT("MMOpenAL: recording sound to %s (%i Hz)%s%s"), *FileName, Rate, bVideo ? TEXT(", and into the video") : TEXT(""), Live);
		else
			Ar.Logf(TEXT("MMOpenAL: recording sound into the video (%i Hz)%s"), Rate, Live);
		return 1;
	}
	if ( ParseCommand(&Str, TEXT("END")) )
	{
		if ( !bOn )
		{
			Ar.Logf(TEXT("MMOpenAL: no sound being recorded"));
			return 1;
		}
		bOn = 0;
		GMMMusicManual = 0;
		MMMonitor::Close();
		const QWORD Frames = Done;
		UBOOL Bad = 0;
		const UBOOL bHadFile = File != nullptr;
		if ( File )
		{
			File->Seek(0);
			Header(*File, Frames);
			File->Close();
			Bad = File->IsError();
			delete File;
			File = nullptr;
		}
		Render = nullptr;
		VidPush = nullptr;
		GMMAudioClock = -1.0;
		MMSwitchDevice(0, Rate);
		if ( Bad )
			Ar.Logf(TEXT("MMOpenAL: could not finish %s"), *FileName);
		else if ( !bHadFile )
			Ar.Logf(TEXT("MMOpenAL: sound done - in the video, %.3f s (%llu samples at %i Hz)"),
				(DOUBLE)Frames / Rate, (unsigned long long)Frames, Rate);
		else
			Ar.Logf(TEXT("MMOpenAL: sound done - %s, %.3f s (%llu samples at %i Hz)"),
				*FileName, (DOUBLE)Frames / Rate, (unsigned long long)Frames, Rate);
		return 1;
	}
	if ( bOn )
		Ar.Logf(TEXT("MMOpenAL: recording sound to %s, %.3f s so far"), *FileName, (DOUBLE)Done / Rate);
	else
		Ar.Logf(TEXT("MMOpenAL: ready"));
	return 1;
	unguard;
}

// Whether a take is mixing its sound now (the voice hardening in
// ALAudioSubsystem.cpp applies only then).
UBOOL MMAudioTakeOn()
{
	return MMAudio::bOn;
}

// MMAUDIO_LOG (see MM_Audio.h). Kept in release builds: it is the tool for
// diagnosing missing sounds.
static INT MMLogLevel()
{
	static INT L = -1;
	if ( L < 0 )
	{
		const char* V = getenv("MMAUDIO_LOG");
		L = V ? atoi(V) : 0;
	}
	return L;
}
void MMAudioLogResult(USound* Sound, AActor* Actor, INT Id, const TCHAR* What)
{
	if ( MMLogLevel() >= 2 )
		debugf(TEXT("MMSND %s t=%.3f %s by %s slot %i: %s"), MMAudio::bOn ? TEXT("TAKE") : TEXT("PLAY"),
			Actor && Actor->Level ? Actor->Level->TimeSeconds : -1.f,
			Sound ? Sound->GetName() : TEXT("-"), Actor ? Actor->GetName() : TEXT("-"), (Id >> 1) & 7, What);
}
void MMAudioLogStart(USound* Sound, AActor* Actor)
{
	static INT bLog = -1;
	if ( bLog < 0 )
		bLog = MMLogLevel() == 1;
	if ( bLog && MMAudio::bOn )
		debugf(TEXT("MMAUDIO start %s by %s at sample %llu (frame %.3f at 30 fps)"), Sound->GetName(), Actor ? Actor->GetName() : TEXT("-"),
			(unsigned long long)MMAudio::Done, (DOUBLE)MMAudio::Done / (MMAudio::Rate / 30.0));
}

// First run: copy the stock ALAudio section (volumes, device, reverb...) so
// the game sounds as it did with ALAudio.
void MMTakeOverStockSettings(UObject* Subsystem)
{
	static UBOOL Done = 0;
	if (Done)
		return;
	Done = 1;
	static const TCHAR* const From[] = { TEXT("ALAudio.ALAudioSubsystem") };
	TMultiMap<FString,FString>* Mine = GConfig->GetSectionPrivate(TEXT("MMOpenAL.MMOpenALSubsystem"), 0, 1);
	if (Mine && Mine->Num())
		return;
	for (INT f = 0; f < ARRAY_COUNT(From); f++)
	{
		TMultiMap<FString,FString>* Old = GConfig->GetSectionPrivate(From[f], 0, 1);
		if (!Old || !Old->Num())
			continue;
		TArray<FString> Keys, Values;
		for (TMultiMap<FString,FString>::TIterator It(*Old); It; ++It)
		{
			Keys.AddItem(It.Key());
			Values.AddItem(It.Value());
		}
		for (INT i = 0; i < Keys.Num(); i++)
			GConfig->SetString(TEXT("MMOpenAL.MMOpenALSubsystem"), *Keys(i), *Values(i));
		Subsystem->LoadConfig();
		debugf(NAME_Init, TEXT("MMOpenAL: took over the %i settings of %s"), Keys.Num(), From[f]);
		return;
	}
}

// After a device switch (start or end of a take) a module song restarts:
// seek back to where it was. xmp seeks to the start of the pattern, so the
// rest is played through silently.
void MMResumeMusic(ALAudioMusicHandle* MusicHandle)
{
	if ((GMMMusicResumeMs > 0 || GMMMusicFromSection) && GMMMusicResumeTitle == MusicHandle->MusicTitle)
	{
		INT Target = GMMMusicResumeMs;
		if (GMMMusicFromSection)
		{
			// Counted from the song section's start (where the level starts
			// the song): one frame played finds its time; wrapped round at
			// the song's end, as it loops.
			struct xmp_frame_info Fi;
			xmp_play_frame(MusicHandle->xmpcontext);
			xmp_get_frame_info(MusicHandle->xmpcontext, &Fi);
			const INT T0 = Max(Fi.time - Fi.frame_time / 1000, 0);
			const INT Len = Fi.total_time - T0;
			Target = T0 + (Len > 0 ? Target % Len : Target);
		}
		xmp_seek_time(MusicHandle->xmpcontext, Target);
		for (INT n = 0; n < 60000; n++)
		{
			struct xmp_frame_info Fi;
			xmp_get_frame_info(MusicHandle->xmpcontext, &Fi);
			if (Fi.time + Fi.frame_time / 1000 >= Target || xmp_play_frame(MusicHandle->xmpcontext) != 0)
				break;
		}
		debugf(TEXT("MMOpenAL: %s goes on from %.2f s"), *MusicHandle->MusicTitle, Target / 1000.0);
	}
	GMMMusicResumeTitle = TEXT("");
	GMMMusicResumeMs = 0;
	GMMMusicFromSection = 0;
}
