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
| PS3 | yes, with a `.pkg` | a real PS3: Forest levels and the boss at mostly 60 frames a second, sound, text, quick loading. RPCS3: the same, 1-4 and 5-2, and a level of Super Meat World | on a real PS3: the faster lights and video memory, Super Meat World; coming back from the XMB (broke the picture once); long play |
| PS4 | yes, with a `.pkg` | shadPS4: starts, reads its files, runs the menus and loads levels, but with drawing left out | **anything on screen**; a real PS4; sound and gamepad |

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
`resources/`, `new_gamedata.dat` and `ps3textures.dat`. To try it in RPCS3,
rename the `.self` to `EBOOT.BIN` and put it next to the game's files.
`UserData/` is kept there too.

- **Shaders.** A PS3 can't compile them, so `ps3/shaders/Shaders.cmake` lists
  the formulas the game builds and compiles each while building. One that is
  not in the list stops the game with a message that names it: add it there.
- **Memory.** Level 1-1 alone has some 325 MB of pictures on the PC and the
  console has 256 MB for them. The first 96 MB of large pictures are kept as
  they are, later ones as DXT1 or DXT5, and at half the size when even that
  doesn't fit. Soft gradients can show bands. The large ones in
  `ps3textures.dat` are all DXT1 or DXT5.
- **`ps3textures.dat`.** The game's pictures, made ready for the RSX on a
  computer; the PS3 takes long to do that itself. Everyone makes their own
  with `ps3textures` (`tools/ps3textures.cpp`; Windows and Linux): start it and
  it finds the game next to itself or in Steam, or drag the game's folder onto
  it. Put the `ps3textures.dat` it leaves next to itself beside `EBOOT.BIN`.
  - If you use `new_gamedata.dat` or `mods/`, have them in the game's folder or
    next to the tool, and make the file again when they change.
  - The tool can be shared, the file it makes can't: it holds the game's art.
  - Without the file, or for a picture not in it, the PS3 does the work.

  To build the tool:

      cmake --build build --config Release --target ps3textures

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
  `libScePigletv2VSH.sprx` and `libSceShaccVSH.sprx` in
  `/data/self/system/common/lib/`. They are Sony's and can't be included. The
  way around them is a graphics backend that uses the PS4's own graphics
  library with shaders compiled beforehand; that is not written.
- **shadPS4** has no Piglet of its own, so the game stops there with "Could
  not load libScePigletv2VSH.sprx".
- **OpenOrbis's headers.** Its `struct stat` and `pthread_mutexattr_t` don't
  have the size the system uses; see `FileInfo` in
  `posix/PlatformFile_Posix.cpp` and `CriticalSection` in
  `posix/PlatformThread_Posix.cpp` before using either elsewhere.
- **PkgTool.Core.** The Linux one needs OpenSSL 1.1. Under WSL the Windows one
  does the same; see the top of `cmake/ps4_package.sh`. A package with all of
  the game's files took ten minutes from WSL's own disk.

## What the consoles leave out

Super Meat World's web site (no HTTP; only the PS4), the mouse and keyboard, and changing
the resolution. The level editor needs a mouse.
