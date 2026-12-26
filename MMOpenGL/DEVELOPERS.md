# MMOpenGL: developer notes

MMOpenGL is OldUnreal's OpenGL renderer (the SDK's `UTGLROpenGLDrv`)
built as its own package, with recording features for demo movie making. What
it does in a net game is listed in `REVIEW.txt`.

## Layout

The stock files keep their names and structure. All additions are in `MM_*`
files, and each stock function gains at most a line or two calling into them.
Diffing against the SDK's `UTGLROpenGLDrv` shows every change to stock code.

- **Class name.** The class registers as `UMMOpenGLRenderDevice`, so
  it can be installed next to `OpenGLDrv`. A `#define` in `UTGLROpenGL.h` maps
  `UOpenGLRenderDevice` to it. Only `DECLARE_CLASS` and `IMPLEMENT_CLASS` use
  the real name.
- **Shared state.** `Inc/MM_Shared.h` declares everything the modules share.
  Each variable is defined in the module named in its section.
- **Device members.** The new members are in one block at the end of the
  class in `UTGLROpenGL.h`.

| File | Contents |
|---|---|
| `MM_Device.cpp` | Hooks called from the stock device: config, Exec, Lock, SetSceneNode, Unlock, EndFlash |
| `Inc/MM_Draw.h` | How one primitive is drawn into the frame and the background layers (used by the stock draw functions) |
| `MM_Capture.cpp` | Take commands, frame readback through PBOs, depth maps, CPU motion blur |
| `MM_Encoders.cpp`, `MM_fpng.cpp` | Image encoders on worker threads (no engine headers) |
| `MM_Video.cpp` | FFmpeg video output, audio mux (no engine headers) |
| `MM_GpuBlur.cpp` | GPU motion blur accumulation, motion-vector fill, cutout look |
| `MM_Background.cpp` | Background layers: matte, fill; the flat batch that collects the matte layer's one-colour draws (`MMBgQueueFacet`, `MMBgQueueTris`, `MMBgFlushBatch`) |
| `MM_Matte.cpp`, `MM_Fill.cpp` | The individual layers and passes. The fill collects opaque BSP surfaces and mesh triangle lists and draws them in one go with its own program (`MMFillQueueFacet`, `MMFillQueueTris`, `MMFillFlush`); each mesh pixel knows its triangle, for per-vertex motion. Weapon and HUD coverage comes from the frame's change after the world (`MMFillHudCopy`) |
| `MM_ActorHook.cpp` | Records the actor of each mesh draw (patches calls to `URender::DrawMesh`), and tells `MM_Fades.cpp` of each sprite (`URender::DrawActorSprite`) |
| `MM_Time.cpp` | Paced limiter, take clock, texture clock (patches the engine's tick and `UTexture::Tick`'s clock read). Also `MOVIEDICE`: the random numbers, the level's clock while a picture is drawn, the light on players and the looped pictures begin with the take, so two takes of one moment are alike |
| `MM_Grade.cpp` | The colour grade. The game's own windows are left out of it (`MM_Aside.cpp`) |
| `MM_Bloom.cpp` | A shader's `//@bloom`: a supersampled scene is shrunk once (`MMBloomShrink`) and every layer runs at the frame's own size |
| `MM_Wire.cpp` | A shader's `//@wire`: the world as lines and plain surfaces. The outlines of the map's faces are collected and drawn after it; what colour a surface gets is worked out in the fragment shaders (`Inc/OpenGL_ShaderWriter.h`, `WireLook`) from the way it faces |
| `MM_Dots.cpp` | `MOVIEDOTS`: dotted curves in the world for mods, drawn in one go |
| `MM_Aside.cpp` | `MOVIEASIDE`: what a mod draws for the one who films, on the screen but not in the file. It is drawn as ever, taken off the frame again before the frame is captured, and laid on afterwards for the window. Also `MOVIEWINDOWS`: what is drawn after it is the game's windows, which the colour grade passes by |
| `MM_Shaders.cpp` | `MOVIESHADER`: the user's own fragment shaders over the picture, in demos and offline (the lock is told at its top), with their settings, pictures and clock; `CustomShaders/` has the ReadMe for writing one, and the eight that come with it |
| `MM_Swaps.cpp` | A texture of the game's drawn as a picture or as another texture (a shader's `//@replace`, `//@textures`), at the texture's way into the draw functions |
| `MM_Meshes.cpp` | A mesh of the game's, or a player's, drawn as another one (`//@mesh`, `//@meshes`): the actor has it for the length of its `DrawMesh` and of `UMesh::GetRenderBoundingBox` |
| `MM_Shake.cpp`, `MM_View.cpp` | The view shaken by hits (`//@shake`), and what is hooked in `URender`'s function table for it: the camera of the picture, the weapon in hand, and the level, whose zone sheets are kept when it is seen from the void |
| `MM_Look.cpp` | What is in the middle of the picture, and what whoever is watched wears, by name, for the settings that want a mesh, a texture or a player named |
| `MM_Players.cpp` | `MOVIEPLAYERS`: a demo's players on an even line through their places, read ahead from the file; set for the picture and put back before the next update |
| `MM_Poses.cpp` | `MOVIEPOSES`: mesh animations in curves (patches `ULodMesh`'s `GetFrame`) |
| `MM_Fades.cpp` | `MOVIEFADES`: the pictures of an animated sprite faded into one another, and put in their right order |
| `MM_Mips.cpp` | Mipmaps for textures that come without (`GenerateMipmaps`), made as they are uploaded |
| `Inc/MM_Keep.h` | The GL state saved and put back around a full-screen pass |
| `MM_Sky.cpp`, `MM_SkyDecode.cpp` | The level's sky shown as a picture (a shader's `//@sky`): the panorama drawn at the first draw of a frame that is not for the sky zone (`MMSkyBefore`, called at the top of every draw function in `OpenGL.cpp`), sky-zone draws skipped. The image readers (stb_image, tinyexr) are in `MM_SkyDecode.cpp` with no engine headers: the engine replaces `operator new`/`delete`, and their allocations must stay with the C runtime |
| `MM_Display.cpp` | MOVIERES letterboxing and the depth view |
| `MM_Dev.cpp` | Development switches (`MMGL_*` environment variables) |

