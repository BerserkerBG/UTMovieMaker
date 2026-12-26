Custom shaders
==============

A shader is a text file that says what colour every pixel of the picture
gets. This folder is for your own, and for those others have made. Eight come
with UTMovieMaker

  Bloom               glow around bright parts of the picture, in three layers
  Cinematic           colours, dark corners, grain and black bars of a film
  Mesh Replacer       shows a mesh or a player as another mesh
  Screen Shake        the camera shakes when something blows up
  Shockwaves          explosions and combos send a wave through the air
  Skybox Replacer     shows a 360 degree picture of yours as the sky
  Texture Replacer    shows a texture as a picture of yours or another texture
  Wireframe           draws the world as lines and plain surfaces

Put a new one in this folder with the ending .glsl and pick it in UTMovieMaker
on the Compositing tab under Custom Shaders. Every row there is one shader, and
there can be fifty of them. The rows are like layers. The top one lies on top
of the others, so it is the last to change the picture. Settings opens a window
with everything the shader lets you change, and the field beside the list takes
a key that switches the shader on and off.

They work in demos and in a game of your own. Online the renderer does not even
open this folder.


Writing one
-----------
It is GLSL 3.30, the language of OpenGL's own shaders, set up like an image
shader on shadertoy.com. One function is all it needs, and it is called for
every pixel:

  void mainImage(out vec4 Color, in vec2 Pixel)
  {
      vec2 uv = Pixel / iResolution.xy;     // 0 to 1, from the lower left
      Color = texture(iChannel0, uv);       // what is there now
      Color.rgb = 1.0 - Color.rgb;          // turned into its negative
  }

If it has a mistake, the tab says what is wrong and in which line. Save the
file again and it is tried again, so you can keep it open in Notepad and
watch the picture follow while the demo plays.

A shader cannot remember anything from one picture to the next. What moves
has to be worked out from the time, or from how long ago a shot was fired.


Settings
--------
A line that starts with //@ makes a setting. It gets a control in the
shader's Settings window, and the shader reads it by its name:

  //@slider Power = 1.0  min=0 max=3 step=0.05  label="Strength"

  void mainImage(out vec4 Color, in vec2 Pixel)
  {
      vec3 c = texture(iChannel0, Pixel / iResolution.xy).rgb;
      Color = vec4(c * Power, 1.0);
  }

The line is all there is to it. Do not write a uniform for it as well.

  //@slider Name = 1.0  min=0 max=3 step=0.05
        a slider with a number box            float
  //@number Name = 4  min=1 max=20 step=1
        a number box alone                    float
  //@check Name = on
        a box to tick                         bool
  //@list Name = 0  items="Thin|Wide|Double"
        a list to pick from                   int, 0 for the first
  //@color Name = #FF8040
        a colour, or 255 128 64               vec3, 0 to 1
  //@button Name
        a button                              float, the seconds since it
                                              was pressed
  //@texture Name = "file.png"
        a picture from this folder            sampler2D

Each of them can have these as well:
  label="..."   what it is called in the window (its name, if left out)
  help="..."    what the window says when the mouse is on it
  when="..."    when it is there. when="Glow" is as long as Glow is on,
                when="Mode=2" while Mode is 2, and > and < work too. Two at
                once have a & in between, when="Glow&Mode>0"

And these are for the window alone:
  //@title The name of the shader
  //@section A heading
  //@text A line of text

A shader can have 96 of these lines, 6 of them pictures. What you change is
remembered for each row, and Reset in the window puts back what the file says.

A shader runs on the world, with the weapon in it and without the HUD. A list
called mmCovers lets the user choose. With its second entry the shader runs on
the whole picture, HUD and all. The number says which one it starts with.

  //@list mmCovers = 0  items="World|Whole picture"  label="Covers"


Pictures
--------
PNG, JPG, TGA, BMP, PCX, GIF, PSD, QOI, HDR and EXR. The file has to be in
this folder. Leave out the = and the file, and the shader starts without one
and it is picked in the window.

  //@texture Dirt = "dirt.png"  label="Lens dirt"

  texture(Dirt, uv)     the picture at uv, 0 to 1 from the lower left. It
                        repeats beyond that
  DirtSize              its size in pixels

Another line shows a texture of the game's as a picture of yours, on
everything that has it, for as long as the shader is on:

  //@replace Botpack.JuRocket1 = "rocket.png"  label="Rocket skin"

The name is the one UnrealEd's texture browser has, the package first. The
group in the middle can be left out, and a * at the end takes every texture
that begins like this, the game's letters and windows aside. The picture is
stretched to the texture's shape. Where the game leaves parts of a texture
out, those of yours that are transparent are left out. An animated texture
is several, one for each step of it.


What the game draws
-------------------
A shader only sees the finished picture. These lines change what is in it, and
the renderer does the work. A file can have nothing else in it, no mainImage
either.

  //@mesh Botpack.RocketMk2 = "Botpack.WarShell"  label="Rockets"
        shows one mesh as another. Both can be a mesh or a class. A class
        brings its size and its skins with it, and a gun is held where that
        one is
  //@meshes 3
        three of these for the user to fill in, meshes or players, and a button
        for more, up to 12. This is all there is in Mesh Replacer.glsl
  //@textures 3
        the same for textures
  //@shake
        the camera shakes, with all the settings of Screen Shake.glsl
  //@sky
        a 360 degree picture as the sky, with all the settings of
        Skybox Replacer.glsl
  //@bloom
        the glow of Bloom.glsl, with all its settings. A mainImage in the same
        file comes after it
  //@wire
        the world drawn as in Wireframe.glsl, with all its settings

