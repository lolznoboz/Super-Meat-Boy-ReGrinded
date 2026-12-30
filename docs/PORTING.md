# Building for Linux, PS3 and PS4

The game talks to the system only through the headers in `src/platform/`.
Each system has its own files behind them, picked in `cmake/Ports.cmake`:

| | Graphics | Sound | Input, window | Files, threads |
|---|---|---|---|---|
| Windows | `win32/` (Direct3D 9) | `win32/` (XAudio2) | `win32/` | `win32/` |
| Linux | `gl/` (OpenGL ES 2) | `common/AudioMixer.cpp` + SDL 3 | `sdl/` | `posix/` |
| PS4 | `gl/` + `ps4/GlContext_PS4.cpp` | the mixer + `ps4/` | `ps4/` | `posix/` |
| PS3 | `ps3/PlatformGraphics_RSX.cpp` | the mixer + `ps3/` | `ps3/` | `posix/` + `ps3/Ps3Pthread.h` |

The Windows version is built as before (see the README); nothing here
changes it.

All of them need the files of the PC version of the game: `gamedata.dat`,
`gameaudio.dat`, `locdb.txt`, `buttonmap.cfg`, `resources/` and, if you have
it, `new_gamedata.dat`. They are not part of this project. Don't put them, or
packages made with them, online.

## How far each one is

| | Builds | Tried | Not tried, or missing |
|---|---|---|---|
| Linux | yes | menus and level 1-1, sound, saving | a real gamepad, a computer other than the one it was made on, the rest of the levels |
| PS3 | yes, with a `.pkg` | a real PS3: a long session of 60 levels and boss scenes, sound, text, quick loading, quitting to the XMB. RPCS3: the same, and a level of Super Meat World | the whole game from start to end, 1080p |
| PS4 | yes, with a `.pkg` | a real PS4 Pro: texts, pictures and sound, Super Meat World, 1080p. At 2160p some levels slow down. shadPS4: the rest of the game's work, with drawing left out | the whole game from start to end, a PS4 that is not a Pro with this version, a PS5 |

## Ready-made pictures: `textures.dat`

All versions, Windows too, can take the game's pictures from this file. They
are compressed for the video card (DXT), so they load faster and need far less
video memory. It is optional: without it, Windows and Linux do as before.
From the start to level 5-1's map on Windows, with and without the file:

| | Without | With |
|---|---|---|
| graphics memory at most | 460 MB | 181 MB |
| making the first 63 pictures | 1.0 s | 0.3 s |

The compression costs a little quality: greys can be tinted slightly, and soft
gradients can show bands.

Everyone makes their own with `ps3textures` (`tools/ps3textures.cpp`; Windows
and Linux): start it and it finds the game next to itself or in Steam, or drag
the game's folder onto it. Put the `textures.dat` it leaves next to itself where
the game has `gamedata.dat`. Its first name, `ps3textures.dat`, still works.

- If you use `new_gamedata.dat` or `mods/`, have them in the game's folder or
  next to the tool, and make the file again when they change. A picture that is
  not in the file is loaded as usual.
- The tool can be shared, the file it makes can't: it holds the game's art.
- Direct3D 9 only takes compressed pictures whose sides are multiples of 4. On
  Windows the others (53 of 275) are loaded as usual.

To build the tool:

    cmake --build build --config Release --target ps3textures

## Your own pictures in a console's package

Put them into `package/ps4` or `package/ps3` before you make the package. The
`README.md` in each says which files it takes: the icon, backgrounds, music and,
for the PS3, a `PARAM.SFO`. Git ignores them.

## Linux

