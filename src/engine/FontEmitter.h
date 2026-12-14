// Bitmap fonts (Src\FontEmitter.cpp). SMB_1::TextEmitterFont, 0x44 bytes.
//
// resources/Fonts/*.fnt are AngelCode BMFont binary files ("BMF" 3): a
// 4-byte header, then blocks of { u8 type; u32 size; data }. The font
// keeps the whole file and points into it, as the original does. Page
// textures (resources/Fonts/<page>.png) are created by the device-created
// callback and released by the device-released one.
#pragma once

#include "RenderLayer.h"

#include <stdint.h>
#include <wchar.h>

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

// A piece of text drawn with a TextEmitterFont (0x8c bytes). It lives in
// a render layer like any other object.
class FontEmitter : public RenderLayerObject
{
public:
    // 0x004f4a50: uses `font`, or loads the font file at `fontPath` if
    // `font` is NULL.
    FontEmitter(const char* fontPath, TextEmitterFont* font);
    ~FontEmitter() override;

    // 0x004f67d0: copies the text and lays it out again.
    void SetText(const wchar_t* text);
    const wchar_t* Text() const { return m_text ? m_text : L""; }

    // 0x004f54c0: builds one quad per glyph into a vertex buffer per font
    // page. TODO: not rebuilt yet; this milestone stops at the text.
    void Layout();

    TextEmitterFont* m_font = nullptr;   // +0x10
    wchar_t*  m_text = nullptr;          // +0x14
    int       m_length = 0;              // +0x18
    int       m_capacity = 0;            // +0x1c
    int       m_unk20 = 0;               // +0x20
    float     m_color[4];                // +0x24 black (DAT_006f8e0c)
    float     m_unk34 = 0, m_unk38 = 0;  // +0x34
    float     m_scale[2];                // +0x3c 1, 1
    int       m_alignment = 0;           // +0x44 0 centre?, 1 left, 2 right (from _l_ftex / _r_ftex)
    float     m_maxGlyphHeight = 0;      // +0x48
    int       m_multiline = 0;           // +0x4c
    void*     m_pageBuffers = nullptr;   // +0x50 one vertex buffer per page
    int       m_pageCapacity[10];        // +0x54 4 each
    float     m_width = 0, m_height = 0; // +0x7c
    float     m_unk84 = 1.0f, m_unk88 = 1.0f; // +0x84
};

} // namespace SMB_1

// 0x00505130: loads the font for the current language into g_font
// (DAT_0070c108), or tells the existing one to recreate its pages.
void UIBase_LoadFont();

extern SMB_1::TextEmitterFont* g_font;   // DAT_0070c108
