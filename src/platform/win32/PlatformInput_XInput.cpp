// The Windows pad backend: XInput 9.1.0 (XINPUT9_1_0.dll), the version the
// original game imports.
#include "platform/PlatformInput.h"

#include <windows.h>
#include <xinput.h>

namespace Platform {

bool Pad_Read(int index, PadState* state)
{
    XINPUT_STATE xs = {};
    if (XInputGetState((DWORD)index, &xs) != ERROR_SUCCESS)
        return false;
    state->buttons = xs.Gamepad.wButtons;
    state->leftTrigger = xs.Gamepad.bLeftTrigger;
    state->rightTrigger = xs.Gamepad.bRightTrigger;
    state->leftX = xs.Gamepad.sThumbLX;
    state->leftY = xs.Gamepad.sThumbLY;
    state->rightX = xs.Gamepad.sThumbRX;
    state->rightY = xs.Gamepad.sThumbRY;
    return true;
}

} // namespace Platform
