# UTMovieMaker

Film high-quality footage from Unreal Tournament demos. UTMovieMaker records
every single frame, however long each one takes to render, at the frame
rate and resolution you choose, so the footage is always perfectly smooth,
even at settings your PC couldn't play in real time.

<p align="center">
  <img src="docs/UTMovieMaker.png" alt="The UTMovieMaker window" width="450">
</p>

- **Output:** supports a variety of video formats and containers: H.264,
  H.265, AV1, ProRes 4444, DNxHR 444, FFV1, MagicYUV, UT Video and MPEG-4, in
  MP4, MOV, MKV and AVI, or image sequences in PNG, QOI, JPG, TGA and BMP.
- **Sound is perfectly synced:** the game's sound is recorded frame by frame
  and mixed together with the footage.
- **Frame-exact filming in demos:** record the same moment again and get
  identical frames every time.
- **Record passes for compositing:** record multiple passes
  <ins>all at once</ins>, in a single playback, instead of replaying the demo
  for each one - Alpha matte, Depth map, Clean plate and your custom shaders,
  together or each on its own.
- **Cinematography:** real film-style motion blur that blends many pictures
  across a camera shutter. Full colour grading, shown live as you adjust it.
- **Demo tools:** film at any resolution, rendered natively at that size
  rather than upscaled from your screen, so you can film true 4K on a 1080p
  monitor. Smooth out the jittery movement of the players in a demo, and
  their animations in slow motion, with a custom demo smoother. Supports
  creative in-game effects such as X-Ray and Echoes. World float holds a demo
  just before its end with the world still running, so you can keep looking
  around and filming.
- **Custom shaders:** bloom in layers, the world as a wireframe with flat
  shading, shockwaves at every explosion, a cinematic look, screen shake, your
  own sky, and replacing meshes, players and textures, in demos and offline.
  Add your own, each gets its own settings window. A shader can use the depth,
  the camera and where the shots, hits and players are.
- **Live recording:** record your games live as you play, encoded on your
  graphics card so the game keeps running smoothly.
- **Batch mode:** record a whole list of demos unattended, one after another.
  Each recording can start and stop at a set moment.
- **Custom renderer (MMOpenGL):** improved visuals, exposure and contrast,
  colour correction adjustments, pawn brightness control, high mesh detail,
  smooth frame limiter.
  Built on OldUnreal's OpenGL renderer.
- **Custom audio driver (MMOpenAL):** richer sound, 3D headphone audio,
  improved directional sounds, true stereo music and many more sound
  adjustments and improvements. Built on OldUnreal's OpenAL driver.

## Requirements

Unreal Tournament with **OldUnreal's patch 469f or newer, 64-bit version**
(Windows x64 or Linux x64), from
[OldUnreal's patch releases](https://github.com/OldUnreal/UnrealTournamentPatches/releases).
469f is the first patch with a 64-bit Windows build; 32-bit Unreal Tournament
cannot load MMOpenGL and MMOpenAL.

## Install

1. Download the zip for your system from [Releases](../../releases):
   Windows or Linux.
2. Extract all files in your `UnrealTournament/System` folder.
3. Start the game. In Preferences, select **MMOpenGL** as the renderer and
   **MMOpenAL** as the audio driver, then restart the game. In the list of
   renderers the game shows when it starts, tick **Show all devices** to see
   MMOpenGL.
4. Open UTMovieMaker from the **Mod** menu.

UTMovieMaker comes with its own renderer and audio driver. Please make sure
your client has both of them running in order for UTMovieMaker to work.

The full UTMovieMaker guide is in [UTMovieMaker_Readme.txt](UTMovieMaker_Readme.txt).

## Works with

- **[BersCam](https://github.com/BerserkerBG/BersCam)** - camera paths for
  demos. Its path is on UTMovieMaker's timeline with buttons that play it, a
  recording can stop where the path ends, and its markers, HUD and messages
  stay on your screen but out of your footage.
- **[BersWeapons](https://github.com/BerserkerBG/BersWeapons)** - your own
  weapon models, positions and weapon sway in first person, in games and in
  demos. A recording shows the weapons just as you see them.

## Batch mode and scripting

Batch mode records a list of demos unattended: set up the jobs in
`System/UTMovieMakerBatch.ini`, start UT, and read the results in the log. How to write the file is in the readme's
[Batch mode](UTMovieMaker_Readme.txt) section.

A job can run console commands before it records, for example to change a
setting just for that recording:

    Commands[0]=set MMOpenGL.MMOpenGLRenderDevice SSAAFactor 2

Every console command and setting the renderer and the audio driver add is
listed in [MMOpenGL/REVIEW.txt](MMOpenGL/REVIEW.txt) and
[MMOpenAL/REVIEW.txt](MMOpenAL/REVIEW.txt).

## Building from source

How to build the mod, the renderer and the audio driver, and how releases
are built, is in [BUILDING.md](BUILDING.md).

## Licence

- The UTMovieMaker UnrealScript mod is public domain
  ([Unlicense](UTMovieMaker/LICENSE)).
- MMOpenGL is built from the OpenGL renderer in OldUnreal's 469 SDK (UTGLR,
  by Chris Dohnal, on Epic's OpenGL renderer), and MMOpenAL from its OpenAL
  audio driver (ALAudio). Epic's files are licensed for personal,
  non-commercial use under the
  [Epic Games Terms of Service](https://legal.epicgames.com/en-US/epicgames/tos).
- Third-party code keeps its own licence: FFmpeg (LGPL 2.1+), KissFFT
  (BSD), fpng and stb (public domain), QOI (MIT), tinyexr (BSD).

## Credits

**UTMovieMaker** by Berserker, with the movie-making modifications in MMOpenGL
and MMOpenAL.

**Xclusive** - UdemoMR, a proof of concept that recorded demos frame by frame
and ultimately became the inspiration for UTMovieMaker.

**MMOpenGL** is built on OldUnreal's OpenGL renderer for UT 469:
- Fernando "Higor" Velazquez ([CacoFFF](https://github.com/CacoFFF)) - the 469 OpenGL renderer.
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
(image saving, the sky and custom shaders' pictures), GLM, nv-codec-headers,
the AMF headers and libva (maths, NVIDIA, AMD and VA-API video encoding).

⚠️ This mod is AI assisted.
