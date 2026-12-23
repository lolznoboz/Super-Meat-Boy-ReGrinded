// The Windows pads: the XInput users, then the Sony pads.
#include "PadBackends.h"

#include <windows.h>

namespace Platform {

bool Pad_Read(int index, PadState* state)
{
    if (index < PAD_XINPUT_MAX)
        return XInputPad_Read(index, state);
    return SonyPad_Read(index - PAD_XINPUT_MAX, state);
}

PadKind Pad_Kind(int index)
{
    if (index < PAD_XINPUT_MAX)
        return XInputPad_Kind(index);
    return SonyPad_Kind(index - PAD_XINPUT_MAX);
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
