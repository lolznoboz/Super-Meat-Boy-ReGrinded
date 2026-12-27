// Src\FontEmitter.cpp, plus the font part of Src\UIBase.cpp
#include "FontEmitter.h"
#include "GameLocalizedText.h"
#include "Animation.h"
#include "Graphics.h"
#include "VertexBuffer.h"
#include "Log.h"
#include "Texture.h"
#include "Win32/File.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <string>

SMB_1::TextEmitterFont* g_font = nullptr;   // DAT_0070c108

namespace SMB_1 {

// The font file is used where it was read. On a big-endian machine its
// numbers are put into the machine's order first.
static uint32_t Swap(uint8_t* data, size_t size)
{
    uint8_t number[4] = {};
    SwapToLittleEndian(data, number, size);
    memcpy(data, number, size);
    uint32_t v = 0;
    if (size == 4)
        memcpy(&v, number, 4);
    return v;
}

static void SwapFont(uint8_t* data, uint32_t size)
{
    // Block types: 1 info, 2 common, 3 pages, 4 chars, 5 kerning.
    for (uint32_t offset = 4; offset + 5 <= size;) {
        const int type = data[offset];
        uint8_t* block = data + offset + 5;
        const uint32_t length = Swap(data + offset + 1, 4);
        if (length > size - offset - 5)
            break;
        if (type == 2) {
            for (int i = 0; i < 5; ++i)
                Swap(block + i * 2, 2);
        } else if (type == 4) {
            for (uint32_t at = 0; at + sizeof(FontGlyph) <= length; at += sizeof(FontGlyph)) {
                Swap(block + at, 4);
                for (int i = 0; i < 7; ++i)
                    Swap(block + at + 4 + i * 2, 2);
            }
        } else if (type == 5) {
            for (uint32_t at = 0; at + 2 <= length; at += 2)
                Swap(block + at, 2);
        }
        offset += 5 + length;
    }
}

// 0x004f4bf0
TextEmitterFont::TextEmitterFont(const char* path)
{
    FileDesc desc;
    desc.path = path;
    File file(desc);
    uint32_t size = file.Size();
    m_data = (uint8_t*)malloc(size);
    file.Read(m_data, size);
    SwapFont(m_data, size);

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

// 0x004f6180
const FontGlyph& TextEmitterFont::FindGlyph(uint32_t id) const
{
    const FontGlyph* glyphs = Glyphs();
    for (uint16_t i = 0; i < m_numGlyphs; ++i)
        if (glyphs[i].id == (id & 0xffff))
            return glyphs[i];
    return glyphs[0];
}

// 0x004f61e0
int16_t TextEmitterFont::Kerning(uint16_t first, uint16_t second) const
{
    if (m_hasKerning != 1)
        return 0;
    const uint16_t* pairs = (const uint16_t*)m_kerning;
    uint16_t count = (uint16_t)*(const uint32_t*)m_kerning / 6;
    for (uint16_t i = 0; i < count; ++i)
        if (pairs[i * 3 + 2] == first && pairs[i * 3 + 3] == second)
            return (int16_t)pairs[i * 3 + 4];
    return 0;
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
    CreateBuffers();
    // TODO: registers CreateBuffers / ReleaseBuffers as device-created and
    // device-released callbacks (0x004f3570 / 0x004f3610).
}

FontEmitter::~FontEmitter()
{
    ReleaseBuffers();
    free(m_pageStreams);
    free(m_text);
}

// 0x004f5010
void FontEmitter::CreateBuffers()
{
    if (g_font)
        m_font = g_font;   // every emitter ends up on the UI font
    int pages = m_font->NumPages();
    if (!m_pageStreams)
        m_pageStreams = (VertexStream**)calloc(pages, sizeof(VertexStream*));
    for (int i = 0; i < pages; ++i) {
        VertexBufferDesc desc = {};
        desc.size = m_pageCapacity[0] * 0x60;   // 6 vertices of 16 bytes per glyph
        desc.stride = 0x10;
        desc.usage = 5;
        desc.frequencyType = 0;
        desc.frequency = 1;
        VertexBuffer* vb = VertexBuffer_Create(desc);
        m_pageStreams[i] = VertexStream_Create(1, 2, 4, PRIM_TRIANGLELIST, &vb, g_declPos2Tex2);
    }
    Layout();
}

// 0x004f53b0
void FontEmitter::ReleaseBuffers()
{
    if (!m_pageStreams)
        return;
    for (int i = 0; i < m_font->NumPages(); ++i) {
        if (!m_pageStreams[i])
            continue;
        delete m_pageStreams[i]->streams[0];
        delete m_pageStreams[i];
        m_pageStreams[i] = nullptr;
    }
}

// 0x004f67d0
void FontEmitter::SetText(const wchar_t* text)
{
    if (!text)
        text = L"";   // the original passes NULL to wcslen here
    int length = (int)wcslen(text);
    if (m_capacity < length + 2) {
        m_text = (wchar_t*)realloc(m_text, (length + 2) * sizeof(wchar_t));
        m_capacity = length + 2;
    }
    memcpy(m_text, text, (length + 1) * sizeof(wchar_t));
    m_length = length;
    Layout();
}

// 0x004f6250
float FontEmitter::LineOffset(int start) const
{
    float pen = 0.0f, width = 0.0f;
    for (int i = start; i < m_length; ++i) {
        uint16_t c = (uint16_t)m_text[i];
        const FontGlyph& g = m_font->FindGlyph(c);
        width = pen;
        if (c == L'\n')
            break;
        if (c == L' ')
            pen += (float)m_font->FindGlyph('M').xadvance * 0.5f;
        int16_t kern = m_font->Kerning(0, c);   // the original passes 0 as the first character
        width = (float)(kern + (g.xadvance - m_font->PaddingRight()) + g.width) * 0.5f + pen;
        pen = width;
    }
    if (m_alignment == 0)
        return width * -0.5f;
    if (m_alignment == 2)
        return -width;
    return 0.0f;
}

// 0x004f54c0
void FontEmitter::Layout()
{
    const int pages = m_font->NumPages();
    if (!m_pageStreams)
        return;
    for (int p = 0; p < pages; ++p) {
        if (m_pageCapacity[p] < m_length) {
            VertexBuffer_Resize(m_pageStreams[p]->streams[0], m_length * 0x60);
            m_pageCapacity[p] = m_length;
        }
    }
    m_width = 0.0f;
    m_height = 0.0f;
    float penX = 0.0f, penY = 0.0f;
    Texture* page0 = m_font->Page(0);
    if (!page0)
        return;
    const float texW = (float)(uint16_t)page0->m_width;
    const float texH = (float)(uint16_t)page0->m_height;

    struct PageWrite { int count; float* data; };
    PageWrite writes[10] = {};
    for (int p = 0; p < pages; ++p) {
        writes[p].data = (float*)VertexBuffer_Lock(m_pageStreams[p]->streams[0]);
        writes[p].count = 0;
    }

    m_maxGlyphHeight = 0.0f;
    uint16_t prev = 0;
    m_multiline = 0;
    for (int i = 0; i < m_length; ++i) {
        if (m_text[i] == L'\n') {
            m_multiline = 1;
            break;
        }
    }
    float lineStart = m_multiline == 1 ? LineOffset(0) : 0.0f;

    auto clamp01 = [](float v) { return v > 1.0f ? 1.0f : (v < 0.0f ? 0.0f : v); };
    for (int i = 0; i < m_length; ++i) {
        uint16_t c = (uint16_t)m_text[i];
        const FontGlyph& g = m_font->FindGlyph(c);
        if (c == L'\n') {
            penX = 0.0f;
            penY -= (float)m_font->FindGlyph('M').height * 1.2f;
            if (m_multiline == 1)
                lineStart = LineOffset(i + 1);
            continue;
        }
        if (c == L' ')
            penX += (float)m_font->FindGlyph('M').xadvance * 0.5f;
        int16_t kern = m_font->Kerning(prev, c);
        float cx = (float)g.width * 0.5f + lineStart + penX + (float)kern;
        float half = (float)g.yoffset * 0.5f;
        float cy = penY - half;
        if (c == L'"' || c == L'\'')
            cy += half;
        // The original nudges '-', U+30FC and U+4E00 down by 7 for the
        // Japanese, Chinese and Korean fonts (0x00453cd0, always 0 on PC).
        float hh = (float)g.height * 0.5f;
        float hw = (float)g.width * 0.5f;
        if (m_maxGlyphHeight < hh)
            m_maxGlyphHeight = hh;
        float u0 = clamp01((float)g.x / texW);
        float v0 = clamp01((float)g.y / texH);
        float u1 = clamp01((float)g.width / texW) + u0;
        float v1 = clamp01((float)g.height / texH) + v0;

        PageWrite& w = writes[g.page];
        if (w.data) {
            // Two triangles: (bl, br, tl) and (br, tr, tl).
            const float quad[6][4] = {
                { cx - hw, cy - hh, u0, v1 }, { cx + hw, cy - hh, u1, v1 }, { cx - hw, cy + hh, u0, v0 },
                { cx + hw, cy - hh, u1, v1 }, { cx + hw, cy + hh, u1, v0 }, { cx - hw, cy + hh, u0, v0 },
            };
            memcpy(w.data + w.count * 4, quad, sizeof(quad));
        }
        w.count += 6;

        penX = (float)((g.xadvance - m_font->PaddingRight()) + m_font->Kerning(prev, c) + g.width) * 0.5f + penX;
        if (m_width <= penX)
            m_width = penX;
        m_height = -penY;
        prev = c;
    }

    for (int p = 0; p < pages; ++p) {
        VertexStream* vs = m_pageStreams[p];
        vs->vertexCount = writes[p].count;
        vs->primitiveCount = writes[p].count / 3;
        VertexBuffer_Unlock(vs->streams[0]);
    }
}

// 0x004f6790
void FontEmitter::SetHeight(float height)
{
    float s = (height / (float)m_font->FindGlyph('M').height) * 0.5f;
    m_scale[0] = s;
    m_scale[1] = s;
}

// 0x004f6440
void FontEmitter::Render()
{
    if (!m_text)
        return;
    float offset[2];
    if (m_alignment == 1) {
        offset[0] = 0.0f; offset[1] = 0.0f;
    } else if (m_alignment == 2) {
        offset[0] = m_width; offset[1] = 0.0f;
    } else {
        offset[0] = m_width * 0.5f; offset[1] = m_height * -0.5f;
    }
    if (m_multiline == 1)
        offset[0] = 0.0f;   // each line was aligned by Layout
    g_graphics->DisableFog();

    float scale[2] = { m_scale[0] * 1.3f, m_scale[1] * 1.3f };
    if (g_aspectMode == 1)
        scale[1] = (g_aspectExtra + 1.0f) * scale[1];
    else if (g_aspectMode == 2)
        scale[0] = (g_aspectExtra + 1.0f) * scale[0];
    if (m_unk20 == 1)
        scale[0] *= 1.3f;
    scale[0] *= m_unk84;
    scale[1] *= m_unk88;

    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->ClearPixelStages();
    g_graphics->ClearTexGens();
    int slot = g_graphics->SetTexture(0xff, m_font->Page(0));
    // Lines hang down from the position; lift by half the tallest glyph and
    // move by the scaled alignment offset.
    float translate[2] = {
        m_position[0] - offset[0] * scale[0],
        m_position[1] + m_maxGlyphHeight * scale[1] * 0.5f - offset[1] * scale[0],
    };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(scale, nullptr, translate);
    g_graphics->SetPixelStage(SourceTexture(slot), 1, SRC_CONSTANT1, 0, OP_MODULATE, OUT_RESULT);
    g_graphics->SetPixelConstant(0, m_color);
    g_graphics->SetSamplerState(slot, SS_MINFILTER, 1);
    g_graphics->SetSamplerState(slot, SS_MAGFILTER, 1);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->Draw(m_pageStreams[0], nullptr);
    g_graphics->SetSamplerState(slot, SS_MINFILTER, 1);
    g_graphics->SetSamplerState(slot, SS_MAGFILTER, 1);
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
