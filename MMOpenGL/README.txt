MMOpenGL v080 - an OpenGL renderer for making movies from UT demos
==========================================================================
For Unreal Tournament with patch 469f or newer, 64-bit (Windows x64 or
Linux x64).

INSTALL
  Extract all files in your UnrealTournament/System folder, the MMOpenGL
  folder with them (the FFmpeg libraries, only needed for video takes;
  the renderer runs without them). On Windows that is the folder with the
  64-bit UnrealTournament.exe, on Linux the one with ut-bin-amd64.

  If an older MMOpenGL.int or MMOpenGL_Settings.int is in
  SystemLocalized/int, delete it: the game reads that folder first.

  Then pick "MMOpenGL" under Preferences > Rendering, or set in
  UnrealTournament.ini (on Linux ~/.utpg/System/UnrealTournament.ini),
  [Engine.Engine]:
    GameRenderDevice=MMOpenGL.MMOpenGLRenderDevice
  Its settings have their own section,
    [MMOpenGL.MMOpenGLRenderDevice]
  and start as the stock OpenGL renderer's defaults (copy that section's
  lines over if you had tuned it).

WHAT IT ADDS (everything else is the stock 469 OpenGL renderer)
  Everything UTMovieMaker records with: frame-exact takes saved by the
  renderer itself as images or video files (with the take's sound), motion
  blur, bloom and colour grading, custom skies, alpha matte, depth maps,
  wireframe and X-ray, all set from UTMovieMaker's window. Every console
  command and setting it adds is listed in REVIEW.txt (in the source).
  Two of them are useful on their own:

  1. Paced frame limiter
     FrameLimit=60      in the renderer's section (0 = off), or the console
                        command  MOVIELIMIT 60
     Keeps a schedule: frame n goes to the screen at start + n/60. It sleeps
     on a high-resolution timer until just before the deadline, spins the
     last moment, and makes sure the frame is finished before it waits, so
     what is held is the finished picture. A frame that is too slow to make
     its deadline starts a new schedule (no short catch-up frame after it).
     While it is on, the game's own FrameRateLimit is ignored, but set that
     to 0 anyway. VSync settings work as before.
     MOVIESTATS         how evenly the last frames (up to 1200) went to the
                        screen: average, spread, 1%/50%/99%, longest
     MOVIESTATS RESET   start counting again (e.g. after loading a map)

  2. Take clock
     MOVIECLOCK 60      from now on every frame moves the world by exactly
                        1/60 s, however long the frame really took
     MOVIECLOCK 0       back to real time
     MOVIECLOCK         say what it is doing
     UTMovieMaker uses it on its own: the take locks it at
     the capture rate and gives it back at the end. Nothing is paced while it
     is locked. You do not normally type it yourself.

SOURCE
  Video: FFmpeg 7.1.1 (LGPL 2.1+), loaded at run time (Src\MM_Video.cpp).
  Source\MMOpenGL\ThirdParty\FFmpeg\ has its complete source, its licence and how
  the DLLs were built (FFmpeg_README.txt); its headers, needed to build the
  renderer, are in Source\MMOpenGL\Inc\ext\ffmpeg.
  Encoders in Source\MMOpenGL\Inc\ext: fpng (Rich Geldreich, public domain), QOI
  (Dominic Szablewski, MIT - qoi_LICENSE.txt), stb_image_write (Sean
  Barrett, public domain).
  Sky image readers, same folder: stb_image (Sean Barrett, public domain),
  tinyexr (Syoyo Fujita and contributors, 3-clause BSD - its licence is at
  the top of tinyexr.h).
  Source\MMOpenGL\ is the UTGLR OpenGL renderer from the OldUnreal 469f SDK with
  the package renamed, plus the MM_*.cpp files and a few lines where they
  are called (see DEVELOPERS.md). The UTGLR renderer is by Chris Dohnal (included
  in OldUnreal's patches with his permission), on top of Epic's OpenGL
  renderer (Daniel Vogel, Loki Software); Epic's files are licensed for
  personal, non-commercial use.
  build_linux_x64.sh builds MMOpenGL.so: GCC 12 on Ubuntu 22.04 (the
  compiler and C library the 469f Linux build uses), linked against the
  game's Core.so, Engine.so, Render.so and libSDL3; SDL3's headers only.
  build_ffmpeg_linux.sh builds the Linux FFmpeg libraries, same
  configuration as the Windows ones.
  build_windows_x64.sh builds MMOpenGL.dll: clang-cl 20, lld-link,
  the MSVC CRT and Windows SDK via xwin, the 469f SDK's x64 libraries, and
  one header patch (Core\Inc\UnX86.h line 175: the __m128 operators are
  skipped for clang, which has them built in).
