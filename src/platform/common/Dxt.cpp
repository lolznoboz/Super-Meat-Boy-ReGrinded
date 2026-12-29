// A quick encoder: each block's colours go on the line between the corners
// of the box around them, its alphas between the smallest and largest.
#include "platform/common/Dxt.h"

#include <string.h>
#include <algorithm>

namespace Platform {

namespace {

uint16_t To565(const int* c)
{
    return (uint16_t)((c[0] * 31 + 127) / 255 << 11 | (c[1] * 63 + 127) / 255 << 5 | (c[2] * 31 + 127) / 255);
}

void From565(uint16_t v, int* c)
{
    c[0] = (v >> 11) * 255 / 31;
    c[1] = (v >> 5 & 63) * 255 / 63;
    c[2] = (v & 31) * 255 / 31;
}

void Colors(const uint8_t (*pixels)[4], uint8_t* out)
{
    int low[3] = { 255, 255, 255 }, high[3] = { 0, 0, 0 };
    int seen = 0;
    int sum[3] = { 0, 0, 0 };
    for (int i = 0; i < 16; ++i) {
        if (pixels[i][3] == 0)
            continue;   // can't be seen
        ++seen;
        for (int c = 0; c < 3; ++c) {
            low[c] = std::min(low[c], (int)pixels[i][c]);
            high[c] = std::max(high[c], (int)pixels[i][c]);
            sum[c] += pixels[i][c];
        }
    }
    if (!seen) {
        for (int c = 0; c < 3; ++c)
            low[c] = high[c] = pixels[0][c];
        seen = 1;
        memcpy(sum, low, sizeof(sum));
    }
    // Which way red and blue go when green goes up.
    int red = 0, blue = 0, alongRed = 0;
    for (int i = 0; i < 16; ++i) {
        if (pixels[i][3] == 0)
            continue;
        const int r = pixels[i][0] - sum[0] / seen, g = pixels[i][1] - sum[1] / seen, b = pixels[i][2] - sum[2] / seen;
        red += r * g;
        blue += b * g;
        alongRed += r * b;
    }
    if (high[1] == low[1])
        blue = alongRed;   // no green to go by: blue goes by red
    int from[3], to[3];
    for (int c = 0; c < 3; ++c) {
        const int inset = (high[c] - low[c]) >> 4;
        from[c] = high[c] - inset;
        to[c] = low[c] + inset;
    }
    if (red < 0)
        std::swap(from[0], to[0]);
    if (blue < 0)
        std::swap(from[2], to[2]);

    uint16_t a = To565(from), b = To565(to);
    uint32_t bits = 0;
    if (a < b)
        std::swap(a, b);   // four colours, not three and a hole
    if (a != b) {
        int ends[4][3];
        From565(a, ends[0]);
        From565(b, ends[1]);
        const int d[3] = { ends[1][0] - ends[0][0], ends[1][1] - ends[0][1], ends[1][2] - ends[0][2] };
        const int length = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        for (int i = 15; i >= 0; --i) {
            int along = 0;
            if (pixels[i][3] != 0)
                for (int c = 0; c < 3; ++c)
                    along += (pixels[i][c] - ends[0][c]) * d[c];
            // 0, 1/3, 2/3, 1 of the way are the codes 0, 2, 3, 1.
            const int code = along * 6 < length ? 0 : along * 2 < length ? 2 : along * 6 < length * 5 ? 3 : 1;
            bits = bits << 2 | (uint32_t)code;
        }
    }
    out[0] = (uint8_t)a;
    out[1] = (uint8_t)(a >> 8);
    out[2] = (uint8_t)b;
    out[3] = (uint8_t)(b >> 8);
    for (int i = 0; i < 4; ++i)
        out[4 + i] = (uint8_t)(bits >> (8 * i));
}

void Alphas(const uint8_t (*pixels)[4], uint8_t* out)
{
    int low = 255, high = 0;
    for (int i = 0; i < 16; ++i) {
        low = std::min(low, (int)pixels[i][3]);
        high = std::max(high, (int)pixels[i][3]);
    }
    out[0] = (uint8_t)high;
    out[1] = (uint8_t)low;
    uint64_t bits = 0;
    if (high != low) {
        const int range = high - low;
        for (int i = 15; i >= 0; --i) {
            // Steps of a seventh down from the largest: codes 0, 2..7, 1.
            const int step = ((high - pixels[i][3]) * 14 + range) / (range * 2);
            bits = bits << 3 | (uint64_t)(step == 0 ? 0 : step == 7 ? 1 : step + 1);
        }
    }
    for (int i = 0; i < 6; ++i)
        out[2 + i] = (uint8_t)(bits >> (8 * i));
}

} // namespace

void Dxt_Encode(const uint8_t* rgba, uint32_t width, uint32_t height, bool alpha, std::vector<uint8_t>* out)
{
    const uint32_t across = (width + 3) / 4, down = (height + 3) / 4;
    const uint32_t size = alpha ? 16 : 8;
    out->resize((size_t)across * down * size);
    uint8_t* block = out->data();
    uint8_t pixels[16][4];
    for (uint32_t by = 0; by < down; ++by) {
        for (uint32_t bx = 0; bx < across; ++bx, block += size) {
            for (uint32_t y = 0; y < 4; ++y) {
                const uint8_t* row = rgba + (size_t)std::min(by * 4 + y, height - 1) * width * 4;
                if (bx * 4 + 4 <= width) {
                    memcpy(pixels[y * 4], row + bx * 16, 16);
                } else {
                    for (uint32_t x = 0; x < 4; ++x)
                        memcpy(pixels[y * 4 + x], row + (size_t)std::min(bx * 4 + x, width - 1) * 4, 4);
                }
            }
            if (alpha)
                Alphas(pixels, block);
            Colors(pixels, block + (alpha ? 8 : 0));
        }
    }
}

// The sixteen alphas of a DXT5 block.
static void BlockAlphas(const uint8_t* block, uint8_t* out)
{
    const int a = block[0], b = block[1];
    uint8_t steps[8] = { (uint8_t)a, (uint8_t)b, 0, 0, 0, 0, 0, 255 };
    for (int i = 1; i < (a > b ? 7 : 5); ++i)
        steps[i + 1] = (uint8_t)(a > b ? (a * (7 - i) + b * i) / 7 : (a * (5 - i) + b * i) / 5);
    uint64_t bits = 0;
    for (int i = 5; i >= 0; --i)
        bits = bits << 8 | block[2 + i];
    for (int i = 0; i < 16; ++i, bits >>= 3)
        out[i] = steps[bits & 7];
}

void Dxt_Decode(const uint8_t* blocks, uint32_t width, uint32_t height, bool alpha, std::vector<uint8_t>* rgba)
{
    rgba->resize((size_t)width * height * 4);
    const uint8_t* block = blocks;
    for (uint32_t by = 0; by < height; by += 4) {
        for (uint32_t bx = 0; bx < width; bx += 4, block += alpha ? 16 : 8) {
            uint8_t alphas[16];
            memset(alphas, 255, sizeof(alphas));
            if (alpha)
                BlockAlphas(block, alphas);
            const uint8_t* c = block + (alpha ? 8 : 0);
            const uint32_t ends[2] = { c[0] | (uint32_t)c[1] << 8, c[2] | (uint32_t)c[3] << 8 };
            int colors[4][3];
            for (int e = 0; e < 2; ++e) {
                const int r = ends[e] >> 11, g = ends[e] >> 5 & 63, b = ends[e] & 31;
                colors[e][0] = r << 3 | r >> 2;
                colors[e][1] = g << 2 | g >> 4;
                colors[e][2] = b << 3 | b >> 2;
            }
            const bool four = alpha || ends[0] > ends[1];
            for (int i = 0; i < 3; ++i) {
                colors[2][i] = four ? (colors[0][i] * 2 + colors[1][i]) / 3 : (colors[0][i] + colors[1][i]) / 2;
                colors[3][i] = four ? (colors[0][i] + colors[1][i] * 2) / 3 : 0;
            }
            for (uint32_t i = 0; i < 16; ++i) {
                const uint32_t x = bx + i % 4, y = by + i / 4;
                if (x >= width || y >= height)
                    continue;
                uint8_t* to = &(*rgba)[((size_t)y * width + x) * 4];
                const int* color = colors[c[4 + i / 4] >> (i % 4 * 2) & 3];
                for (int k = 0; k < 3; ++k)
                    to[k] = (uint8_t)color[k];
                to[3] = alphas[i];
            }
        }
    }
}

uint32_t Dxt_SolidFrom(const uint8_t* blocks, uint32_t width, uint32_t height, bool alpha, bool* opaque)
{
    *opaque = true;
    if (!alpha)
        return 0;
    const uint32_t across = (width + 3) / 4;
    for (uint32_t by = (height + 3) / 4; by-- > 0;) {
        int least = 255;
        for (uint32_t bx = 0; bx < across; ++bx) {
            uint8_t alphas[16];
            BlockAlphas(blocks + ((size_t)by * across + bx) * 16, alphas);
            for (uint8_t a : alphas)
                least = std::min(least, (int)a);
            if (least < SOLID_ALPHA)
                return std::min(by * 4 + 4, height);
        }
        *opaque = *opaque && least == 255;
    }
    return 0;
}

uint32_t Rgba_SolidFrom(const uint8_t* rgba, uint32_t width, uint32_t height, bool* opaque)
{
    *opaque = true;
    for (uint32_t y = height; y-- > 0;) {
        int least = 255;
        for (uint32_t x = 0; x < width; ++x)
            least = std::min(least, (int)rgba[((size_t)y * width + x) * 4 + 3]);
        if (least < SOLID_ALPHA)
            return y + 1;
        *opaque = *opaque && least == 255;
    }
    return 0;
}

void Dxt_OpaqueBlocks(const uint8_t* blocks, uint32_t width, uint32_t height, bool alpha, std::vector<bool>* opaque)
{
    const size_t count = (size_t)((width + 3) / 4) * ((height + 3) / 4);
    opaque->assign(count, true);
    for (size_t i = 0; alpha && i < count; ++i, blocks += 16) {
        uint8_t alphas[16];
        BlockAlphas(blocks, alphas);
        (*opaque)[i] = *std::min_element(alphas, alphas + 16) == 255;
    }
}

void Rgba_OpaqueBlocks(const uint8_t* rgba, uint32_t width, uint32_t height, std::vector<bool>* opaque)
{
    const uint32_t across = (width + 3) / 4;
    opaque->assign((size_t)across * ((height + 3) / 4), true);
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x)
            if (rgba[((size_t)y * width + x) * 4 + 3] != 255)
                (*opaque)[(size_t)(y / 4) * across + x / 4] = false;
}

} // namespace Platform
