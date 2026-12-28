#include "platform/common/TexturePack.h"

#include <string.h>

namespace Platform {

uint64_t TexturePack_Key(const uint8_t* png, size_t size)
{
    static const uint8_t kMagic[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    if (size < 8 || memcmp(png, kMagic, 8) != 0)
        return 0;
    uint64_t hash = 0xcbf29ce484222325ull;   // FNV-1a
    size_t at = 8;
    while (at + 12 <= size) {
        const uint32_t length = (uint32_t)png[at] << 24 | (uint32_t)png[at + 1] << 16 | (uint32_t)png[at + 2] << 8 | png[at + 3];
        if (length > size - at - 12)
            return 0;
        const uint8_t* parts[2] = { png + at, png + at + 8 + length };   // length and name; checksum
        for (int i = 0; i < 12; ++i)
            hash = (hash ^ (i < 8 ? parts[0][i] : parts[1][i - 8])) * 0x100000001b3ull;
        if (memcmp(png + at + 4, "IEND", 4) == 0)
            return hash ? hash : 1;
        at += 12 + length;
    }
    return 0;
}

} // namespace Platform
