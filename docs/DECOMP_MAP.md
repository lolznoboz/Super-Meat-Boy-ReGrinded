# Ghidra export map (SuperMeatBoy.exe.c)

Where things are in the PC export. Line numbers refer to
`Game/SuperMeatBoy.exe.c` and are approximate. `tools/inventory.py` lists
every function with its line range and a guessed source file
(`docs/inventory.csv`, summary in `docs/inventory_summary.md`).

## The binary

- `SuperMeatBoy.exe`: PE32 (x86), image base 0x400000, MSVC 2013 linker
  (12.0), built 2018-10-22. PDB path:
  `C:\Users\blit\Desktop\CurrentProjects\super_meat_boy_windows\SuperMeatBoyProject\System\SuperMeatBoy_Release.pdb`.
- Imports: d3d9, d3dx9_43, XINPUT9_1_0, DINPUT8, WINMM, steam_api, plus
  WS2_32/WLDAP32/CRYPT32/Normaliz (a statically linked HTTP library,
  probably libcurl).
- Statically linked: MSVC CRT and STL, ConcRT, Crypto++ (ECDSA, AES,
  SHA), stb_vorbis (`Src\stb_vorbis.cpp`). These are not reconstructed;
  `inventory.py` tags the named ones as `lib`. Many unnamed `FUN_` entries
  in the high address range are library code too.
- Game classes live in namespace `SMB_1` (RTTI names, about 120 classes:
  `GSuperMeatBoy`, `MeatBoyCharactor`, `DefaultMeatBoy`, `SMBPalette`,
  `TileLevelLayer`, `SMBMenu`, bosses, characters, UI, Flash-style menu
  classes `FlashMovieClip` etc.). The engine is the "Tommunism engine"
  (`TommunismEngineError`).

## Original source files

Assert and allocation calls pass `__FILE__`, which gives the original file
names. Engine files are `Src\*.cpp`, game files `SuperMeatBoy\Src\*.cpp`.
`src/engine/` and `src/game/` use the same names.

## Engine helpers

| function | meaning |
|---|---|
| `FUN_005cd5b6(expr, file, line)` (line ~339946) | assert (wide strings) |
| `FUN_0044ad40(size, file, line)` (line ~52433) | tracked `new` |
| `FUN_0044c800(log, fmt, ...)` | log printf (`DAT_00711788` is the engine log) |
| `FUN_0044c890(engineLog, gameLog)` | opens `UserData/TommunismEngine.log` and `UserData/SMBLog.log` |
| `FUN_00458f70(name)` | opens a `.dat` archive (`gamedata.dat` -> `DAT_00711e08`, `gameaudio.dat` -> `DAT_00711e04`) |
| `Src\Win32\File.cpp` functions (`0044db40`-`004596f0`) | file stream: open, read, seek |

## Boot

Reconstructed functions are listed in `docs/progress.csv`.

| function | meaning |
|---|---|
| `entry` (line ~344190) | CRT startup, calls WinMain(0x400000, 0, cmdline, show) |
| `FUN_004f1c00` | **WinMain** (main.cpp): `-buildloc` mode, opens the logs, `new GSuperMeatBoy(cmdline)` (0x3a0 bytes, ctor `FUN_00465480`), `new Engine(params)` (0x90 bytes), then `while (Engine::Run())` |
| `FUN_004f6cd0` | **Engine::Engine** (Engine.cpp): command line, `Registry(0)`, window, resource pool, graphics, archives, audio, render test (tear down + recreate), fonts, `locdb.txt`, `game->Init()` |
| `FUN_004f91d0` | **Engine::Run**: one message or one frame (`FUN_004f8640`) |
| `FUN_004f8300` | Engine destructor body: relaunches the exe when `DAT_0070bee4` (restart) is set |
| `FUN_00455700` / `FUN_00455a70` / `FUN_00455bd0` | Registry load / get-or-create / save (`UserData//Reg%i.dat`) |
| `FUN_00454ea0` / `FUN_00455110` | Window constructor ("TOMMUNISMENGINE_GAME") / default WndProc |
| `FUN_00453020` | locdb.txt loader; `FUN_00453a00` maps the Steam language to a column |
| `FUN_00467060` (SuperMeatBoy.cpp) | reads `UserData/savegame.dat` |

Not reconstructed yet in the startup path: resource pool `FUN_005084c0`,
graphics `FUN_004f1ee0` and shader setup (`FUN_00510930` ... `FUN_004f2320`),
audio `FUN_004f9c80`, render test `FUN_004f8850`, `FUN_004f8ef0`
(resolution fit), fonts and UI (`FUN_00505330`, `FUN_00520f90`,
`FUN_00506540`, `FUN_0051a9c0`), the worker thread at `LAB_004f95c0`,
Steam, and the frame `FUN_004f8640`.

## Next targets

1. ~~Boot path~~ (done, see above).
2. D3D9 graphics (`D3DGraphics.cpp`, `Texture.cpp`, `Shader.cpp`) to the title screen.
3. Level load (`LevelBase.cpp`, `SMBPalette.cpp`) and `MeatBoyCharactor.cpp`
   / `DefaultMeatBoy.cpp` physics.

## Notes on the export

- Unlike the 360 export, string literals appear inline and SMB_1 vftables
  are named, so constructors can be matched to classes directly.
- The export has no addresses for functions Ghidra named (library code).
  `tools/ghidra/ExportFunctions.java` writes a full address/name/size list
  from the Ghidra project if we need it.
