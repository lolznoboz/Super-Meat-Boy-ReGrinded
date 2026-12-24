// The readings of an ordinary joystick or game pad (one that is neither an
// XInput pad nor Sony's), turned into a PadState. No system calls here: the
// backends only fetch the numbers.
#pragma once

#include "PlatformInput.h"

#include <stdint.h>

namespace Platform {

// What such a pad reports, as DirectInput's DIJOYSTATE has it: the axes
// 0..65535 (right and down positive), the hat in hundredths of a degree
// clockwise from up (anything else when let go) and the buttons.
struct JoystickReading
{
    int32_t  x = 0x7fff;
    int32_t  y = 0x7fff;
    int32_t  rightX = 0x7fff;
    int32_t  rightY = 0x7fff;
    uint32_t hat = 0xffffffff;
    bool     buttons[32] = {};
};

// 0x0052df90, up to the callbacks.
void Joystick_Decode(const JoystickReading& reading, PadState* state);

} // namespace Platform
