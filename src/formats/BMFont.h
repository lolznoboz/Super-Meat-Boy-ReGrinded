// resources/Fonts/*.fnt - AngelCode BMFont binary, version 3 (standard).
// Page textures are the matching *_N.png files.
#pragma once

#include "../core/Types.h"
#include <map>
#include <string>
#include <vector>

namespace smb {

struct BMGlyph
{
    u32 id;
    u16 x, y, width, height;
    s16 xoffset, yoffset, xadvance;
    u8  page, channel;
};

struct BMFont
{
    std::string face;
    s16 fontSize;
    u16 lineHeight, base, scaleW, scaleH, pages;
    std::vector<std::string> pageFiles;
    std::map<u32, BMGlyph> glyphs;
    std::map<u64, s16> kerning;          // (first << 32 | second) -> amount

    const BMGlyph* glyph(u32 codepoint) const;
    s16 kern(u32 first, u32 second) const;
};

bool loadBMFont(const std::vector<u8>& data, BMFont& out, std::string* error = NULL);

} // namespace smb