Needs CMake, Ninja, a C++17 compiler and SDL 3 (the system's, or its source).

    cmake -G Ninja -S . -B build-linux -DCMAKE_BUILD_TYPE=Release
    ninja -C build-linux

Without SDL 3 on the system, add `-DSDL3_SOURCE_DIR=<folder of SDL 3's source>`
and it is built in. Run `SuperMeatBoy` in the folder with the game's files.
File names are found whatever their case. The options are those of Windows
(`-windowed`, `-1280x720`, ...).

The graphics card has to repeat textures of any size (`GL_OES_texture_npot`,
or a desktop OpenGL driver); all current ones do.

## PS3

Needs [ps3toolchain and PSL1GHT](https://github.com/ps3dev), and `cgc` of
NVIDIA's Cg toolkit, which PSL1GHT's `cgcomp` calls to compile the shaders.

    export PS3DEV=/usr/local/ps3dev PSL1GHT=/usr/local/ps3dev
    cmake -G Ninja -S . -B build-ps3 -DCMAKE_TOOLCHAIN_FILE=cmake/ps3.cmake
    ninja -C build-ps3            # SuperMeatBoy.self
    ninja -C build-ps3 package    # SuperMeatBoy.pkg

`-DSMB_GAME_DIR=<folder>` puts the game's files into the package. Without it,
copy them to `/dev_hdd0/game/SMBP00002/USRDIR/` afterwards: `gamedata.dat`,
`gameaudio.dat`, `locdb.txt` (nearly all of the text), `buttonmap.cfg`,
`resources/`, `new_gamedata.dat` and `textures.dat`. To try it in RPCS3,
rename the `.self` to `EBOOT.BIN` and put it next to the game's files.
`UserData/` is kept there too.

- **Shaders.** A PS3 can't compile them, so `ps3/shaders/Shaders.cmake` lists
  the formulas the game builds and compiles each while building. One that is
  not in the list stops the game with a message that names it: add it there.
- **Memory.** Level 1-1 alone has some 325 MB of pictures on the PC and the
  console has 256 MB for them. The first 96 MB of large pictures are kept as
  they are, later ones as DXT1 or DXT5, and at half the size when even that
  doesn't fit. Soft gradients can show bands. The large ones in
  `textures.dat` are all DXT1 or DXT5.
- **`textures.dat`** (see above) spares the PS3 the slowest part of loading. Put
  it beside `EBOOT.BIN`. Without it, or for a picture not in it, the PS3 does
  the work itself.
- **1080p, to try.** The game shows 720p. With an empty file `1080p.txt` beside
  `EBOOT.BIN` it shows 1080p, if the television and the console's display settings
  have that. It is more than twice the drawing, and some 50 MB less for pictures.
- **The log.** `UserData/TommunismEngine.log` says whether the archives are
  complete, which reads failed and, every 600 frames and for each level
  (`PS3: 1-4: ...`), how long the frames took, how much of that was work of the
  processor and how much waiting for the RSX, and how long the RSX itself
  worked. Below that, each frame of more than 20 ms (the first 16). RPCS3's
  times say nothing about a console's.
- **What RPCS3 doesn't show.** It has no vertex cache to go stale and its disk
  is quick. So small draws send their vertices with the commands, all of the
  RSX's settings are sent anew for each frame, and `File` reads the archives
  through a buffer. librsx's `rsxSetTimeStamp` is broken; don't use it.
- **Tiles.** The original draws each tile by itself, which is too much for the
  PS3's processor. The ports draw up to 80 at a time (`SMB_TILE_BATCHES`,
  `SMBPalette::AddTile`); Windows does as the original.
- **Lights.** The original sets the depth of the whole screen for each of a
  level's lights, 18 screens a frame in 1-4. The ports keep to the part of the
  screen a light can reach (`SMB_LIGHT_AREAS`, `Gfx_SetScissor`), with the same
  picture; Windows does as the original.
- **What can't be seen.** The original sends everything to the video card, also
  what is outside the screen. In the first level of Minneapolis that is almost
  half of 920 pieces a frame, and its 25 backgrounds, one behind the other, fill
  the screen 17 times over. All ports skip a quad outside the screen
  (`SMB_SKIP_UNSEEN`, `D3DGraphics::QuadInView`) and what lies under the solid
  lower parts of four backgrounds or more (`SMBPalette::FindCovers`). Frames with
  and without this came out the same; Windows does as the original.
- **Music.** To open or rewind a file of music took the game's own thread up to
  a quarter of a second. With `SMB_ARCHIVES_ON_DISK` the thread that streams the
  file does it (`WaveFile::BackgroundThread`); music that is asked for before its
  file is ready starts a moment later (`XAudioCue::StartWaiting`), and a file goes
  back to its start as soon as its music stops.
- **Many sounds.** The 50 blocks that come and go in 5-12 have a sound each, and
  up to 72 sounds play at once. The mixer (`common/AudioMixer.cpp`) handles a
  stretch of samples at a time, on the PS3 with AltiVec, whose processor waits
  long to turn each integer into a float. Sounds with no volume only move on. The
  log says how long the mixing took ("sound", part of the work).
- **Loading ahead.** On a console, reading a file in the middle of a frame shows
  as a stutter. With `SMB_ARCHIVES_ON_DISK` the menu of the next world is read
  while the one before slides away, and a chapter's intro once the chapter is
  picked (`FlashLibrary_LoadAhead`, `FlashLibrary_Open`). The loading picture
  stays until all pictures are there (`Engine::StopLoadingThread`). Threads that
  load while the game runs come after it (`Platform::Thread_ForLoading`), as the
  PS3 has room for two at a time. The consoles read the list of Teh Internets
  once, at the start, and keep the archive of the chapter that is open.
- **Races for two** run the game twice. Both take their pictures from one place,
  by what the PNG holds (`ShareImage` in `Texture.cpp`), on Windows too: 75 MB
  instead of 149 on a console. The loading picture shows while the second game is
  made. With `SMB_ARCHIVES_ON_DISK` the last six level files stay in memory and
  the level after the next is read ahead (`File::ReadLevelAhead`), so that one
  player's new level doesn't stop the other.
- **Shadows.** The original keeps room for the longest shadows a level could have
  for each light. The ports make them in one place and give each light a buffer
  of the size it needs (`SMB_SMALL_SHADOWS`).
- **A long first frame** doesn't count for the cut scenes: the PS4 makes its
  shaders for more than two seconds, after which the save notice and the intro
  were over (`Engine::LoadingThreadMain`).
- **Video memory.** The back buffer, the light target and the depth are in
  memory the RSX lays out in tiles (`MakeTile`), which it reads and writes much
  faster; there are 15 such places. The depth is only looked at where it can
  make a difference. Vertices that stay the same for 8 frames are kept in video
  memory instead of being copied for each frame. RPCS3 shows no difference in
  speed for any of this.
- **The internet.** Super Meat World works (`posix/PlatformHttp_Posix.cpp`, as
  on Linux). Without a connection its lists stay empty, and the log says why.
- **Quitting.** The program may only end once the sound's thread has stopped and
  the RSX has nothing left to do (`End` in `ps3/PlatformWindow_PS3.cpp`); without
  that a real console crashes. The log says how far it got.
- **Threads.** The toolchain is made for programs with one thread:
  `std::shared_ptr` does not count safely between threads (don't share one
  between two), `Guards.cpp` makes function-local statics safe, and
  `VideoMemory.h` stands in for PSL1GHT's `rsxMemalign`, which keeps its notes in
  video memory. In the engine, `Audio_DeviceLock` always comes before
  `XAudio_VoiceLock`.
- **Hangs.** A thread of its own (`Watch` in `ps3/PlatformWindow_PS3.cpp`) puts
  the log on the disk ten times a second, writes down what is known when no
  picture comes for five seconds, and ends the program after 15 (if the RSX
  hangs) or 60. `UserData/TommunismEngine_before.log` is the log of the time
  before.
- **The save notice.** The consoles (`SMB_CONSOLE`) show
  `Intro/save_console.am` of `new_gamedata.dat`, the Xbox 360's, with
  `autosavemsg` of `locdb.txt`; without that file, `save.am` with the same
  text. Windows and Linux show `save.am` with one of `gamepadtext1` to `5`.
- **Byte order.** The PS3 is big-endian. Read files with `File::ReadValue` or
  `ReadU32LE`, and the two halves of a tile with `TileWord`.
- `gamedata.dat` and `gameaudio.dat` stay on the disk instead of in memory
  (`SMB_ARCHIVES_ON_DISK`); the same goes for the PS4.

## PS4

Needs the [OpenOrbis toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain)
(v0.5.2 was used), clang and lld.

    export OO_PS4_TOOLCHAIN=<folder>/PS4Toolchain
    cmake -G Ninja -S . -B build-ps4 -DCMAKE_TOOLCHAIN_FILE=cmake/ps4.cmake
    ninja -C build-ps4            # eboot.bin
    ninja -C build-ps4 package    # IV0000-SMBP00001_00-SUPERMEATBOYPORT.pkg

`-DSMB_GAME_DIR=<folder>` puts the game's files into the package. Without it,
copy them to `/data/SuperMeatBoy/` on the console, where `UserData/` is kept
as well.

- **Two modules of Sony's are needed.** The game draws with the console's
  OpenGL ES (Piglet), and Piglet compiles shaders only with
  `libSceShaccVSH.sprx`, which a PS4 as sold does not have. The game looks for
  `libScePigletv2VSH.sprx` (744,208 bytes) and `libSceShaccVSH.sprx`
  (10,394,272 bytes), both of the 4.74 developer system, in
  `/data/SuperMeatBoy/`, the package's `sce_module/` and
  `/data/self/system/common/lib/`, in this order. They are Sony's: don't put
  them into this project or into a package you share (`.gitignore` leaves
  `*.sprx` and `*.prx` out). The way around them is a graphics backend that
  uses the PS4's own graphics library with shaders compiled beforehand; that
  is not written.
- **Piglet is changed after loading** so that it uses the compiler, at places
  found by [flatz](https://github.com/flatz/ps4_gl_test) for this one version;
  see `GlContext_PS4.cpp`. Its functions are looked up in the module that was
  loaded (`ps4/Piglet.h`). Linking with `-lScePigletv2VSH` would call the
  console's own, which can't compile shaders.
- **The log** is `/data/SuperMeatBoy/UserData/TommunismEngine.log`
  (`TommunismEngine_before.log` is the one of the time before): the modules,
  what Piglet can do, shaders that fail, OpenGL errors, the memory left, and
  frame times for each level, with a line for each frame of more than 20 ms (the
  first 16 of 600) and what took the time. When no frame is shown for 5 seconds it says
  what the drawing was at. A crash leaves `crash.txt` next to it, with
  places counted from `Game_Main`; `llvm-nm SuperMeatBoy.elf` tells which
  functions they are in.
- **`eglSwapInterval` stays 0.** The first run on a console, with 1, stood
  still before its first picture; other programs that draw with Piglet all
  have 0. The engine times its frames itself.
- **Wide text.** A `wchar_t` has four bytes for clang and OpenOrbis's C++
  library, but two for its C library, so `wcslen` and `swprintf` end every text
  after its first letter. `ps4/WideText_PS4.cpp` has the ones the game uses;
  don't call others (`wcstol`, `fputws`, ...) without adding them there.
- **Memory for textures** is short: Piglet takes it from the same 448 MB as the
  heap, and reports 505 when it runs out. Pictures of more than 512 x 512 are
  made DXT1 or DXT5 as they load (`SMB_GL_COMPRESS`), which brings the title
  screen from 300 MB to under 90. Should one still not fit, it is sent at half
  its size, and the log says so.
- **PS4 Pro.** `ATTRIBUTE` in the package has the bit for its Neo mode, without
  which it gives a program no more than a PS4 has. The game shows 1080p there
  too: at 2160p a real PS4 Pro slows down in some levels (2-1, 2-6). To have
  2160p all the same, put an empty file `2160p.txt` into `/data/SuperMeatBoy/`.
  Then the window and the game's back buffer are 3840 x 2160, the lights'
  picture half of that (`ps4/Console_PS4.cpp`). If Piglet refuses the window, the
  game goes on in 1080p. For the first 300 frames the file is called
  `2160p_failed.txt`; if the game never gets further, that name stays, and it
  starts in 1080p the next time. Give the file its old name to try again.
- **Uneven frames on a PS4.** The engine keeps the time of its frames itself
  (swap interval 0), 16.666 ms each, while a television's are 16.683. So they ran
  ahead of the screen until, for some ten seconds, every second one had to wait
  for a picture to draw in. `SMB_SCREEN_PACE` begins a frame as much later as the
  last one waited (`ScreenShift` in `engine/Engine.cpp`). The log tells by how
  much, and what took the time in slow frames. To try the screen's own time
  instead, put a file `vsync.txt` in `/data/SuperMeatBoy/`; delete it if the
  picture stays black.
- **Too much to draw at 2160p.** Some levels fill the screen many times over.
  `SMB_HIDE_COVERED` (Linux and PS4) marks in the depth buffer what the solid
  tiles of layers 0 and 2 will cover, before anything of the level is drawn, and
  leaves it out until then (`TileLevel::BeginCovers`, `Gfx_SetCovers`); the
  picture is the same. If frames still have to wait for the graphics,
  `SMB_FEWER_PIXELS` (PS4) goes on with that level in 1800 rows, then 1440, made
  larger for the screen (`ChooseShare`). The log says when. Its line "the screen
  showed ..." is what the system knows of the pictures that got there, which the
  engine's own times can't tell.
- **Files on the consoles.** Their disks can take several frames to have
  something for certain. The log's lines, the times and the achievements are
  therefore written by a thread of their own (`Stream_WriteLater`,
  `File_ReplaceLater`); a whole file is still written beside the old one, put on
  the disk, and only then put in its place.
- **PS5.** The game shows the DualSense's buttons if the system's
  `sceKernelIsProspero` says 1 or the processor is of AMD's family 17h (a PS4 has
  16h). Not tried on a console yet. The log has a line with all it was told
  (`PS4: AuthenticAMD family ...`).
- **`textures.dat`** (see above) goes into
  `/data/SuperMeatBoy/`. Without it the PS4 needs about a second for each of the
  worlds' pictures in the world list, which stay black until then.
- **Shaders** take the PS4 a tenth of a second each. Those in `gl/ShaderList.h`
  (each way of placing the corners with each way of coloring, and those the game
  was seen to use) are made at the start, behind the system's own picture. One that is missing
  there is made when it is first needed and kept in `UserData/shaders.txt`, for
  the start of the next time (`SMB_GL_SHADER_LIST`).
- **The internet.** `posix/PlatformHttp_Posix.cpp` uses the system's own
  library, libSceNet: OpenOrbis's `getaddrinfo` has no name server to ask. The
  time limits of its sockets have numbers of their own (0x1105, 0x1106,
  0x1109); the usual ones take a `timeval`. Without a connection Super Meat
  World's lists stay empty, and the log says why. For shadPS4 to be online, set
  `connected_to_network` in its `config.json`.
- **shadPS4** has none of the system's libraries that the two modules need, so
  the game stops or crashes there while it loads the compiler.
- **OpenOrbis's headers.** Its `struct stat` and `pthread_mutexattr_t` don't
  have the size the system uses; see `FileInfo` in
  `posix/PlatformFile_Posix.cpp` and `CriticalSection` in
  `posix/PlatformThread_Posix.cpp` before using either elsewhere.
- **PkgTool.Core.** The Linux one needs OpenSSL 1.1. Under WSL the Windows one
  does the same; see the top of `cmake/ps4_package.sh`. A package with all of
  the game's files took ten minutes from WSL's own disk.

## What the consoles leave out

The mouse and keyboard, and changing the resolution. The level editor needs a mouse.
