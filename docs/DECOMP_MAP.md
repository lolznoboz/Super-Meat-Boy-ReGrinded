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

Not reconstructed yet in the startup path: audio `FUN_004f9c80`,
`FUN_004f8ef0` (resolution fit), fonts and UI (`FUN_00505330`,
`FUN_00520f90`, `FUN_00506540`, `FUN_0051a9c0`), the worker thread at
`LAB_004f95c0`, Steam, and most of the frame `FUN_004f8640`.

## Graphics

| function | meaning |
|---|---|
| `FUN_005084c0` | ResourcePool constructor (0x4c bytes, `DAT_0070c184`): 100 slots of 0x84 bytes + u16 index table |
| `FUN_004f1ee0` | Graphics constructor (0x9cc bytes, `DAT_0070b590`): 4 matrices, desired/current GPUState (+0x688 / +0x34c, 0x33c bytes each), creates D3DGraphics |
| `FUN_00628740` / `FUN_006271d0` | D3DGraphics create / constructor (0xc bytes: device, IDirect3D9, back buffer; `DAT_00711148`). Present params at `DAT_00711100`, shader profiles from D3DX (`DAT_007111b4` ps, `DAT_0071119c` vs), PS/VS 2.0 required |
| `FUN_006278d0` | D3DGraphics destructor: releases, deletes both shader libraries |
| `FUN_00628050` | loads `psshaders.frags` / `vsshaders.frags` into ShaderLibrary objects (`DAT_00711140` / `DAT_00711144`); also the device-reset callback |
| `FUN_00521060` | ShaderLibrary constructor (0x9f0 bytes): source = `"\n#define SHADER_DX 1\n\n"` + ShaderMacros.h + frags, parsed by `FUN_00522550` |
| `FUN_00627a70` | applies the desired GPUState to the device (diffs against the current one), then copies it over |
| `FUN_00628690` | Clear (flag bit 1 = Z, bits 0/2 = target) |
| `FUN_006285f0` / `FUN_00628880` / `FUN_006288a0` | BeginScene / EndScene / Present (sets `DAT_0070b588` on device lost) |
| `FUN_005167e0` / `FUN_00628f30` | Texture create ("Creating Texture in Memory") / D3D texture create (D3DX for files and memory images, CreateTexture otherwise); formats at `DAT_006bc278` = R8G8B8, A8R8G8B8, A16B16G16R16F |
| `FUN_005158a0` / `FUN_00515850` | device resources: full-screen quad VB (`DAT_0070c260`) and 4 vertex declarations / release |
| `FUN_004f8850` | render test: two 2048x2048 render targets, 10 frames of 8 passes, logs ms per frame and the average |

| `FUN_004f1e70` | GPUState reset (0x33c bytes: memset 0xff, then clears; leaves the fog stage at 0xffffffff, so `FUN_004f2320` must run before drawing) |
| `FUN_004f2060` | set pixel stage { ch1, ch1 texcoord, ch2, ch2 texcoord, op, output } (assert text names `GPUState::MAX_PIXEL_STAGES`) |
| `FUN_004f2e50` / `FUN_004f2dc0` / `FUN_004f2df0` | set texture (one slot on PC) / render state slot / sampler state |
| `FUN_004f2690` / `FUN_004f2ce0` | edit matrix N (marks dirty) / matrix mode (0: all but matrix 2, 1: all) |
| `FUN_004f2390` | Draw(vertex stream, index buffer), appends the fog stage for the draw |
| `FUN_006287e0` | apply state + DrawPrimitive / DrawIndexedPrimitive |
| `FUN_00521830` / `FUN_00522460` / `FUN_005219f0` / `FUN_00521fe0` | shader library: add fragment call / begin / generate `_fragMain` / get-or-compile (cache) |
| `FUN_0052d8a0` / `FUN_006296c0` / `FUN_00629a10` | Shader create / D3DXCompileShader vertex / pixel (macro COMPILEFORDX9=1, flags 0x1000) |
| `FUN_00515d70` / `FUN_00628c20` | VertexBuffer create / D3D side |
| `FUN_0051d700` / `FUN_00629330` | VertexDeclaration create / D3D element translation |
| `FUN_00515fb0` | VertexStream (streams, primitive count, vertex count, primitive type, declaration) |
| `FUN_00508790` / `FUN_00508b50` / `FUN_005091d0` | resource pool: tracked alloc / find by name / set name |
| `FUN_00505330` / `FUN_00505130` | UIBase init (render layer, font) / load font for the language |
| `FUN_004f4bf0` / `FUN_004f5120` / `FUN_004f53f0` | TextEmitterFont constructor (BMFont binary) / create page textures / release them |

