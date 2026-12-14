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
src/engine/     Tommunism engine, one file per original Src\*.cpp            (to do)
src/game/       game code, one file per original SuperMeatBoy\Src\*.cpp      (to do)
src/platform/   Win32 entry point and platform glue                          (to do)
tools/smbcheck.cpp         runs every loader over the PC data
tools/inventory.py         splits the Ghidra export into functions and maps them to source files
tools/ghidra/              Ghidra scripts
docs/FORMATS.md            data formats (PC differences first)
docs/DECOMP_MAP.md         where things are in the export
docs/inventory_summary.md  functions per original source file (generated)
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

## Status

- [x] Data loaders ported from SMB_PS3 and checked against the PC data (see docs/FORMATS.md)
- [x] Function inventory: 19,062 functions in the export; 1,266 game functions mapped to 72 source files so far
- [ ] Boot: WinMain, Log, File, archives, locdb (check: same `TommunismEngine.log` as the original)
- [ ] D3D9 graphics, textures and shaders to the title screen
- [ ] Level loading and rendering, Meat Boy physics
- [ ] Menus, audio (XAudio2, MS-ADPCM), input, saves, Steam (stubbed first)
