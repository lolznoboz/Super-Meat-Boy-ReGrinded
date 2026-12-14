// Src\FontEmitter.cpp, plus the font part of Src\UIBase.cpp
#include "FontEmitter.h"
#include "GameLocalizedText.h"
#include "Log.h"
#include "Texture.h"
#include "Win32/File.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <string>

SMB_1::TextEmitterFont* g_font = nullptr;   // DAT_0070c108

namespace SMB_1 {

// 0x004f4bf0
TextEmitterFont::TextEmitterFont(const char* path)
{
    FileDesc desc;
    desc.path = path;
    File file(desc);
    uint32_t size = file.Size();
    m_data = (uint8_t*)malloc(size);
    file.Read(m_data, size);

    // Walk the blocks: header(4), then { type(1), size(4), data(size) }.
    uint32_t offset = 5;
    m_info = m_data + offset;
    offset += *(const uint32_t*)m_info + 5;
    m_common = m_data + offset;
    offset += *(const uint32_t*)m_common + 5;
    m_pageNames = m_data + offset;
    offset += *(const uint32_t*)m_pageNames + 5;
    m_chars = m_data + offset;
    offset += *(const uint32_t*)m_chars + 5;
    m_kerning = m_data + offset;
    m_hasKerning = offset + 1 < size;   // a kerning block follows the chars
    m_numGlyphs = (uint16_t)(*(const uint32_t*)m_chars / sizeof(FontGlyph));

    strcpy(m_folder, "resources/Fonts/");
    CreatePages();
    // TODO: registers CreatePages / ReleasePages as device callbacks
    // (0x004f3570 / 0x004f3610).
}

TextEmitterFont::~TextEmitterFont()
{
    ReleasePages();
    free(m_pages);
    free(m_data);
}

// 0x004f5120
void TextEmitterFont::CreatePages()
{
    if (!m_pages)
        m_pages = (Texture**)calloc(NumPages(), sizeof(Texture*));
    const char* name = (const char*)m_pageNames + 4;
    for (int i = 0; i < NumPages(); ++i) {
        std::string path = std::string(m_folder) + name;   // 0x0047c3f0
        TextureDesc desc;
        desc.fileName = path.c_str();
        desc.format = 0;
        desc.levels = 1;
        m_pages[i] = Texture_Create(desc);
        name += strlen(name) + 1;
    }
}

// 0x004f53f0
void TextEmitterFont::ReleasePages()
{
    if (!m_pages)
        return;
    for (int i = 0; i < NumPages(); ++i) {
        delete m_pages[i];   // 0x00508e30
        m_pages[i] = nullptr;
    }
}

// 0x004f4a50
FontEmitter::FontEmitter(const char* fontPath, TextEmitterFont* font)
{
    m_color[0] = m_color[1] = m_color[2] = 0.0f;
    m_color[3] = 1.0f;
    m_scale[0] = m_scale[1] = 1.0f;
    for (int& c : m_pageCapacity)
        c = 4;
    if (font) {
        m_font = font;   // shared; the original does not take a reference here
    } else {
        assert(fontPath && "Font not specified in font emitter creation");
        m_font = new TextEmitterFont(fontPath);   // 0x00508790(0x44, 1)
    }
    // 0x004f5010 creates the page vertex buffers; it is also registered
    // as the device-created callback, with 0x004f53b0 as the released one.
    // TODO: rebuild with Layout().
}

FontEmitter::~FontEmitter()
{
    free(m_text);
}

// 0x004f67d0
void FontEmitter::SetText(const wchar_t* text)
{
    int length = (int)wcslen(text);
    if (m_capacity < length + 2) {
        m_text = (wchar_t*)realloc(m_text, (length + 2) * sizeof(wchar_t));
        m_capacity = length + 2;
    }
    memcpy(m_text, text, (length + 1) * sizeof(wchar_t));
    m_length = length;
    Layout();
}

// 0x004f54c0
void FontEmitter::Layout()
{
    // TODO: glyph quads per page, line breaks, kerning, alignment.
}

} // namespace SMB_1

// 0x00505130
void UIBase_LoadFont()
{
    if (g_font) {
        g_font->CreatePages();   // vtable slot 1
        return;
    }
    // 0x00453c90 asks Steam for the game language. No Steam yet: English.
    switch (LocalizedText_LanguageColumn("english")) {
    case 2:  g_font = new SMB_1::TextEmitterFont("resources/Fonts/Japanese.fnt"); break;
    case 7:  g_font = new SMB_1::TextEmitterFont("resources/Fonts/Korean.fnt"); break;
    case 8:
    case 10: g_font = new SMB_1::TextEmitterFont("resources/Fonts/Chinese.fnt"); break;
    case 12: g_font = new SMB_1::TextEmitterFont("resources/Fonts/Russian.fnt"); break;
    default: g_font = new SMB_1::TextEmitterFont("resources/Fonts/EFIGS.fnt"); break;
    }
}