If two shaders replace the same thing, the upper row wins. What BersWeapons
shows is never replaced.

When a recording has a pass for the custom shaders, those that change the
picture are on that pass alone. What replaces something or shakes the camera is
in every pass, so that all of them fit each other.


Time, pause and slow motion
---------------------------
Everything that has to do with time goes by the game. In a pause it stands
still, so you can fly around a shockwave, and it goes on from there when the
demo does. In slow motion it is slow. In a recording it is exact.

In the Settings window, Time can be set to Real time instead: it never stops
and is never slow. In a recording that is the time of the video. This line
makes it the shader's own choice:

  //@clock real

  iTime              seconds
  iTimeDelta         seconds since the last picture
  iFrame             pictures so far
  mmGameTime         always the game's
  mmRealTime         always real time
  mmPaused           true while the demo is paused


What it can use
---------------
 The picture
  iChannel0          the picture, with every shader below this one on it
  iResolution        its size in pixels
  mmPixels           how many of its pixels make one of the window's (more
                     than 1 with supersampling)

 The world. Distances are in the game's units (a player is 78 high), and z
 is up.
  mmDepth(uv)        how far ahead of the camera what is seen at uv is
  mmWorld(uv)        the place in the level that is seen at uv
  mmWeapon(uv)       true where the weapon in hand is, to leave it out
  mmScreen(place)    where a place in the level is on the picture: .xy as
                     uv, .z how far ahead of the camera (below 0: behind)
  mmRay(uv)          which way uv looks, one unit ahead
  mmCamera           where the camera is
  mmAhead mmRight mmUp   the way it looks, and its right and up
  mmView             half the width and height of the view, one unit ahead

 Shots in the air: for (int i = 0; i < mmShots; i++)
  mmShotKind(i)      1 rocket, 2 grenade, 3 flak ball, 4 flak chunk, 5 shock
                     ball, 6 ripper blade, 7 bio, 8 pulse ball, 9 redeemer,
                     10 translocator, 0 anything else
  mmShotPos(i)       where it is
  mmShotFrom(i)      where it was fired
  mmShotVel(i)       which way it flies, and how fast
  mmShotAge(i)       seconds since it was fired
  mmShotGone(i)      0 while it flies, then the seconds since it hit
  mmShotWatched(i)   true if it is from the player you watch. In the free
                     camera it is true for all of them

 Hits: for (int i = 0; i < mmHits; i++)
  mmHitKind(i)       as for shots, and 11 shock combo, 12 instagib, 13 shock
                     beam, 14 bullet, 15 sniper rifle
  mmHitPos(i)        where
  mmHitDir(i)        which way the effect there faces, for most of them away
                     from the wall
  mmHitAge(i)        seconds since
  mmHitWatched(i)    as for shots

 Players: for (int i = 0; i < mmPlayers; i++)
  mmPlayerPos(i)     the middle of his body
  mmPlayerVel(i)     which way he moves, and how fast
  mmPlayerTeam(i)    0 red, 1 blue, 2 green, 3 gold, -1 none
  mmPlayerHealth(i)  his health
  mmPlayerEyes(i)    true for the one whose eyes you look through
  mmPlayerWatched(i) true for the one you watch, from behind as well

 Noise
  mmHash(vec3)       a random number from 0 to 1, always the same for the
                     same three numbers
  mmNoise(vec3)      a smooth one, for smoke, clouds and flames

Of the shots and hits there are the 32 nearest each, up to 4 seconds after
they are over, and up to 24 players who are alive.


Trying it out
-------------
A shader that asks for shots or hits has a Test shot in its Settings window.
Fire sends a made-up one out of the view and lets it hit what is in front.
Only this shader is told of it. It works in a pause too. This line says which
shots are in the list, all of them if it is left out:

  //@test rocket combo

They are rocket, grenade, flak, ball, combo, beam, ripper, bio, pulse,
bullet, sniper, instagib and redeemer.


All of it in one
----------------
A ring of light around every explosion. Save it as Ring.glsl to try it.
Shockwaves.glsl is the longer example, with more settings.

  //@title Ring
  //@slider Size = 400  min=50 max=1000 step=10  label="Size"
  //@slider Life = 0.5  min=0.1 max=3 step=0.05  label="Seconds"
  //@color  Tint = #FFB060  label="Colour"
  //@test   rocket combo

  void mainImage(out vec4 Color, in vec2 Pixel)
  {
      vec2 uv = Pixel / iResolution.xy;
      Color = texture(iChannel0, uv);
      vec3 place = mmWorld(uv);
      for (int i = 0; i < mmHits; i++)
      {
          float t = mmHitAge(i) / Life;
          if (t > 1.0) continue;
          float d = distance(place, mmHitPos(i));
          float ring = 1.0 - smoothstep(0.0, 30.0, abs(d - Size * t));
          Color.rgb += Tint * ring * (1.0 - t);
      }
  }
