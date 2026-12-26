# MMOpenAL: developer notes

MMOpenAL is OldUnreal's ALAudio driver built as its own package. It
mixes a take's sound on the take clock instead of playing it.

## Layout

The stock files keep their structure, so a diff against the SDK's `ALAudio`
shows every change.

- **Class name.** The class registers as `UMMOpenALSubsystem`. A
  `#define` in `ALAudioSubsystem.h` maps the stock name `UALAudioSubsystem`
  to it.
- **Hooks in `ALAudioSubsystem.cpp`.** Each is a short block marked
  `MMOpenAL`:
  - **Init.** Opens an OpenAL Soft loopback device during a take, with every
    voice available. On first run it copies the stock ALAudio settings.
  - **Music streaming.** The refill is factored into `MMRefillMusic`, so a take
    can refill before each mix. Songs resume after a device switch.
    The buffering thread is `MMMusicThread` instead of one of the game's
    `GThreadFactory`, whose Kill does not always wait for it on Linux.
  - **PlaySound.** During a take:
    - the lowest-priority voice gives way when no channel is free;
    - a no-override sound may replace a slot sound that has under 0.1 s left.
  - **NoteDestroy.** During a take, a one-shot sound that has not been mixed
    yet plays out when its actor is destroyed.
  - **Time.** Music fades and raw streams use `MMAudioSeconds()`: the take
    clock during a take, real time otherwise.
  - **Stereo mix.** `MMStereoAttrs` turns `StereoMode` and `HRTFSet` into
    context attributes, for the output device and the loopback device alike.
    OpenAL Soft finds `.mhr` data sets in the current folder whenever it lists
    them, so `MMHrtfFolder` writes the embedded set (`Src/MM_HrtfData.cpp`,
    from `tools/embed_hrtf.py`) to a temp folder and `FMMInHrtfDir` makes it the current folder
    around the HRTF query and `alcCreateContext` (`chdir` on Linux, where
    OpenAL Soft also looks in the current folder first).
- **`tools/make_hrtf.py`.** Builds `MovieMaker HRTF.mhr` from the HRTF built
  into `OpenAL32.dll`: one fixed correction curve applied to every filter
  (minimum phase, 128 taps). The script says how the curve was measured.
- **`MM_AudioCapture.cpp`.** The `MOVIEAUDIO` commands, the WAV writer, the
  feed to MMOpenGL's video muxer, and the logging.
- **`MM_Audio.h`.** The state shared between the two.

## Logging

`MMAUDIO_LOG` is an environment variable, kept in release builds because it is
how missing sounds are diagnosed:

- `MMAUDIO_LOG=1` logs each sound started in a take, with its sample position.
- `MMAUDIO_LOG=2` logs every `PlaySound` call and what came of it: played on
  which channel, refused, no channel, or stopped when its actor was destroyed.

## Building

- **Windows:** `build/build_windows_x64.sh` (clang-cl, lld-link).
- **Linux:** `build/build_linux_x64.sh`, GCC 12 on Ubuntu 22.04 as the game.
  Links against the game's `Core.so`, `Engine.so` and the sound libraries it
  ships in `System/`; Ogg and Vorbis are compiled in.
- On Linux UT's file writer puts relative paths under `~/.utpg/System`, so
  `MOVIEAUDIO BEGIN` makes a relative `FILE=` absolute against the game's
  System folder, where MMOpenGL writes the frames.
