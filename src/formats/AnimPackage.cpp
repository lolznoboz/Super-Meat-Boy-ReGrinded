#include "AnimPackage.h"
#include "../core/ByteReader.h"
#include <string.h>

namespace smb {

f32 Anim::duration() const
{
    f32 d = 0.0f;
    for (size_t i = 0; i < layers.size(); ++i)
        if (layers[i].totalDuration > d) d = layers[i].totalDuration;
    return d;
}

int AnimPackage::findAnim(const std::string& name) const
{
    for (u32 i = 0; i < animCount && i < names.size(); ++i)
        if (names[i] == name) return (int)i;
    return -1;
}

AnimPackage::SymbolKind AnimPackage::symbolKind(u32 symbol) const
{
    if (symbol < animCount) return SYM_ANIM;
    if (symbol < animCount + textCount) return SYM_TEXT;
    return SYM_BITMAP;
}

const AnimSymbol* AnimPackage::symbolInfo(u32 symbol) const
{
    // Entries are sorted by index (id >> 1); the table may skip unused bitmaps.
    size_t lo = 0, hi = symbols.size();
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        u32 idx = symbols[mid].id >> 1;
        if (idx == symbol) return &symbols[mid];
        if (idx < symbol) lo = mid + 1; else hi = mid;
    }
    return NULL;
}

static bool sane(f32 v) { return v == v && v < 1e6f && v > -1e6f; }

// True if the 56 bytes at `r` look like an Element (see header comment).
static bool looksLikeElement(const ByteReader& r)
{
    if (r.remaining() < 56) return false;
    ByteReader p(r.cur(), 56);
    if (p.u32_() > 65535) return false;
    for (int i = 0; i < 8; ++i)
        if (!sane(p.f32_())) return false;
    for (int i = 0; i < 8; ++i) {
        s16 c = (s16)p.u16_();
        if (c > 255 || c < -255) return false;
    }
    return p.u32_() < 256;
}

static void readElement(ByteReader& r, AnimElement& e)
{
    e.symbol = r.u32_();
    e.x = r.f32_();       e.y = r.f32_();
    e.scaleX = r.f32_();  e.scaleY = r.f32_();
    e.skewX = r.f32_();   e.skewY = r.f32_();
    e.pivotX = r.f32_();  e.pivotY = r.f32_();
    for (int c = 0; c < 4; ++c) {
        e.color.offset[c] = (s16)r.u16_();
        e.color.percent[c] = (s16)r.u16_();
    }
    e.flags = r.u32_();
}

static bool fail(std::string* error, const std::string& msg)
{
    if (error) *error = msg;
    return false;
}

bool loadAnimPackage(const std::vector<u8>& data, AnimPackage& out, std::string* error)
{
    out = AnimPackage();
    ByteReader r(data);
    if (data.size() >= 4 && data[1] == '0' && data[2] == '1' && data[3] == 'F' &&
        (data[0] == '0' || data[0] == '1')) {
        r.readBytes(out.magic, 4);
        out.formatVersion = data[0] == '1' ? 2 : 1;
    } else {
        out.formatVersion = 0;   // legacy, no magic
    }
    out.magic[4] = 0;

    u16 namesSize = r.u16_();
    out.animCount = r.u16_();
    out.fps = r.f32_();
    out.textCount = out.formatVersion >= 2 ? r.u32_() : 0;
    if (!r.ok() || namesSize > r.remaining() || !(out.fps > 0.0f && out.fps <= 240.0f))
        return fail(error, "bad .am header");

    const char* p = (const char*)r.cur();
    size_t start = 0;
    for (size_t i = 0; i < namesSize; ++i) {
        if (p[i] == 0) {
            out.names.push_back(std::string(p + start, i - start));
            start = i + 1;
        }
    }
    r.skip(namesSize);
    if (out.names.size() != out.animCount + out.textCount)
        return fail(error, "name count does not match header");

    if (out.formatVersion == 0) {
        out.bodyDecoded = false;     // legacy body layout not supported
        return true;
    }

    // ---- animations ----
    out.anims.resize(out.animCount);
    for (u32 a = 0; a < out.animCount; ++a) {
        Anim& anim = out.anims[a];
        anim.name = out.names[a];
        anim.flags = r.u32_();
        anim.width = r.f32_();
        anim.height = r.f32_();
        u32 layerCount = anim.flags >> 1;
        if (!r.ok() || layerCount > 4096 || (size_t)layerCount * 4 > r.remaining())
            return fail(error, "bad layer count in anim '" + anim.name + "'");
        anim.layers.resize(layerCount);
        for (u32 L = 0; L < layerCount; ++L) {
            u32 n = r.u32_();
            if (n > 100000) return fail(error, "bad key count in anim '" + anim.name + "'");
            anim.layers[L].keys.resize(n);
        }
        for (u32 L = 0; L < layerCount; ++L) {
            AnimLayer& layer = anim.layers[L];
            layer.totalDuration = 0.0f;
            for (size_t k = 0; k < layer.keys.size(); ++k) {
                AnimKey& key = layer.keys[k];
                key.tween = r.u32_();
                key.declaredElements = r.u32_();
                key.duration = r.f32_();
                key.sound[0] = r.s32_();
                key.sound[1] = r.s32_();
                key.sound[2] = r.s32_();
                if (!r.ok() || key.declaredElements > 100000)
                    return fail(error, "bad key in anim '" + anim.name + "'");
                for (u32 e = 0; e < key.declaredElements; ++e) {
                    if (!looksLikeElement(r)) {
                        out.missingElements += key.declaredElements - e;
                        break;
                    }
                    AnimElement el;
                    readElement(r, el);
                    key.elements.push_back(el);
                }
                layer.totalDuration += key.duration;
            }
        }
        if (!r.ok()) return fail(error, "truncated anim '" + anim.name + "'");
    }

    // ---- symbol table ----
    u32 symbolCount = r.u32_();
    if (!r.ok() || (size_t)symbolCount * 12 > r.remaining()) return fail(error, "bad symbol table");
    out.symbols.resize(symbolCount);
    for (u32 i = 0; i < symbolCount; ++i) {
        out.symbols[i].id = r.u32_();
        out.symbols[i].width = r.f32_();
        out.symbols[i].height = r.f32_();
    }

    // ---- sounds ----
    u32 soundCount = r.u32_();
    if (!r.ok() || soundCount > 4096) return fail(error, "bad sound table");
    for (u32 i = 0; i < soundCount; ++i) {
        std::string s = r.cstr();
        if (!r.ok()) return fail(error, "truncated sound table");
        out.sounds.push_back(s);
    }
    if (!r.eof()) return fail(error, "trailing bytes after sound table");
    out.bodyDecoded = true;
    return true;
}

} // namespace smb