Shader fragment tables (names, declarations, arguments, and the 0x30-byte
fragment-call descriptors at `0x006fd4d8`-`0x006fe5e8`) are copied into
`src/engine/ShaderFragments.cpp` with their addresses.

D3DX replacements: the reconstruction does not link d3dx9. Shader profiles
come from the device caps, shaders compile with D3DCompile (d3dcompiler_47,
part of Windows) and images load through WIC. These are marked "D3DX
replacement" in the code.

## Game start, loader and animation libraries

| Address | Function | File |
|---|---|---|
| `0x00467060` | `GSuperMeatBoy::Init` (start only: button map, viewport mode, Reg0 profile settings, cutscene manager) | `src/game/SuperMeatBoy.cpp` |
| `0x00467a60` | `LoadButtonMap` (buttonmap.cfg) | `src/game/SuperMeatBoy.cpp` |
| `0x00466900` | gamepad button number from a config value | `src/game/SuperMeatBoy.cpp` |
| `0x00455fe0` | error message box (non-fatal) | `src/game/SuperMeatBoy.cpp` |
| `0x004637f0` | `GSMBCutSceneManager` constructor (loading screen part) | `src/game/CutSceneManager.cpp` |
| `0x00503c90` | set a text field from a localized string | `src/game/CutSceneManager.cpp` |
| `0x00511620` `0x00512480` `0x00511f50` `0x00512020` `0x00511960` `0x005129f0` | `PropertiesFile` load, block parse, find block, find value, clear, remove char | `src/engine/PropertiesFile.cpp` |
| `0x004f6b40`, table `0x006f8e70` | key code from name, key names | `src/engine/Keyboard.cpp` |
| `0x00510850` `0x00510690` `0x00510940` `0x00510af0` `0x00510ff0` | Loader: new group, start job, job record, thread proc, wait for group | `src/engine/Loader.cpp` |
| `0x0051b770` `0x0051b9e0` `0x0051ba20` | `TexturePackage` create, delete, create texture by id | `src/engine/TexturePackage.cpp` |
| `0x00516300` | `TextureAtlas` (texture + `_coords.itx`) | `src/engine/Texture.cpp` |
| `0x004f3de0` `0x004f3f50` `0x004f4550` `0x004f4010` `0x004f4880` | `RenderLayer` constructor, add layer, remove layer, add object, swap layers | `src/engine/RenderLayer.cpp` |
| `0x00505330` | `UIBase_Init` (UI layer + font) | `src/engine/RenderLayer.cpp` |
| `0x004f4a50` `0x004f67d0` `0x004f5010` `0x004f53b0` | `FontEmitter` constructor, `SetText`, create / release page buffers | `src/engine/FontEmitter.cpp` |
| `0x004fd200` | `FlashLibrary` constructor (.am loader) | `src/engine/Animation.cpp` |
| `0x005005f0` `0x005005c0` `0x00500990` | texture atlas job, device created / released | `src/engine/Animation.cpp` |
| `0x00501800` `0x00501a60` `0x00501320` `0x005016b0` | find movie clip, find text field, marker symbol, entry by index | `src/engine/Animation.cpp` |
| `0x004fe900` `0x004fed40` | `FlashEditableTextField`, `FlashTextField` constructors | `src/engine/Animation.cpp` |
| `0x00500260` `0x00502050` | load sound (existence only; cue TODO), new cue sets | `src/engine/Animation.cpp` |
| `0x00453d80` | `PlatformPath` ("pc" / "pc_med" / "pc_low" + path) | `src/engine/Engine.cpp` |

## Drawing

