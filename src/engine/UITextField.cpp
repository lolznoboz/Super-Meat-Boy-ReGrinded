#include "UITextField.h"
#include "FontEmitter.h"
#include "Graphics.h"
#include "Keyboard.h"

namespace SMB_1 {

UITextField::UITextField()
{
    if (!g_font)
        UIBase_LoadFont();
    m_emitter = new FontEmitter(nullptr, g_font);
    m_emitter->m_alignment = 2;
    m_emitter->m_unk20 = 1;
    for (float& c : m_emitter->m_color)
        c = 1.0f;   // DAT_006f9168
}

UITextField::~UITextField()
{
    Unfocus();
    delete m_emitter;
}

void UITextField::Update()
{
    if (!m_focused)
        return;
    if (!m_justFocused && g_keyboard && g_keyboard->m_anyState == KEYSTATE_PRESSED) {
        int key = g_keyboard->m_lastKey;
        if (key == 0x13 || key == 0x1d) {   // backspace, delete
            if (!m_text.empty())
                m_text.pop_back();
            m_emitter->SetText(m_text.c_str());
        } else if (g_keyboard->m_lastChar >= ' ' && g_keyboard->m_lastChar < 0x7f) {
            // (The original takes every character, enter and tab too.)
            m_text += (wchar_t)g_keyboard->m_lastChar;
            m_emitter->SetText(m_text.c_str());
        }
    }
    m_justFocused = false;
}

void UITextField::Render(const float* position)
{
    // The box itself has a clear colour (DAT_0070c098 is never set), so
    // only the text is drawn here.
    const float unitScale[2] = { 1.0f, 1.0f };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(unitScale, nullptr, position);
    g_graphics->PushMatrix(0);
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    // 0x004f6700
    float scale = 15.0f / (float)m_emitter->m_font->FindGlyph('M').height * 2.0f * 240.0f / 853.0f;
    m_emitter->m_scale[0] = m_emitter->m_scale[1] = scale;
    m_emitter->m_position[0] = m_halfSize[0];
    m_emitter->m_position[1] = 0.0f;
    m_emitter->Render();
    g_graphics->PopMatrix();
}

void UITextField::Focus()
{
    if (!m_focused && g_keyboard) {
        g_keyboard->SaveCallbacks(&m_savedKeys);   // 0x004f6b10
        g_keyboard->m_blocked = 1;                 // 0x004f6bd0
    }
    m_focused = true;
    m_justFocused = true;
}

void UITextField::Unfocus()
{
    if (m_focused && g_keyboard) {
        g_keyboard->RestoreCallbacks(&m_savedKeys);   // 0x004f6c60
        g_keyboard->m_blocked = 0;                    // 0x004f6c90
    }
    m_focused = false;
}

void UITextField::SetText(const wchar_t* text)
{
    m_text = text;
    m_emitter->SetText(text);
}

} // namespace SMB_1
