#include "BMFont.h"
#include "../core/ByteReader.h"

namespace smb {

const BMGlyph* BMFont::glyph(u32 cp) const
{
    std::map<u32, BMGlyph>::const_iterator it = glyphs.find(cp);
    return it == glyphs.end() ? NULL : &it->second;
}

s16 BMFont::kern(u32 first, u32 second) const
{
    std::map<u64, s16>::const_iterator it = kerning.find(((u64)first << 32) | second);
    return it == kerning.end() ? 0 : it->second;
}

bool loadBMFont(const std::vector<u8>& data, BMFont& out, std::string* error)
{
    out = BMFont();
    ByteReader r(data);
    u8 sig[4];
    r.readBytes(sig, 4);
    if (!r.ok() || sig[0] != 'B' || sig[1] != 'M' || sig[2] != 'F' || sig[3] != 3) {
        if (error) *error = "not a BMFont v3 binary";
        return false;
    }
    while (r.remaining() >= 5) {
        u8 type = r.u8_();
        u32 size = r.u32_();
        if (size > r.remaining()) { if (error) *error = "block out of range"; return false; }
        ByteReader b(r.cur(), size);
        r.skip(size);
        switch (type) {
        case 1: // info
            out.fontSize = (s16)b.u16_();
            b.skip(12);
            out.face = b.cstr();
            break;
        case 2: // common
            out.lineHeight = b.u16_();
            out.base = b.u16_();
            out.scaleW = b.u16_();
            out.scaleH = b.u16_();
            out.pages = b.u16_();
            break;
        case 3: // page names
            while (!b.eof()) out.pageFiles.push_back(b.cstr());
            break;
        case 4: // chars, 20 bytes each
            while (b.remaining() >= 20) {
                BMGlyph g;
                g.id = b.u32_();
                g.x = b.u16_(); g.y = b.u16_();
                g.width = b.u16_(); g.height = b.u16_();
                g.xoffset = (s16)b.u16_(); g.yoffset = (s16)b.u16_();
                g.xadvance = (s16)b.u16_();
                g.page = b.u8_(); g.channel = b.u8_();
                out.glyphs[g.id] = g;
            }
            break;
        case 5: // kerning, 10 bytes each
            while (b.remaining() >= 10) {
                u32 first = b.u32_(), second = b.u32_();
                out.kerning[((u64)first << 32) | second] = (s16)b.u16_();
            }
            break;
        default:
            break;
        }
    }
    return !out.glyphs.empty();
}

} // namespace smb
