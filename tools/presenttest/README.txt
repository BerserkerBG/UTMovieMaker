MMOpenGL present test
=====================

Measures how MMOpenGL's frames reach the screen, and how much lag they
have on the way, with Intel's PresentMon. It runs offline, starts the game
by itself a few times and closes it again. Never run it while you are
connected to a server.


Before the test
---------------
1. MMOpenGL is your renderer, in the version this test came with.
2. Set the game to the window mode you play with (fullscreen or
   borderless), and turn G-Sync/FreeSync off for now.
3. Close everything that draws over games, like the Discord or Steam
   overlay.
4. Set "Vulkan/OpenGL present method" in the NVIDIA Control Panel (Manage
   3D settings) to Auto. The test asks which one is set.


Run the test
------------
1. Unzip this folder anywhere and close every Unreal Tournament.
2. Double-click RunPresentTest.bat and allow the administrator prompt.
   PresentMon needs it to read Windows' event tracing.
3. Pick the exe you start the game with, in its System folder.
4. Type which NVIDIA present method is set.
5. Keep your hands off the mouse and keyboard until the window says Done,
   about 5 minutes. The game starts six times on DM-Deck16][, four of
   them with MMOpenGL's new DXGI presentation, turns the view slowly and
   quits by itself.
6. Send the zip it names, PresentTest-results-....zip.

The first time, the test downloads PresentMon 2.6.0 from Intel's GitHub
into the PresentMon folder next to it, and checks that the file is the
expected one before using it. Nothing is installed in Windows.

The test changes four settings in your ini for its runs (MaxFramesQueued,
DXGIPresent, FrameLimit and SwapInterval) and puts your ini back as it was at the end.


What is in the results
----------------------
- A PresentMon recording of each run: when every frame was presented,
  shown and how long it took to reach the screen.
- The game log of each run, with MMOpenGL's frame stats.
- system.txt: Windows version, processor, graphics card and driver, and
  which NVIDIA present method was set.
- settings.txt: the renderer's and the window's settings.