| Address | Function | File |
|---|---|---|
| `0x004f8640` `0x004f8fe0` `0x004f96e0` `0x004f90c0` | engine frame, 16.666 ms wait, fixed-step update (timing part), render | `src/engine/Engine.cpp` |
| `0x004f8d30` `0x004f9920` `0x004f99b0` | ticked flag, step in seconds, step in ms | `src/engine/Engine.h` |
| `0x004f47e0` `0x004f46f0` | render all enabled layers, layer render (fog-stage tint, objects) | `src/engine/RenderLayer.cpp` |
| `0x004f28d0` `0x004f26c0` `0x004f2c90` | push / pop matrix (product in MATRIX 1), set matrix | `src/engine/Graphics.cpp` |
| `0x004f2190` `0x004f2e30` `0x004f2bc0` `0x004f2d20` | texgen, texgen matrix (vertex constants via `0x00628ac0`), fog stage, shader params | `src/engine/Graphics.cpp` |
| `0x00451af0` `0x00452280` `0x004523d0` `0x00452c90` | scale, scale-rotate-translate, scale-skew-translate, to texture transform | `src/engine/Matrix.h` |
| `0x005047e0` `0x00504750` | camera ortho, apply camera mode | `src/engine/Camera.cpp` |
| `0x00516d00` | atlas sprite: bind texture, texcoord transform for one sprite | `src/engine/Texture.cpp` |
| `0x00515ea0` `0x00515e60` `0x00515f50` | vertex buffer resize, lock, unlock | `src/engine/VertexBuffer.cpp` |
| `0x004f54c0` `0x004f6440` `0x004f6250` `0x004f6790` | font layout (quads per page), font render, line offset, set height | `src/engine/FontEmitter.cpp` |
| `0x004f6180` `0x004f61e0` | font glyph lookup, kerning | `src/engine/FontEmitter.cpp` |
| `0x004feab0` `0x00503240` `0x00503a90` | `FlashLibraryInstance` constructor, render, aspect scale | `src/engine/Animation.cpp` |
| `0x00503480` `0x005036b0` `0x00501600` | clip draw, timeline (wrap / clamp, keys, tweens), find key | `src/engine/Animation.cpp` |
| `0x00503d10` | element draw (pivot, skew, tween, colour transform) | `src/engine/Animation.cpp` |
| `0x005034c0` `0x005035e0` `0x00503b50` | symbol draw, text field draw, bind bitmap | `src/engine/Animation.cpp` |
| `0x00464070` `0x00464580` `0x00464730` `0x00463c60` | cutscene manager render, loading screen draw, show / hide loading | `src/game/CutSceneManager.cpp` |

Elements in a clip's keys are `FlashLibraryInstance`s (the loader builds
them with the instance constructor `0x004feab0`), which is why an
instance has tween links.

Deviations: the frame clears the back buffer to black before the layers
(the original does not clear there); timeline sounds (`0x00502af0`), the
pause hand-off of `m_playState`, the letterbox bars (`0x00512d10`) and the
input / UI / game updates inside `0x004f96e0` are TODO. Nothing shows the
loading screen at startup: the game calls `ShowLoading` when it loads
levels.

The loader thread runs at the lowest priority, so where its "Creating
Texture Package" / "Deleting texture package" lines fall in the engine log
changes from run to run (in the original log the loading.tp job finishes
some 1,800 lines later).

## Audio and characters

Audio (`src/engine/Audio.*`, `WaveFile.*`) uses XAudio2 2.9 from
Microsoft's XAudio2Redist NuGet package (`xaudio2_9redist.dll`, copied
next to the exe; Windows 7 SP1+), where the original creates XAudio2 2.7
through COM (`0x005305e0`). The package goes in
`../ThirdParty/XAudio2Redist/1.2.13`; without it CMake falls back to the
Windows 10+ system XAudio2. Every sound is a RIFF .wav of
MS-ADPCM data; the cue rebuilds an ADPCMWAVEFORMAT with the standard
coefficient table (the original writes its last pair one field early).
Playback, voices and the music refill thread are TODO.

| Address | Function | Notes |
|---|---|---|
| `0x004f9c80` | `Audio::Audio` | device + mastering voice, `DAT_0070bf94` |
| `0x004fab20` | `AudioCue::Create` | "Creating Audio Cue from %s", shared by path |
| `0x004fb250` / `0x004fa730` | find / add loaded sound | 0x88-byte records under a lock |
| `0x005301b0` | `XAudioCue::XAudioCue` | XAUDIO2_BUFFER, loop region for flag 4 |
| `0x00507880` | `WaveFile::WaveFile` | "newost/" soundtrack first unless an old save exists; RIFF / OggS; streaming = 3 x 0x19000 |
| `0x00508310` | `WaveFile::FindChunk` | scans every 2 bytes |
| `0x00508150` / `0x00508210` | `CopyData` / `NextStreamBuffer` | |
| `0x00454140` / `0x00454120` / `0x00454460` | `File::Seek` / `Tell` / `Write` | |

