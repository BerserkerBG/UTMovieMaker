UTMovieMaker v103
=================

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
   MMOpenAL as the audio driver, then restart the game. In the list of
   renderers the game shows when it starts, tick Show all devices to see
   MMOpenGL.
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
  or drag to seek, and use Pause. Seeking back takes longer the further
  into the demo you are, as udemo reads the demo again from its start.
  With BersCam installed, Play Camera and Seek Point 1 are beside the other
  buttons, and its camera path appears on the timeline as an orange line.
- Record the same moment twice and the two recordings match, down to the
  gibs, the sparks and the marks on the walls. So you can record it again
  with other settings and put one on top of the other. Only the ripples of
  water, slime and fire run their own way.
- Each tab has a button that resets it, and the Movie Maker tab also has
  Reset All Settings for every tab. Both ask first. Resetting a tab in
  Compositing also switches that effect off. Reset All Settings switches
  every effect off and clears every UTMovieMaker keybind.
- A keybind field: click it, then press the key. Escape = cancel,
  Backspace = unbind, Shift+click = add another key. Right-click it for
  Clear Keybind.


The tabs
--------
  Movie Maker     The recorder: frame rate, output format, resolution,
                  motion blur, demo smoothing, record passes and the
                  on-screen recording text.
  Render Settings Change how the game looks and sounds, on screen and in
                  every recording.
    Video Settings  Antialiasing, gamma, lighting and colour grading.
    Audio Settings  Headphone or speaker mixing, volumes, music and
                  reverb.
  Compositing     Mattes, effects and custom shaders, in tabs of their own.
                  A check mark on a tab shows that something in it is on.
    udemo Matte   Tools for compositing in your video editor.
      Alpha Matte A black and white mask of the players, or the players
                  on a transparent background (Alpha cutout).
      Depth Map   How far away everything is, for fog, depth of field or
                  cutting out by distance. Can also be viewed on screen.
      Clean Plate Shows the world as a clean plate (empty map without
                  actors).
    udemo Effects These change the picture itself.
      X-Ray       Shows players and anything else you choose through
                  walls, as they are, in a colour, or as a ghost outline.
      Echo Repeater  Trails the demo's recorder with echoes, each showing
                  where he was a little earlier.
    Custom Shaders  Shaders that change the picture or what is in it, each
                  with a settings window of its own. Bloom, Cinematic, Mesh
                  Replacer, Screen Shake, Shockwaves, Skybox Replacer,
                  Texture Replacer and Wireframe come with it, and you can
                  add your own.
  Extras          How demos play. World float, pause, seek messages, the
                  game clock, NPLoader, IG+ animations, the mouse, the
                  buttons under the timeline and BersCam.
  About           A quick guide, what each tab is for, and the credits.

Enable vs Record passes: each matte and effect has an Enable box: enabled,
it shows on screen and in the recording. To save one as a separate file
instead, tick it under Record passes on the Movie Maker tab. Every pass is
drawn at the same moment, so they line up frame for frame, but each one
adds recording time. Custom shaders have a pass as well. Record passes,
mattes and effects work in demos only.

