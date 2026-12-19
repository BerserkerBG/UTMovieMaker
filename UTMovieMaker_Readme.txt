UTMovieMaker v102
=========================

UTMovieMaker is made for filming high-quality footage from Unreal
Tournament demos with the purpose of movie making. It records every
single frame, however long each one takes to render, so the footage is
always perfectly smooth, even at settings your PC couldn't play in real
time. The full toolset works only in demo play, using the Demo Manager
(udemo) that comes with OldUnreal's 469 patch. Live games can be recorded
as well.

UTMovieMaker comes with its own renderer (MMOpenGL) and audio driver
(MMOpenAL), each with its own readme. This mod requires you to have both
of them running in order for it to work.


Requirements
------------
Unreal Tournament with OldUnreal's patch 469f or newer, 64-bit version
(Windows x64 or Linux x64). 469f is the first patch with a 64-bit Windows
build; 32-bit Unreal Tournament cannot load MMOpenGL and MMOpenAL.


Install
-------
1. Extract all files in your UnrealTournament/System folder, including
   the MMOpenGL folder.
2. Start the game. In Preferences, select MMOpenGL as the renderer and
   MMOpenAL as the audio driver, then restart the game.
3. Open UTMovieMaker from the Mod menu.


Quick guide
-----------
Before you start, make sure MMOpenGL is your renderer and MMOpenAL your
audio driver (see Install).

1. Play a demo - using the Demo Manager (udemo).
2. Open the UTMovieMaker window - from the Mod menu, or with the Open UTMM
   key set on the Movie Maker tab.
3. Choose your settings - on the Movie Maker tab, set the frame rate,
   output format and resolution. Turn on motion blur or any other effects
   you want.
4. Decide from where you want to start recording - a recording begins at
   the point where the demo is. Use the timeline at the bottom of the
   window to go there.
5. Start Recording - press the Start Recording button or use your Record
   keybind. The window automatically closes. Press the button or keybind
   again to stop.
6. Where to find your recordings - in UnrealTournament\MovieMakerRecordings,
   unless you specified a different path. Each recording gets a folder of
   its own.

Good to know:
- Hover over any setting to read what it does in the help bar at the
  bottom of the window.
- UTMovieMaker's settings are saved in System\UTMovieMaker.ini, and the
  renderer's and audio driver's settings in System\UnrealTournament.ini.
- While a demo plays, the bottom of the window shows its timeline. Click
  or drag to seek, use -15s and +15s to jump back or forward 15 seconds,
  and use Pause. If your camera path tool shares its path, the path
  appears as an orange line, with Play Camera and Seek Point 1 beside the
  other buttons.
- Each tab has Reset to Defaults (that tab) and Reset All Settings (every
  tab). Both ask first. Reset to Defaults on a Matte or Effects tab also
  switches that effect off. Reset All Settings switches every effect off
  and clears every UTMovieMaker keybind.
- A keybind field: click it, then press the key. Escape = cancel,
  Backspace = unbind, Shift+click = add another key.


The tabs
--------
  Movie Maker     The recorder: frame rate, output format, resolution,
                  motion blur, demo smoothing, render passes and the
                  on-screen recording text.
  Render Settings Change how the game looks and sounds, on screen and in
                  every recording.
    Video Settings  Antialiasing, gamma, lighting, colour grading, bloom
                  and custom skies.
    Audio Settings  Headphone or speaker mixing, volumes, music and
                  reverb.
  Matte           Tools for compositing in your video editor.
    Alpha Matte   A black and white mask of the players, or the players
                  on a transparent background (Alpha cutout).
    Depth Map     How far away everything is, for fog, depth of field or
                  cutting out by distance. Can also be viewed on screen.
    Clean Plate   Shows the world as a clean plate (empty map without
                  actors).
  Effects         These change the picture itself.
    X-Ray         Shows players and anything else you choose through
                  walls, as they are, in a colour, or as a ghost outline.
    Wireframe     Draws the world as the edges of its polygons.
    Echo Repeater Trails the demo's recorder with echoes, each showing
                  where he was a little earlier.
  About           A quick guide, what each tab is for, and the credits.

