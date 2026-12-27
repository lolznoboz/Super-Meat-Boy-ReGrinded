#include "platform/common/Lz.h"

#include <string.h>

namespace Platform {

// A length of 15 goes on in the bytes that follow, until one is not 255.
static bool More(const uint8_t*& in, const uint8_t* end, size_t* length)
{
    if (*length != 15)
        return true;
    uint8_t b;
    do {
        if (in == end)
            return false;
        b = *in++;
        *length += b;
    } while (b == 255);
    return true;
}

bool Lz_Unpack(const uint8_t* in, size_t size, uint8_t* out, size_t outSize)
{
    const uint8_t* const end = in + size;
    uint8_t* const start = out;
    uint8_t* const outEnd = out + outSize;
    while (in < end) {
        const uint8_t token = *in++;
        size_t length = token >> 4;
        if (!More(in, end, &length) || length > (size_t)(end - in) || length > (size_t)(outEnd - out))
            return false;
        memcpy(out, in, length);
        in += length;
        out += length;
        if (in == end)
            break;   // the last piece has no copy
        if (end - in < 2)
            return false;
        const size_t back = in[0] | (size_t)in[1] << 8;
        in += 2;
        length = token & 15;
        if (!More(in, end, &length))
            return false;
        length += 4;
        if (!back || back > (size_t)(out - start) || length > (size_t)(outEnd - out))
            return false;
        const uint8_t* from = out - back;
        if (back >= length) {
            memcpy(out, from, length);
            out += length;
        } else if (back >= 8) {
            for (; length >= 8; length -= 8, out += 8, from += 8)
                memcpy(out, from, 8);
            while (length--)
                *out++ = *from++;
        } else {
            while (length--)
                *out++ = *from++;
        }
    }
    return out == outEnd;
}

} // namespace Platform
