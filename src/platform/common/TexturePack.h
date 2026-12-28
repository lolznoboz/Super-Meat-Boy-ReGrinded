// textures.dat (or ps3textures.dat, its first name): the game's pictures made
// ready for the video card by tools/ps3textures.cpp. To read PNG pictures and
// pack them as DXT takes the PS3 most of a level's loading time, and a PS4 a
// second for the largest; a computer needs much less video memory with it. The
// file is not needed: a picture that is not in it is made from its PNG.
//
// All numbers are big-endian:
//   char magic[4] = "SMT1"; u32 count;
//   count x { u32 keyHigh, keyLow; u16 width, height; u32 format; u32 offset, size, unpacked; }
//     in the order of their keys
//   the pictures, each packed with LZ4
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Platform {

enum TexturePackFormat { TEXPACK_ARGB = 0, TEXPACK_DXT1 = 1, TEXPACK_DXT5 = 5 };
enum { TEXPACK_ENTRY = 28 };

// What a PNG picture is found by: a hash of its chunks' checksums. 0 if it
// is none.
uint64_t TexturePack_Key(const uint8_t* png, size_t size);

// True if there is such a file, with pictures in it.
bool TexturePack_Exists();

// The size and format of the picture of `png`. False if there is no such file,
// or not that picture in it.
bool TexturePack_Find(const uint8_t* png, size_t size, uint32_t* width, uint32_t* height, TexturePackFormat* format);

// Finds and unpacks the picture of `png`. False if there is no such file, or
// not that picture in it. ARGB pictures are the bytes A, R, G, B.
bool TexturePack_Load(const uint8_t* png, size_t size, uint32_t* width, uint32_t* height, TexturePackFormat* format,
                      std::vector<uint8_t>* pixels);

} // namespace Platform
