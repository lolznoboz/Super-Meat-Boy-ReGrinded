# Super Meat Boy (PC) data formats

Notes written from Xbox 360 and PC files with the PC differences first. The loaders live in `src/formats/` and
`tools/smbcheck` runs all of them over the PC data.

## PC differences

- **Archives.** All game data is in `gamedata.dat` (2770 files, 29 folders) and
  all audio in `gameaudio.dat` (616 files). Same archive format as the 360
  (`src/core/DatArchive.h`); there is no loose `gamedata/` folder.
- **Custom archives.** `mods/*.dat` use the same format and go before both
  (`src/engine/OverridePackages.h`; made with `tools/datpack.cpp`).
- **Art folders.** `pc/`, `pc_med/` and `pc_low/` (one per graphics quality
  setting) instead of `xbox/`. Each has Animals, Animations, Bosses, HUD,
  Inst, Intro, LevelPalettes, Menus.
- **Audio.** RIFF WAVE with format tag 0x0002 (MS-ADPCM): 466 mono, 150 stereo.
  Folders `audio/`, `audio/sfx/`, `newost/audio/`, `newost/audio/sfx/`
  (the `newost` set is the alternative soundtrack). `stb_vorbis.cpp` is
  also linked into the exe.
- **locdb.txt** sits next to the exe: 896 strings, 12 languages.
- **Shaders** are HLSL source in `resources/Shaders` (`psshaders.frags`,
  `vsshaders.frags`, `ShaderMacros.h`), compiled at startup with
  `D3DXCompileShader`.
- **Extra file types** not checked yet: `.rpl` (9, replays), `.dbtest` (1).
- **smbcheck result (2026-12-14):** every file parses except 4 levels:
  `1.smbl` (version 1), `boss6 - Copy.smbl` (corrupted), and
  `Bandage.chapterfix.smbl` / `Rapture.chapterfix.smbl` (not levels; to check).
  587/587 good levels have their SMB trailer decoded; 632 of 656 `.am` files
  decode fully (24 legacy header-only).

---


## .smbl: level

The engine reader is `Function_82215688` (Tommunism engine). The game-specific
trailer is read by a callback that the game registers at `DAT_827617cc =
LAB_8211df10`. That function is not decompiled in the export.

```
u32  magic         "10LT" (TL01) or "20LT" (TL02), read as LE u32 0x544C3031/2
                   absent in very old files: then this dword is the version
u32  version       only if magic is present (4..7 in shipped data)
u8   flag          0xFF
char palette[256]  "forest.lp" + NUL + leftover junk
u32  hdrA, hdrB
u16  width, height (tiles)
8 x { f32 rgba[4]; f32 value; }     per-layer params
u32  runCount[3]
3 tile layers, RLE: runCount[L] x u32 { len = v >> 22; value = v & 0x3FFFFF }
                    the runs must fill exactly width*height cells
u32  objCount[8]
objects, per list: f32 pos[3]; f32 scale[2]; u32 u2C; u16 id10;
                   (TL01/TL02 only) u32 u34; u32 u38; f32 f3C[2]; f32 f44[2];
f32  boundsMin[2], boundsMax[2]
--- SMB trailer (game callback, receives `version`) ---
u8   lightCount
lightCount x { f32 pos[3]; f32 rgb[3]; f32 unk; f32 radius; f32 unk; u32 flags; }  (40 B, point lights, see below)
u8   flag (1)
f32  startPos[3]   Meat Boy spawn point (x, y); z = camera distance (zoom), e.g. -400 in 1-1
...  version-dependent lists, not yet mapped:
       v4: nothing more
       v5/v6: u32 unk; u32 n; n x { u32 type; f32 x; f32 y; }
       v7: u32 unk; u32 n; n x 28-byte records { u32 type; f32 x, y, z(0), -550, f, f }
            followed by further lists (moving saws / paths)
"TEND"             footer on TL02 files (written as the u32 0x54454E44)
```

The runtime offsets (`u2C`, `id10`, ...) are the field offsets in the 360
object struct (0x50 bytes per object). That makes them easy to match against
the game code that uses them.