Characters (`src/game/MeatBoyCharactor.*`): `GSuperMeatBoy::Init` loads
all 31 character slots for both players (`0x004e9b00`). Each character
type is a subclass that passes its .am library to `0x004dee80`; the
library is cached by the FNV-1a hash of its path, so the second load of
a type only finds clips. The props file is `CharProps/<name>.props`
(version, 11 floats, then 16/22/24 vec2 and 8/9 vec3 by version, then up
to 5 floats); a missing one is copied from meatboyanim.props.
`Initialize` (`0x004e15d0`) makes 40 clones (`0x004e0e30` / `0x004e9460`
/ `0x004e0c20`); 12 classes find extra clips first. `0x004ea1b0`
unindents the log with no matching indent, so the indent level drops by
one per character in the original log too.

| Address | Function |
|---|---|
| `0x004dee80` | `MeatBoyCharactor::MeatBoyCharactor` (loading part) |
| `0x004e1030` | `MeatBoyCharactor::LoadClips` (24 states + `_alt<n>`, 9 effects) |
| `0x004e15d0` | `MeatBoyCharactor::Initialize` |
| `0x004e0e30` | `MeatBoyCharactor::CreateClones` |
| `0x004e0c20` | clone constructor |
| `0x004ea1b0` | `CreateCharacter` (type switch, class names in the header) |
| `0x004e9460` | `CloneCharacter` |
| `0x004e9b00` | `LoadCharacterSlot` |

Still TODO for characters: the SceneObject2D base, collision shapes
(`0x00517c80`), input callbacks (`0x004e28e0`), movement and drawing.

## Startup and title screen

After the characters, `GSuperMeatBoy::Init` (`0x00467060`) creates, in
order: the game's render layers (RenderSetup, Light, Boss, Animal,
Resolution; Last after the instructions), the editor (`0x004a2d30`:
`resources/Textures/editoricons.tp` and `editor.am`), the HUD
(`GMeatHUD`, `0x0045f8c0`), the menu (`GSMBMenu`, `0x004be680`), the
instructions (`0x004d4530`) and the portal (`0x0049c8f0`), then hides the
game and shows the intro player (state 3).