Toggle keybind: every matte and effect has one on its tab, and every row
under Custom Shaders has its own. The key switches it on and off while the
window is closed.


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
                  A recording that stops as the demo ends goes on until
                  the last sounds are out (10 seconds at most), so the
                  announcer finishes the sentence.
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
                  Intel Arc records on Linux only. The default is H.265 on
                  NVIDIA cards, and what your computer can record with on
                  others.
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
                  When the custom height is within a tenth of a whole
                  multiple of your game's height (1368 to 1440, 1080 to
                  2160), the HUD is drawn at exactly that multiple, pixel
                  for pixel, so its text stays sharp.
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
 Demos store movement in small steps, so it can look jerky, most of all in
 slow motion. Smoothing fixes this, on screen and in recordings alike.
  Smooth the recorder  For the player who recorded the demo (on). The next
                  six belong to it.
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
  Smooth everyone else  Everyone but the recorder moves and turns evenly
                  (on). In a demo recorded by a server that is every
                  player. A server moves a player whenever something from
                  him arrives, so he runs in uneven steps. This reads ahead
                  in the demo and draws him on an even line through them,
                  with no delay. A demo started Frame based (a plain
                  demoplay in the console, or that Timing in the Demo
                  Manager) plays Time based with this on: Frame based draws
                  one picture for each the server made and no more, so slow
                  motion can't be smooth in it. You can switch back in
                  udemo's own window.
  Strength        How much uneven movement is smoothed out, in percent
                  (50). High values can round off quick moves.
  Smooth animations  The animations of players and weapons go from pose to
                  pose in curves instead of straight lines (on). You see it
                  best in slow motion.
  Smooth effects  Explosions, smoke, shock balls and other animated sprites
                  fade from one picture to the next instead of jumping (on).
                  The game also mixes up the order of the shock ball's
                  pictures and the pulse gun's; with this on it is right.

 Record passes (Demos only)
  Main Pass       The normal game picture. Each ticked pass is saved
                  separately and adds recording time.
  Alpha Matte     Black and white matte of the players, using the Alpha
                  Matte tab settings. Alpha cutout beside it renders the
                  real picture on a transparent background instead; needs
                  a format with alpha (PNG, MagicYUV, UT Video, FFV1,
                  ProRes).
  Clean Plate     The picture without the action, using the Clean Plate
                  tab settings.
  X-Ray, Echoes   The picture with that effect, using its tab's settings.
  Custom Shaders  The picture with your custom shaders. With this ticked they
                  are on this pass alone. The list beside it:
                    Combined  one pass with all of them on it
                    Separate  a pass for each of them, named after it
                  What the replacers and the shake change is in every pass, so
                  that all passes fit each other.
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

What stays out of a recording: BersCam's camera path, its points, its HUD and
its messages, and the game's Paused message. They stay on your screen while a
demo is recorded, so there is no need to hide them, but they are never in the
footage (Keep BersCam out of recordings on the Extras tab). The game's own HUD
is recorded as you see it.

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
restarts and asks which renderer to use. Tick Show all devices to see
MMOpenGL in the list.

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
  Generate mipmaps  Stops textures made without mipmaps, such as many
                  custom skins, from shimmering in the distance (off).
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
  They change the game's picture. UT's menus and windows keep their own
  colours.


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


udemo Matte: Alpha Matte
------------------------
The world black, the players white: a matte to cut the players out with in
your video editor. With Alpha cutout (Movie Maker tab, Record passes) the
players are drawn as the game draws them, on a transparent background.

  Enable          Turns the Alpha Matte on.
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


udemo Matte: Depth Map
----------------------
  Enable          Shows the world as a depth map, to set it up by eye.
  Near            Min distance where the grey starts, in units. Anything
                  nearer is one shade.
  Far             Max distance where the grey ends. Anything further is
                  one shade.
  Curve           How shades are spread. Even = equal per unit,
                  Logarithmic = more detail near, Inverse = most detail
                  near.
  White is        Near = white at Near, black at Far. Far = inverted.
To save a depth map with every frame, tick Depth Map under Record passes
on the Movie Maker tab.


udemo Matte: Clean Plate
------------------------
Shows the world as a clean plate (empty map without actors). In a take,
tick Clean Plate under Record passes on the Movie Maker tab: it is drawn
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


udemo Effects: X-Ray
--------------------
  Enable          Draws the players and things listed below through walls.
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


udemo Effects: Echo Repeater
----------------------------
  Enable          Shows echoes of the demo's recorder.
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


Custom Shaders
--------------
A shader is a text file (.glsl) that changes the picture, or what is in it.
They work in demos and in a game of your own. Online they are off, and the
renderer does not even open the files.

