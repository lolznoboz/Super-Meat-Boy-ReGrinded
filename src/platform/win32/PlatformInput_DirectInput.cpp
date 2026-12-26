// Joysticks and game pads that are not XInput pads, through DirectInput 8 as
// in the original (0x0052f230 looks for them, 0x0052e6a0 opens one and
// 0x0052eb70 reads it).
//
// Unlike the original, which only looks when the game starts, pads plugged
// in later are found too, an unplugged one gives its place back instead of
// ending the game ("Failed to get Joystick device"), and Sony's pads are
// left to PlatformInput_Sony.cpp.
#define DIRECTINPUT_VERSION 0x0800
#include "PadBackends.h"
#include "platform/JoystickReport.h"

#include <windows.h>
#include <dinput.h>

#include <algorithm>
#include <string>
#include <vector>

namespace Platform {

struct DirectPad
{
    IDirectInputDevice8A* device = nullptr;
    GUID                  instance = {};
    // Some pads have their right stick on Z and Rz instead of Rx and Ry.
    bool                  hasRightStick = false;
    bool                  rightStickOnZ = false;
    PadKind               kind = PAD_KIND_XBOX360;
};
static DirectPad      g_pads[PAD_DIRECT_MAX];
static IDirectInput8A* g_directInput = nullptr;
static bool           g_lookAgain = false;   // a pad was closed

static void ClosePad(DirectPad& pad)
{
    if (!pad.device)
        return;
    pad.device->Unacquire();
    pad.device->Release();
    pad = DirectPad();
    g_lookAgain = true;
}

static bool HasAxis(IDirectInputDevice8A* device, DWORD offset)
{
    DIDEVICEOBJECTINSTANCEA object = {};
    object.dwSize = sizeof(object);
    return SUCCEEDED(device->GetObjectInfo(&object, offset, DIPH_BYOFFSET));
}

// 0x0052e840, which asks WMI for the devices with "IG_" in their name; the
// device's own path has it as well.
static bool IsXInputPad(IDirectInputDevice8A* device)
{
    DIPROPGUIDANDPATH path = {};
    path.diph.dwSize = sizeof(path);
    path.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    path.diph.dwObj = 0;
    path.diph.dwHow = DIPH_DEVICE;
    if (FAILED(device->GetProperty(DIPROP_GUIDANDPATH, &path.diph)))
        return false;
    std::wstring name = path.wszPath;
    std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) { return (wchar_t)towupper(c); });
    return name.find(L"IG_") != std::wstring::npos;
}

// 0x0052e6a0
static BOOL CALLBACK OnDevice(const DIDEVICEINSTANCEA* found, void*)
{
    const int type = GET_DIDEVICE_TYPE(found->dwDevType);
    if (type != DI8DEVTYPE_GAMEPAD && type != DI8DEVTYPE_JOYSTICK)
        return DIENUM_CONTINUE;
    // The product's GUID starts with the USB vendor and product numbers.
    if (SonyPad_Handles(LOWORD(found->guidProduct.Data1), HIWORD(found->guidProduct.Data1)))
        return DIENUM_CONTINUE;
    DirectPad* freePad = nullptr;
    for (DirectPad& pad : g_pads) {
        if (!pad.device) {
            if (!freePad)
                freePad = &pad;
        } else if (IsEqualGUID(pad.instance, found->guidInstance)) {
            return DIENUM_CONTINUE;
        }
    }
    if (!freePad)
        return DIENUM_STOP;

    IDirectInputDevice8A* device = nullptr;
    if (FAILED(g_directInput->CreateDevice(found->guidInstance, &device, nullptr)))
        return DIENUM_CONTINUE;
    // The original gives the format before it asks for exclusive use, with
    // flags DirectInput refuses (1 alone), so the pad ends up shared.
    if (IsXInputPad(device) || FAILED(device->SetDataFormat(&c_dfDIJoystick))) {
        device->Release();
        return DIENUM_CONTINUE;
    }
    freePad->device = device;
    freePad->instance = found->guidInstance;
    // The DualShock 3's numbers: product 0x0268 of vendor 0x054c.
    if (found->guidProduct.Data1 == 0x0268054c)
        freePad->kind = PAD_KIND_DUALSHOCK3;
    if (HasAxis(device, DIJOFS_RX) && HasAxis(device, DIJOFS_RY)) {
        freePad->hasRightStick = true;
    } else if (HasAxis(device, DIJOFS_Z) && HasAxis(device, DIJOFS_RZ)) {
        freePad->hasRightStick = true;
        freePad->rightStickOnZ = true;
    }
    device->Acquire();
    return DIENUM_CONTINUE;
}

// Looks for pads at the start and whenever Windows' list of devices has
// changed. Asked at most twice a second.
static void LookForPads()
{
    static bool looked = false;
    static DWORD lastLook = 0;
    static std::vector<std::string> lastDevices;
    DWORD now = GetTickCount();
    if (looked && now - lastLook < 500)
        return;
    lastLook = now;

    std::vector<std::string> devices;
    for (const HidPad& pad : ListHidPads())
        devices.push_back(pad.path);
    if (looked && !g_lookAgain && devices == lastDevices)
        return;
    looked = true;
    g_lookAgain = false;
    lastDevices.swap(devices);

    if (!g_directInput &&
        FAILED(DirectInput8Create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                                  (void**)&g_directInput, nullptr)))
        return;
    g_directInput->EnumDevices(DI8DEVCLASS_ALL, OnDevice, nullptr, DIEDFL_ATTACHEDONLY);
}

PadKind DirectPad_Kind(int slot)
{
    return g_pads[slot].kind;
}

bool DirectPad_Read(int slot, PadState* state)
{
    if (slot == 0)
        LookForPads();
    DirectPad& pad = g_pads[slot];
    if (!pad.device)
        return false;
    pad.device->Poll();
    DIJOYSTATE raw = {};
    HRESULT hr = pad.device->GetDeviceState(sizeof(raw), &raw);
    if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) {
        hr = pad.device->Acquire();
        if (SUCCEEDED(hr))
            hr = pad.device->GetDeviceState(sizeof(raw), &raw);
    }
    if (FAILED(hr)) {
        ClosePad(pad);   // unplugged
        return false;
    }

    JoystickReading reading;
    reading.x = raw.lX;
    reading.y = raw.lY;
    if (pad.hasRightStick) {
        reading.rightX = pad.rightStickOnZ ? raw.lZ : raw.lRx;
        reading.rightY = pad.rightStickOnZ ? raw.lRz : raw.lRy;
    }
    reading.hat = raw.rgdwPOV[0];
    for (int i = 0; i < 32; ++i)
        reading.buttons[i] = (raw.rgbButtons[i] & 0x80) != 0;
    Joystick_Decode(reading, state);
    return true;
}

} // namespace Platform