| Address | What | Rebuilt in |
|---|---|---|
| `0x0045f8c0` | GMeatHUD ctor: save/intro1/intro2 libraries, captions, starts the save notice cutscene, popup/timer/HUD libraries | `src/game/MeatHUD.cpp` |
| `0x00461590` / `0x00460e10` / `0x00461610` | save notice -> intro 1 -> intro 2 -> free intros + state 0xd | `MeatHUD.cpp` |
| `0x00461c90` | intro skip: any key (keyboard +8) or pad | `MeatHUD.cpp` |
| `0x00461010` | HUD render (intro modes 5/6 only) | `MeatHUD.cpp` |
| `0x00463f40` / `0x00463cb0` / `0x00464780` / `0x00464070` | cutscene play / update / render | `src/game/CutSceneManager.cpp` |
| `0x00467ff0` / `0x00467ed0` | show / hide the game layers (layer +0x380) | `src/game/SuperMeatBoy.cpp` |
| `0x0046a5d0` | ChangeState (intro, title 0xd, main menu 0xc) | `SuperMeatBoy.cpp` |
| `0x0046ab30` | game update (cutscene + menu update only) | `SuperMeatBoy.cpp` |
| `0x004be680` | GSMBMenu ctor (library loads; the tail after `0x004bf3bf` is only in the disassembly) | `src/game/SMBMenu.cpp` |
| `0x004c6c30` | menu render, title states 0xb-0x10 | `SMBMenu.cpp` |
| `0x004cdd00` | menu update (title states) | `SMBMenu.cpp` |
| `0x004c8110` | title "start" frame drawn under the intro | `SMBMenu.cpp` |
| `0x004cc260` / `0x004c1e40` / `0x004cc780` / `0x004c1410` | show title / hide title / show main menu / start pressed | `SMBMenu.cpp` |
| `0x00506540`, `0x0052f230`, `0x0052ecc0`, `0x004f6850` | input module, DirectInput keyboard and its poll | `src/engine/Input.cpp` |
| `0x004cc780` | show the main menu: key bindings, restart, item texts | `SMBMenu.cpp` |
| `0x004ca6f0` | builds one main menu item (element of "mainmenu1", names at `0x006848d0`) | `SMBMenu.cpp` |
| `0x004caf60` | main menu texts; "exit" moves into the unlock item's place outside the demo | `SMBMenu.cpp` |
| `0x004c2230` / `0x004c0e70` / `0x004c0bc0` | main menu down / up / select | `SMBMenu.cpp` |
| `0x00507330`, `0x005075d0` | UILabel (the "version 1.2.5" label) | `src/engine/UILabel.cpp` |
| `0x004f85f0` / `0x004f9340` / `0x004f8470` | loading thread: keeps a cutscene drawing while Init loads | `src/engine/Engine.cpp` |
| `0x004ff110` | FlashLibrary destructor ("Destroying Library") | `src/engine/Animation.cpp` |
| `0x00456b10`, `0x00456340`-`0x00456a70` | WinUserProfile: UserData/ files and PROFILESETTING%i | `src/engine/Win32/UserProfile.cpp` |
| `0x00477940` / `0x0047ae20` / `0x004799a0` / `0x0047a080` | SMBChapterData ctor / reset / load / read savegame.dat (with the old-format conversion) | `src/game/SMBChapterData.cpp` |
| `0x00477f60` / `0x00478370` / `0x00479290` / `0x004795b0` / `0x004798a0` / `0x004798d0` | bandage unlocks / completion check / chapter percent / total percent / chapter unlocked / flag test | `SMBChapterData.cpp` |
| `0x004c1f20` | hide the main menu | `SMBMenu.cpp` |
| `0x004cc9c0` | after "titleout": state 10 and the "worldtrans2" cutscene | `SMBMenu.cpp` |
| `0x0046a570` / `0x00466ff0` | show / hide the world map (game state 10) | `SuperMeatBoy.cpp` |
| `0x004cc940` / `0x004c2010` / `0x004c5570` / `0x004cdba0` | world map show / hide / load chapter library / unload | `SMBMenu.cpp` |
| `0x004cb0d0` / `0x004cb220` / `0x004ccd40` / `0x004c1130` | world map texts / pads / button icons | `SMBMenu.cpp` |
| `0x00506b80`, `0x00506d60`, `0x00506fa0`, `0x00507000` | key and button combinations typed in order (the character select codes) | `src/engine/KeyCombo.cpp` |
| `0x0048d580`, `0x0048d470`, `0x0048ba20`, `0x0048e530`, `0x00493fa0`, `0x00476440` | making the next level's palette on a thread while a level is played | `src/game/PalettePreload.cpp` |
| `0x0052eb70` / `0x0052e350` | reading the pads (XInput; DualShock 4 and DualSense over HID, choosing the pad in use, one move on two buttons (`SetMoveCallback`) and the red light of the Sony pads (`Pad_SetLight`, set in `main.cpp`) are additions) | `src/engine/Joystick.cpp`, `src/platform/win32/PlatformInput_*.cpp`, `src/platform/SonyPadReport.cpp` |
| `0x00628530` / `0x004f2680` / `0x004f8ef0` | the 16:9 or 4:3 part of the window the picture is drawn in / its switch / the nearest video mode. "Fullscreen" is a borderless window in the original too | `src/engine/D3DGraphics.cpp`, `Graphics.h`, `Engine.cpp`, `src/platform/win32/PlatformDisplay_Win32.cpp` |
| `0x0052f230` / `0x0052e6a0` / `0x0052e840` / `0x0052df90` | the pads that are not XInput pads, through DirectInput 8 (finding pads plugged in later is an addition) | `src/platform/win32/PlatformInput_DirectInput.cpp`, `src/platform/JoystickReport.cpp` |
| `0x004c88d0` / `0x004c6b30` / `0x004c19a0` / `0x004cd0c0` / `0x004c93c0` / `0x004c9480` / `0x004c9590` | world map keys, next chapter, chapter slide | `SMBMenu.cpp` |
| `0x004cd880` / `0x004c9a90` / `0x004c69b0` | back from the world map to the title | `SMBMenu.cpp` |
| `0x0046f400` / `0x004710c0` / `0x00470970` / `0x0046fba0` / `0x00476f50` | SMBChapter ctor / load a .chapter file / level / warp zone / side | `src/game/SMBChapter.cpp` |
| `0x00475a70` / `0x00475ba0` / `0x00470730` / `0x00470760` | chapter intro play / second clip / stop / unload | `SMBChapter.cpp` |
| `0x00475ca0` / `0x00476c70` / `0x004704d0` / `0x00477180` | chapter menu loops play / volumes / world swap / stop | `SMBChapter.cpp` |
| `0x004c11c0` / `0x004cd800` / `0x004cce80` / `0x004c8eb0` / `0x004c8c60` / `0x004c8c10` | chapter picked, screen covered, chapter intro and its callbacks | `src/game/SMBMenuLevelSelect.cpp` |
| `0x004c2be0` / `0x004cd900` / `0x004c1090` | level menu load (pads, links) / unload | `SMBMenuLevelSelect.cpp` |
| `0x004695b0` / `0x00466cf0` / `0x004cb520` / `0x004c1c80` | show / hide the chapter map (game state 9) | `SuperMeatBoy.cpp`, `SMBMenuLevelSelect.cpp` |
| `0x004c8630` / `0x004cace0` / `0x004c62a0` / `0x004c5e10` / `0x004c5f50` / `0x004c6160` | level menu keys, select a level, move | `SMBMenuLevelSelect.cpp` |
| `0x004ca180` / `0x004c9c40` / `0x004c17e0` | level info panel / boss pad / level title | `SMBMenuLevelSelect.cpp` |
| `0x004c2650` / `0x004ccdd0` / `0x004c8d80` / `0x004cd380` | light / dark switch, back to the world map | `SMBMenuLevelSelect.cpp` |
| `0x004be2d0` / `0x004cdc60` / `0x004c8340` / `0x004c0990` | Tweening::Basic<FPUVector> | `SMBMenuLevelSelect.cpp` |
| `0x00479040` / `0x00479440` / `0x00479860` / `0x00479790` / `0x00478ea0` | level record, bandage totals, boss unlocks | `SMBChapterData.cpp` |
| `0x0047b250` / `0x0047af60` / `0x0047b340` / `0x0047b710` | save (thread) / write savegame.dat / record a level result / warp zone end | `SMBChapterData.cpp` |
| `0x004fbd00` / `0x004fca30` / `0x004fca00` / `0x004fc910` / `0x004fac80` | play a cue / stop / volume / music volume / new instance | `src/engine/Audio.cpp` |
| `0x00530ad0` / `0x0052fd50` / `0x0052fbe0` / `0x0052fb60` | XAudio2 voice start / buffer end callback / voice pool | `Audio.cpp` |
| `0x00508380` / `0x00508090` / `0x00508210` | music stream rewind / refill thread / next buffer | `src/engine/WaveFile.cpp` |

