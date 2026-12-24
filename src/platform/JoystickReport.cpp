#include "JoystickReport.h"

namespace Platform {

// DAT_006fa8d8: which button of the joystick each of the pad's buttons is.
// The order is that of the common PlayStation-like pads.
static const struct { uint8_t from; uint16_t button; } kButtons[10] = {
    { 1, PAD_A }, { 2, PAD_B }, { 0, PAD_X }, { 3, PAD_Y },
    { 4, PAD_LEFT_SHOULDER }, { 5, PAD_RIGHT_SHOULDER },
    { 8, PAD_BACK }, { 9, PAD_START },
    { 10, PAD_LEFT_THUMB }, { 11, PAD_RIGHT_THUMB },
};

static int16_t Axis(int32_t value)
{
    if (value < -32767)
        return -32767;
    return value > 32767 ? (int16_t)32767 : (int16_t)value;
}

void Joystick_Decode(const JoystickReading& reading, PadState* state)
{
    *state = PadState();
    for (const auto& entry : kButtons)
        if (reading.buttons[entry.from])
            state->buttons |= entry.button;
    // The triggers are buttons here, so all or nothing.
    state->leftTrigger = reading.buttons[6] ? 0xff : 0;
    state->rightTrigger = reading.buttons[7] ? 0xff : 0;

    // The original compares with these eight angles and no others.
    switch (reading.hat) {
    case 0:     state->buttons |= PAD_DPAD_UP; break;
    case 4500:  state->buttons |= PAD_DPAD_UP | PAD_DPAD_RIGHT; break;
    case 9000:  state->buttons |= PAD_DPAD_RIGHT; break;
    case 13500: state->buttons |= PAD_DPAD_RIGHT | PAD_DPAD_DOWN; break;
    case 18000: state->buttons |= PAD_DPAD_DOWN; break;
    case 22500: state->buttons |= PAD_DPAD_DOWN | PAD_DPAD_LEFT; break;
    case 27000: state->buttons |= PAD_DPAD_LEFT; break;
    case 31500: state->buttons |= PAD_DPAD_LEFT | PAD_DPAD_UP; break;
    }

    state->leftX = Axis(reading.x - 0x7fff);
    state->leftY = Axis(0x7fff - reading.y);
    state->rightX = Axis(reading.rightX - 0x7fff);
    state->rightY = Axis(0x7fff - reading.rightY);
}

} // namespace Platform
