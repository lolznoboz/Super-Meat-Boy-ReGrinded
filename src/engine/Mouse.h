// The mouse (0x50 bytes, the mouse part of Src\Input.cpp), polled with the
// other devices. Only Super Meat World's screens use it on the PC (and the
// level editor, not rebuilt, whose wheel and movement are left out).
#pragma once

#include "Keyboard.h"

enum MouseButton { MOUSE_LEFT = 0, MOUSE_RIGHT, MOUSE_MIDDLE, MOUSE_BUTTONS };

class Mouse
{
public:
    Mouse();   // 0x0051d370
    ~Mouse();

    // The pointer in the window, -1..1 (x to the right, y down).
    float    m_x = 0.0f;                     // +0x0c
    float    m_y = 0.0f;                     // +0x10
    KeyState m_buttons[MOUSE_BUTTONS];       // +0x14
    // 0x0051d540: called on every poll the button is not up.
    void SetCallback(int button, KeyCallback fn, void* arg);
    struct { KeyCallback fn; void* arg; } m_callbacks[MOUSE_BUTTONS] = {};   // +0x38
};

extern Mouse* g_mouse;   // DAT_0070c408

// 0x0052ef50: only while the game's window is in front.
void Mouse_Poll();