Enable vs Render passes: each matte and effect has an Enable box: enabled,
it shows on screen and in the recording. To save one as a separate file
instead, tick it under Render passes on the Movie Maker tab. Every pass is
drawn at the same moment, so they line up frame for frame, but each one
adds recording time. Mattes and effects work in demos only, each with its
own Toggle Keybind.


Movie Maker
-----------
  Open UTMM window  Custom keybind that opens this window (and closes it
                  again). Works in demos and in any game, online too.
  Record Keybind  Custom keybind that starts and stops recording.
  Start Recording Start or stop recording. While a demo plays it records
                  the demo from where it is; otherwise it records the game
                  as you play it (live recording), with its sound.

 Recording
  Frames per second  The frame rate of the output (60).
  Recording speed (Demos)  Real time (the default): the game never runs
                  faster than the footage itself, which keeps your PC
                  cooler and quieter. Fast as possible: no limit.
  Use all hardware resources  Records as fast as your computer's hardware
                  resources can handle. Your computer may feel slower
                  until the recording ends (off by default).
  Stop recording (Demos)  When the demo ends, when the BersCam camera path
                  ends, after a set length (Length, in seconds), or only
                  when you stop it. Hold adds extra seconds at the end.
  Unpause when recording starts  A paused demo, or a paused
                  single-player game, plays as soon as recording starts
                  (on). Off: recording starts while it stays paused; a
                  demo records the paused moment until you unpause it (a
                  free camera can move around it). Online games are never
                  unpaused.

 Output
  Output Format   Video or images. Lossless and near lossless formats
                  keep full quality for editing (MagicYUV, UT Video, FFV1,
                  PNG, ProRes, DNxHR). Small formats (H.264, H.265,
                  MPEG-4, NVIDIA's on NVIDIA cards, AMD/Intel's on AMD
                  and Intel cards) make small files for sharing. AV1 on
                  Intel Arc records on Linux only. H.264 is the default.
  Quality         For formats that compress, like JPG and .mp4. Higher =
                  better and bigger (70). Around 90 is hard to tell from
                  lossless.
  Resolution      The game's resolution, or any size and aspect ratio you
                  choose, for example 4K on a 1440p screen. Type the width
                  and height in the boxes beside it. Works in demos and in
                  live recordings while playing or spectating; while
                  recording, the window shows the picture fitted in.
  HUD Lock        Lock the scaling of all HUD elements when using higher
                  custom resolutions than your game resolution. On by
                  default. Beside it, how it is scaled:
                    Smooth   text with smooth, sharp edges; smooth
                             textures smooth; a crosshair with Smooth
                             crosshair off stays sharp
                    Crisp    sharp edges, every pixel the same size
                    Nearest neighbour  sharp everywhere; unless the
                             custom resolution is 2x or 3x your screen,
                             some pixels come out wider than others
  Record sound    Saves the game's sound with your footage, inside the
                  video or as a separate .wav file. It stays in sync even
                  when recording is slower than real time. Needs MMOpenAL.
  Demo music timing  Controls which section to play when filming demos:
                  Off, Demo clock (the default), Match time or Start over.
                  Needs Record sound.
  Hear sound while recording demo takes
                  Plays the sound on your speakers as you record. It may
                  stutter, since recording isn't real time, but the saved
                  sound is perfect.
  Output Name     Names each recording and its folder. Codes: L = demo
                  name, Y = year, M = month, D = day, H = hour, O =
                  minute, S = second. The default L__Y-M-D__H-O makes
                  DM-Deck16][__2026-11-13__22-45. Left empty: Capture1,
                  Capture2...
  Output Folder   Where recordings are saved. Default:
                  UnrealTournament\MovieMakerRecordings
                  (..\MovieMakerRecordings from the System folder), or a
                  full path. Open beside it opens the folder in File
                  Manager/Explorer.

 Motion Blur (Demos only)
 Blurs movement the way a film camera does. Each frame is rendered several
 times at slightly different moments, and the pictures are blended.
  Pictures a frame  How many pictures are blended into each frame (10).
                  More = smoother blur, but slower. 10 to 20 is enough
                  with Motion-vector fill.
  Motion-vector fill  Smooths the blur between pictures, so fast movement
                  is one streak instead of separate copies. Lets you use
                  fewer Pictures. On by default.
  Shutter (degrees)  How long the shutter stays open. 180 is the standard
                  film look, 360 is the longest blur, lower is sharper.
                  The default is 200.
  Shutter shape   How the pictures are weighted across the shutter: Soft
                  ends, Bell (strongest in the middle, the default), Even,
                  Fading trail (newest strongest) or Wide gaussian.
  Frame blending  How the pictures are combined. Picture: a plain average.
                  Light: bright things smear brighter, like a camera
                  sensor. Gamma (the default): you set the amount.
  Gamma           Used when Frame blending is set to Gamma (6). Higher =
                  brighter things dominate the blur more.

 Demo Smoothing
 Demos store movement in small steps, so the first person view can look
 jerky. Smoothing fixes this for the player who recorded the demo.
 BersCam can overwrite this setting.
  Frames behind   How far behind the newest data the view is shown (1 to
                  4, default 3). More = smoother, less = closer to the
                  original.
  Movement        Smooths movement between demo steps, and keeps the
                  player on lifts.
  Smooth steps    Removes the jerkiness when walking on stairs. Needs
                  Movement.
  Steady eye height  Keeps the camera height still when he fires, dodges
                  or lands. Needs Movement.
  Rotation        Smooths aim and body turning.
  Remove view roll  Keeps the view level when he fires or gets hit.

 Render passes (Demos only)
  Main Pass       The normal game picture. Each ticked pass is saved
                  separately and adds recording time.
  Alpha Matte     Black and white matte of the players, using the Alpha
                  Matte tab settings. Alpha cutout beside it renders the
                  real picture on a transparent background instead; needs
                  a format with alpha (PNG, MagicYUV, UT Video, FFV1,
                  ProRes).
  Clean Plate     The picture without the action, using the Clean Plate
                  tab settings.
  X-Ray, Echoes, Wireframe  The picture with that effect, using its tab's
                  settings.
  Depth Map       A depth map saved with every frame, using the Depth Map
                  tab settings. Its file format is beside it: 16-bit PNG,
                  32-bit EXR (the distance itself, in units), or the
                  output format.

 On-screen recording text
  Enable on-screen recording text  Recording status displayed while
                  recording: "Recording", and when it ends "Recording
                  saved" with the folder, or "Recording stopped" and what
                  happened. Never in the recording. On by default.
  Text size       0.5 to 2 (0.75).
  Text from top (%)  Moves the text up or down (5).

Live recording: with no demo playing, Start Recording (or the Record
keybind) records the game as you play it into a video file with its sound.
It favours your gameplay: when the PC cannot keep up, frames are left out
rather than the game slowed down.

Disk space: recording stops when 1 GB is left on the disk (by default;
CaptureMinFreeMB in the renderer's settings). At 2560x1440 a PNG frame is
2 to 6 MB, so a minute at 60 fps is 6 to 20 GB.


Render Settings: Video Settings
-------------------------------
The MMOpenGL renderer's settings. With another renderer in use the tab is
locked, with Change Video Renderer in the box at its top: the game
restarts and asks which renderer to use.

 Picture
  Antialiasing    Smooths jagged edges. MSAA = sharper, CMAA2 = faster but
                  softer. Off by default.
  MSAA samples    With MSAA: the number of samples per pixel. Higher =
                  smoother edges, at the cost of performance.
  Supersampling   Renders at a higher resolution and scales down. Smoother
                  edges and textures, at the cost of performance.
  Gamma mode      How the Brightness slider lights the picture. OpenGL =
                  more contrast, Competitive = brighter shadows,
                  Balanced (the default) = in between.
  Gamma offset    Adjusts the brightness set by Gamma mode (0.25). Higher =
                  lighter midtones, lower = darker.
  High mesh detail  Stops distant meshes from losing detail: Pawn meshes
                  only, or All meshes.
  Brighter Pawns  Makes players, bots and monsters (and what they carry)
                  brighter, 1 to 3. The rest of the level stays as the
                  mapper lit it.
  Lightmap atlas  Packs the level's lightmaps (its baked lighting) into a
                  few large textures, which can improve performance (on).
  Max frames queued  How many frames the graphics card may have waiting:
                  0 (Driver decides), 1 (the default) or 2. 1 prevents
                  stutter when playing with an uncapped frame rate.
  DXGI presentation (Win)  Sends the game's frames to the screen through
                  DirectX instead of OpenGL (on). Windows only. Adds a
                  negligible amount of input lag.
  Detail textures Adds fine texture detail to surfaces seen up close (on).
  Volumetric lighting  Shows light beams and haze in the air, in levels
                  that have them (on).
  Sprites don't stack  Stops overlapping smoke and explosions from adding
                  up to white (off).
  Screen flashes  Colour flashes over the screen from hits, pickups and
                  firing, and underwater tint (off).
  Coronas         Shows the coronas (light glow) that mappers place
                  around lights (on).

 Light and Colour
  Exposure (stops)  Brightens or darkens the picture.
  Contrast        Adjusts the difference between dark and bright areas.
  Saturation      Colour intensity.
  Vibrance        Boosts dull colours more than strong ones.
  Temperature (blue-orange)  Makes the picture cooler or warmer.
  Tint (green-magenta)  Shifts the picture's colour towards green or
                  magenta.
  Colour filter   Tints the picture with a colour (255 255 255 = none).

 Bloom
  Bloom on        Adds glow around bright pixels.
  View            Preview mode for judging bloom: Picture, Glow alone, or
                  Half and half.
  Highlight roll-off  How glow looks where it's brighter than white. 1 =
                  keeps colour, 0 = clips to white.
  Layer 1 / 2 / 3 Selects the bloom layer the settings below control.
                  Active layers are added together.
  Layer on        Enables this bloom layer (layer 1 is on by default).
  Blending mode   How this layer's glow is added to the picture: Screen,
                  Add or Light, similar to Photoshop's blending modes.
  Source          What this layer's glow comes from: Everything, World,
                  Meshes or Sprites.
  Intensity       How strong this layer's glow is.
  Threshold range How bright an area must be to glow. 1 = only white,
                  lower = more of the picture glows.
  Softness        How gradually the glow fades in below the threshold.
  Glow radius     How far the glow spreads from bright areas.
  Anamorphic      Stretches the glow sideways.
  Glow colour tint  The glow's colour.
  Bloom in passes Main, X-Ray, Echoes: which render passes get bloom.

 Sky (Offline and demos)
  Replace the sky Replaces the level's sky with a panorama image (HDRI or
                  any 2:1 picture). Its path is typed beside it (a full
                  path, or from the System folder; EXR, HDR, PNG, JPG and
                  more), with Reload after you've changed and saved the
                  image.
  Exposure (stops), Contrast, Saturation  The sky's own.
  Rotation (degrees)  Turns the sky around to place its sun or skyline
                  where you want it.
  Highlight roll-off  How the sky looks where it's brighter than white,
                  like an HDRI's sun.
  Sky tint        Tints the sky with a colour.

 Mouse
  Keep mouse when paused (Demos only)  Keeps the mouse captured in a
                  window or borderless during demo pause (on).

 Reset to Defaults also clears the chosen sky image.


Render Settings: Audio Settings
-------------------------------
The MMOpenAL audio driver's settings: what you hear and what a recording
saves. With another audio driver in use the tab is locked, with Change
Audio Driver in the box at its top. While a recording runs the tab is
locked.

 Stereo
  Mix for         Headphones (the default) = 3D sound that follows where
                  each sound is. Speakers = plain stereo panning.
  Directional sound  How much a sound to one side is quieter in the other
                  ear: Normal or Strong (the default).
 Volume
  Sounds, Speech, Announcer, Music  The game's sounds, voices (taunts and
                  orders), the announcer and game messages, and the music.
 Sounds
  Equalize sounds Evens out loud and quiet sounds. Overall loudness stays
                  the same (off).
  Map ambience    The volume of ambient sounds in levels (100).
  Doppler         How much the pitch of passing sounds bends (1).
  Muffle sounds behind walls and underwater  Makes sounds out of sight
                  quieter and duller, and all sounds duller underwater.
  Sound channels  Maximum number of sounds that can play at once (64). A
                  recording always mixes with 256.
 Music
  True stereo music  Plays the music's own stereo straight to your ears,
                  for clearer and richer sound (on).
  Speaker angle   Angle of the music's two virtual speakers. Needs True
                  stereo music off.
  Stereo width    How far apart the music's instruments are panned.
  Pan separation  Spreads out songs that don't pan their own channels.
  Smoothing       How instruments are played back between samples. Spline
                  (the default) = smoothest, None = rough, like old sound
                  cards.
 Rooms
  Reverb          Turns on echo in rooms where the level defines one.
  Old reverb for zones without a preset  Creates an echo for zones that
                  only have UT's old echo settings.
  Reverb (%)      How strong the echo is.