The export cuts functions short at a `free` it believes never returns
(`0x0051b9e0` and the end of `0x004be680` are examples): check the
disassembly when a function seems to stop early.

## The level editor

`-devmode` starts it (`0x00467060`: an empty 50 x 50 level, F1 is bound to
`0x00469970`). Its toolbar and forms are clips of `editor.am`.

| Address | What | Rebuilt in |
|---|---|---|
| `0x00469970` | F1: game <-> editor (`0x004a5a80` in, `0x004a7800` out) | `src/game/SMBEditor.cpp` |
| `0x004b2800` | a step: view, wheel, keys | `SMBEditor.cpp` |
| `0x004b10c0` .. `0x004b1c10` | the eight modes | `SMBEditor.cpp` |
| `0x004b0960` .. `0x004b0dc0` | the eight layers | `SMBEditor.cpp` |
| `0x004ab470` / `0x0050b6d0` | new level | `SMBEditor.cpp`, `src/engine/LevelEdit.cpp` |
| `0x004ad620` | drawing | `src/game/SMBEditorDraw.cpp` |
| `0x004afcf0` / `0x004ac430` / `0x004ac120` / `0x004ac370` / `0x004ac080` | left button: tiles, objects, camera, lights, animals | `src/game/SMBEditorTools.cpp` |
| `0x004a1ab0` / `0x004b2460` | a form / its step | `src/game/SMBEditorForms.cpp` |
| `0x004af5c0` / `0x0050daa0` / `0x0047bee0` / `0x00515150` | save: the engine's part, the game's trailer, the paths | `SMBEditorForms.cpp`, `LevelEdit.cpp`, `SMBGameLevel.cpp` |

