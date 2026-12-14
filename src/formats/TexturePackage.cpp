#include "TexturePackage.h"
#include "../core/ByteReader.h"
#include <string.h>

namespace smb {

static u32 readBE32(const u8* p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }

bool loadTexturePackage(const std::vector<u8>& data, TexturePackage& out, std::string* error)
{
    out = TexturePackage();
    out.blob = data;
    ByteReader r(out.blob);
    u32 count = r.u32_();
    if (!r.ok() || count == 0 || count > 1024 || (size_t)count * 17 + 4 > data.size()) {
        if (error) *error = "bad texture count";
        return false;
    }
    static const u8 kPng[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    for (u32 i = 0; i < count; ++i) {
        TextureEntry e;
        memset(&e, 0, sizeof(e));
        e.offset = r.u32_();
        e.size = r.u32_();
        r.readBytes(e.pad, sizeof(e.pad));
        if ((u64)e.offset + e.size > data.size()) {
            if (error) *error = "texture entry out of range";
            return false;
        }
        const u8* p = &out.blob[e.offset];
        // PNG: signature, then IHDR chunk (length, "IHDR", w, h, depth, type)
        if (e.size >= 33 && memcmp(p, kPng, 8) == 0 && memcmp(p + 12, "IHDR", 4) == 0) {
            e.width = readBE32(p + 16);
            e.height = readBE32(p + 20);
            e.bitDepth = p[24];
            e.colorType = p[25];
        }
        out.entries.push_back(e);
    }
    return r.ok();
}

bool loadTextureAtlas(const std::vector<u8>& data, std::vector<AtlasRect>& out, std::string* error)
{
    out.clear();
    ByteReader r(data);
    // Newer files (menus, intros) start with "10XI"; older ones have no header.
    size_t header = 0;
    if (data.size() >= 4 && memcmp(&data[0], "10XI", 4) == 0) header = 4;
    if ((data.size() - header) % 20 != 0) {
        if (error) *error = "itx size is not a multiple of 20";
        return false;
    }
    r.skip(header);
    out.resize((data.size() - header) / 20);
    for (size_t i = 0; i < out.size(); ++i) {
        out[i].u = r.f32_();
        out[i].v = r.f32_();
        out[i].w = r.f32_();
        out[i].h = r.f32_();
        out[i].rotation = r.f32_();
    }
    return r.ok();
}

} // namespace smb
