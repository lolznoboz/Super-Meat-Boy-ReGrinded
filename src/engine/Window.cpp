#include "Window.h"
#include "Log.h"

Window* g_window = nullptr;   // DAT_00711dd8

// 0x00454ea0
Window::Window(const WindowDesc& desc)
    : m_hwnd(nullptr), m_desc(desc), m_screenWidth(0), m_screenHeight(0), m_aspect(1.0f)
{
    if (desc.createWindow != 1) {
        m_hwnd = desc.externalHwnd;
    } else {
        Platform::WindowParams params;
        params.title = desc.title;
        params.width = desc.width;
        params.height = desc.height;
        params.fullscreen = m_desc.fullscreen == 1;
        params.show = desc.show == 1;
        m_hwnd = Platform::Window_Create(params, &m_screenWidth, &m_screenHeight);
        if (!m_hwnd)
            FatalError("Unable to create window");
        m_desc.externalHwnd = nullptr;
    }
    m_aspect = (float)desc.width / (float)desc.height;
    g_window = this;
    Platform::Window_SetGame(m_hwnd);
    // The original also calls CreateWindowStationA(NULL, 0, 0x37f, NULL)
    // here and keeps the result in DAT_00711ee4. Purpose unknown; skipped.
}

// 0x004550e0
Window::~Window()
{
    // +0x08 is cleared when this object created the window itself.
    if (m_desc.externalHwnd == nullptr)
        Platform::Window_Destroy(m_hwnd);
    if (g_window == this) {
        g_window = nullptr;
        Platform::Window_SetGame(nullptr);
    }
}