The writer was checked by loading and saving 406 of the version 7 levels in
`gamedata.dat`: every field, tile, object, light, camera point, animal and path
came out the same. Not rebuilt: uploading a level or chapter (needs a Steam
login; without one the original shows the same notice).

## Achievements and leaderboards

Steam did both in the original. Here `src/platform/PlatformServices.h`
does, with one backend (`src/platform/local/`) that keeps them in
`UserData/achievements.dat` and `UserData/leaderboards.dat` and never goes
online; an online one can be added behind the same calls.

| function | meaning |
|---|---|
| `FUN_00456c70(profile, {1, id})` | gives achievement `id` (table `0x006f64b8`, 48 of them, `Achievements.cpp`) |
| `FUN_00478370(record)` | after a level: 100%, warp levels, the Cotton Alley, runs without dying (`+0x3958` ...) |
| `FUN_00478680(chapter)` | a chapter's summed best times (table `0x006f6ad0`) |
| `FUN_00465260` | the level's board number (`SMBLB_V2_%i`; 0 is the whole game's, 1 Super Meat World's) |
| `FUN_0046b200` / `FUN_0047b9d0` | sends a level's time / the whole game's |
| `FUN_004bd5c0` ... `FUN_004be270` | `SMBLeaderBoardMenu` |
| `FUN_0045ef50` | libcurl; Super Meat World's levels come from `team-meat.com/getLevel.php`, not from Steam |

Different on purpose:

- every run of a level is kept (the best 50), not only the personal best,
  and a best time from before the boards were kept is added when its board
  is opened;
