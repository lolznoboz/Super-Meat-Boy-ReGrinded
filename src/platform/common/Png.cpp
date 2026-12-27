#include "platform/common/Png.h"

#include <stdlib.h>
#include <string.h>

namespace Platform {

namespace {

uint32_t U32BE(const uint8_t* p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// ---- Inflate (RFC 1951) ----

struct Huffman
{
    enum { FAST_BITS = 10 };
    uint16_t fast[1 << FAST_BITS];     // the symbol of each code this short
    uint8_t  fastLength[1 << FAST_BITS];   // 0 = a longer code
    uint16_t count[16];
    uint16_t symbols[288];

    // Makes the table of `n` code lengths.
    bool Build(const uint8_t* lengths, int n)
    {
        memset(count, 0, sizeof(count));
        for (int i = 0; i < n; ++i)
            ++count[lengths[i]];
        count[0] = 0;
        int left = 1;
        for (int len = 1; len < 16; ++len) {
            left = left * 2 - count[len];
            if (left < 0)
                return false;
        }
        uint16_t offsets[16] = {}, codes[16] = {};
        for (int len = 1; len < 15; ++len) {
            offsets[len + 1] = (uint16_t)(offsets[len] + count[len]);
            codes[len + 1] = (uint16_t)((codes[len] + count[len]) << 1);
        }
        memset(fastLength, 0, sizeof(fastLength));
        for (int i = 0; i < n; ++i) {
            const int len = lengths[i];
            if (!len)
                continue;
            symbols[offsets[len]++] = (uint16_t)i;
            uint32_t code = codes[len]++;
            if (len > FAST_BITS)
                continue;
            uint32_t reversed = 0;
            for (int b = 0; b < len; ++b)
                reversed |= ((code >> b) & 1) << (len - 1 - b);
            for (uint32_t at = reversed; at < (1u << FAST_BITS); at += 1u << len) {
                fast[at] = (uint16_t)i;
                fastLength[at] = (uint8_t)len;
            }
        }
        return true;
    }
};

struct Inflater
{
    const uint8_t* in;
    const uint8_t* end;
    uint8_t*       out;
    size_t         size;       // of out
    size_t         at = 0;     // in out
    uint64_t       bits = 0;
    int            numBits = 0;
    int            past = 0;   // bytes asked for after the end

    void Fill()
    {
        while (numBits <= 56) {
            uint64_t next = 0;
            if (in < end)
                next = *in++;
            else
                ++past;
            bits |= next << numBits;
            numBits += 8;
        }
    }
    uint32_t Take(int n)   // up to 16
    {
        if (numBits < n)
            Fill();
        uint32_t v = (uint32_t)(bits & ((1u << n) - 1));
        bits >>= n;
        numBits -= n;
        return v;
    }
    int Symbol(const Huffman& h)
    {
        if (numBits < 16)
            Fill();
        const uint32_t peek = (uint32_t)bits & ((1u << Huffman::FAST_BITS) - 1);
        if (int len = h.fastLength[peek]) {
            bits >>= len;
            numBits -= len;
            return h.fast[peek];
        }
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= (int)(bits & 1);
            bits >>= 1;
            --numBits;
            const int count = h.count[len];
            if (code - count < first)
                return h.symbols[index + (code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

    bool Codes(const Huffman& literals, const Huffman& distances)
    {
        static const uint16_t kLengths[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
                                               67, 83, 99, 115, 131, 163, 195, 227, 258 };
        static const uint8_t kLengthBits[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
                                                 4, 4, 4, 4, 5, 5, 5, 5, 0 };
        static const uint16_t kDistances[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
                                                 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
        static const uint8_t kDistanceBits[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7,
                                                   8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
        for (;;) {
            int symbol = Symbol(literals);
            if (symbol < 0 || past > 16)
                return false;
            if (symbol < 256) {
                if (at >= size)
                    return false;
                out[at++] = (uint8_t)symbol;
                continue;
            }
            if (symbol == 256)
                return true;
            symbol -= 257;
            if (symbol >= 29)
                return false;
            size_t length = kLengths[symbol] + Take(kLengthBits[symbol]);
            int code = Symbol(distances);
            if (code < 0 || code >= 30)
                return false;
            size_t distance = kDistances[code] + Take(kDistanceBits[code]);
            if (distance > at || length > size - at)
                return false;
            uint8_t* to = out + at;
            const uint8_t* from = to - distance;
            at += length;
            if (distance >= length)
                memcpy(to, from, length);
            else
                while (length--)
                    *to++ = *from++;
        }
    }

    bool Stored()
    {
        // Whole bytes from here on: those read ahead go back.
        Take(numBits & 7);
        while (numBits >= 8 && past > 0) {
            numBits -= 8;
            --past;
        }
        in -= numBits / 8;
        bits = 0;
        numBits = 0;
        if (end - in < 4)
            return false;
        const uint32_t length = in[0] | in[1] << 8;
        in += 4;
        if ((size_t)(end - in) < length || length > size - at)
            return false;
        memcpy(out + at, in, length);
        in += length;
        at += length;
        return true;
    }

    bool Run()
    {
        static const uint8_t kOrder[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
        Huffman literals, distances;
        for (;;) {
            const uint32_t last = Take(1), type = Take(2);
            uint8_t lengths[320] = {};
            if (type == 0) {
                if (!Stored())
                    return false;
            } else if (type == 1) {
                memset(lengths, 8, 144);
                memset(lengths + 144, 9, 112);
                memset(lengths + 256, 7, 24);
                memset(lengths + 280, 8, 8);
                memset(lengths + 288, 5, 30);
                if (!literals.Build(lengths, 288) || !distances.Build(lengths + 288, 30) || !Codes(literals, distances))
                    return false;
            } else if (type == 2) {
                const int numLiterals = (int)Take(5) + 257, numDistances = (int)Take(5) + 1, numCodes = (int)Take(4) + 4;
                for (int i = 0; i < numCodes; ++i)
                    lengths[kOrder[i]] = (uint8_t)Take(3);
                if (!literals.Build(lengths, 19))
                    return false;
                memset(lengths, 0, sizeof(lengths));
                for (int i = 0; i < numLiterals + numDistances;) {
                    int symbol = Symbol(literals), repeat = 1;
                    uint8_t value = 0;
                    if (symbol < 0)
                        return false;
                    if (symbol < 16) {
                        value = (uint8_t)symbol;
                    } else if (symbol == 16) {
                        if (i == 0)
                            return false;
                        value = lengths[i - 1];
                        repeat = 3 + (int)Take(2);
                    } else {
                        repeat = symbol == 17 ? 3 + (int)Take(3) : 11 + (int)Take(7);
                    }
                    if (i + repeat > numLiterals + numDistances)
                        return false;
                    while (repeat--)
                        lengths[i++] = value;
                }
                if (!literals.Build(lengths, numLiterals) || !distances.Build(lengths + numLiterals, numDistances) ||
                    !Codes(literals, distances))
                    return false;
            } else {
                return false;
            }
            if (last)
                return true;
        }
    }
};

// ---- PNG ----

// Undoes a row's filter. `bpp` is the bytes from a pixel to the next.
bool Unfilter(int filter, uint8_t* row, const uint8_t* above, size_t bytes, size_t bpp)
{
    switch (filter) {
    case 0:
        return true;
    case 1:
        for (size_t i = bpp; i < bytes; ++i)
            row[i] = (uint8_t)(row[i] + row[i - bpp]);
        return true;
    case 2:
        if (above)
            for (size_t i = 0; i < bytes; ++i)
                row[i] = (uint8_t)(row[i] + above[i]);
        return true;
    case 3:
        for (size_t i = 0; i < bytes; ++i) {
            const int left = i >= bpp ? row[i - bpp] : 0, up = above ? above[i] : 0;
            row[i] = (uint8_t)(row[i] + ((left + up) >> 1));
        }
        return true;
    case 4:
        for (size_t i = 0; i < bytes; ++i) {
            const int a = i >= bpp ? row[i - bpp] : 0, b = above ? above[i] : 0;
            const int c = i >= bpp && above ? above[i - bpp] : 0;
            const int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c);
            row[i] = (uint8_t)(row[i] + (pa <= pb && pa <= pc ? a : pb <= pc ? b : c));
        }
        return true;
    }
    return false;
}

} // namespace

bool Png_Decode(const uint8_t* data, size_t size, uint32_t* width, uint32_t* height, std::vector<uint8_t>* rgba)
{
    static const uint8_t kSignature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    if (size < 33 || memcmp(data, kSignature, 8) != 0)
        return false;
    uint32_t w = 0, h = 0;
    int depth = 0, type = -1;
    bool interlaced = false;
    uint8_t palette[256][4];
    memset(palette, 0xff, sizeof(palette));
    int key[3] = { -1, -1, -1 };   // the colour that is transparent
    std::vector<uint8_t> packed;
    for (size_t at = 8; at + 12 <= size;) {
        const uint32_t length = U32BE(data + at);
        const uint8_t* chunk = data + at + 8;
        if (length > size - at - 12)
            break;   // cut off: what is there may do
        if (memcmp(data + at + 4, "IHDR", 4) == 0 && length >= 13) {
            w = U32BE(chunk);
            h = U32BE(chunk + 4);
            depth = chunk[8];
            type = chunk[9];
            interlaced = chunk[12] != 0;
        } else if (memcmp(data + at + 4, "PLTE", 4) == 0) {
            for (uint32_t i = 0; i < length / 3 && i < 256; ++i)
                memcpy(palette[i], chunk + i * 3, 3);
        } else if (memcmp(data + at + 4, "tRNS", 4) == 0) {
            if (type == 3) {
                for (uint32_t i = 0; i < length && i < 256; ++i)
                    palette[i][3] = chunk[i];
            } else {
                for (uint32_t i = 0; i < length / 2 && i < 3; ++i)
                    key[i] = chunk[i * 2] << 8 | chunk[i * 2 + 1];
            }
        } else if (memcmp(data + at + 4, "IDAT", 4) == 0) {
            packed.insert(packed.end(), chunk, chunk + length);
        } else if (memcmp(data + at + 4, "IEND", 4) == 0) {
            break;
        }
        at += (size_t)length + 12;
    }

    int channels;
    switch (type) {
    case 0: case 3: channels = 1; break;
    case 2: channels = 3; break;
    case 4: channels = 2; break;
    case 6: channels = 4; break;
    default: return false;
    }
    const bool depthFine = depth == 8 || (type != 3 && depth == 16) ||
                           ((type == 0 || type == 3) && (depth == 1 || depth == 2 || depth == 4));
    if (!depthFine || w == 0 || h == 0 || w > 16384 || h > 16384 || packed.size() < 6)
        return false;

    // An interlaced image (Adam7) is seven small ones: every so manieth
    // pixel of every so manieth row.
    struct Pass
    {
        uint32_t x, y, stepX, stepY;
    };
    static const Pass kWhole[1] = { { 0, 0, 1, 1 } };
    static const Pass kAdam7[7] = { { 0, 0, 8, 8 }, { 4, 0, 8, 8 }, { 0, 4, 4, 8 }, { 2, 0, 4, 4 },
                                    { 0, 2, 2, 4 }, { 1, 0, 2, 2 }, { 0, 1, 1, 2 } };
    const Pass* passes = interlaced ? kAdam7 : kWhole;
    const int numPasses = interlaced ? 7 : 1;
    const auto passWidth = [w](const Pass& p) { return (w + p.stepX - 1 - p.x) / p.stepX; };
    const auto passHeight = [h](const Pass& p) { return (h + p.stepY - 1 - p.y) / p.stepY; };
    const auto rowSize = [=](uint32_t width) { return ((size_t)width * channels * depth + 7) / 8; };
    size_t rawSize = 0;
    for (int i = 0; i < numPasses; ++i)
        if (passWidth(passes[i]))
            rawSize += (rowSize(passWidth(passes[i])) + 1) * passHeight(passes[i]);
    const size_t bpp = channels * depth >= 8 ? (size_t)channels * depth / 8 : 1;
    std::vector<uint8_t> raw(rawSize);
    Inflater inflater;
    inflater.in = packed.data() + 2;   // after zlib's header
    inflater.end = packed.data() + packed.size();
    inflater.out = raw.data();
    inflater.size = raw.size();
    if (!inflater.Run() || inflater.at != raw.size())
        return false;
    std::vector<uint8_t>().swap(packed);

    rgba->resize((size_t)w * h * 4);
    const int step = depth == 16 ? 2 : 1;
    uint8_t* row = raw.data();
    for (int i = 0; i < numPasses; ++i) {
        const Pass& pass = passes[i];
        const uint32_t columns = passWidth(pass), rows = columns ? passHeight(pass) : 0;
        const size_t rowBytes = rowSize(columns);
        const uint8_t* above = nullptr;
        for (uint32_t y = 0; y < rows; ++y, row += rowBytes) {
            const int filter = *row++;
            if (!Unfilter(filter, row, above, rowBytes, bpp))
                return false;
            above = row;
            uint8_t* out = rgba->data() + ((size_t)(pass.y + y * pass.stepY) * w + pass.x) * 4;
            if (depth == 8 && type == 6 && !interlaced) {
                memcpy(out, row, rowBytes);
                continue;
            }
            for (uint32_t x = 0; x < columns; ++x, out += pass.stepX * 4) {
                int v[4];
                if (depth < 8) {
                    const int shift = 8 - depth - (int)(x * depth & 7);
                    v[0] = row[x * depth >> 3] >> shift & ((1 << depth) - 1);
                } else {
                    const uint8_t* p = row + (size_t)x * channels * step;
                    for (int c = 0; c < channels; ++c)
                        v[c] = depth == 16 ? p[c * 2] << 8 | p[c * 2 + 1] : p[c];
                }
                if (type == 3) {
                    memcpy(out, palette[v[0]], 4);
                    continue;
                }
                const bool clear = key[0] == v[0] && (type == 0 || (type == 2 && key[1] == v[1] && key[2] == v[2]));
                for (int c = 0; c < channels; ++c)
                    v[c] = depth == 16 ? v[c] >> 8 : depth < 8 ? v[c] * 255 / ((1 << depth) - 1) : v[c];
                const bool gray = channels < 3;
                out[0] = (uint8_t)v[0];
                out[1] = (uint8_t)(gray ? v[0] : v[1]);
                out[2] = (uint8_t)(gray ? v[0] : v[2]);
                out[3] = (uint8_t)(clear ? 0 : channels == 4 ? v[3] : channels == 2 ? v[1] : 255);
            }
        }
    }
    *width = w;
    *height = h;
    return true;
}

} // namespace Platform
