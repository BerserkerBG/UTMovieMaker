# UTMovieMaker

Film high-quality footage from Unreal Tournament demos. UTMovieMaker renders
every single frame, with no dropped frames, at the frame rate and
resolution you choose, so the footage is perfectly smooth. The game may run
slower than real time while it films.

- Frame-exact takes from demos: record the same moment twice and get the same
  frames.
- Video (MP4 and more) or picture sequences, with the game's sound recorded on
  the take's own clock.
- Motion blur, bloom, colour grading and custom skies; alpha matte and depth
  passes for compositing; X-Ray, Wireframe and Echo Repeater effects; demo
  smoothing for the player who recorded the demo.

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
tab and setting.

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
build notes are attached to each release.

## Licence

<!-- Choose a licence for your own code before publishing - see the notes. -->
- UTMovieMaker's UnrealScript and the MMOpenGL/MMOpenAL source written for
  this project: see [LICENSE](LICENSE).
- MMOpenGL is built from the OpenGL renderer in OldUnreal's 469 SDK (UTGLR,
  by Chris Dohnal, on Epic's OpenGL renderer), and MMOpenAL from its OpenAL
  audio driver (ALAudio). Epic's files are licensed for personal,
  non-commercial use under the
  [Epic Games Terms of Service](https://legal.epicgames.com/en-US/epicgames/tos).
- Third-party code keeps its own licence: FFmpeg (LGPL 2.1+), KissFFT
  (BSD), fpng and stb (public domain), QOI (MIT), tinyexr (BSD).

## Credits

Unreal Tournament by Epic Games. Patch 469 and its SDK by OldUnreal.
