MMOpenGL
========

MMOpenGL is the renderer of UTMovieMaker. It is built from OldUnreal's
OpenGL renderer (UTGLR) and extends it with everything UTMovieMaker films
with: every frame saved by the renderer itself as images or video, motion
blur, record passes, alpha mattes, depth maps, clean plates, X-ray and
custom resolutions. On top of that it improves the game's look with colour
grading and custom shaders.

It works on its own as well. You can use it as your everyday renderer in
any game, online too.


Requirements
------------
Unreal Tournament with OldUnreal's patch 469f or newer, 64-bit version
(Windows x64 or Linux x64), and a graphics card with OpenGL 3.3.


Install
-------
1. Extract all files in your UnrealTournament/System folder, the MMOpenGL
   folder with them (the FFmpeg libraries, needed only to record video
   files).
2. Start the game. In Preferences > Rendering, select MMOpenGL, then
   restart the game.
If an older MMOpenGL.int or MMOpenGL_Settings.int is in
System\SystemLocalized\int, delete it: the game reads that folder first.


Recording
---------
While UTMovieMaker records, MMOpenGL saves every frame itself, straight
from the graphics card, encoding on several threads:
  Images          PNG, QOI, JPG, TGA, BMP
  Lossless video  MagicYUV, UT Video, FFV1
  Editing video   ProRes 4444, DNxHR 444
  Small video     H.264, H.265 and AV1 on NVIDIA and AMD cards, and on
                  AMD and Intel cards through VA-API on Linux; H.264 and
                  H.265 through Windows; MPEG-4 on any PC
The take's sound from MMOpenAL goes into the video file.
For the small video formats the graphics card also turns each frame into
the video's own colours before it is read back, so less data crosses to
the processor and the encoder gets the frame as it is.

The game runs on the recording's own clock: every frame moves the world by
exactly one frame of the footage, however long it took to draw, so no
frame is ever dropped and the footage is perfectly smooth. Animated
textures, fire, water and effects follow the same clock.


What it adds
------------
All of these are on UTMovieMaker's Video Settings tab (Render Settings).

 Everywhere, online too
  Colour grading  Exposure, contrast, saturation, vibrance, temperature,
                  tint and a colour filter.
  Brighter Pawns  Makes players, bots and monsters brighter while the rest
                  of the level stays as the mapper lit it.
  High mesh detail  Stops distant meshes from losing detail.
  Generate mipmaps  Stops textures made without mipmaps from shimmering
                  in the distance.
  Sprites don't stack  Stops overlapping smoke and explosions from adding
                  up to white.
  Lightmap atlas  Packs the level's lightmaps into a few large textures,
                  which can improve performance, without light bleeding
                  onto the edges of surfaces.
  Supersampling   Renders at a higher resolution and scales down.
  DXGI presentation (Win)  Sends the game's frames to the screen through
                  DirectX instead of OpenGL (on). Windows only. Adds a
                  negligible amount of input lag.

 Offline games and demos
  Custom shaders  Bloom, a wireframe world, shockwaves, a film's look, a
                  shaking camera, a sky of your own, other meshes and
                  textures, and whatever you write yourself. They are set up
                  on UTMovieMaker's Compositing tab.

 Demos
 Smooth players, animations and effects, alpha matte, depth map, clean
 plate, X-ray, motion blur and custom resolutions (with HUD Lock) are
 set up in UTMovieMaker's window and work while a demo plays.


Paced frame limiter
-------------------
A frame limiter that keeps every frame on schedule, for smooth play at a
steady frame rate. Frame n goes to the screen at exactly start + n/60, so
small delays never add up, and a frame that misses its moment starts a new
schedule instead of a rushed catch-up frame. It is not used while filming
a demo: Recording speed on the Movie Maker tab decides how fast a
recording runs.
  FrameLimit=60   in the renderer's settings (0 = off), or the console
                  command MOVIELIMIT 60. While it is on, the game's own
                  FrameRateLimit is not used; set that to 0.
  MOVIESTATS      how evenly the last frames went to the screen: average,
                  spread, 1%/50%/99% and the longest.
  MOVIESTATS RESET  starts counting again (for example after loading a
                  map).


Settings
--------
MMOpenGL's settings are in System\UnrealTournament.ini (on Linux
~/.utpg/System/UnrealTournament.ini), under
[MMOpenGL.MMOpenGLRenderDevice]. UTMovieMaker's window sets them for you.
REVIEW.txt in the source lists every console command and setting it adds.


Source and credits
------------------
The source is in the UTMovieMaker source download, in MMOpenGL. It is the
UTGLR OpenGL renderer from OldUnreal's 469f SDK with the package renamed,
plus the MM_*.cpp files and the lines where they are called (see
DEVELOPERS.md).
The UTGLR renderer is by Chris Dohnal (included in OldUnreal's patches
with his permission), on top of Epic's OpenGL renderer (Daniel Vogel, Loki
Software). Epic's files are licensed for personal, non-commercial use.

Video: FFmpeg 7.1.1 (LGPL 2.1 or later), loaded only when a video
recording starts. MMOpenGL\ThirdParty\FFmpeg\ in the source has its
complete source, its licence and how the libraries were built
(FFmpeg_README.txt).
Images: fpng (Rich Geldreich, public domain), QOI (Dominic Szablewski,
MIT, qoi_LICENSE.txt), stb_image_write (Sean Barrett, public domain).
Pictures of custom shaders and the sky: stb_image (Sean Barrett, public
domain), tinyexr (Syoyo Fujita and contributors, 3-clause BSD, licence at
the top of tinyexr.h). All in MMOpenGL\Inc\ext.

Windows: built with clang-cl 20 and lld-link against the 469f SDK, the
MSVC runtime and the Windows SDK (build/build_windows_x64.sh). Linux:
built with GCC 12 on Ubuntu 22.04 against the game's own libraries
(build/build_linux_x64.sh). The FFmpeg libraries: build_ffmpeg_*.sh.

UTMovieMaker's changes in MMOpenGL were created with AI assist.
