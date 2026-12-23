// The layouts, from the first byte after the report's header:
//   basic (DualShock 4 always, DualSense over Bluetooth until a program
//   turns its full reports on):
//     u8 leftX, leftY, rightX, rightY; u8 buttons[3]; u8 l2, r2
//   full DualSense:
//     u8 leftX, leftY, rightX, rightY; u8 l2, r2; u8 counter; u8 buttons[3]
//   buttons[0]: low nibble the d-pad (0 up, clockwise to 7, 8 released),
//               then square, cross, circle, triangle
//   buttons[1]: L1, R1, L2, R2, Share / Create, Options, L3, R3
// The sticks are 0..255, down positive.
#include "SonyPadReport.h"

namespace Platform {

static int16_t Axis(uint8_t v)
{
    return (int16_t)((int)v * 257 - 32768);
}

static int16_t AxisUp(uint8_t v)
{
    return (int16_t)(32767 - (int)v * 257);
}

// A worn trigger can rest a little above 0, and the game takes anything
// above 0 as pressed.
static uint8_t Trigger(uint8_t v)
{
    return v < 8 ? 0 : v;
}

static void DecodeFields(const uint8_t* sticks, const uint8_t* buttons, const uint8_t* triggers, PadState* state)
{
    static const uint16_t kHat[8] = {
        PAD_DPAD_UP, PAD_DPAD_UP | PAD_DPAD_RIGHT, PAD_DPAD_RIGHT, PAD_DPAD_RIGHT | PAD_DPAD_DOWN,
        PAD_DPAD_DOWN, PAD_DPAD_DOWN | PAD_DPAD_LEFT, PAD_DPAD_LEFT, PAD_DPAD_LEFT | PAD_DPAD_UP,
    };
    static const uint16_t kFace[4] = { PAD_X, PAD_A, PAD_B, PAD_Y };
    // L2 and R2 are read as triggers.
    static const uint16_t kOther[8] = {
        PAD_LEFT_SHOULDER, PAD_RIGHT_SHOULDER, 0, 0, PAD_BACK, PAD_START, PAD_LEFT_THUMB, PAD_RIGHT_THUMB,
    };
    unsigned held = 0;
    const int hat = buttons[0] & 0x0f;
    if (hat < 8)
        held |= kHat[hat];
    for (int i = 0; i < 4; ++i)
        if (buttons[0] & (0x10 << i))
            held |= kFace[i];
    for (int i = 0; i < 8; ++i)
        if (buttons[1] & (1 << i))
            held |= kOther[i];
    state->buttons = (uint16_t)held;
    state->leftX = Axis(sticks[0]);
    state->leftY = AxisUp(sticks[1]);
    state->rightX = Axis(sticks[2]);
    state->rightY = AxisUp(sticks[3]);
    state->leftTrigger = Trigger(triggers[0]);
    state->rightTrigger = Trigger(triggers[1]);
}

SonyReportResult SonyPad_Decode(PadKind kind, const uint8_t* data, size_t size, PadState* state)
{
    if (size < 10)
        return SONYREPORT_IGNORED;
    const uint8_t report = data[0];
    if (kind == PAD_KIND_DUALSENSE) {
        const uint8_t* full = nullptr;
        if (report == 0x31 && size >= 12)
            full = data + 2;
        else if (report == 0x01 && size != 10 && size != 78 && size >= 11)
            full = data + 1;   // USB; over Bluetooth report 1 is the basic one
        if (full) {
            DecodeFields(full, full + 7, full + 4, state);
            return SONYREPORT_STATE;
        }
        if (report != 0x01)
            return SONYREPORT_IGNORED;
        DecodeFields(data + 1, data + 5, data + 8, state);
        return SONYREPORT_STATE;
    }
    if (report == 0x01) {
        if (size == 64 && (data[31] & 0x04) != 0)
            return SONYREPORT_NO_PAD;
        DecodeFields(data + 1, data + 5, data + 8, state);
        return SONYREPORT_STATE;
    }
    // Full Bluetooth reports: two more header bytes, the first one's top bit
    // set when the report holds the pad's state.
    if (report >= 0x11 && report <= 0x19 && size >= 12 && (data[1] & 0x80) != 0) {
        DecodeFields(data + 3, data + 7, data + 10, state);
        return SONYREPORT_STATE;
    }
    return SONYREPORT_IGNORED;
}

} // namespace Platform
