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

static const size_t kRectSize = 20, kSheetEntrySize = 28, kSheetFooterSize = 16;

static AtlasRect readRect(ByteReader& r)
{
    AtlasRect rect;
    rect.u = r.f32_();
    rect.v = r.f32_();
    rect.w = r.f32_();
    rect.h = r.f32_();
    rect.rotation = r.f32_();
    return rect;
}

// Looks for the sheet extension at the end of `size` bytes, of which the
// first `header` are the magic. Returns its size, or 0 for a plain atlas.
static size_t findSheetExtension(const u8* data, size_t size, size_t header, u32* sheetCount, u32* entryCount)
{
    const size_t body = size - header;
    if (body < kSheetFooterSize)
        return 0;
    ByteReader r(data, size);
    r.seek(size - kSheetFooterSize);
    char magic[4];
    r.readBytes(magic, 4);
    if (memcmp(magic, "SHX1", 4) != 0)
        return 0;
    const u32 sheets = r.u32_();
    const u32 entries = r.u32_();
    const u32 extSize = r.u32_();
    if ((u64)entries * kSheetEntrySize + kSheetFooterSize != extSize || extSize > body ||
        (body - extSize) % kRectSize != 0)
        return 0;
    const size_t rects = (body - extSize) / kRectSize;
    r.seek(size - extSize);
    for (u32 i = 0; i < entries; ++i) {
        const u32 rect = r.u32_();
        const u32 sheet = r.u32_();
        r.skip(kRectSize);
        if (rect >= rects || sheet < 1 || sheet >= sheets)
            return 0;
    }
    *sheetCount = sheets;
    *entryCount = entries;
    return extSize;
}

void readTextureAtlas(const void* data, size_t size, AtlasFile& out)
{
    // Newer files (menus, intros) start with "10XI"; older ones have no header.
    out.packed = size >= 4 && memcmp(data, "10XI", 4) == 0;
    const size_t header = out.packed ? 4 : 0;
    u32 entries = 0;
    out.sheetCount = 1;
    const size_t extSize = findSheetExtension((const u8*)data, size, header, &out.sheetCount, &entries);

    ByteReader r(data, size);
    r.skip(header);
    out.rects.resize((size - header - extSize) / kRectSize);
    for (size_t i = 0; i < out.rects.size(); ++i)
        out.rects[i] = readRect(r);
    out.sheets.assign(out.rects.size(), 0);
    if (extSize == 0)
        return;
    r.seek(size - extSize);
    for (u32 i = 0; i < entries; ++i) {
        const u32 rect = r.u32_();
        out.sheets[rect] = r.u32_();
        out.rects[rect] = readRect(r);
    }
}

bool loadTextureAtlas(const std::vector<u8>& data, std::vector<AtlasRect>& out, std::string* error)
{
    out.clear();
    AtlasFile file;
    readTextureAtlas(data.empty() ? NULL : &data[0], data.size(), file);
    if (file.sheetCount == 1 && (data.size() - (file.packed ? 4 : 0)) % kRectSize != 0) {
        if (error) *error = "itx size is not a multiple of 20";
        return false;
    }
    out.swap(file.rects);
    return true;
}

} // namespace smb
