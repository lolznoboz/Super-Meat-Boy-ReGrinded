// .am animation package (characters, enemies, HUD, menus, cutscenes).
//
// Flash-style timelines exported by Team Meat's tool. Decoded from the data
// and verified by rendering (Meat Boy's run/idle/jump draw correctly) and by
// parsing 185/193 shipped files exactly to EOF. The other 8 are an older
// headerless format that no data file references.
//
// Header (little-endian):
//   char magic[4]       "101F" | "001F" | absent (legacy)
//   u16  namesSize
//   u16  animCount
//   f32  fps            30 in most files
//   u32  textCount      "101F" only
//   char names[namesSize]   animCount anim names, then textCount text-field names
//
// Body: animCount animations, then the symbol table, then sounds:
//   Anim    { u32 flags;            // layerCount = flags >> 1, loop = flags & 1
//             f32 width, height;    // bounds
//             u32 keyCount[layerCount];
//             Key keys[sum(keyCount)]; }        // layer-major order
//   Key     { u32 tween;            // 1 = interpolate elements to the next key
//             u32 elementCount;
//             f32 duration;         // seconds
//             s32 sound[3];         // index into the sound table, -1 = none
//             Element elements[elementCount]; }
//   Element { u32 symbol;           // see "symbol space" below
//             f32 x, y;             // y-up world units
//             f32 scaleX, scaleY;
//             f32 skewX, skewY;     // radians; equal values = rotation
//             f32 pivotX, pivotY;   // ~0 in practice (unverified)
//             s16 color[8];         // r,g,b,a pairs of {offset -255..255, percent -100..100}
//             u32 flags; }          // 0, 1 or 2 (blend mode?)
//   u32 symbolCount; { u32 id; f32 width, height; } [symbolCount]
//                       // id = (index << 1) | 1 for anims/text, (index << 1) for bitmaps;
//                       // width/height = bitmap HALF-extents in world units
//                       // (meatboyanim idle1: doubled sizes span exactly the
//                       // anim bounds 16.95 x 13.85). Sorted by index; unused
//                       // bitmaps may be left out.
//   u32 soundCount; char soundNames[soundCount][] (NUL-terminated)
//
// Symbol space (Element::symbol and the symbol table index):
//   [0, animCount)                        nested animation
//   [animCount, animCount + textCount)    text field (names like "title_l_ftex")
//   [animCount + textCount, ...)          bitmap; subtract the base to index _coords.itx
//
// Exporter quirk: a few keys claim more elements than are stored (the
// exporter skipped instances of deleted symbols). The loader validates each
// element and stops reading a key's elements when the data is not an
// element; `missingElements` counts these. The original game must cope the
// same way since these files ship (replaysave.am, sf2intro.am).
#pragma once

#include "../core/Types.h"
#include <string>
#include <vector>

namespace smb {

struct AnimColor
{
    s16 offset[4];      // r, g, b, a  (-255..255)
    s16 percent[4];     // r, g, b, a  (-100..100)
};

struct AnimElement
{
    u32 symbol;
    f32 x, y;
    f32 scaleX, scaleY;
    f32 skewX, skewY;
    f32 pivotX, pivotY;
    AnimColor color;
    u32 flags;
};

struct AnimKey
{
    u32 tween;
    u32 declaredElements;     // as stored; may exceed elements.size()
    f32 duration;
    s32 sound[3];
    std::vector<AnimElement> elements;
};

struct AnimLayer
{
    std::vector<AnimKey> keys;
    f32 totalDuration;
};

struct Anim
{
    std::string name;
    u32 flags;
    f32 width, height;
    std::vector<AnimLayer> layers;   // file order; layer 0 is the bottom (drawn first)
    bool loops() const { return (flags & 1) != 0; }
    f32 duration() const;            // longest layer
};

struct AnimSymbol
{
    u32 id;
    f32 width, height;   // half-extents as stored; full size is 2x
};

struct AnimPackage
{
    char magic[5];
    u32  formatVersion;     // 2 = "101F", 1 = "001F", 0 = legacy (no magic)
    u32  animCount;
    u32  textCount;
    f32  fps;
    std::vector<std::string> names;  // animCount anims, then textCount text fields
    bool bodyDecoded;                // false for legacy files (header + names only)
    std::vector<Anim> anims;
    std::vector<AnimSymbol> symbols;
    std::vector<std::string> sounds;
    u32  missingElements;

    int  findAnim(const std::string& name) const;

    enum SymbolKind { SYM_ANIM, SYM_TEXT, SYM_BITMAP };
    SymbolKind symbolKind(u32 symbol) const;
    // Size info for a symbol (bitmaps: size in world units). NULL if the
    // table has no entry (it lists only symbols the file uses).
    const AnimSymbol* symbolInfo(u32 symbol) const;
    u32  bitmapIndex(u32 symbol) const { return symbol - animCount - textCount; }
    const std::string& textName(u32 symbol) const { return names[symbol]; }
};

bool loadAnimPackage(const std::vector<u8>& data, AnimPackage& out, std::string* error = NULL);

} // namespace smb