Matte: Alpha Matte (Demos only)
-------------------------------
The world black, the players white: a matte to cut the players out with in
your video editor. With Alpha cutout (Movie Maker tab, Render passes) the
players are drawn as the game draws them, on a transparent background.

  Enable          Turns the Alpha Matte on.
  Toggle Keybind  Switches it on and off while a demo plays.
  The recorder    How the player who recorded the demo, and his Echo
                  Repeater echoes, appear.
  Other players   How other players, bots and monsters appear.
  Dead bodies     How dead players and the pieces they break into appear.
  Held guns       How the gun in a player's hand appears, from outside and
                  through his eyes (also: Like the player).
  Projectiles     How rockets, shock balls, flak shells and grenades
                  appear.
  Sprites         How flat effects like smoke, sparks, flames and
                  explosions appear. Keep = their own colours.
  Classes         Draws specific classes their own way, such as flags,
                  pickups or mod items, including classes made from them.
                  Type a class as Package.Name (e.g. Botpack.CTFFlag), or
                  Capture the one you are spectating.
Each row: Off = disabled, Hide = not drawn, Keep = white, Cut = black but
still hides what's behind.

Switch the matte on before you start recording: switching it makes the
renderer reload its textures, and the game stops for a moment.


Matte: Depth Map (Demos only)
-----------------------------
  Enable          Shows the world as a depth map, to set it up by eye.
  Toggle Keybind  Switches the depth view on and off while a demo plays.
  Near            Min distance where the grey starts, in units. Anything
                  nearer is one shade.
  Far             Max distance where the grey ends. Anything further is
                  one shade.
  Curve           How shades are spread. Even = equal per unit,
                  Logarithmic = more detail near, Inverse = most detail
                  near.
  White is        Near = white at Near, black at Far. Far = inverted.
