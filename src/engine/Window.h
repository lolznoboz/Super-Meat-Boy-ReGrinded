// Game window. Constructor at 0x00454ea0; the system's part of it and the
// window procedure are in platform/win32/PlatformWindow_Win32.cpp. The code
// sits with Src\Engine.cpp in the exe.
#pragma once

#include "platform/PlatformWindow.h"

#include <stdint.h>

// Window creation parameters (0x40 bytes; built by Engine::Engine).
struct WindowDesc
{
    uint32_t unk00 = 0;            // +0x00
    void*    externalHwnd = nullptr;     // +0x04  used when createWindow != 1
    uint16_t width = 640;          // +0x08
    uint16_t height = 480;         // +0x0a
    uint32_t fullscreen = 0;       // +0x0c
    uint32_t show = 0;             // +0x10
    uint32_t createWindow = 0;     // +0x14
    void*    wndProc = nullptr;    // +0x18  a window procedure of the game's own; never set
    char     title[0x20] = {};     // +0x1c
};

class Window
{
public:
    explicit Window(const WindowDesc& desc);
    ~Window();   // 0x004550e0

    void*    Handle() const     { return m_hwnd; }   // the system's (an HWND)
    uint16_t Width() const      { return m_desc.width; }
    uint16_t Height() const     { return m_desc.height; }
    bool     Fullscreen() const { return m_desc.fullscreen == 1; }
    // Part of 0x00628980: the size and full screen setting after a reset.
    void SetMode(uint16_t width, uint16_t height, uint32_t fullscreen)
    {
        m_desc.width = width;
        m_desc.height = height;
        m_desc.fullscreen = fullscreen;
    }

private:
    void*      m_hwnd;              // +0x00
    // +0x04..+0x43: copy of the WindowDesc, whose first field is then
    // overwritten with the module handle
    WindowDesc m_desc;
    int        m_screenWidth;       // +0x44
    int        m_screenHeight;      // +0x48
    float      m_aspect;            // +0x4c
    // +0x50: passed to ShowCursor on every message; never set (see
    // Platform::Window_SetGame)
};

extern Window* g_window;   // DAT_00711dd8
