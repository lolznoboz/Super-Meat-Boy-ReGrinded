# Super Meat Boy: ReGrinded!: A source reconstructed update to the original Super Meat Boy game!

**Ai disclaimer: This project is heavily Ai-assisted. If you do not like Ai, you may want to step away.**

Welcome to Super Meat Boy: ReGrinded!

This project is not in any way affiliated or endorsed by Team Meat.

This is an open source reconstructed from the original PC executable of Super Meat Boy by Team Meat!

This project aims to be a multi-platform definitive all-in-one version of Super Meat Boy that combines features from every version of the game.

## Feature List against the regular PC version:

• PC and Console character rosters together at last. The console and PC characters unlock with eachother (ex: Gish and Headcrab both unlock at 10 bandages)
The character roster can be modified in SETTINGS > GAME SETTINGS > CHARACTERS to include only the console characters, PC characters or both.

• Teh Internets from the Xbox 360 version is available at 20 bandages. It is completely offline, which will preserve the levels forever!

• Wider controller support, complete with button prompts (including swappable X/O buttons for Japanese players)
The original PC version only supported Xinput controllers.

• Mod folder support: A modded archive .dat in the mods folder next to the EXE overrides the default dats and the ReGrinded dat next to the EXE.
There are a few example mods that are included in the Releases separate from the main download

• Animation editor for anyone who wants to make their own things. The source isn't in this repo, but it is included in this repo's release.

• Multi-platform support (some are not available right now but are planned for the future, the ones that are included as of now are marked with X):
Windows                X
MacOS 
Linux                  X
PlayStation 3          X
PlayStation 4          X
PlayStation Vita
Xbox 360 (planned)
Xbox One (planned) 
Nintendo Wii (planned)
Nintendo Wii U (planned)
Nintendo Switch (planned)

I do not own any of those consoles aswell, so if anyone who does own those consoles wants to help out, feel free to do so.

• Built-in achievements accessible through STATISTICS > ACHIEVEMENTS

## Here's a quick feature comparison list of every version of the game.

PC:
PC Character Roster
Race Mode
Super Meat World
2010 + 2015 Soundtrack

Xbox 360:
Console Character Roster
Teh Internets
2010 Soundtrack

Nintendo Switch:
Console Character Roster
Race Mode
2015 Soundtrack

PS4, PS Vita and Wii U:
Console Character Roster
2015 Soundtrack

**No game code or data is included!!.** The build reads the data
(`gamedata.dat`, `gameaudio.dat`, `resources/`, `locdb.txt`) from your
install.

This build is based off of Super Meat Boy v1.2.5 of the Steam version. You need to copy the
gamedata.dat, gameaudio.dat, locdb.txt files and the resources folder next to the exe.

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


## Single-player race

There is an unused single player race mode from the original game, it's implemented here. The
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

Every `.dat` in a `mods` folder next to the exe is laid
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

From the Xbox 360 version of the game. The Xbox 360's online chapters can be played from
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
 
 I did not test the level editor so use with your own caution.

## Status

- [x] Function inventory: 19,062 functions in the export; 1,266 game functions mapped to 72 source files so far
- [x] Boot: WinMain, Log, File, archives, registry (Reg0.dat), window, locdb. Our
      `TommunismEngine.log` matches the original for every line this code
      writes; graphics, shader, font and render-test lines are still missing.
      The locdb loader matches a reference split on all 338 rows.
- [ ] D3D9 graphics, textures and shaders to the title screen
- [ ] Level loading and rendering, Meat Boy physics
- [ ] Menus, audio (XAudio2, MS-ADPCM), input, saves; Steam replaced by local achievements and leaderboards


## Credits

Claude by Anthropic: Reverse engineered the entire game and added many of the new features needed.

AwkwardGames: Made the original gamedata.dat unpacker that was immensely helpful for the projects.

The National Security Agency of the United States: Making Ghidra which made the project even possible in the first place.

Team Meat: Making probably one of my most favorite games of all time, which is Super Meat Boy! Thank you Edmund McMillen and Tommmy Refenes!

The rest of the credits are listed in THIRD_PARTY_LICENSES.md