To save a depth map with every frame, tick Depth Map under Render passes
on the Movie Maker tab.


Matte: Clean Plate (Demos only)
-------------------------------
Shows the world as a clean plate (empty map without actors). In a take,
tick Clean Plate under Render passes on the Movie Maker tab: it is drawn
at the same moment as the Main pass, so it lines up with it frame for
frame.

  Enable          Shows the clean plate on screen while a demo plays.
  The recorder    The player who recorded the demo.
  Other players   Other players, bots and monsters, with their guns and
                  what they carry (flags, power-up shells).
  Dead bodies     Dead players and the pieces they break into.
  First-person gun  The gun in front of the camera when watching through
                  a player's eyes.
  Projectiles     Rockets, shock balls, flak, grenades and other shots.
  Effects         Smoke, sparks, flashes, explosions and other effects.
  Shadows and decals  Player shadows, scorch marks, blood and other
                  decals.
  Pickups         Weapons, ammo, health and items lying about.
  Everything else Every other actor that is drawn: decorations, flags at
                  their bases, mod actors.
  Classes         Removes or keeps specific classes, including classes
                  made from them. Type a class as Package.Name (e.g.
                  Botpack.CTFFlag), or Capture the one you are spectating.
                  A row decides before the lists above.
Each list: Remove (the default) or Keep. The map, its movers and the
lights' coronas always stay, and the HUD is left out.


