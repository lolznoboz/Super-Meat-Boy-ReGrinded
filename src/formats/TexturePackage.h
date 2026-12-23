// .tp texture package and _coords.itx sprite atlas.
//
// .tp layout (little-endian):
//   u32 count
//   count x { u32 offset; u32 size; u8 pad[9]; }   // 17 bytes, pad is junk
//   PNG files at the given absolute offsets
//
// .itx layout: optional "10XI" magic (menus/intros), then an array of
// 20-byte sprite rects:
//   { f32 u, v, w, h; f32 rotation; }   // UV units (0..1), rotation is 0 or
//                                        // pi/2 when the packer rotated it
// An animation package with two or more sheets adds (not in the original,
// which reads such a file as a longer plain one):
//   M x { u32 rect; u32 sheet; f32 u, v, w, h, rotation; }   replaces rects[rect]
//   { "SHX1"; u32 sheetCount; u32 M; u32 extSize = M * 28 + 16; }   last 16 bytes
// Sheet i is image i of the .tp.
#pragma once

#include "../core/Types.h"
#include <string>
#include <vector>

namespace smb {

struct TextureEntry
{
    u32 offset;
    u32 size;
    u8  pad[9];
    // From the PNG IHDR (0 if not a PNG):
    u32 width, height;
    u8  bitDepth, colorType;
};

struct TexturePackage
{
    std::vector<u8> blob;                 // whole file
    std::vector<TextureEntry> entries;

    const u8* imageData(size_t i) const { return &blob[entries[i].offset]; }
    size_t    imageSize(size_t i) const { return entries[i].size; }
};

bool loadTexturePackage(const std::vector<u8>& data, TexturePackage& out, std::string* error = NULL);

struct AtlasRect
{
    f32 u, v, w, h;
    f32 rotation;    // radians
    bool rotated() const { return rotation > 0.7853982f; }
};

struct AtlasFile
{
    bool packed;                      // starts with "10XI"
    u32  sheetCount;                  // 1 for a plain atlas
    std::vector<AtlasRect> rects;
    std::vector<u32> sheets;          // the sheet of each rect
};

// Reads an atlas as the game does: a plain file is as many whole rects as
// fit, any bytes left over ignored. A file is extended only if every field
// of the extension is valid.
void readTextureAtlas(const void* data, size_t size, AtlasFile& out);

// The same, but fails on a file with bytes left over.
bool loadTextureAtlas(const std::vector<u8>& data, std::vector<AtlasRect>& out, std::string* error = NULL);

} // namespace smb
