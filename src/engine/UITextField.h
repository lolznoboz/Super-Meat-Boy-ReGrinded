// A box text can be typed in (0x5c bytes, constructor 0x0051d880): the
// "textfield" clips of the animation libraries, such as Super Meat World's
// search box.
#pragma once

#include <string>

namespace SMB_1 {

class FontEmitter;

class UITextField
{
public:
    // The originals' looks for a clip: a clear box, white text 15 high,
    // aligned to the right edge.
    UITextField();
    ~UITextField();

    // 0x0051e030 (vtable slot 1): while it has the keyboard, the key that
    // just went down is typed; backspace and delete take the last character.
    void Update();
    // 0x0051dcb0 (slot 2), inside a clip: on MATRIX 0, moved by `position`.
    void Render(const float* position);
    // 0x0051dc80 / 0x0051dc60 (slots 5 and 6): takes the keyboard from the
    // menus, and gives it back.
    void Focus();
    void Unfocus();
    bool Focused() const { return m_focused; }

    const std::wstring& Text() const { return m_text; }
    // 0x0051dfe0
    void SetText(const wchar_t* text);

    float m_halfSize[2] = {};   // +0x54 half the box
    bool  m_enabled = true;     // +0x3c 0: the level editor's forms do not let it be clicked

private:
    std::wstring m_text;                 // +0x28
    FontEmitter* m_emitter = nullptr;    // +0x40
    bool         m_focused = false;      // +0x44
    bool         m_justFocused = false;  // +0x45
    void*        m_savedKeys = nullptr;  // DAT_0070b6c8, one for all fields
};

} // namespace SMB_1
