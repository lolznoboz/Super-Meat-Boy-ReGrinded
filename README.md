# Super Meat Boy (PC): source reconstruction

A readable C++ reconstruction of the PC version of Super Meat Boy, rebuilt
from the Ghidra export of your own copy of `SuperMeatBoy.exe`. The aim is
code that behaves like the original, not a byte-for-byte match. Every
reconstructed function names the address it came from:

```cpp
// 0x004f6cd0  Src\Engine.cpp
bool Engine::Init(...)
```

**No game code or data is included.** The build reads the data
(`gamedata.dat`, `gameaudio.dat`, `resources/`, `locdb.txt`) from your
install. Never commit game files or the Ghidra export.

## Layout

```
src/core/       byte reader, VFS, gamedata.dat reader, text-config parser   (ported from SMB_PS3)
src/formats/    loaders: .smbl .tp .itx .am .props .fnt .chapter .lp locdb, WAV info (ported from SMB_PS3)
src/engine/     Tommunism engine, one file per original Src\*.cpp            (startup path so far)
src/game/       game code, one file per original SuperMeatBoy\Src\*.cpp      (WinMain, GSuperMeatBoy shell)
tools/smbcheck.cpp         runs every loader over the PC data
tools/inventory.py         splits the Ghidra export into functions and maps them to source files
tools/showfn.py            prints export functions by name (uses docs/inventory.csv)
tools/peek.py              reads strings/data from SuperMeatBoy.exe by address
tools/loctest.cpp, loccheck.py   checks the reconstructed locdb loader
tools/ghidra/              Ghidra scripts
docs/FORMATS.md            data formats (PC differences first)
docs/DECOMP_MAP.md         where things are in the export
docs/inventory_summary.md  functions per original source file (generated)
docs/progress.csv          reconstructed functions: export name -> our function
```

`src/core` and `src/formats` keep the `smb` namespace from the PS3 project.
Reconstructed engine and game code uses the original names from RTTI and
assert strings (namespace `SMB_1`).

## Build

Visual Studio 2022 or newer with "Desktop development with C++". The game is
32-bit, so configure for Win32:

```
cmake -S . -B build -A Win32
cmake --build build --config Release
build\Release\smbcheck.exe "..\Game"
python -I tools\inventory.py "..\Game\SuperMeatBoy.exe.c" docs
```

## Run

`SuperMeatBoy_recon.exe` must run in a folder that looks like the game
folder. It writes `UserData\TommunismEngine.log`, `SMBLog.log` and may write
`Reg0.dat`, so don't run it inside your real install. Make a `run` folder
(ignored by git) with hard links to the big archives and copies of the rest:

```
mkdir run\UserData
mklink /H run\gamedata.dat ..\Game\gamedata.dat
mklink /H run\gameaudio.dat ..\Game\gameaudio.dat
copy ..\Game\locdb.txt run\ & copy ..\Game\buttonmap.cfg run\
copy ..\Game\UserData\Reg0.dat run\UserData\
cd run & ..\build\Release\SuperMeatBoy_recon.exe
```

(`mklink` is a cmd built-in.) It opens an empty window for now; close it
to exit. Command-line switches from the original work (`-notest`,
`-windowed`, `-demo`, `-lowdetail`, `-1280x720`, ...; see `Engine::ParseArgument`).

## Race Mode (two players)

"Race Mode" on the title menu is the two-player mode of the Switch version and
of the PC's DLC. Both players run the same levels side by side on one screen,
against one clock, and the first one through wins. A race is either one
chapter (or all of them) or a random pick from the chapters you add, with light
levels, dark levels or both. Each player starts with bandages, and a skip from
the pause menu costs two.

It needs at least one controller. With two, each player has one; the second
player's joins when a button of it is pressed. With one, the other player uses
the keyboard. Whoever starts the race is player 1, on the left. A race never
touches the save, the leaderboards or the achievements.

## Single-player race

The original also has a finished race for one player that nothing opens. The
start option `-race` puts it in the place of "Start Game" on the title screen:

```
SuperMeatBoy_recon.exe -race 3                 chapter 3's light levels
SuperMeatBoy_recon.exe -race 3 both shuffle    light and dark, in a random order
SuperMeatBoy_recon.exe -race all dark          chapters 1 to 6
SuperMeatBoy_recon.exe -race random levels=30  30 levels from every chapter
SuperMeatBoy_recon.exe -race random 1 2 both   20 levels from chapters 1 and 2
```

One clock runs over all the levels after a countdown. Bandages buy skips from
the pause menu, two each. A race never touches the save, the leaderboards or
the achievements.

## Custom archives (mods)

Not in the original. Every `.dat` in a `mods` folder next to the exe is laid
over `gamedata.dat` and `gameaudio.dat`: a file in it is used in the place of
the game's file with the same path. The original archives are never written.

`new_gamedata.dat` next to the exe is loaded the same way, before the `mods`
folder, so archives in `mods` win over it. It holds this version's own art. If
it is missing, the game shows a warning and then runs with the original art.

`datpack.exe` (built with the game) makes the archives. Lay the files out in a
folder as they are in `gamedata.dat` / `gameaudio.dat`, then drop the folder on
`datpack.exe`, or:

```
datpack list gamedata.dat titlescreen                     find a file's path
datpack extract gamedata.dat pc/Menus/titlescreen MyMod    copy it out
datpack extractall gamedata.dat MyFolder                  copy every file out
datpack MyMod mods\MyMod.dat                               pack the folder
```

Dropping a `.dat` on `datpack.exe` also copies every file out, into a new
folder next to it.

- One archive can hold art, levels and sounds together, and new files too.
- With several archives, the last in alphabetical order wins.
- Art is under `pc/`, `pc_med/` or `pc_low/`, one for each quality setting.
- The music exists twice: `audio/` for players whose save was there at the
  first run, `newost/audio/` for the others. Replace both to be sure.
- `UserData/` files (save, settings, replays) can't be replaced this way, nor
  the pictures in the loose `resources` folder.
- `UserData\TommunismEngine.log` lists the archives found, any that were
  skipped and why, and a `Using custom file` line for each file used.

## Teh Internets

Not in the original PC game. The Xbox 360's online chapters can be played from
the folder `Levels/TehInternets` next to the exe; "Worlds" in the settings
picks whether the map has that world, Super Meat World or both. See
docs/TEH_INTERNETS.md.

## Level editor

`SuperMeatBoy_recon.exe -devmode` starts in an empty level; F1 goes to the
editor and back to playing. Levels are written to `Levels\<name>.smbl` next to
the exe. The editor loads those first, then the game's own levels by name
("1-1"). In the normal game a level of your own replaces the game's when it is
put in an archive in `mods` (see above).

- Left button places (tiles: hold to draw), right button erases a tile, or picks
  a light, animal or camera point. Shift + drag selects, control + drag takes
  out of the selection, delete deletes.
- The wheel changes the brush. Tiles: shift the shape, control turns, tab turns
  the texture, space flips. Others: shift depth, control size, space turns,
  tab flips.
- T tiles, H objects, Z props, Y animated props, X parallax, L lights,
  N animals, C camera; 1 to 8 the layer.
- W A S D move, Q and E zoom, B puts the start under the pointer, "`" snaps.
- Tiles: F fills the selection, R replaces what is there, G picks the tile
  under the pointer. Objects: G waypoints. Control + C and V copy and paste.
- Control + N, L, S: new, load, save. F9 saves again, F2 the layer's colour,
  F5 a camera point, F6 a light, F8 properties, F10 a bigger level.
- Upload and Create Chapter need Steam, which this version does not use: they
  only say so.

## Status

- [x] Data loaders ported from SMB_PS3 and checked against the PC data (see docs/FORMATS.md)
- [x] Function inventory: 19,062 functions in the export; 1,266 game functions mapped to 72 source files so far
- [x] Boot: WinMain, Log, File, archives, registry (Reg0.dat), window, locdb. Our
      `TommunismEngine.log` matches the original for every line this code
      writes; graphics, shader, font and render-test lines are still missing.
      The locdb loader matches a reference split on all 338 rows.
- [ ] D3D9 graphics, textures and shaders to the title screen
- [ ] Level loading and rendering, Meat Boy physics
- [ ] Menus, audio (XAudio2, MS-ADPCM), input, saves; Steam replaced by local achievements and leaderboards