These come with UTMovieMaker:
  Bloom           Glow around bright parts of the picture, in up to three
                  layers. Each has its own strength, size, threshold and
                  colour, and comes from everything or only from the world,
                  the models or the sprites. View shows the glow alone, or
                  the picture with it on one half.
  Cinematic       The colours of a film, with contrast, dark corners, a soft
                  glow, grain and black bars.
  Mesh Replacer   Shows a mesh as another one, for example rockets as
                  Redeemer missiles, or a player as the Boss. For a mesh,
                  type its name like Botpack.Vial, or press Capture to take
                  what is in the middle of the picture. For a player, pick
                  Player and type his name or a part of it. His echoes and
                  his body change with him. The name in With can be a mesh, a
                  class like Botpack.WarShell, or a player model as UT's
                  player menu calls it, like Boss or Nali. Custom textures
                  shows the textures the mesh is made of, [0], [1] and so on,
                  each to be replaced as in the Texture Replacer. Leave With
                  empty to change only those.
  Screen Shake    The camera shakes when something blows up or hits near it.
                  You choose how it moves, how hard it is for each weapon,
                  and whose hits count. The weapon in hand stays still.
  Shockwaves      Rockets, grenades, flak balls, exploding ripper blades,
                  combos and the Redeemer send a wave through the air that
                  bends what is behind it and splits its colours. Every wave
                  lasts as long as you set. Only the watched player = only
                  the shots of whom you spectate.
  Skybox Replacer  Shows a 360 degree picture of yours as the sky, an HDRI or
                  any picture twice as wide as it is high (EXR, HDR, PNG, JPG
                  and more). Type or paste its path into Image. It has its
                  own exposure, contrast, saturation, roll-off and tint, and
                  Rotation turns the sky around to place its sun or skyline
                  where you want it. Without a picture the settings change
                  the level's own sky.
  Texture Replacer  Shows a texture as a picture of yours, or as another
                  texture, on everything that has it. The list at the top has
                  the textures of whatever you spectate. Right-click one and
                  pick Copy, then paste it into a Replace field with Ctrl+V.
                  With takes the path of a picture, or a texture like
                  Botpack.JuRocket1. The new one is drawn as the old one was,
                  see-through or glowing.
  Wireframe       Draws the world as lines and plain surfaces. The surfaces
                  can have one colour for floors, one for walls and one for
                  ceilings, one colour for all, a light from one side, the
                  map's own light, or their textures. Players, the weapon in
                  hand, pickups and all other models each have a colour of
                  their own, and players that of their team. Lines have a
                  width and a colour. Everything can fade with distance.
What BersWeapons shows is never replaced.

 The tab
  Open folder     Opens System/MMOpenGL/CustomShaders. A file you put there
                  shows up in the lists by itself. The ReadMe in it tells how
                  to write one.
  Rows            Each row is one shader, with a box to switch it on and a
                  list to pick it from. The rows are like layers: the top one
                  lies on top of the others. The same shader can be in two
                  rows, with other settings in each.
  Toggle Keybind  The field beside the list. Click it and press the key that
                  switches this row's shader on and off.
  Settings        Opens the shader's own settings in a window. It stays open
                  when you close the main window. You can change them while
                  the shader is off as well.
  X               Takes the row away, with its settings and its keybind.
  + Add more shaders  Adds a row. There can be 50.
When a shader has a mistake, the line below it says what is wrong. In a take
with record passes the shaders are on a pass of their own (Custom Shaders under
Record passes).

 The Settings window
 What is in it is up to the shader. These are there where they make sense:
  Time            Game time = the shader stands still when the demo is
                  paused, so you can fly around a paused shockwave, and is
                  slow in slow motion. Real time = it always runs.
  Covers          World = the level, everyone in it and the weapon in hand.
                  Whole picture = the HUD too. While a window or a menu is
                  open every shader covers the world only.
  Test shot       What Fire sends. Only with shaders that react to shots or
                  hits.
  Fire            Sends a made-up shot out of the view, in a pause too, to
                  see what the shader makes of it. The demo is not changed.
  Reset           Puts every setting back to what the shader's file says.


