#include "UILabel.h"
#include "FontEmitter.h"
#include "Graphics.h"
#include "Matrix.h"
#include "Window.h"

namespace SMB_1 {

UILabelStyle g_defaultLabelStyle;

// 0x004f6700: scales the emitter so an 'M' is `pixels` tall on screen
// (the label draws on a -1..1 camera, so pixels are divided by the window
// size).
static void SetPixelHeight(FontEmitter* emitter, float pixels)
{
    float s = (pixels / (float)emitter->m_font->FindGlyph('M').height) * 2.0f;
    if (emitter->m_unk20 == 1) {
        s = (s * 240.0f) / 853.0f;
        emitter->m_scale[0] = s;
        emitter->m_scale[1] = s;
        return;
    }
    emitter->m_scale[0] = s / (float)g_window->Width();
    emitter->m_scale[1] = s / (float)g_window->Height();
}

// 0x00507330
UILabel::UILabel(const UILabelStyle* style)
    : m_style(style)
{
    TextEmitterFont* font = style->font ? style->font : g_font;
    m_emitter = new FontEmitter(nullptr, font);   // 0x004f4a50
    SetPixelHeight(m_emitter, style->height);
    m_emitter->m_alignment = 1;
}

UILabel::~UILabel()
{
    delete m_emitter;
}

// 0x00507870 -> 0x004f67d0
void UILabel::SetText(const wchar_t* text)
{
    m_emitter->SetText(text);
}

// 0x00507860
void UILabel::SetAlignment(int alignment)
{
    m_emitter->m_alignment = alignment;
}

// 0x005075d0
void UILabel::Draw()
{
    if (m_visible == 0)
        return;
    g_graphics->SetMatrixMode(0);
    g_graphics->EditMatrix(3).SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    float translate[2] = {
        (m_position[0] / (float)g_window->Width()) * 2.0f,
        (m_position[1] / (float)g_window->Height()) * 2.0f,
    };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(m_scale, nullptr, translate);
    g_graphics->PushMatrix(0);
    for (int i = 0; i < 4; ++i)
        m_emitter->m_color[i] = m_style->color[i];
    SetPixelHeight(m_emitter, m_style->height);
    m_emitter->Render();
    g_graphics->PopMatrix();
}

} // namespace SMB_1
