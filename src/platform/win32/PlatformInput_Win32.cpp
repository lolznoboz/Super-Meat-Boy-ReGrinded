// The Windows pads: the XInput users, the Sony pads, then the others; and
// the mouse.
#include "PadBackends.h"

#include <windows.h>

namespace Platform {

bool Pad_Read(int index, PadState* state)
{
    if (index < PAD_XINPUT_MAX)
        return XInputPad_Read(index, state);
    index -= PAD_XINPUT_MAX;
    if (index < PAD_SONY_MAX)
        return SonyPad_Read(index, state);
    return DirectPad_Read(index - PAD_SONY_MAX, state);
}

PadKind Pad_Kind(int index)
{
    if (index < PAD_XINPUT_MAX)
        return XInputPad_Kind(index);
    if (index < PAD_XINPUT_MAX + PAD_SONY_MAX)
        return SonyPad_Kind(index - PAD_XINPUT_MAX);
    return PAD_KIND_XBOX360;
}

// The original reads the buttons through DirectInput and the pointer from
// the system; here the system gives both.
bool Mouse_Read(void* window, MouseState* state)
{
    HWND hwnd = (HWND)window;
    if (GetForegroundWindow() != hwnd)
        return false;
    POINT point;
    RECT client;
    if (!GetCursorPos(&point) || !ScreenToClient(hwnd, &point) || !GetClientRect(hwnd, &client) ||
        client.right <= 0 || client.bottom <= 0)
        return false;
    state->x = (float)point.x / (float)client.right * 2.0f - 1.0f;
    state->y = (float)point.y / (float)client.bottom * 2.0f - 1.0f;
    static const int kButtons[3] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON };
    for (int i = 0; i < 3; ++i)
        state->buttons[i] = (GetAsyncKeyState(kButtons[i]) & 0x8000) != 0;
    return true;
}

uint32_t Mouse_Time()
{
    return GetTickCount();
}

std::vector<HidPad> ListHidPads()
{
    std::vector<HidPad> pads;
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || count == 0)
        return pads;
    std::vector<RAWINPUTDEVICELIST> devices(count + 8);
    count = (UINT)devices.size();
    UINT found = GetRawInputDeviceList(devices.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (found == (UINT)-1)
        return pads;
    for (UINT i = 0; i < found; ++i) {
        if (devices[i].dwType != RIM_TYPEHID)
            continue;
        RID_DEVICE_INFO info = {};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if ((int)GetRawInputDeviceInfoA(devices[i].hDevice, RIDI_DEVICEINFO, &info, &size) <= 0)
            continue;
        // Generic desktop page: joystick (4) or gamepad (5).
        if (info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5))
            continue;
        char path[512] = {};
        size = sizeof(path) - 1;
        if ((int)GetRawInputDeviceInfoA(devices[i].hDevice, RIDI_DEVICENAME, path, &size) <= 0)
            continue;
        HidPad pad;
        pad.path = path;
        pad.vendor = (uint16_t)info.hid.dwVendorId;
        pad.product = (uint16_t)info.hid.dwProductId;
        pads.push_back(pad);
    }
    return pads;
}

} // namespace Platform
