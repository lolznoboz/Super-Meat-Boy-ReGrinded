// Reads PNG images, the only kind the game has.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Platform {

// Decodes `data` into rows of R, G, B, A bytes from the top down. False if
// it is not a PNG image or a broken one.
bool Png_Decode(const uint8_t* data, size_t size, uint32_t* width, uint32_t* height, std::vector<uint8_t>* rgba);

} // namespace Platform
