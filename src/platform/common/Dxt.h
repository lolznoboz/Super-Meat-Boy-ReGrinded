// Makes DXT1 and DXT5 textures (four and eight bits a pixel) of pictures.
#pragma once

#include <stdint.h>
#include <vector>

namespace Platform {

// `rgba` is width x height; DXT5 if `alpha`, else DXT1. Rows of blocks
// follow each other without gaps; blocks over the edge repeat it.
void Dxt_Encode(const uint8_t* rgba, uint32_t width, uint32_t height, bool alpha, std::vector<uint8_t>* out);

} // namespace Platform
