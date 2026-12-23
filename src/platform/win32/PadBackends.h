// The parts of the Windows pad backend.
#pragma once

#include "platform/PlatformInput.h"

#include <string>
#include <vector>

namespace Platform {

// XInput (PlatformInput_XInput.cpp): user 0..PAD_XINPUT_MAX-1.
bool XInputPad_Read(int user, PadState* state);
PadKind XInputPad_Kind(int user);

// DualShock 4 and DualSense (PlatformInput_Sony.cpp): 0..PAD_SONY_MAX-1.
bool SonyPad_Read(int slot, PadState* state);
PadKind SonyPad_Kind(int slot);

// A joystick or gamepad in Windows' list of raw input devices.
struct HidPad
{
    std::string path;   // opens with CreateFile
    uint16_t    vendor = 0;
    uint16_t    product = 0;
};
std::vector<HidPad> ListHidPads();

} // namespace Platform