- there is one list ("Best On This PC"), so W (friends / everyone / near
  the player) and space (the player's Steam page) do nothing;
- a save's earlier achievements are given when it is loaded
  (`GrantFromSave`); runs without dying cannot be told from a save;
- the unlock message and the list (W on the statistics) stand in for
  Steam's overlay; the prompt for it is `buttony` and the text field
  `achevetext` on `statsidle` in a custom `titlepopup.am` (the shipped one
  has neither, though W still works). The titles marked `*` in `Achievements.cpp` are not the
  originals.

Tofu Boy's (`0x28`) comes from the character select's code, and the two of
Super Meat World (`0x2e`, `0x2f`) from its Christmas levels; see
`SUPER_MEAT_WORLD.md` for the site and its protocol.

## Next targets

1. ~~Boot path~~ (done, see above).
2. D3D9 graphics: device, GPUState, shader assembly and compiling, vertex
   buffers, PNG textures, render test and the EFIGS font are done.
   buttonmap.cfg, render layers, the loader, texture packages and .am
   loading are done. The render loop, text layout and drawing, and
   animation playback and drawing are done (the loading screen draws).
   Audio cue loading and character loading are done (the log matches the
   original through the 62 characters). The startup objects, the intro
   player and the title screen are done: the save notice, both intros and
   "press start" play, and the main menu works with the keyboard (moving,
   the version label, exit; start plays "titleout"). Start Game loads savegame.dat
   and opens the world map: left / right slide between unlocked chapters
   and Esc goes back to the title. Select plays the chapter's intro and
   opens its level select (moving, info panel, light / dark world, Esc
   back). The title, world map and chapter menu music plays, and the save
   writer is done (writing the loaded save back gives identical bytes).
   Next: starting a level (0x004c1270, the character select 0x004c4a30),
   the other menu screens, the exit confirmation box, achievements and
   unlock popups, the pads, sound effects, and the clip lookups of the
   editor, portal, pause and leaderboard screens.
3. Level load (`LevelBase.cpp`, `SMBPalette.cpp`) and `MeatBoyCharactor.cpp`
   / `DefaultMeatBoy.cpp` physics.

## Notes on the export

- Unlike the 360 export, string literals appear inline and SMB_1 vftables
  are named, so constructors can be matched to classes directly.
- The export has no addresses for functions Ghidra named (library code).
  `tools/ghidra/ExportFunctions.java` writes a full address/name/size list
  from the Ghidra project if we need it.

## Bosses

A boss is made with its level (or its intro) by `Boss_Create` (`0x004f1600`),
drawn from its own layer, and told where things are by the level's
`bosspos0` .. `bosspos9` markers. When it is beaten the chapter's outro plays,
then the "Chapter complete" screen, and the next chapter opens.

| Original | What | File |
|---|---|---|
| `0x004f13c0` .. `0x004f1b00` | base class, markers, the current boss | `SMBBoss.cpp` |
| `0x004ed6f0` | chapter 1: Lil' Slugger | `ForestBoss.cpp` |
| `0x004eee10` | chapter 2: C.H.A.D. | `HospitalBoss.cpp` |
| `0x004ec680` | chapter 3: Brownie, playing `Bosses/brownie.rpl` | `FactoryBoss.cpp` |
| `0x004ee0c0` | chapter 4: Little Horn; `0x004d8720` his little Meat Boys | `HellBoss.cpp`, `SMBAnimal.cpp` |
| `0x004efb20` | chapter 5: the maggots | `RaptureBoss.cpp` |
| `0x004ecba0` | chapter 6: Dr. Fetus, playing `Bosses/drfetus.rpl`; the way out in `boss62` / `boss62x` (dark world) | `FinalBoss.cpp` |
| `0x004bbd50` / `0x004bc1c0` | the credits after him | `SMBCreditRoll.cpp` |
| `0x004bc2e0` to `0x004bcd10` | Teh Internets' chapter list (nothing opens it in the original) | `SMBInternetChapterSel.cpp` |
| `0x004c26e0` / `0x004cb480` | the chapter complete screen | `SMBMenuChapterEnd.cpp` |
| `0x00477250` / `0x00475840` / `0x004706a0` | outro: load / play / end | `SMBChapter.cpp` |
| `0x004bb2a0` | a run from an `.rpl` file | `ReplayRecorder.cpp` |
| `0x004d03b0` / `0x004cf710` / `0x004d0850` | the demo's "buy the game" screen: load / open / draw | `SMBUpsell.cpp` |
| `0x004539f0` / `0x004669c0` | the demo becomes the whole game | `SMBMenu.cpp` |

The PC game never sets its demo flag (`DAT_007117a0`); the start option
`-demo` is an addition.

### The race mode

| Original | What | File |
|---|---|---|
| `0x004ccba0` / `0x004cc9c0` | sets a race up / starts it after the title | `RaceMode.cpp` |
| `0x004724c0` | the levels and music of several chapters | `SMBChapter.cpp` |
| `0x0048b5e0` | the chapter of the level being played | `SMBChapter.cpp` |
| `0x00474c90` (part) | the next level of the race, or its end | `SMBGameLevel.cpp` |
| `0x0046ab30` (part) | the countdown and the clock | `RaceMode.cpp` |
| `0x00478c30` / `0x0047b340` (parts) | the race's own records and bandages | `SMBChapterData.cpp` |
| `0x004ca8a0` / `0x004c0ac0` (parts) | the pause menu: skip a level | `SMBMenuPause.cpp` |
| `0x004c26e0` / `0x004c8b50` | the end screen | `SMBMenuChapterEnd.cpp` |

Nothing calls `0x004ccba0`; the start option `-race` is an addition. Left out:
Super Meat World's races (their levels came from the site). Different on
purpose: the clock is shown while racing (the original sets its text but does
not draw it), and the records go to the right world where light turns to dark.

### The two-player race (Switch)

The PC program only has what is above. The two-player mode follows the Switch
version; these addresses are in its program, not the PC's.

| Switch | What | File |
|---|---|---|
| `0x710006a7d8` .. `0x710006cd3c` | the "Race Mode" menu | `SMBRaceMenu.cpp` |
| `0x71000b1864` | starts the race and the second player's game | `SMBMenu.cpp`, `RaceMode.cpp` |
| `0x71000ce568` | the messages between the two games | `second/RaceLink.h` |
| `0x710001163c` | countdown, clock, progress lines | `second/RaceOverlay.cpp` |
| `0x71000afd00` | the title menu's item | `SMBMenu.cpp` |

The Switch's program holds the whole game twice, one for each player. Here
CMake compiles the game's files, and the engine files that keep the game's
state, a second time inside `namespace Player2` (`second/SecondGame.h`); the
two share graphics, sound and files. A game or engine header that a second
copy must share has to be listed in `second/Shared.h`. `SMB_PLAYER` is 1 in
the second copy, which never saves and plays no music.

Different from the Switch: the devices (`Input_Split` in `engine/Input.h`),
and the message when there is no controller.

Obstacles on level layers 2, 4 and 5 are scenery and never touch anything
(`0x00489e10`), apart from the smoke and particle markers.
