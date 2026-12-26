/*=============================================================================
	MM_Audio.h: MMOpenAL state shared with the stock driver code.

	Defined in MM_AudioCapture.cpp unless noted.
=============================================================================*/
#pragma once

#include <mutex>

struct ALAudioMusicHandle;
struct ALAudioSoundInstance;

// Take state.
UBOOL MMAudioTakeOn();                 // a take is mixing its sound now
extern FString GMMMusicResumeTitle;    // song to resume after a device switch
extern INT     GMMMusicResumeMs;       // and its position (ms)
FLOAT MMRemaining(ALAudioSoundInstance& P);   // seconds left of a playing sound (ALAudioSubsystem.cpp)

// Music streaming (ALAudioSubsystem.cpp). During a take the take refills the
// music itself before each mix (GMMMusicManual); either way under GMMMusicLock.
extern std::mutex     GMMMusicLock;
extern volatile UBOOL GMMMusicManual;
void MMRefillMusic(ALAudioMusicHandle* MusicHandle);
void MMResumeMusic(ALAudioMusicHandle* MusicHandle);

// MMAUDIO_LOG=1: sound starts in a take with their sample; =2: every PlaySound
// call and its outcome, in a take or not.
void MMAudioLogStart(USound* Sound, AActor* Actor);
void MMAudioLogResult(USound* Sound, AActor* Actor, INT Id, const TCHAR* What);

// Copies the stock ALAudio section on first run (see Init).
void MMTakeOverStockSettings(UObject* Subsystem);
