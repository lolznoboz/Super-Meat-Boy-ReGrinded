#include "Mouse.h"
#include "Graphics.h"
#include "Input.h"
#include "Window.h"
#include "platform/PlatformInput.h"

Mouse* g_mouse = nullptr;   // DAT_0070c408

// 0x0051d370
Mouse::Mouse()
{
    g_mouse = this;
}

Mouse::~Mouse()
{
    g_mouse = nullptr;
}

// 0x0051d540
void Mouse::SetCallback(int button, KeyCallback fn, void* arg)
{
    m_callbacks[button].fn = fn;
    m_callbacks[button].arg = arg;
}

// 0x0052ef50
void Mouse_Poll()
{
    if (!g_mouse || !g_window)
        return;
    static uint32_t s_last = Platform::Mouse_Time();
    Platform::MouseState state;
    g_mouse->m_wheel = 0.0f;
    if (!Platform::Mouse_Read(g_window->Handle(), &state))
        return;
    g_mouse->m_wheel = state.wheel;
    uint32_t now = Platform::Mouse_Time();
    int elapsed = (int)(now - s_last);
    s_last = now;
    g_mouse->m_x = state.x;
    g_mouse->m_y = state.y;
    // With bars above and below the picture (D3DGraphics::ResetViewport) the
    // pointer is measured against the picture. The original measures it
    // against the window, so there its clicks land beside the pointer.
    if (g_graphics && g_graphics->ViewportMode() == 1) {
        float pictureHeight = (float)g_window->Width() / 1.7777778f;
        if (pictureHeight < (float)g_window->Height())
            g_mouse->m_y *= (float)g_window->Height() / pictureHeight;
    }
    for (int i = 0; i < MOUSE_BUTTONS; ++i) {
        KeyState& key = g_mouse->m_buttons[i];
        Input_StepKey(key, state.buttons[i], elapsed);   // 0x00506aa0
        if (key.state != KEYSTATE_UP && g_mouse->m_callbacks[i].fn)
            g_mouse->m_callbacks[i].fn(&key, g_mouse->m_callbacks[i].arg);
    }
}
