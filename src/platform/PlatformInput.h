// Platform input: the small layer between the engine's game pad code
// (Src\DIDevices.cpp / Src\Joystick.cpp) and the system's pad API. Only a
// Windows backend exists (XInput 9.1.0, in win32/PlatformInput_XInput.cpp),
// as the original read its pads.
#pragma once

#include <stdint.h>

namespace Platform {

enum { PAD_MAX = 4 };

// The buttons, as XInput numbers them.
enum PadButton : uint16_t
{
    PAD_DPAD_UP = 0x0001,
    PAD_DPAD_DOWN = 0x0002,
    PAD_DPAD_LEFT = 0x0004,
    PAD_DPAD_RIGHT = 0x0008,
    PAD_START = 0x0010,
    PAD_BACK = 0x0020,
    PAD_LEFT_THUMB = 0x0040,
    PAD_RIGHT_THUMB = 0x0080,
    PAD_LEFT_SHOULDER = 0x0100,
    PAD_RIGHT_SHOULDER = 0x0200,
    PAD_A = 0x1000,
    PAD_B = 0x2000,
    PAD_X = 0x4000,
    PAD_Y = 0x8000,
};

// One reading of a pad: the buttons held, the triggers (0..255) and the
// sticks (-32768..32767, up and right positive).
struct PadState
{
    uint16_t buttons = 0;
    uint8_t  leftTrigger = 0;
    uint8_t  rightTrigger = 0;
    int16_t  leftX = 0;
    int16_t  leftY = 0;
    int16_t  rightX = 0;
    int16_t  rightY = 0;
};

// Reads pad `index` (0..PAD_MAX-1); false when none is plugged in there.
bool Pad_Read(int index, PadState* state);

} // namespace Platform
