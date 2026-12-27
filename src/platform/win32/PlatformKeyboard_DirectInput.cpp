// Windows backend of PlatformKeyboard.h: DirectInput 8, as the original.
#define DIRECTINPUT_VERSION 0x0800
#include "platform/PlatformKeyboard.h"

#include <windows.h>
#include <dinput.h>

namespace Platform {

static IDirectInput8A*       g_directInput = nullptr;   // DAT_0070ca50
static IDirectInputDevice8A* g_diKeyboard = nullptr;    // DAT_0070cb08
static HWND                  g_helperWindow = nullptr;  // DAT_0070ca54

// The system part of 0x0052f230, and the keyboard half of 0x0052e6a0 (the
// device enumeration callback).
bool Keyboard_Open()
{
    HMODULE instance = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "TOMMUNISMENGINE_HELPERWIN";
    wc.hInstance = instance;
    RegisterClassExA(&wc);
    g_helperWindow = CreateWindowExA(0, "TOMMUNISMENGINE_HELPERWIN", "HELPERWIN", WS_OVERLAPPEDWINDOW,
                                     CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                     HWND_MESSAGE, nullptr, instance, nullptr);
    if (FAILED(DirectInput8Create(instance, DIRECTINPUT_VERSION, IID_IDirectInput8A,
                                  (void**)&g_directInput, nullptr)))
        return false;
    if (SUCCEEDED(g_directInput->CreateDevice(GUID_SysKeyboard, &g_diKeyboard, nullptr))) {
        g_diKeyboard->SetDataFormat(&c_dfDIKeyboard);
        // The original asks for exclusive access (1) on the helper window
        // and polls only while the game window is in front; background
        // non-exclusive access gives the same result and always succeeds.
        g_diKeyboard->SetCooperativeLevel(g_helperWindow, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
    }
    return true;
}

// The system part of 0x0052f380.
void Keyboard_Close()
{
    if (g_diKeyboard) {
        g_diKeyboard->Unacquire();
        g_diKeyboard->Release();
        g_diKeyboard = nullptr;
    }
    if (g_directInput) {
        g_directInput->Release();
        g_directInput = nullptr;
    }
    if (g_helperWindow) {
        DestroyWindow(g_helperWindow);
        UnregisterClassA("TOMMUNISMENGINE_HELPERWIN", GetModuleHandleA(nullptr));
        g_helperWindow = nullptr;
    }
}

// The start of 0x0052ecc0.
bool Keyboard_Read(void* window, uint8_t keys[256])
{
    if (!g_diKeyboard || GetForegroundWindow() != (HWND)window)
        return false;
    if (FAILED(g_diKeyboard->Poll()) && FAILED(g_diKeyboard->Acquire()))
        return false;
    return SUCCEEDED(g_diKeyboard->GetDeviceState(256, keys));
}

// 0x0052dd50
uint8_t Keyboard_Char(uint8_t key)
{
    UINT vk = MapVirtualKeyA(key, MAPVK_VSC_TO_VK);
    return (uint8_t)MapVirtualKeyA(vk, MAPVK_VK_TO_CHAR);
}

} // namespace Platform
