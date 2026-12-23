// The XInput pads: XInput 9.1.0 (XINPUT9_1_0.dll), the version the original
// game imports. Which Xbox pad it is comes from the device's USB vendor and
// product numbers, which the original never asked for.
#include "PadBackends.h"

#include <windows.h>
#include <xinput.h>

namespace Platform {

static bool    g_connected[PAD_XINPUT_MAX] = {};
static PadKind g_kind[PAD_XINPUT_MAX] = {};

// XInputGetCapabilitiesEx, entry 108 of XINPUT1_4.dll (Windows 8 and
// later). It has no name and no documentation; SDL reads the numbers the
// same way.
struct CapabilitiesEx
{
    XINPUT_CAPABILITIES caps;
    WORD  vendor;
    WORD  product;
    WORD  version;
    WORD  unk1;
    DWORD unk2;
};
typedef DWORD(WINAPI* GetCapabilitiesExFn)(DWORD one, DWORD user, DWORD flags, CapabilitiesEx* out);

static GetCapabilitiesExFn GetCapabilitiesEx()
{
    static bool asked = false;
    static GetCapabilitiesExFn fn = nullptr;
    if (!asked) {
        asked = true;
        char path[MAX_PATH + 32];
        UINT length = GetSystemDirectoryA(path, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            strcat(path, "\\xinput1_4.dll");
            if (HMODULE dll = LoadLibraryA(path))
                fn = (GetCapabilitiesExFn)(void*)GetProcAddress(dll, (LPCSTR)108);
        }
    }
    return fn;
}

// The kind of the pad with these numbers. Xbox 360 pads, and the many that
// imitate one, use the Xbox 360 driver, which lists the pad ("IG_" in the
// path) with its own numbers. The Xbox One driver lists every pad as
// Microsoft's 0x02ff.
static PadKind KindFromIds(uint16_t vendor, uint16_t product, const std::vector<HidPad>& pads)
{
    const uint16_t kMicrosoft = 0x045e;
    if (vendor == 0 || product == 0)
        return PAD_KIND_XBOX360;   // the Xbox 360 wireless receiver
    if (vendor == kMicrosoft) {
        static const uint16_t kXbox360[] = { 0x028e, 0x028f, 0x0291, 0x02a0, 0x02a1, 0x02a9, 0x0719 };
        for (uint16_t id : kXbox360)
            if (product == id)
                return PAD_KIND_XBOX360;
        return PAD_KIND_XBOXONE;
    }
    bool xboxOneDriver = false;
    for (const HidPad& pad : pads) {
        if (pad.path.find("IG_") == std::string::npos && pad.path.find("ig_") == std::string::npos)
            continue;
        if (pad.vendor == vendor && pad.product == product)
            return PAD_KIND_XBOX360;
        if (pad.vendor == kMicrosoft && pad.product == 0x02ff)
            xboxOneDriver = true;
    }
    return xboxOneDriver ? PAD_KIND_XBOXONE : PAD_KIND_XBOX360;
}

static PadKind FindKind(int user)
{
    const std::vector<HidPad> pads = ListHidPads();
    CapabilitiesEx caps = {};
    GetCapabilitiesExFn getCaps = GetCapabilitiesEx();
    if (getCaps && getCaps(1, (DWORD)user, 0, &caps) == ERROR_SUCCESS)
        return KindFromIds(caps.vendor, caps.product, pads);
    // Windows 7: Xbox One when every XInput pad plugged in is one.
    int xboxOne = 0, others = 0;
    for (const HidPad& pad : pads) {
        if (pad.path.find("IG_") == std::string::npos && pad.path.find("ig_") == std::string::npos)
            continue;
        if (KindFromIds(pad.vendor, pad.product, pads) == PAD_KIND_XBOXONE)
            ++xboxOne;
        else
            ++others;
    }
    return xboxOne > 0 && others == 0 ? PAD_KIND_XBOXONE : PAD_KIND_XBOX360;
}

bool XInputPad_Read(int user, PadState* state)
{
    XINPUT_STATE xs = {};
    if (XInputGetState((DWORD)user, &xs) != ERROR_SUCCESS) {
        g_connected[user] = false;
        return false;
    }
    if (!g_connected[user]) {
        g_connected[user] = true;
        g_kind[user] = FindKind(user);
    }
    state->buttons = xs.Gamepad.wButtons;
    state->leftTrigger = xs.Gamepad.bLeftTrigger;
    state->rightTrigger = xs.Gamepad.bRightTrigger;
    state->leftX = xs.Gamepad.sThumbLX;
    state->leftY = xs.Gamepad.sThumbLY;
    state->rightX = xs.Gamepad.sThumbRX;
    state->rightY = xs.Gamepad.sThumbRY;
    return true;
}

PadKind XInputPad_Kind(int user)
{
    return g_kind[user];
}

} // namespace Platform