Extras (Demos only)
-------------------
  World float (freeze demo end)  Keeps a demo from ending (on). Just
                  before its end the demo stands still and the world keeps
                  going, so you can look around. Seek back to play on. Pause
                  pauses the world. A take recorded through the end goes on
                  filming the world until its Stop recording setting.
                  BersCam follows it, and uses its own World float only while
                  this one is off.
  Keep demo paused when closing menus  Closing UT's menu leaves a demo you
                  paused paused (on). Without it, closing the menu plays
                  the demo again.
  Hide seek messages  Keeps the lines udemo prints where a seek landed
                  ("Currently at ...", "Level.TimeSeconds = ...") off the
                  screen, for every seek: the timeline, the buttons beside it
                  and seekto in the console (on). They stay in the console.
                  Also keeps off the match info (server, game, map) a seek can
                  bring back, and World float's "Demo ended" line, which goes
                  to the console only.
  Fix game clock after seeks  After a seek, the match timer and the
                  scoreboard's elapsed and remaining time show where the demo
                  is (on). Without it they count on from the demo's start
                  until the game corrects the timer at the next whole minute,
                  and the elapsed time stays off. The match time Music
                  timing uses is put right too. A seek back while the demo
                  is paused keeps a mod's HUD timer on the screen (IG+ and
                  UTPure's, under health and armor), which before came back
                  only once the demo played.
  Silence NPLoader in demos  Keeps a demo recorded on a server with
                  NPLoader from minimising the game to offer installing
                  packages (on). See NPLoader in demos below.
  Fix IG+ animations  IG+ draws the players with animations of its own. In a
                  paused demo they jump to another pose, and in a recording
                  a player can slide along in the last pose of a dodge. This
                  puts both right (on).
  Keep mouse when paused  Keeps the mouse in the game in Windowed or
                  Borderless while a demo is paused, so you can still look
                  around (on). The MMOpenGL renderer's.
  Show -10s and +10s buttons  Adds them beside Pause, at the bottom of the
                  window (on). They jump back or forward 10 seconds. Pressed
                  a few times in a row they add up and make one seek.
 BersCam (greyed out where it is not installed)
  Show BersCam buttons  Adds Play Camera and Seek Point 1 at the bottom of
                  the window (on). Play Camera plays your camera path, Seek
                  Point 1 takes the demo to where it begins.
  Keep BersCam out of recordings  BersCam's path, points, HUD and messages
                  stay on your screen but are not in the recording (on).


Works with
----------
  BersCam         Camera paths for demos. Its path is on the timeline with
                  buttons that play it, and a recording can stop where the
                  path ends.
                  https://github.com/BerserkerBG/BersCam
  BersWeapons     Your own weapon models, positions and weapon sway in first
                  person, in games and in demos. A recording shows the weapons
                  just as you see them. The custom shaders know its weapon in
                  hand as the game's own, and the replacers leave it alone.
                  https://github.com/BerserkerBG/BersWeapons


NPLoader in demos
-----------------
Demos recorded on servers with NPLoader can minimise the game to offer
installing packages. With Silence NPLoader in demos ticked (Extras tab,
on by default), UTMovieMaker silences this while a demo plays, so your
recording isn't interrupted. Seeking back is safe. Playing the demo needs
none of the packages it offers.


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
     Commands[2]=set MMOpenGL.MMOpenGLRenderDevice SSAAFactor 2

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
  Berserker - the mod, and the movie-making modifications in MMOpenGL and
  MMOpenAL.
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
stb_image and tinyexr (image saving, the sky and the pictures of custom
shaders), GLM, nv-codec-headers, the AMF headers and libva (maths, NVIDIA,
AMD and VA-API video encoding).

UTMovieMaker was created with AI assist.