Effects: X-Ray (Demos only)
---------------------------
  Enable          Draws the players and things listed below through walls.
  Toggle Keybind  Switches X-Ray on and off while a demo plays.
  Black world     Draws the world black and the players as normal. With
                  Alpha Matte on, its settings are used instead.
  Outline         Adds an outline of one colour around everything the rows
                  draw, except the player you're spectating. With its
                  Colour, Look (solid or translucent) and Thickness in
                  pixels.
  Rows            What is drawn through walls, and how. If several rows
                  match, the first ticked one decides the look.
    For           Players = players and bots. Mesh/Class = anything with
                  that mesh or class (Package.Name, e.g. Botpack.Soldier,
                  Botpack.CTFFlag; typed or captured). Projectiles =
                  weapon projectiles.
    Which         Which players (all, only the demo's recorder, all but
                  him, not on his team, one team, or one player by name),
                  which mesh or class, or whose projectiles.
    Render        Default = as the game draws it. Unlit = full brightness.
                  Colour = one solid colour. Translucent = that colour,
                  faint. Outline only = just the ghost outline, and walls
                  in between still show.
    Colour        For Colour and Translucent.
X-Ray is drawn with the HUD: with UT's HUD hidden while watching a player,
nothing is drawn (BersCam's Clean HUD keeps it working).


Effects: Wireframe (Demos only)
-------------------------------
  Enable          Draws the world as the edges of its polygons.
  Toggle Keybind  Switches wireframe on and off while a demo plays.
  The map         How the level appears. Lines = outlines of its faces,
                  Solid = as the game draws it, Hidden = not drawn.
  Players         How players appear with their guns, including yours in
                  first person.
  Other meshes    How pickups, projectiles, bodies, decals and other
                  meshes appear.
  Normal, Masked, Translucent, Modulated  How each kind of surface is
                  drawn: Filled (hides what's behind it), Outline only
                  (hollow) or Hidden. Shadows and decals are never drawn.
  Keep surface borders  Keeps the line between surfaces of one flat face.
                  Off = one outline per face.
  Line width      Width of the lines in pixels.
  Mesh lines      Triangles = every edge of a mesh. Quads = removes the
                  line between two triangles if they make a flat face.


Effects: Echo Repeater (Demos only)
-----------------------------------
  Enable          Shows echoes of the demo's recorder.
  Toggle Keybind  Switches the Echo Repeater on and off while a demo
                  plays.
  Echoes of       The recorder = player who recorded the demo. A player by
                  name = type the name or Capture the one you are
                  spectating.
  Black world     Draws the world black and the players as normal. With
                  Alpha Matte on, its settings are used instead.
  Hide everyone else  With Black world: draws only the echoed player and
                  his echoes.
  Echoes          Number of echoes (1-256).
  Time between    Seconds of demo time between echoes. The first is this
                  far behind the player.
  Translucent     Draws the echoes translucent. Off = drawn the way the
                  player is.
  Unlit           Draws the echoes at full brightness, not lit by the map.
  Brightness      Brightness of all the echoes. 1 = same as the player.
                  Fade applies on top of it.
  Fade            How much brightness each echo passes on to the next. 1 =
                  all alike.
  Even out        Turns down overlapping echoes so they don't add up. 0 =
                  off.
  Fatness         How fat the echoes are. 128 = same as the player.
  Gun in hand     Each echo holds the gun of the player.


NPLoader in demos
-----------------
Demos recorded on servers with NPLoader can minimise the game to offer
installing packages. UTMovieMaker silences this while a demo plays, so
your recording isn't interrupted. Seeking back is safe.


Batch mode
----------
Records a list of demos one after another, unattended, from a script.
Batch mode is set up in a file instead of the UTMovieMaker window, and its
results are written to the log. Everything else - format, frame rate,
passes, effects - comes from your saved UTMovieMaker settings, so set those
up in the window first.

1. Make System\UTMovieMakerBatch.ini:

     [UTMovieMaker.MM_Batch]
     bRun=True
     bQuitWhenDone=True
     Demo[0]=final_round
     Demo[1]=C:\Demos\final round
     Start[1]=95
     Length[1]=12
     Title[1]=clip_L_H-O-S
     Demo[2]=other
     Commands[2]=set MMOpenGL.MMOpenGLRenderDevice BloomOn 1

   Each job is the lines with its number: Demo[0] and the others with [0]
   are the first job, [1] the second, and so on up to [63], run in order.
   Only Demo is needed:
     Demo      the demo: its name, or its full path
     Start     seconds into the demo where the recording begins (0 = its
               very first frame, the default)
     Length    seconds to record; leave out to record to the end of the
               demo
     Title     the recording's name, Output Name codes included; leave out
               to use your Output Name
     Commands  console commands run before the recording, split by |

2. Start UT as usual. The jobs begin once the game is up; with
   bQuitWhenDone=True UT quits after the last one.

3. Read the results in System\UnrealTournament.log (or the log you started
   UT with): one line per step, each starting with "UTMovieMaker batch:" -
   recording, done (the recording's name and folder), or FAILED and why (a
   demo that did not start, a recording that did not start, a recording
   that stopped making frames - what it made is kept). The last line counts
   them.

bRun goes back to False as soon as the jobs start, so the next time UT
starts it is an ordinary start; set it to True again for the next batch.
UTMovieMaker has to start with UT, as it does from its Mod menu entry.


Credits
-------
UTMovieMaker
  Berserker - vibecoded mod, and the movie-making modifications in
  MMOpenGL and MMOpenAL.
  Xclusive - UdemoMR, a proof of concept that recorded demos frame by frame
  and ultimately became the inspiration for UTMovieMaker.

MMOpenGL - built on OldUnreal's OpenGL renderer for UT 469.
  Fernando "Higor" Velazquez (CacoFFF) - the 469 OpenGL renderer.
  Chris Dohnal - UTGLR, the renderer it grew from.
  Daniel Vogel - the original UT OpenGL renderer.
  Further work: Smirftsch / OldUnreal, Stijn Volckaert, NitroGL, Leonhard
  Gruenschloss.

MMOpenAL - built on OldUnreal's ALAudio.
  Jochen "Smirftsch" Gornitz, Sebastian "Hanfling" Kaufel, Fernando "Higor"
  Velazquez, Joseph I. Valenzuela.

Unreal Tournament by Epic Games. The 469 patch and SDK by OldUnreal.

Third-party: FFmpeg (video files, LGPL 2.1 or later), OpenAL Soft (sound,
as shipped with UT 469), Ogg/Vorbis (Xiph.org), KissFFT, fpng, QOI,
stb_image and tinyexr (image saving and sky images), GLM, nv-codec-headers,
the AMF headers and libva (maths, NVIDIA, AMD and VA-API video encoding).
