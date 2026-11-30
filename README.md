# UTMovieMaker

Film high-quality footage from Unreal Tournament demos. UTMovieMaker records
every single frame, however long each one takes to render, at the frame
rate and resolution you choose, so the footage is always perfectly smooth,
even at settings your PC couldn't play in real time.

- Frame-exact recordings from demos: record the same moment twice and get
  the same frames.
- Video (MP4 and more) or image sequences, with the game's sound recorded in
  sync with every frame.
- Any resolution, such as 4K on a 1440p screen, with HUD Lock keeping the HUD
  at your screen's scale.
- Motion blur, bloom, colour grading and custom skies.
- Render passes for compositing: alpha matte, depth map and clean plate,
  saved alongside the main picture and lined up frame for frame.
- X-Ray, Wireframe and Echo Repeater effects, and demo smoothing for the
  player who recorded the demo.
- Live recording of the game as you play, and batch mode for recording a
  list of demos unattended.

UTMovieMaker comes with its own renderer, **MMOpenGL**, and audio driver,
**MMOpenAL**. It needs both to work.

## Requirements

- Unreal Tournament with **OldUnreal's patch 469f or newer, 64-bit version**
  (Windows x64 or Linux x64).
  469f is the first patch with a 64-bit Windows build; any later patch works
  too. 32-bit Unreal Tournament cannot load MMOpenGL and MMOpenAL.
- Get the patch from [OldUnreal](https://github.com/OldUnreal/UnrealTournamentPatches/releases).

## Install

1. Download the zip for your system from [Releases](../../releases):
   Windows or Linux.
2. Extract all files in your `UnrealTournament/System` folder.
3. Start the game. In Preferences, select **MMOpenGL** as the renderer and
   **MMOpenAL** as the audio driver, then restart the game.
4. Open UTMovieMaker from the **Mod** menu.

The full guide is in [UTMovieMaker_Readme.txt](UTMovieMaker_Readme.txt): every
tab and setting. The renderer and the audio driver have their own:
[MMOpenGL](MMOpenGL/README.txt) and [MMOpenAL](MMOpenAL/README.txt).

## Batch mode and scripting

Batch mode records a list of demos one after another with nobody at the
PC: set up the jobs in `System/UTMovieMakerBatch.ini`, start UT, and read
the results in the log. How to write the file is in the readme's
[Batch mode](UTMovieMaker_Readme.txt) section.

A job can run console commands before it records, for example to change a
setting just for that recording:

    Commands[0]=set MMOpenGL.MMOpenGLRenderDevice BloomOn 1

Every console command and setting the renderer and the audio driver add is
listed in [MMOpenGL/REVIEW.txt](MMOpenGL/REVIEW.txt) and
[MMOpenAL/REVIEW.txt](MMOpenAL/REVIEW.txt).

## Building from source

**UTMovieMaker (UnrealScript)**

1. Copy the `UTMovieMaker` folder into your `UnrealTournament` folder, and
   its `UTMovieMaker.int` into `System`.
2. In `System/UnrealTournament.ini`, under `[Editor.EditorEngine]`, add
   `EditPackages=UTMovieMaker` after the udemo line.
3. Delete `System/UTMovieMaker.u` if it exists, and run `ucc make` from the
   `System` folder.

**MMOpenGL and MMOpenAL (C++)**

Both are built against the
[OldUnreal 469 SDK](https://github.com/OldUnreal/UnrealTournamentPatches).
How to build each one for Windows and Linux, and with which compilers, is in
[MMOpenGL/DEVELOPERS.md](MMOpenGL/DEVELOPERS.md) and
[MMOpenAL/DEVELOPERS.md](MMOpenAL/DEVELOPERS.md). The build scripts are in
each one's `build` folder.

The video formats use FFmpeg, loaded at run time. Its source, licence and
build notes are in [MMOpenGL/ThirdParty/FFmpeg](MMOpenGL/ThirdParty/FFmpeg).

**Release builds**

Every release is built by GitHub Actions from the tagged source
([.github/workflows/release.yml](.github/workflows/release.yml)): the
Windows files are cross-compiled on Ubuntu 24.04, the Linux files are built
on Ubuntu 22.04 with GCC 12, and UTMovieMaker.u is compiled by the patch's
own UCC. The scripts are in [ci](ci), and every download they use (the
OldUnreal patch and SDK, the libraries' sources, the compilers' Windows
headers) is pinned to a hash or commit in [ci/inputs.sh](ci/inputs.sh).
Each release names the commit and the run that built it, and lists the
zips' SHA-256 hashes.

The same scripts build everything on any Ubuntu machine:

    bash ci/build_windows.sh out/windows
    bash ci/build_linux.sh out/linux
    bash ci/build_u.sh out/u
    bash ci/package.sh $(bash ci/version.sh) out/windows out/linux out/u dist

The packages each script needs are listed at its top.

## Licence

- UTMovieMaker's UnrealScript and the MMOpenGL/MMOpenAL source written for
  this project: all rights reserved, by Berserker. You are welcome to
  download, use and build UTMovieMaker; ask before reusing its code
  elsewhere.
- MMOpenGL is built from the OpenGL renderer in OldUnreal's 469 SDK (UTGLR,
  by Chris Dohnal, on Epic's OpenGL renderer), and MMOpenAL from its OpenAL
  audio driver (ALAudio). Epic's files are licensed for personal,
  non-commercial use under the
  [Epic Games Terms of Service](https://legal.epicgames.com/en-US/epicgames/tos).
- Third-party code keeps its own licence: FFmpeg (LGPL 2.1+), KissFFT
  (BSD), fpng and stb (public domain), QOI (MIT), tinyexr (BSD).

## Credits

**UTMovieMaker:** Berserker - vibecoded mod, and the movie-making
modifications in MMOpenGL and MMOpenAL.

**Xclusive** - UdemoMR, a proof of concept that recorded demos frame by frame
and ultimately became the inspiration for UTMovieMaker.

**MMOpenGL** is built on OldUnreal's OpenGL renderer for UT 469:
- Fernando "Higor" Velazquez ([CacoFFF](https://github.com/CacoFFF)) - the 469 renderer: render paths,
  texture upload, ARB shaders, geometry buffering, CMAA2.
- Chris Dohnal - UTGLR, the renderer it grew from.
- Daniel Vogel - the original UT OpenGL renderer.
- Further work: Smirftsch / OldUnreal, Stijn Volckaert, NitroGL, Leonhard
  Gruenschloss.

**MMOpenAL** is built on OldUnreal's ALAudio, by Jochen "Smirftsch" Gornitz,
Sebastian "Hanfling" Kaufel, Fernando "Higor" Velazquez and Joseph I.
Valenzuela.

**Unreal Tournament** by Epic Games. The 469 patch and SDK by [OldUnreal](https://github.com/OldUnreal).

**Third-party:** FFmpeg (video files), OpenAL Soft (sound, as shipped with
UT 469), Ogg/Vorbis (Xiph.org), KissFFT, fpng, QOI, stb_image and tinyexr
(image saving and sky images), GLM, nv-codec-headers and the AMF headers
(maths, NVIDIA and AMD video encoding).
