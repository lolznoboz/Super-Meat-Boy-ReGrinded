// Makes DXT1 and DXT5 textures (four and eight bits a pixel) of pictures.
#pragma once

#include <stdint.h>
#include <vector>

namespace Platform {

// `rgba` is width x height; DXT5 if `alpha`, else DXT1. Rows of blocks
// follow each other without gaps; blocks over the edge repeat it.
void Dxt_Encode(const uint8_t* rgba, uint32_t width, uint32_t height, bool alpha, std::vector<uint8_t>* out);
// The other way round.
void Dxt_Decode(const uint8_t* blocks, uint32_t width, uint32_t height, bool alpha, std::vector<uint8_t>* rgba);
// From which row down to its last a picture is solid: no pixel has an alpha
// below SOLID_ALPHA (its height if there are no such rows). `opaque`: they all
// have 255.
enum { SOLID_ALPHA = 220 };
uint32_t Dxt_SolidFrom(const uint8_t* blocks, uint32_t width, uint32_t height, bool alpha, bool* opaque);
uint32_t Rgba_SolidFrom(const uint8_t* rgba, uint32_t width, uint32_t height, bool* opaque);
// Which squares of 4 x 4 pixels have an alpha of 255 all over, row by row.
void Dxt_OpaqueBlocks(const uint8_t* blocks, uint32_t width, uint32_t height, bool alpha, std::vector<bool>* opaque);
void Rgba_OpaqueBlocks(const uint8_t* rgba, uint32_t width, uint32_t height, std::vector<bool>* opaque);

} // namespace Platform
