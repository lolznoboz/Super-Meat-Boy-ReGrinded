// The block format of LZ4 (https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Platform {

// Unpacks `data` into the `outSize` bytes of `out`. False if it doesn't come
// to exactly that many.
bool Lz_Unpack(const uint8_t* data, size_t size, uint8_t* out, size_t outSize);

} // namespace Platform