### Level geometry and rendering (verified by rendering 1-1)

- **World space** is y-up and a tile is **20 world units**. The tile map is centred on the origin, and **row 0 is the bottom row**. 1-1's stored spawn point (−230, −170) is exactly the centre of the first air cell above the floor.
- **Tile value:**
  - bits 0–7: tile index, **1-based** (cell = index − 1 in the palette's tile texture, a square grid of `numtiles` cells, 10 × 10 of 60 px in every palette; 0 = empty). The `.lp`'s `tilesize` is parsed but never used by the PC game (factory and rapture say 50 but use 60 px cells too)
  - bits 8–11: group (index 0 plus a group marks special/switch tiles in the 360 code)
  - bits 12–13: rotation (1 = +90° counter-clockwise, 2 = 180°, 3 = −90°), from the 360 code: `*(u16*)(tile+2) >> 12 & 3`
  - bit 14 / bit 15: flip X / flip Y, applied before the rotation (world = T·R·S)
  - bits 16–17: texture rotation, 90° steps counter-clockwise, applied to the art inside the tile before the flips and the tile rotation (the geometry, including slope triangles, ignores it). 1-1 uses 2 on most of its ground tiles and grass tufts; most other levels leave it 0. Found by matching tile edges across levels; the 360 editor cycles this field with its own button.
  - bits 18–19: shape. 0 = full square; 2 = 45° half tile (solid half up and to the left at rotation 0; drawn as the triangle TL, TR, BL); 3 = same triangle without collision; 1 = half-height tile (the top half is solid at rotation 0, then flipped and rotated like the art; collides as a half-tile rectangle). 1-1's right-hand ledge is a row of these at rotation 2, so only its bottom half shows
  - bits 22–31: filled in at runtime
- **Tile atlas cells:** each 60 px cell holds 50 px of tile art plus a 5 px bleed margin on every side; only the inner 50 px are mapped onto the 20-unit tile. Mapping the whole cell makes every tile look shrunk and shows dark seams between backdrop tiles (fitted to a PC screenshot of 1-1: 5 texels beat 4.5 and 5.5).
- **Layer order**, back to front: list 2 without depth (background picture) → every object with a depth (`pos[2] > 0`: parallax strips, clouds), farthest first → list 1 (fogged rocks) → tile layer 1 (dark backdrop) → list 3 (dark rocks) → list 0 (trees, small rocks) → list 4 → *player* → lights → **tile layer 0** (main) → list 5 → tile layer 2 → lists 7, 6. 60 levels (2-1, 3-1, …) have no background object; the PC game still shows the palette background there, so the rewrite draws it with param 2's tint. Checked against the 360's 1-1: the fogged rocks peek out from behind the backdrop, the dark rocks and pines stand in front of it. (The lists' memory order in the 360 level struct is 2, 1, 0, 3, 4, 5, 7, 6.)
- **Object fields:** `u2C` is the rotation in radians (as float bits); `pos[2]` is the depth for parallax and clouds.
- **Object id:**
  - bits 0–9: index
  - bit 10 / bit 11: flip X / flip Y
  - bits 12–15: source. 0 is a setpiece from the palette's `setpieces` atlas, scaled by `scale/100`; index 512 there is the `background` picture (drawn full-screen) and 256+k is the k-th `paralax` image. 1 is the palette's `animation` package (smoke, clouds). 3 is the `obstacles` package (saws, Bandage Girl `levelend1`, `signpost_xbox`, shooters and so on).
- **Art scale:** the setpiece atlas spans 200 world units across (2.56 px per unit for the 512 px forest atlas); at that size every upright tree and bush in 1-1 to 1-3 sits on the ground, 1–2 units deep. Width uses `scale[0]`, height `scale[1]` (percent). Parallax images (`paralax` k, object index 256+k) are 7.8125·`scale[0]` world units per texel (a 256 px strip is 2000·scale wide), their edge at the object's x and centred on its y; they repeat sideways and their bottom row of texels continues down to the bottom of the view.
- **Depth:** objects with `pos[2] = z > 0` (parallax strips, distant clouds) sit behind the level plane and are seen by the game's perspective camera from the level's camera distance D (`startPos[2]`, 400 in 1-1): position = camera + (pos − camera)·k and size ·k with k = D / (D + z). Parallax size, anchor and depth were fitted to a PC screenshot of 1-1 (correlation 0.87 on background-only areas, with a sharp peak at the 7.8125 scale).
- **Layer tints:** the 8 `{rgba, value}` params tint object list N with param N: colour = lerp(texel, rgb, amount). amount = value for objects at depth 0, and 1 − (1 − value)·k² for deeper ones (1-1's strips at z 300–450 come out ~85% fogged, as on the 360). In 1-1, list 2 (background picture) gets full fog = flat sky colour, list 3 (big rocks) 40% dark; backdrop tile layer 1 uses param 3 too, main tile layer 0 param 4, foreground tile layer 2 param 6, and Meat Boy param 5. Obstacles (source 3: saws, needles, Bandage Girl) take their list's tint too (black needles in silhouette levels). The same params make the **silhouette** levels (every amount 1: 1-16x is black main tiles, Meat Boy and foreground, dark green backdrop and trees, light green sky; 2-3x purple on purple) and the **colour-corrected** ones (partial amounts: 2-1 pushes main tiles 30% and the sky 50% towards dark purple).
- **Camera** (PC `SuperMeatBoy.exe`, `FUN_00462a90`): a 45° perspective camera looking at the level plane from the distance in `startPos[2]` (1-1: 400, 1-2: 500, 2-1: 450; 500 if 0), so the screen shows 2·tan(22.5°)·distance units top to bottom (331.4 in 1-1). Each 60 Hz frame it moves 25% of the way to Meat Boy's position, then is clamped inside `bounds` (the 4 floats after the object lists); a range narrower than the view keeps it centred. The clamp always uses the view size at distance 500 (or the level's own distance when beyond 800), even for zoomed-in levels.
- **Hazards:** placed obstacles (source 3) whose clip is a saw (`saw*`, `movin*`, `spinner*`), fire/lava (`fire*`, `lava`, hell's `test2`), or sharp (`needles`, `needlefall`, the hospital's `Symbol 111` needle clusters, hell's `forest - river copy` and `blood`, salt `bigsalt`/`salt2x`/`salt3`/`saltfall`, `maggots`, `spikes`, `spikesjill`, `buttholekiller`). The PC game looks up its live entities (shooters, turrets, keys, portals, Bandage Girl...) by clip name; the rest are static art. Obstacle clip bounds are the **full** size (a saw is 81 x 82 units at scale 1). The rewrite tests Meat Boy's box against the clip's bitmaps at the current time (circles for saw blades, quads pulled in to 80% otherwise).
- **Blood trail** (PC `FUN_0046b760` paints, `FUN_0046bbf0` draws): every main-layer tile has 4 side slots. When the character touches an exposed side (or a death drop lands in it) and the slot is empty, it gets the character's blood clip (char data +0x560 = effect slot 7; Meat Boy's is `splat`) with a start time. The clip is drawn at the side's midpoint, rotated so its drips point into the tile (top 0, bottom π, right −π/2, left +π/2), scale 1.2; on a 45° slope at the tile centre, ±π/4, scale 1.5. It plays once and holds its last frame.
- **Death burst** (`FUN_004d92f0` / `FUN_004d9420`): 100 drops, vx ∈ [−200, 200], vy ∈ [−100, 500], half-size 1–2.49 (up to 10 of 2.5–3), position p0 + v·t − (0, 550·t²) on a shared clock for up to 5 s; a drop inside a solid tile stops and paints the side it entered. The character also plays `death ani 1`.
- **Character effects** (`FUN_004e07b0`): 9 slots from a name table starting at `land splat` (char data +0x544), offsets {x, y, scale} per slot in the `.props` (the 27 words before the last 5). Slots spawned by the code: 0 landing, 1 jump, 2 wall contact, 3 wall jump, 5/6 running every `.props[n−5]`/`[n−3]` seconds (walk/run button), 7 the trail smear. The slot-to-clip names other than 0 and 7 are inferred from triggers and offsets.
- **Lights:** the trailer's point lights (1-1 has one: (127, 291), grey 0.12, radius 540; later levels have up to 6, often coloured). Each adds colour · (1 − distance/radius) (linear falloff) to everything drawn *behind* tile layer 0: sky, parallax, backdrop tiles, scenery. Solid main-layer tiles (shapes 0–2) cast hard shadows. Tile layer 0 itself and the foreground aren't lit; Meat Boy is (he's drawn before the lights). Checked against a PC screenshot of 1-1: the shadow edge on the backdrop under Bandage Girl's platform is the ray from the light through the platform's corner, the step across it is ~7/255 (matches 0.12 · falloff), and the ground and wall tiles next to it match the unlit colours. The second f32 after the colour (`unk1`, 6–480) changes between level variants with identical lights and isn't used; `flags` is 1 in every shipped light. The rewrite draws the lights with the stencil buffer: per light, shadow quads (main-layer edges facing away from the light, pushed past the radius) mark the stencil, then a radial-falloff quad is added where they didn't.
- **Bloom:** none. An earlier fit added a soft glow to match the bright sky in a 1-1 screenshot, but that brightness is the level's light; with the light drawn, no bloom matches best. The PS3 renderer keeps its bloom code, off by default.
- **Still approximate:** the depth/fog formulas (fitted to one screenshot), whether list 4 and the objects behind the main tiles really take light, and shape 3 (the PC version shows a small notch at the top of 1-1's left backdrop slope that the cut triangle doesn't reproduce).

Tommy Refenes wrote some sort of workflow that converted the Flash animation and images that Edmund McMillen
made to a bitmap format Tommy's engine could read. Below are the findings of this format

## .tp: texture package

```
u32 count
count x { u32 offset; u32 size; u8 pad[9]; }    17 bytes, pad is junk
PNG files at the absolute offsets
```

## _coords.itx: sprite atlas

An optional `"10XI"` magic (menus, intros), then 20-byte records:
`f32 u, v, w, h, rotation` (UV units; rotation is 0 or pi/2 for packer-rotated sprites).

### More than one sheet (this project's extension)

An animation package can spread its sprites over several images of its `.tp`:
image `i` is sheet `i`. The `.itx` then has, after the plain records:

```
M x { u32 rect; u32 sheet; f32 u, v, w, h, rotation; }     28 bytes each
{ "SHX1"; u32 sheetCount; u32 M; u32 extSize = M*28 + 16 }  the last 16 bytes
```

Each entry replaces plain record `rect` and puts it on `sheet` (1 or more);
records without an entry are on sheet 0. The file counts as extended only if
the footer is there, `extSize` is right and fits, the bytes before the
extension are whole records, and every entry has `rect` below the record count
and `1 <= sheet < sheetCount`. Anything else is read as a plain file. A sprite
whose sheet has no image is not drawn.

The original game still loads such a package. It only uses image 0, and shows
what the plain record points at: a transparent square, so the sprite is
invisible there.

## .am: animation package (fully decoded)

These are Flash-style timelines. 185 of the 193 files parse exactly to the
end of the file, and the decode is checked by rendering Meat Boy's run, idle,
jump, wall-slide and saw-death animations correctly. The other 8 are an older
headerless format that no data file references: `dumbmeatboy`,
`meatboyanim1/2`, `Forest_tile_set(backup)`, `intro_animation1`, `newfinal2`
and `retrosetob`. For those, only the header and names load.

```
char magic[4]   "101F" | "001F" | (absent in legacy files)
u16  namesSize
u16  animCount
f32  fps        30 (12, 20, 60 also seen)
u32  textCount  "101F" only
char names[namesSize]   animCount anim names, then textCount text-field names

animCount x Anim {
  u32 flags                 layerCount = flags >> 1, loop = flags & 1
  f32 width, height         bounds
  u32 keyCount[layerCount]  may be 0
  Key keys[...]             layer by layer
}
Key {
  u32 tween                 1 = interpolate to the next key
  u32 elementCount
  f32 duration              seconds
  s32 sound[3]              sound-table index, -1 = none (all 3 equal in practice)
  Element elements[elementCount]
}
Element (56 bytes) {
  u32 symbol
  f32 x, y                  y-up world units
  f32 scaleX, scaleY
  f32 skewX, skewY          radians (equal = plain rotation)
  f32 pivotX, pivotY        ~0, unverified
  s16 rgba[4] x {offset -255..255, percent -100..100}   Flash colour transform
  u32 flags                 0/1/2
}
u32 symbolCount; symbolCount x { u32 id; f32 width, height }
     id = index<<1 | 1 for anims/text, index<<1 for bitmaps; width/height =
     bitmap HALF-extents in world units (full quad = 2x); unused bitmaps may be missing
u32 soundCount; NUL-terminated sound names
```

**Symbol space:** `[0, animCount)` is a nested animation;
`[animCount, animCount+textCount)` is a text field (`*_l_ftex`, `*_c_ftex`,
`*_r_ftex`, probably left/centre/right aligned); anything above that is a
bitmap, at index `symbol - animCount - textCount` in `_coords.itx`.

**Drawing:** a bitmap is a quad of twice its symbol-table size, centred on its local
origin. The element matrix is `[sx·cos(ky), -sy·sin(kx), x; sx·sin(ky), sy·cos(kx), y]`.
Layers draw in file order: the first layer is the bottom (Meat Boy's limbs are in layer 0, behind the body). A packer-rotated atlas
entry is turned back 90° counter-clockwise.

**Exporter quirk:** 3 keys (in `replaysave.am` and `sf2intro.am`) claim more
elements than are stored, because instances of deleted symbols were skipped.
The loader validates each element and stops reading that key's elements when
the data doesn't look like one.

## .props: character tuning

`u32 version` (6: 91 words, 4: 72 words), then 32-bit words (mostly floats).
Fields, numbered after the version word, from the PC version's `MeatBoyCharactor` loader and update in `SuperMeatBoy.exe` (Ghidra export: loader `FUN_004dee80`, update `FUN_004e3000`, jump `FUN_004e16a0`, wall jump `FUN_004e47c0`):

| word | Meat Boy | meaning |
|---|---|---|
| 0 | 13 | run speed factor: top speed ×30 (390), acceleration ×60 per second (780) |
| 1 | 8 | walk speed factor (240, 480) |
| 2 | 300 | jump speed |
| 3 | 350 | wall jump upward speed |
| 4 | 300 | wall jump sideways push (added, then the top speed limit applies) |
| 5 | 0.4 | wall friction: on a wall, gravity × (1 − this) |
| 6 | 0 | velocity damping in the physics step |
| 7 | −550 | gravity, rising and falling |
| 8 | 1 | copied to two body scale fields |
| 9, 10 | 6, 6 | collision probe sizes |
| … | | 16 × 2 and 23 × 3 floats (animation offsets) |
| n−5 | 0.09 | seconds between dust puffs walking |
| n−4 | 0.1 | unknown |
| n−3 | 0.07 | seconds between dust puffs running |
| n−2 | 0.4 | top speed factor on some slopes (0.65 in older files) |
| n−1 | 2 | acceleration multiplier when pushing against the current motion |

Movement rules from the same update: the top speed limit applies on the ground and in the air every frame; on the ground with no direction held Meat Boy stops dead; releasing jump zeroes the upward speed once he is a tile (20 units) above his take-off point; on a wall, a direction only counts after it has been held 250 ms. There is no terminal fall speed (the physics step only applies word 6's damping, 0 for Meat Boy). Not found in that function: the run-button wall grip, air drift with no direction, jump grace times.

## Text configs: .lp, .chapter, charmenu.cfg

```
block
{
    key = "string";
    key = 12.5;
}
```

- `.chapter`: a `chapter` header block (music, intro, boss) followed by level blocks: `normlevel`, `altlevel`, `bosslevel`, and `warp1level` to `warp5level`. Each level block has `file`, `name`, `par` and `id`. The `warp` blocks hold no level file.
- `.lp`: one section per category (`tiles`, `background`, `setpieces`, `animation`, `obstacles`, `transition`, `paralax`, `Pickup`), each pointing to a `texturepackage`/`packageindex`, `textureindex` (.itx) or `animationpackage` (.am).

## .fnt: fonts

Standard AngelCode BMFont binary v3. The pages are `*_0.png`.

## locdb.txt: localisation

UTF-16 BE on Xbox 360 (BOM FE FF), tab-separated: `ref`, then English, Japanese, German, French, Spanish, Italian, Korean, Tchinese, Portuguese, Schinese, Polish, Russian.

## Audio: gamedata/audio/*.wav

RIFF WAVE with format tag 0x0166 (**XMA2**), plus a `seek` chunk. The XMA2
headers carry no loop points; the music loops the whole file. The PS3 cannot
decode XMA2, so `tools/convert_audio.py` converts the files to PCM with ffmpeg.

## Shaders: resources/Shaders

These are HLSL fragments for the 360's D3D fragment linker (`.frags`, `.vsh`,
`.psh`). The PS3 needs them rewritten as Cg vertex/fragment programs, compiled
with `cgcomp`. The game is 2D sprites, so a handful of programs should cover it.

## gamedata.dat (read directly by `DatArchive`)

The layout matches the smb_unpck tool. All 1555 files are byte-identical to
the loose `gamedata` folder.

```
u32 dirCount (14);  dirCount x { s32 index; s32 firstFile }
u32 fileCount (1555); fileCount x { u32 offset; u32 size; u32 dir }   absolute offsets
u32 dirNamesSize, fileNamesSize
NUL-separated dir names ("audio", "xbox/Menus", ...), then full file paths ("Levels/1-1.smbl")
file data
```

The VFS searches loose files first, then the archive, so converted PS3 audio
and mods can override archive files.

## Button prompt clips (.am)

The game picks the frame of the clips `buttona`, `buttonb`, `buttony`,
`buttonax` and `dwbutton` in the menus and HUD by the pad in use
(`SetButtonIcons`, `src/game/SMBMenu.cpp`). One frame of the clip each:

| Clip | Frames |
|---|---|
| original (up to 3) | keyboard, Xbox, numbered pad (unused here) |
| accept / cancel, 11 | keyboard, Xbox 360, Xbox One, PS3/PS4, PS Vita, PS5, PS3/PS4 reversed, PS Vita reversed, PS5 reversed, Switch, Wii U |
| others, 8 | keyboard, Xbox 360, Xbox One, PS3/PS4, PS Vita, PS5, Switch, Wii U |

"Reversed" is for the setting that makes O accept and X cancel for Japanese players. An original
clip shows its Xbox picture for every pad. Vita, Switch and Wii U frames are
never shown since I don't plan on doing those ports yet

The controls help in `Menus/titlepopup` works the same way with the frames of
its clip `page3`, but PS3 and PS4 have a frame each (`ControlsFrame` in
`src/game/SMBMenu.cpp`). The 9 frames: keyboard, Xbox 360, Xbox One, PS3, PS4,
PS Vita, PS5, Switch, Wii U. The original
`page3` is one picture, two frames long: it stays the keyboard's page, and pads
show `page2`. A longer `page3` is used for every device. A layer is only drawn
as far as its keys reach, so the background layers have to cover all frames.

The tips in the first three levels are whole packages (`SMBInstructions`):
`Inst/inst` for the keyboard and `Inst/instxbox` for pads. `Inst/instxboxone`,
`Inst/instps3`, `Inst/instps4` and `Inst/instps5` (not in the original) are used
for those pads if their `.am`, `.tp` and `_coords.itx` are all there. They need
the clip names of `instxbox`.
