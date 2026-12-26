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
void SonyPad_SetLight(uint8_t red, uint8_t green, uint8_t blue);
void SonyPad_Shutdown();
// Whether the pad with these USB numbers is read there.
bool SonyPad_Handles(uint16_t vendor, uint16_t product);

// Every other pad (PlatformInput_DirectInput.cpp): 0..PAD_DIRECT_MAX-1.
bool DirectPad_Read(int slot, PadState* state);
PadKind DirectPad_Kind(int slot);

// A joystick or gamepad in Windows' list of raw input devices.
struct HidPad
{
    std::string path;   // opens with CreateFile
    uint16_t    vendor = 0;
    uint16_t    product = 0;
};
std::vector<HidPad> ListHidPads();

} // namespace Platform
