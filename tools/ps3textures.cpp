// Makes ps3textures.dat (src/platform/ps3/TexturePack.h) of the pictures in
// the game's archives:
//   ps3textures <out> gamedata.dat new_gamedata.dat [more files]
// Put the result next to the PS3's EBOOT.BIN. It holds the game's art, so it
// is yours alone, like the archives it is made of.
#include "platform/common/Lz.h"
#include "platform/common/Png.h"
#include "platform/ps3/Dxt.h"
#include "platform/ps3/TexturePack.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <thread>

using namespace Platform;

typedef std::vector<uint8_t> Bytes;

static uint32_t U32LE(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool ReadWhole(const char* path, Bytes* out)
{
    FILE* f = fopen(path, "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    out->resize((size_t)ftell(f));
    fseek(f, 0, SEEK_SET);
    const bool ok = fread(out->data(), 1, out->size(), f) == out->size();
    fclose(f);
    return ok;
}

// ---- Packing (LZ4's block format) ----

static void PutLength(Bytes* out, size_t length)
{
    for (; length >= 255; length -= 255)
        out->push_back(255);
    out->push_back((uint8_t)length);
}

static void PutPiece(Bytes* out, const uint8_t* literals, size_t count, size_t back, size_t length)
{
    const size_t copy = length ? length - 4 : 0;
    out->push_back((uint8_t)(std::min<size_t>(count, 15) << 4 | std::min<size_t>(copy, 15)));
    if (count >= 15)
        PutLength(out, count - 15);
    out->insert(out->end(), literals, literals + count);
    if (!length)
        return;
    out->push_back((uint8_t)back);
    out->push_back((uint8_t)(back >> 8));
    if (copy >= 15)
        PutLength(out, copy - 15);
}

static Bytes Pack(const Bytes& in)
{
    enum { BITS = 16, TRIES = 64 };
    Bytes out;
    const size_t n = in.size();
    std::vector<int> head(1 << BITS, -1), before(n, -1);
    auto hash = [&](size_t i) { return (U32LE(&in[i]) * 2654435761u) >> (32 - BITS); };
    size_t from = 0, i = 0;
    // The format wants the last 12 bytes free of a copy's start, and the
    // last 5 as they are.
    while (n > 12 && i < n - 12) {
        size_t best = 0, back = 0;
        const uint32_t h = hash(i);
        int at = head[h];
        for (int t = 0; t < TRIES && at >= 0 && i - (size_t)at <= 65535; ++t, at = before[at]) {
            size_t length = 0;
            while (i + length < n - 5 && in[at + length] == in[i + length])
                ++length;
            if (length > best) {
                best = length;
                back = i - (size_t)at;
            }
        }
        const size_t step = best >= 4 ? best : 1;
        if (best >= 4) {
            PutPiece(&out, &in[from], i - from, back, best);
            from = i + best;
        }
        for (size_t k = i; k < i + step && k < n - 12; ++k) {
            const uint32_t hk = hash(k);
            before[k] = head[hk];
            head[hk] = (int)k;
        }
        i += step;
    }
    PutPiece(&out, in.data() + from, n - from, 0, 0);
    return out;
}

// ---- Better colours than the PS3 has the time for ----

static uint16_t To565(const float* c)
{
    int v[3];
    static const int kMost[3] = { 31, 63, 31 };
    for (int i = 0; i < 3; ++i)
        v[i] = (int)floorf(std::min(255.0f, std::max(0.0f, c[i])) * kMost[i] / 255.0f + 0.5f);
    return (uint16_t)(v[0] << 11 | v[1] << 5 | v[2]);
}

static void From565(uint16_t v, float* c)
{
    const int r = v >> 11, g = v >> 5 & 63, b = v & 31;
    c[0] = (float)(r << 3 | r >> 2);
    c[1] = (float)(g << 2 | g >> 4);
    c[2] = (float)(b << 3 | b >> 2);
}

// The best code for each pixel between two colours; returns how far off
// they are. Codes 0, 2, 3, 1 are 0, 1/3, 2/3 and 1 of the way.
static float Fit(const uint8_t (*pixels)[4], uint16_t a, uint16_t b, uint32_t* bits)
{
    float ends[4][3];
    From565(a, ends[0]);
    From565(b, ends[1]);
    for (int c = 0; c < 3; ++c) {
        ends[2][c] = (ends[0][c] * 2 + ends[1][c]) / 3;
        ends[3][c] = (ends[0][c] + ends[1][c] * 2) / 3;
    }
    float all = 0;
    *bits = 0;
    for (int i = 0; i < 16; ++i) {
        if (pixels[i][3] == 0)
            continue;
        float least = 1e30f;
        uint32_t code = 0;
        for (uint32_t k = 0; k < 4; ++k) {
            float off = 0;
            for (int c = 0; c < 3; ++c)
                off += (pixels[i][c] - ends[k][c]) * (pixels[i][c] - ends[k][c]);
            if (off < least) {
                least = off;
                code = k;
            }
        }
        all += least * pixels[i][3];
        *bits |= code << (2 * i);
    }
    return all;
}

static void BetterColors(const uint8_t (*pixels)[4], uint8_t* block)
{
    uint16_t bestA = (uint16_t)(block[0] | block[1] << 8), bestB = (uint16_t)(block[2] | block[3] << 8);
    uint32_t bestBits, bits;
    float best = Fit(pixels, bestA, bestB, &bestBits);

    float middle[3] = {}, weight = 0;
    for (int i = 0; i < 16; ++i) {
        for (int c = 0; c < 3; ++c)
            middle[c] += (float)pixels[i][c] * pixels[i][3];
        weight += pixels[i][3];
    }
    if (weight == 0)
        return;
    for (float& c : middle)
        c /= weight;
    float spread[3][3] = {};
    for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 3; ++c)
            for (int d = 0; d < 3; ++d)
                spread[c][d] += (pixels[i][c] - middle[c]) * (pixels[i][d] - middle[d]) * pixels[i][3];
    float axis[3] = { 1, 1, 1 };
    for (int turn = 0; turn < 12; ++turn) {
        float next[3] = {}, most = 0;
        for (int c = 0; c < 3; ++c) {
            for (int d = 0; d < 3; ++d)
                next[c] += spread[c][d] * axis[d];
            most = std::max(most, fabsf(next[c]));
        }
        if (most == 0)
            break;
        for (int c = 0; c < 3; ++c)
            axis[c] = next[c] / most;
    }
    float length = 0;
    for (float c : axis)
        length += c * c;
    float low = 1e30f, high = -1e30f;
    for (int i = 0; i < 16; ++i) {
        if (pixels[i][3] == 0)
            continue;
        float along = 0;
        for (int c = 0; c < 3; ++c)
            along += (pixels[i][c] - middle[c]) * axis[c];
        low = std::min(low, along / length);
        high = std::max(high, along / length);
    }
    float from[3], to[3];
    for (int c = 0; c < 3; ++c) {
        from[c] = middle[c] + axis[c] * high;
        to[c] = middle[c] + axis[c] * low;
    }
    for (int turn = 0; turn < 4; ++turn) {
        const uint16_t a = To565(from), b = To565(to);
        const float off = Fit(pixels, a, b, &bits);
        if (off < best) {
            best = off;
            bestA = a;
            bestB = b;
            bestBits = bits;
        }
        // The ends that suit these codes best (least squares).
        static const float kWay[4] = { 0, 1, 1.0f / 3, 2.0f / 3 };
        float aa = 0, ab = 0, bb = 0, ax[3] = {}, bx[3] = {};
        for (int i = 0; i < 16; ++i) {
            const float w = pixels[i][3], t = kWay[bits >> (2 * i) & 3], s = 1 - t;
            aa += s * s * w;
            ab += s * t * w;
            bb += t * t * w;
            for (int c = 0; c < 3; ++c) {
                ax[c] += s * w * pixels[i][c];
                bx[c] += t * w * pixels[i][c];
            }
        }
        const float d = aa * bb - ab * ab;
        if (fabsf(d) < 1e-3f)
            break;
        for (int c = 0; c < 3; ++c) {
            from[c] = (ax[c] * bb - bx[c] * ab) / d;
            to[c] = (bx[c] * aa - ax[c] * ab) / d;
        }
    }
    // The larger one first, or DXT1 takes it for three colours and a hole.
    if (bestA < bestB) {
        std::swap(bestA, bestB);
        bestBits ^= 0x55555555;
    }
    if (bestA == bestB)
        bestBits = 0;
    block[0] = (uint8_t)bestA;
    block[1] = (uint8_t)(bestA >> 8);
    block[2] = (uint8_t)bestB;
    block[3] = (uint8_t)(bestB >> 8);
    for (int i = 0; i < 4; ++i)
        block[4 + i] = (uint8_t)(bestBits >> (8 * i));
}

// ---- Pictures ----

struct Picture
{
    const uint8_t*    png;
    size_t            size;
    uint32_t          width = 0, height = 0;
    TexturePackFormat format = TEXPACK_ARGB;
    uint32_t          unpacked = 0;
    Bytes             packed;
    bool              ok = false;
};

static void Convert(Picture* p)
{
    Bytes rgba, out;
    if (!Png_Decode(p->png, p->size, &p->width, &p->height, &rgba))
        return;
    const uint32_t w = p->width, h = p->height;
    if (w > 4096 || h > 4096)
        return;
    if (w * h <= 256 * 256) {   // as PlatformGraphics_RSX.cpp: small ones stay as they are
        out.resize(rgba.size());
        for (size_t i = 0; i < rgba.size(); i += 4) {
            out[i] = rgba[i + 3];
            memcpy(&out[i + 1], &rgba[i], 3);
        }
    } else {
        bool alpha = false;
        for (size_t i = 3; i < rgba.size() && !alpha; i += 4)
            alpha = rgba[i] != 255;
        p->format = alpha ? TEXPACK_DXT5 : TEXPACK_DXT1;
        Dxt_Encode(rgba.data(), w, h, alpha, &out);
        const uint32_t across = (w + 3) / 4, size = alpha ? 16 : 8;
        uint8_t pixels[16][4];
        for (size_t block = 0; block * size < out.size(); ++block) {
            const uint32_t bx = (uint32_t)(block % across) * 4, by = (uint32_t)(block / across) * 4;
            for (uint32_t i = 0; i < 16; ++i)
                memcpy(pixels[i], &rgba[((size_t)std::min(by + i / 4, h - 1) * w + std::min(bx + i % 4, w - 1)) * 4], 4);
            BetterColors(pixels, &out[block * size + size - 8]);
        }
    }
    p->unpacked = (uint32_t)out.size();
    p->packed = Pack(out);
    Bytes check(out.size());
    p->ok = Lz_Unpack(p->packed.data(), p->packed.size(), check.data(), check.size()) && check == out;
}

// The parts of an archive the PS3 has no use for: the smaller versions of
// the art. Empty for a file that is not laid out like gamedata.dat.
static std::vector<std::pair<size_t, size_t>> Skipped(const Bytes& d)
{
    std::vector<std::pair<size_t, size_t>> out;
    if (d.size() < 16)
        return out;
    const uint64_t dirs = U32LE(&d[0]), files = 4 + dirs * 8;
    if (files + 4 > d.size())
        return out;
    const uint64_t count = U32LE(&d[(size_t)files]), names = files + 4 + count * 12;
    if (names + 8 > d.size())
        return out;
    uint64_t name = names + 8 + U32LE(&d[(size_t)names]);
    for (uint64_t i = 0; i < count && name < d.size(); ++i) {
        const char* path = (const char*)&d[(size_t)name];
        const size_t length = strnlen(path, d.size() - (size_t)name);
        const uint8_t* e = &d[(size_t)(files + 4 + i * 12)];
        if (length > 7 && (strncmp(path, "pc_low/", 7) == 0 || strncmp(path, "pc_med/", 7) == 0))
            out.push_back({ U32LE(e), (size_t)U32LE(e) + U32LE(e + 4) });
        name += length + 1;
    }
    return out;
}

static void Put32(FILE* f, uint32_t v)
{
    const uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    fwrite(b, 1, 4, f);
}

int main(int argc, char** argv)
{
    if (argc < 3) {
        fprintf(stderr, "ps3textures <out> <archive or picture>...\n");
        return 2;
    }
    std::vector<Bytes> files((size_t)argc - 2);
    std::map<uint64_t, Picture> pictures;
    for (int i = 2; i < argc; ++i) {
        Bytes& d = files[(size_t)i - 2];
        if (!ReadWhole(argv[i], &d)) {
            fprintf(stderr, "%s can't be read\n", argv[i]);
            return 1;
        }
        const auto skipped = Skipped(d);
        for (size_t at = 0; at + 8 < d.size(); ++at) {
            if (d[at] != 0x89 || memcmp(&d[at], "\x89PNG\r\n\x1a\n", 8) != 0)
                continue;
            bool skip = false;
            for (const auto& s : skipped)
                skip = skip || (at >= s.first && at < s.second);
            const uint64_t key = skip ? 0 : TexturePack_Key(&d[at], d.size() - at);
            if (key) {
                Picture p;
                p.png = &d[at];
                p.size = d.size() - at;
                pictures.emplace(key, p);
            }
        }
    }
    std::vector<Picture*> work;
    for (auto& p : pictures)
        work.push_back(&p.second);
    std::atomic<size_t> next{ 0 };
    std::vector<std::thread> threads;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency() / 2); ++i)
        threads.emplace_back([&] {
            for (size_t k; (k = next++) < work.size();)
                Convert(work[k]);
        });
    for (std::thread& t : threads)
        t.join();
    uint32_t count = 0;
    for (const Picture* p : work)
        count += p->ok;
    FILE* f = fopen(argv[1], "wb");
    if (!f) {
        fprintf(stderr, "%s can't be written\n", argv[1]);
        return 1;
    }
    fwrite("SMT1", 1, 4, f);
    Put32(f, count);
    uint32_t offset = 8 + count * TEXPACK_ENTRY;
    uint64_t unpacked = 0;
    for (const auto& entry : pictures) {
        const Picture& p = entry.second;
        if (!p.ok)
            continue;
        Put32(f, (uint32_t)(entry.first >> 32));
        Put32(f, (uint32_t)entry.first);
        Put32(f, p.width << 16 | p.height);
        Put32(f, p.format);
        Put32(f, offset);
        Put32(f, (uint32_t)p.packed.size());
        Put32(f, p.unpacked);
        offset += (uint32_t)p.packed.size();
        unpacked += p.unpacked;
    }
    for (const Picture* p : work)
        if (p->ok)
            fwrite(p->packed.data(), 1, p->packed.size(), f);
    const bool ok = !ferror(f);
    fclose(f);
    printf("%u of %u pictures, %.1f MB (%.1f MB unpacked)\n", count, (unsigned)work.size(), offset / 1e6, unpacked / 1e6);
    return ok && count == work.size() ? 0 : 1;
}
