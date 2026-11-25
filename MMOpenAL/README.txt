MMOpenAL v023 - the game's sound for takes, on the take's clock
=========================================================================

A copy of OldUnreal's OpenAL audio driver (ALAudio, from the UT 469f SDK)
that plays exactly as ALAudio does - except while a take records.
For Unreal Tournament with patch 469f or newer, 64-bit (Windows x64 or
Linux x64).

Why: a take does not run in real time. A frame can take a second to draw
and save, or a millisecond, so sound played to the speakers meanwhile loops,
stutters or drifts. While a take records, this driver plays nothing: the
game's sound is mixed by OpenAL Soft into a "loopback" device (one with no
output, that mixes exactly as much as it is asked for), and that goes into
a WAV file - and, with MMOpenGL and a video Output Format,
into the take's video file. UTMovieMaker's recorder tells it how far the
movie has got before every step, so the sound is exactly as long as the
video and in step with it frame for frame, however fast or slow the take
runs. Everything else is the game's sound as ever: 3D placement, distance,
Doppler, reverb, ambient sounds, music, your volume settings.

Install
-------
1. Extract all files in your UnrealTournament/System folder (MMOpenAL.dll
   on Windows, MMOpenAL.so on Linux, and MMOpenAL.int). Nothing else: the
   HRTF data set is inside it.
2. In the game: Options, Preferences, Audio, Audio Device: "MMOpenAL".
   Or in UnrealTournament.ini (on Linux ~/.utpg/System/), [Engine.Engine]:
     AudioDevice=MMOpenAL.MMOpenALSubsystem
3. Restart the game. The first time, it takes over ALAudio's settings
   (volumes, device, reverb...).
It uses the OpenAL Soft, libxmp, libsndfile and mpg123 libraries that come
with UT 469f (OpenAL Soft: its loopback device is what makes this work).
Going back: AudioDevice=ALAudio.ALAudioSubsystem.

Every command and setting it adds is listed in REVIEW.txt (in the source).

While a take records its sound nothing is heard; sounds playing when it
starts are cut, and the music goes on from where it was.

Stereo
------
By default the sound is mixed with HRTF: each sound filtered the way your
ears hear it from where it is - left and right, in front or behind, above
or below. Made for headphones. A sound beside you is mostly in the near
ear but heard in the other one too (about 11.5 dB down), instead of in
one ear only.

The HRTF used is "MovieMaker HRTF", carried inside MMOpenAL (OpenAL Soft
reads HRTF data only from files, so MMOpenAL writes it to a folder of its
own in the system's temporary folder - %TEMP%\MMOpenAL on Windows,
/tmp/MMOpenAL-<user> on Linux - and again only if what is there differs):
OpenAL Soft's own, built in, with an even tone. Averaged round the listener
the built-in one is about 8 dB short at 60-125 Hz and 4 dB at 125-250 Hz,
and dips around 8-10 kHz - thin and dull next to plain stereo. This one has
the same direction cues, every direction corrected alike, and averaged
round the listener it is flat to within 0.5 dB from 60 Hz to 18 kHz. The far
ear also hears a little more than in the built-in set (the level
difference between the ears made a little smaller, the timing difference
as it was): 8.4 dB down at 30 degrees to the side and 11.5 dB beside you.

Play and takes use the same mix, so a take sounds as the game did. In
System\UnrealTournament.ini, [MMOpenAL.MMOpenALSubsystem]:
  StereoMode=HRTF       head-related filters, for headphones (default)
  StereoMode=UHJ        stereo with each side a little in the other ear
                        (about -15 dB beside you); speakers or headphones
  StereoMode=Panpot     plain panning: beside you is in one ear only
                        (stock ALAudio's usual)
  StereoMode=Automatic  OpenAL Soft decides (HRTF only for headphones it
                        recognises), as stock ALAudio
  HRTFSet=MovieMaker HRTF Strong
                        the HRTF data set by name; empty, or a name not
                        found, uses OpenAL Soft's built-in one. MMOpenAL
                        carries two (UTMovieMaker's Audio tab picks one):
                          MovieMaker HRTF          Direction Normal
                          MovieMaker HRTF Strong   Direction Strong
                        Strong: the far ear about 10.5 dB down at 30
                        degrees and 14 beside you (Normal: 8.4 and 11.5).
                        Both the same tone round the listener, within
                        0.6 dB, 60 Hz-18 kHz.
                        tools/make_hrtf.py makes them (--all).
  MusicDirect=True      the music's left and right straight to the mix's
                        own (not as two speakers through the HRTF)
  MusicStereoMix=70     how far apart the music's instruments are, 0-100
  EqualizeSounds=False  loud sounds turned down and quiet ones up, each
                        by its own loudness, so quiet sounds still come
                        through in a fight
  MapAmbience=100       the level's own ambient sounds, percent of their
                        volume, 0-100 (not movers, pawns or what they
                        carry); last for a channel, never lifted
  bSoundAttenuate=False sounds out of sight a little quieter and duller,
                        and duller underwater (the stock setting; on in
                        stock ALAudio)
HRTF and UHJ make the output stereo, also on a surround (5.1, 7.1) device:
use Automatic there. UseHRTF (the stock setting) is not used.

Commands (UTMovieMaker sends them; they can be typed too):
  MOVIEAUDIO                         says the driver is here
  MOVIEAUDIO APPLY                   the sound started again with the
                                     settings as they are (not in a take)
  MOVIEAUDIO BEGIN FILE=<path.wav> [RATE=44100|48000|96000] [LIVE]
  MOVIEAUDIO TO <seconds>   or   TO FRAME=<n> SUB=<part> FPS=<rate>
  MOVIEAUDIO END
The WAV is 32-bit float stereo. LIVE: the mix heard on the speakers too.

Source: Source\MMOpenAL in the UTMovieMaker download (ALAudio's, from the
469f SDK, with UTMovieMaker's parts marked "MMOpenAL"; the new files are
Src\MM_AudioCapture.cpp and Src\MM_HrtfData.cpp, the HRTF data set).
Windows: built 64-bit with clang-cl 20 and lld-link against the 469f SDK
(build/build_windows_x64.sh). Linux: GCC 12 on Ubuntu 22.04, as the game,
against its Core.so, Engine.so and sound libraries (build/build_linux_x64.sh).
OpenAL Soft, libxmp, libsndfile headers from their sources, Ogg/Vorbis
linked in.
ALAudio is OldUnreal's, under the terms of the UT 469 SDK.
