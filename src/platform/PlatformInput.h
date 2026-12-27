// Platform input: the small layer between the engine's game pad and mouse
// code (Src\DIDevices.cpp / Src\Joystick.cpp) and the system's APIs. On
// Windows: XInput 9.1.0 (win32/PlatformInput_XInput.cpp) and
// DirectInput 8 for the other pads (win32/PlatformInput_DirectInput.cpp), as
// the original read its pads, and the DualShock 4 and DualSense as HID
// devices (win32/PlatformInput_Sony.cpp, not in the original). Elsewhere
// sdl/, ps3/ and ps4/ have one each.
#pragma once

#include <stdint.h>

namespace Platform {

// Pads 0..3 are the XInput users, 4..7 the Sony pads, 8..11 the others.
enum
{
    PAD_XINPUT_MAX = 4,
    PAD_SONY_MAX = 4,
    PAD_DIRECT_MAX = 4,
    PAD_MAX = PAD_XINPUT_MAX + PAD_SONY_MAX + PAD_DIRECT_MAX
};

// What a pad is, for the pictures of its buttons.
enum PadKind
{
    PAD_KIND_XBOX360 = 0,   // and any pad not known better
    PAD_KIND_XBOXONE,       // Xbox One and Xbox Series
    PAD_KIND_DUALSHOCK3,    // needs a driver that keeps its own USB numbers
    PAD_KIND_DUALSHOCK4,
    PAD_KIND_DUALSENSE,
    PAD_KIND_COUNT
};

// The buttons, as XInput numbers them. On a Sony pad A, B, X and Y are
// cross, circle, square and triangle, BACK is Share / Create and START is
// Options.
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
// The kind of a pad that Pad_Read just found plugged in.
PadKind Pad_Kind(int index);
// The colour of the pads' lights, on those that have one the system lets a
// program set (the DualShock 4 and DualSense), now and when plugged in later.
void Pad_SetLight(uint8_t red, uint8_t green, uint8_t blue);
// The program ends: gives the lights a neutral colour back and lets go of
// the pads.
void Pad_Shutdown();

// The mouse: where its pointer is in the window (-1..1, x to the right, y
// down) and whether its left, right and middle buttons are down.
struct MouseState
{
    float x = 0.0f;
    float y = 0.0f;
    bool  buttons[3] = {};
    float wheel = 0.0f;   // notches turned since the last read, away from the player above 0
};

// False while `window` (the system's handle) is not in front.
bool Mouse_Read(void* window, MouseState* state);
// The window says its wheel turned by `notches`.
void Mouse_AddWheel(float notches);
// Milliseconds, for how long the buttons are held.
uint32_t Mouse_Time();

} // namespace Platform
