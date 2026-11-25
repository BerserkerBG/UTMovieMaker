# MMOpenGL: developer notes

MMOpenGL is OldUnreal's OpenGL renderer (the SDK's `UTGLROpenGLDrv`)
built as its own package, with recording features for demo movie making. It is
meant for offline use; online play should use the stock renderer.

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
| `MM_Background.cpp` | Background layers: matte, wire, fill; the flat batches that collect the matte and wire layers' one-colour draws (`MMBgQueueFacet`, `MMBgQueueTris`, `MMBgFlushBatch`) |
| `MM_Matte.cpp`, `MM_Fill.cpp`, `MM_Wire.cpp` | The individual layers and passes. The fill collects opaque BSP surfaces and mesh triangle lists and draws them in one go with its own program (`MMFillQueueFacet`, `MMFillQueueTris`, `MMFillFlush`); each mesh pixel knows its triangle, for per-vertex motion. Weapon and HUD coverage comes from the frame's change after the world (`MMFillHudCopy`) |
| `MM_ActorHook.cpp` | Records the actor of each mesh draw (patches calls to `URender::DrawMesh`) |
| `MM_Time.cpp` | Paced limiter, take clock, texture clock (patches the engine's tick and `UTexture::Tick`'s clock read) |
| `MM_Bloom.cpp`, `MM_Grade.cpp` | Look. Bloom shrinks a supersampled scene once (`MMBloomShrink`) and runs every layer at the frame's own size |
| `MM_Sky.cpp`, `MM_SkyDecode.cpp` | Sky replacement: the panorama drawn at the first draw of a frame that is not for the sky zone (`MMSkyBefore`, called at the top of every draw function in `OpenGL.cpp`), sky-zone draws skipped. The image readers (stb_image, tinyexr) are in `MM_SkyDecode.cpp` with no engine headers: the engine replaces `operator new`/`delete`, and their allocations must stay with the C runtime |
| `MM_Display.cpp` | MOVIERES letterboxing and the depth view |
| `MM_Dev.cpp` | Development switches (`MMGL_*` environment variables) |

## Frame flow during a take

1. The mod (UTMovieMaker) sends `MOVIEFRAMETAG`, sets up the pass, and
   ticks the demo by one step on the take clock (`MOVIECLOCK`).
2. `Lock`, then `MMLockFrame`, decide what this frame draws: a wireframe frame,
   the depth view, and the active layers.
3. Each draw goes through `MMDrawWorld`, `MMDrawMesh` or `MMDrawSprite`: once
   into the frame (as lines or a flat colour if the frame needs it), then once
   per active layer.
4. `EndFlash` calls `MMEndFlash`: wire lines are flushed, depth is read for
   depth maps, and bloom is composited before the HUD.
5. `Unlock` calls `MMUnlockFrame`: the frame is copied into a PBO, and the
   layers are downsampled and read back. In a take whose motion blur adds
   up on the GPU (`MOVIEREADBACK 0`) the copies stay on the GPU and only
   each frame's average is read back.
6. On the next tick, `MOVIESHOT` or `MOVIEACCUM` maps the copy, checks its tag,
   and saves it or adds it to the blur sum.

## Patches to engine code at run time

Two features rewrite engine code in memory while the game runs. Both are
undone when the renderer shuts down.

- `MM_ActorHook.cpp` redirects the `E8` calls to `URender::DrawMesh` inside
  `Render.dll` through a thunk. On Linux `Render.so` calls it through its
  PLT, so the one GOT slot for `DrawMesh` is pointed at the hook instead.
- `MM_Time.cpp` replaces the engine's `Tick` and `GetMaxTickRate` vtable
  entries, and the call to `appSecondsNew` in `UTexture::Tick`. On Linux
  that call is an `E8` to `Engine.so`'s PLT stub; it is sent to a thunk
  mapped within 2 GB.
- `MM_Elf.cpp` (Linux only) finds a loaded library, its code range and a
  symbol's GOT slot from the ELF dynamic section, and writes into
  read-only pages, restoring their protection from `/proc/self/maps`.

Both are workarounds for missing engine interfaces: the actor of a mesh draw,
an external clock, and the texture animation time. An engine-side interface
would replace them.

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
