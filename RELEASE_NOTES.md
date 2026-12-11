## What's new

- Recording is much faster with the small video formats (H.264, H.265, AV1, MPEG-4): the graphics card now converts each frame's colours, NVIDIA's and AMD's encoders use their quicker settings, and the sound is encoded on its own thread. At 1440p this records about 1.8 times as fast.
- Use all hardware resources (Record tab, off by default): records as fast as your computer's hardware resources can handle. Your computer may feel slower until the recording ends.
- Compress videos removed: the Quality slider decides how big a video is.
- Linux: H.264, H.265 and AV1 recording on AMD and Intel graphics cards (VA-API).
- Output Format: the AMD entries are now AMD/Intel. On Windows they use AMD's encoder, or Windows' own on Intel; on Linux, VA-API.
- Gamma Mode is Balanced by default.
- Custom Alpha HUD is off by default.
- The red box over a locked tab now has Change Video Renderer and Change Audio Driver buttons.
- Fixed: recordings on Windows came out black with DXGI presentation on.
- Fixed: the weapon of a player watched in first person no longer swings about in recordings.