## Frame flow during a take

When a take starts, `MOVIEDICE START` names its moment. From then on the random
numbers are set anew before each update, each read of the demo and each picture.
A seek does the same with `MOVIEDICE SEEK`, so what lies about where it lands is
the same every time. Then, for each frame:

1. The mod (UTMovieMaker) sends `MOVIEFRAMETAG`, sets up the pass, and
   ticks the demo by one step on the take clock (`MOVIECLOCK`).
2. `Lock`, then `MMLockFrame`, decide what this frame draws: a wireframe frame,
   the depth view, and the active layers.
3. Each draw goes through `MMDrawWorld`, `MMDrawMesh` or `MMDrawSprite`: once
   into the frame (as lines or a flat colour if the frame needs it), then once
   per active layer.
4. `EndFlash` calls `MMEndFlash`: wire lines are flushed, depth is read for
   depth maps, and the custom shaders run over the world, before the HUD.
5. `Unlock` calls `MMUnlockFrame`: the frame is copied into a PBO, and the
   layers are downsampled and read back. In a take whose motion blur adds
   up on the GPU (`MOVIEREADBACK 0`) the copies stay on the GPU and only
   each frame's average is read back.
6. On the next tick, `MOVIESHOT` or `MOVIEACCUM` maps the copy, checks its tag,
   and saves it or adds it to the blur sum.

## Patches to engine code at run time

Three features rewrite engine code in memory while the game runs. All are
undone when the renderer shuts down.

- `MM_ActorHook.cpp` redirects the `E8` calls to `URender::DrawMesh` and
  `URender::DrawActorSprite` inside `Render.dll` through a thunk. On Linux
  `Render.so` calls them through its PLT, so the GOT slot for each is
  pointed at the hook instead.
- `MM_Time.cpp` replaces the engine's `Tick` and `GetMaxTickRate` vtable
  entries, and the call to `appSecondsNew` in `UTexture::Tick`. On Linux
  that call is an `E8` to `Engine.so`'s PLT stub; it is sent to a thunk
  mapped within 2 GB.
  For a take's first picture, and the first after a seek, it also replaces
  `LineCheck` in `UModel`'s vtable: a light that does not reach a moving
  player is tried again from where he was up to 0.4 seconds before.
- `MM_Poses.cpp` replaces `GetFrame` in `ULodMesh`'s vtable, on the first
  frame of a demo and until the first one without.
- `MM_Elf.cpp` (Linux only) finds a loaded library, its code range and a
  symbol's GOT slot from the ELF dynamic section, and writes into
  read-only pages, restoring their protection from `/proc/self/maps`.

They are workarounds for missing engine interfaces: the actor of a mesh or
sprite draw, an external clock, the texture animation time, and a mesh's
points before they are drawn. An engine-side interface would replace them.

## Building

- **Release builds** leave out the `MMGL_*` switches; `MM_DEV` defaults to 0.
- **Test builds** add `/DMM_DEV=1`.

- **Windows:** `build/build_windows_x64.sh` (clang-cl, lld-link, xwin's MSVC
  CRT and Windows SDK).
- **Linux:** `build/build_linux_x64.sh`, with GCC 12 on Ubuntu 22.04, which is
  what the 469f Linux build uses. Links against the game's own `Core.so`,
  `Engine.so`, `Render.so` and `libSDL3.so.0`, with the C++ runtime static.
  `OpenGL_Windows.cpp` and `OpenGL_DXGI_Interop.cpp` are left out.

FFmpeg is loaded at run time from `System/MMOpenGL/` and is only needed for
video formats: `build/build_ffmpeg.sh` (Windows DLLs) and
`build/build_ffmpeg_linux.sh` (Linux, loaded by full path in dependency
order, so each finds the ones before it by soname).
