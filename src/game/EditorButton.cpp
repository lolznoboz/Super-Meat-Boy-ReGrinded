#include "EditorButton.h"
#include "engine/Animation.h"
#include "engine/Mouse.h"
#include "engine/UITextField.h"
#include "engine/Window.h"

#include <math.h>

namespace SMB_1 {

void EditorButton::Bind(FlashLibrary* library, FlashLibraryInstance* page, const char* name, bool textField)
{
    m_element = nullptr;
    m_field = nullptr;
    int entry = library->FindClipIndex(name);
    if (!page || entry < 0)
        return;
    m_element = ((FlashMovieClip*)library->Entry(page->m_entry))->FindElement(entry);
    m_entry = entry;
    if (textField && library->Entry(entry)->m_type == FLASH_EDITABLE_TEXTFIELD)
        m_field = ((FlashEditableTextField*)library->Entry(entry))->Field();
    if (!m_field)
        SetFrame(1);
}

void EditorButton::SetFrame(int frame)
{
    if (m_element && !m_field)
        m_element->SetFrame(frame);
}

// 0x004aa9a0
bool EditorButton::Hit() const
{
    if (!m_element || !m_enabled || !g_mouse || !g_window)
        return false;
    float x = g_mouse->m_x, y = -g_mouse->m_y;
    float width = (float)g_window->Width(), height = (float)g_window->Height();
    if (height > 0.0f && width / height != 16.0f / 9.0f)
        y *= width / height;
    float halfWidth = 0, halfHeight = 0, centre[2] = {};
    m_element->GetExtents(&halfWidth, &halfHeight, centre);
    const float* position = m_element->m_position;
    return x > (position[0] - halfWidth) / 426.5f && x < (position[0] + halfWidth) / 426.5f &&
           y > (position[1] - halfHeight) / 240.0f && y < (position[1] + halfHeight) / 240.0f;
}

void EditorButton::Update(Pointer pointer)
{
    if (!m_element || !m_enabled)
        return;
    bool pressed = pointer == MOUSE && g_mouse && g_mouse->m_buttons[MOUSE_LEFT].state == KEYSTATE_PRESSED;
    if (pointer == MOUSE ? Hit() : pointer == PAD_ON_IT) {
        SetFrame(2);
        if (m_hover)
            m_hover(m_hoverArg);
        if (pressed)
            Click();
    } else {
        if (pressed) {
            m_latched = false;
            if (m_field)
                m_field->Unfocus();
        }
        SetFrame(1);
    }
    if (m_latched)
        SetFrame(3);
    if (m_field)
        m_field->Update();
}

void EditorButton::Click()
{
    Select();
    if (m_click)
        m_click(m_clickArg);
}

void EditorButton::SetLatched(bool latched)
{
    m_latched = latched;
    if (latched)
        SetFrame(3);
}

void EditorButton::SetEnabled(bool enabled)
{
    m_enabled = enabled;
    if (m_element)
        m_element->m_entry = enabled ? m_entry : -1;
}

void EditorButton::Clear()
{
    if (m_field)
        m_field->Unfocus();
    SetFrame(1);
}

void EditorButton::Select()
{
    if (m_field && m_field->m_enabled)
        m_field->Focus();
    SetFrame(3);
}

} // namespace SMB_1
