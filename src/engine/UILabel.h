// UILabel (Src\UILabel.cpp): a line of text placed in window pixels, drawn
// with its own FontEmitter (0x30 bytes, vtable 0x00693248). Only what the
// menus use so far is rebuilt.
#pragma once

namespace SMB_1 {

class FontEmitter;
class TextEmitterFont;

// The style a label is made from (DAT_006f9434 is the shared default:
// white, the language's font, 15 pixels).
struct UILabelStyle
{
    float            color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // +0x00
    TextEmitterFont* font = nullptr;   // +0x10 NULL: g_font
    float            height = 15.0f;   // +0x14 pixels (set by 0x00445a80)
};

extern UILabelStyle g_defaultLabelStyle;   // DAT_006f9434

class UILabel
{
public:
    // 0x00507330
    explicit UILabel(const UILabelStyle* style);
    ~UILabel();

    // 0x00507870
    void SetText(const wchar_t* text);
    // 0x00507860: the emitter's alignment (0 centre, 1 left, 2 right).
    void SetAlignment(int alignment);
    // 0x004555e0: in pixels from the window centre, y up.
    void SetPosition(float x, float y) { m_position[0] = x; m_position[1] = y; }
    // vtable slot 7 (0x00507570)
    void Show() { m_visible = 1; }
    // vtable slot 2 (0x005075d0): draws on a -1..1 camera.
    void Draw();

    float              m_position[2] = {};           // +0x10
    float              m_scale[2] = { 1.0f, 1.0f };  // +0x18
    int                m_visible = 0;                // +0x24
    FontEmitter*       m_emitter = nullptr;          // +0x28
    const UILabelStyle* m_style = nullptr;           // +0x2c
};

} // namespace SMB_1
