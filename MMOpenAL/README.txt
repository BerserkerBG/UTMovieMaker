MMOpenAL
========

MMOpenAL is the audio driver of UTMovieMaker. It is built from OldUnreal's
OpenAL driver (ALAudio) and extends it: better headphone sound, true stereo
music, more control over volumes and ambience, and above all recording the
game's sound perfectly in sync with the footage, however slowly the game
runs while filming.

It works on its own as well. You can use it as your everyday audio driver
in any game, online too.


Requirements
------------
Unreal Tournament with OldUnreal's patch 469f or newer, 64-bit version
(Windows x64 or Linux x64). It uses the OpenAL Soft, libxmp, libsndfile and
mpg123 libraries that come with the patch.


Install
-------
1. Extract all files in your UnrealTournament/System folder (MMOpenAL.dll
   on Windows or MMOpenAL.so on Linux, and MMOpenAL.int).
2. Start the game. In Preferences > Audio, select MMOpenAL as the audio
   device, then restart the game.
The first time it starts, it takes over your ALAudio settings (volumes,
device, reverb). To go back, select ALAudio again.


Recording sound
---------------
Filming a demo does not run in real time: a frame can take a second to
draw and save, or a millisecond. Sound played to the speakers during that
time loops, stutters or drifts. While UTMovieMaker records, MMOpenAL mixes
the game's sound frame by frame on the recording's own clock instead, so
the sound is exactly as long as the footage and in step with it frame for
frame. It goes into the video file, or into a .wav file next to the
images.

Everything you hear in the game is in the recording: 3D placement,
distance, Doppler, reverb, ambient sounds, music and your volume settings.
A recording always mixes with 256 sound channels, so no sound is cut off.

While a demo records, nothing is heard unless "Hear sound while recording
demo takes" is on (Movie Maker tab). Demo music timing (Movie Maker tab)
decides which part of the song plays, so every take of the same moment
gets the same music.


What it adds
------------
All of these are on UTMovieMaker's Audio Settings tab (Render Settings),
and work in any game, online too.

 Headphone sound (HRTF)
 Each sound is filtered the way your ears hear it from where it is: left
 or right, in front or behind, above or below. MMOpenAL carries its own
 HRTF sets, with an even tone from deep bass to the highest treble, so
 sounds are not thin and dull as with OpenAL Soft's built-in one.
  Mix for         Headphones (the default) = 3D sound that follows where
                  each sound is. Speakers = plain stereo panning.
  Directional sound  How much a sound to one side is quieter in the other
                  ear: Normal or Strong (the default).

 Sounds
  Equalize sounds Evens out loud and quiet sounds, so quiet sounds still
                  come through in a fight. Overall loudness stays the
                  same. Voices, the announcer and menus are left alone.
  Map ambience    The volume of the level's own ambient sounds, separate
                  from the rest of the game's sounds.

 Music
  True stereo music  Plays the music's own stereo straight to your ears,
                  for clearer and richer sound, instead of through two
                  virtual speakers in the 3D mix.

The other settings on the tab (volumes, Doppler, muffling, sound channels,
speaker angle, stereo width, pan separation, smoothing and reverb) are
ALAudio's own, in one place.


Settings
--------
MMOpenAL's settings are in System\UnrealTournament.ini (on Linux
~/.utpg/System/UnrealTournament.ini), under [MMOpenAL.MMOpenALSubsystem].
Its own:
  StereoMode      HRTF (headphones, the default), UHJ (stereo with each
                  side a little in the other ear, for speakers or
                  headphones), Panpot (plain panning) or Automatic (OpenAL
                  Soft decides, as ALAudio). For a surround (5.1, 7.1)
                  device, use Automatic.
  HRTFSet         MovieMaker HRTF Strong (the default) or MovieMaker HRTF
                  (Normal).
  EqualizeSounds  True or False (False).
  MapAmbience     0 to 100 (100).
  MusicDirect     True or False (True).


Console commands
----------------
UTMovieMaker sends these itself. They can be typed too:
  MOVIEAUDIO          says whether the driver is here and recording
  MOVIEAUDIO APPLY    restarts the sound with the current settings
  MOVIEAUDIO BEGIN FILE=<path.wav> [RATE=44100|48000|96000] [LIVE]
                      starts recording the sound (LIVE: also heard)
  MOVIEAUDIO END      finishes the recording
The .wav file is 32-bit float stereo. Recording does not work in an online
game.


Source and credits
------------------
The source is in the UTMovieMaker source download, in MMOpenAL. It is
OldUnreal's ALAudio from the 469f SDK, with the ALAudio fixes of
469f-rc8 and UTMovieMaker's parts marked "MMOpenAL"; the new files are
Src\MM_AudioCapture.cpp and Src\MM_HrtfData.cpp (the HRTF sets, made by
tools/make_hrtf.py from OpenAL Soft's built-in set). REVIEW.txt lists every
command and setting it adds.
Windows: built with clang-cl 20 and lld-link against the 469f SDK
(build/build_windows_x64.sh). Linux: built with GCC 12 on Ubuntu 22.04
against the game's own libraries (build/build_linux_x64.sh).
ALAudio is OldUnreal's, under the terms of the UT 469 SDK. OpenAL Soft is
by Chris Robinson and contributors.

UTMovieMaker's changes in MMOpenAL were created with AI assist.
