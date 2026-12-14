// Bitmap fonts (Src\FontEmitter.cpp). SMB_1::TextEmitterFont, 0x44 bytes.
//
// resources/Fonts/*.fnt are AngelCode BMFont binary files ("BMF" 3): a
// 4-byte header, then blocks of { u8 type; u32 size; data }. The font
// keeps the whole file and points into it, as the original does. Page
// textures (resources/Fonts/<page>.png) are created by the device-created
// callback and released by the device-released one.
#pragma once

#include <stdint.h>

namespace SMB_1 {

class Texture;

#pragma pack(push, 1)
struct FontGlyph   // 20 bytes, BMFont "chars" block
{
    uint32_t id;
    uint16_t x, y, width, height;
    int16_t  xoffset, yoffset, xadvance;
    uint8_t  page, channel;
};
#pragma pack(pop)

class TextEmitterFont
{
public:
    explicit TextEmitterFont(const char* path);   // 0x004f4bf0
    ~TextEmitterFont();

    void CreatePages();    // 0x004f5120 (device-created callback)
    void ReleasePages();   // 0x004f53f0 (device-released callback)

    uint16_t LineHeight() const { return *(const uint16_t*)(m_common + 4); }
    uint16_t Base() const       { return *(const uint16_t*)(m_common + 6); }
    uint16_t ScaleW() const     { return *(const uint16_t*)(m_common + 8); }
    uint16_t ScaleH() const     { return *(const uint16_t*)(m_common + 10); }
    uint16_t NumPages() const   { return *(const uint16_t*)(m_common + 12); }
    uint16_t NumGlyphs() const  { return m_numGlyphs; }
    const FontGlyph* Glyphs() const { return (const FontGlyph*)(m_chars + 4); }
    Texture* Page(int i) const  { return m_pages ? m_pages[i] : nullptr; }

private:
    int            m_refCount = 1;        // +0x04 (BaseResource)
    const uint8_t* m_info = nullptr;      // +0x08 each points at the block's size field
    const uint8_t* m_common = nullptr;    // +0x0c
    const uint8_t* m_pageNames = nullptr; // +0x10
    const uint8_t* m_chars = nullptr;     // +0x14
    const uint8_t* m_kerning = nullptr;   // +0x18
    int            m_hasKerning = 0;      // +0x1c
    uint8_t*       m_data = nullptr;      // +0x20 the whole file
    uint16_t       m_numGlyphs = 0;       // +0x24
    char           m_folder[0x20] = {};   // +0x28 std::string "resources/Fonts/"
    Texture**      m_pages = nullptr;     // +0x40
};

} // namespace SMB_1

// 0x00505130: loads the font for the current language into g_font
// (DAT_0070c108), or tells the existing one to recreate its pages.
void UIBase_LoadFont();

extern SMB_1::TextEmitterFont* g_font;   // DAT_0070c108
