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

#include <string.h>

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

// The checksum of Bluetooth reports: CRC-32 over the byte 0xa2 (an output
// report's Bluetooth header) and the report.
static uint32_t OutputChecksum(const uint8_t* data, size_t size)
{
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i <= size; ++i) {
        crc ^= i == 0 ? 0xa2 : data[i - 1];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

// The layouts (as in Linux's hid-playstation driver), from the first byte
// after the header:
//   DualShock 4 (0x05 over USB, 0x11 over Bluetooth):
//     u8 what is set (1 rumble, 2 light, 4 blinking), u8, u8; u8 rumble[2];
//     u8 red, green, blue; u8 blink[2]
//   DualSense (0x02 over USB, 0x31 over Bluetooth):
//     u8 what is set[2] (the second's 4: light); ...; at 38 u8 what is set
//     (2: light setup); at 41 u8 light setup (2: fade the pad's own out);
//     at 44 u8 red, green, blue
size_t SonyPad_EncodeLight(PadKind kind, bool bluetooth, bool setup, uint8_t sequence, const uint8_t rgb[3],
                           uint8_t* data)
{
    memset(data, 0, SONYREPORT_LIGHT_MAX);
    uint8_t* fields;
    size_t size;
    if (kind == PAD_KIND_DUALSENSE) {
        if (bluetooth) {
            data[0] = 0x31;
            data[1] = (uint8_t)(sequence << 4);
            data[2] = 0x10;
            fields = data + 3;
            size = 78;
        } else {
            data[0] = 0x02;
            fields = data + 1;
            size = 48;
        }
        if (setup) {
            fields[38] = 0x02;
            fields[41] = 0x02;
        } else {
            fields[1] = 0x04;
            memcpy(fields + 44, rgb, 3);
        }
    } else {
        if (bluetooth) {
            data[0] = 0x11;
            data[1] = 0xc4;   // a report with a checksum; input every 4 ms
            fields = data + 3;
            size = 78;
        } else {
            data[0] = 0x05;
            fields = data + 1;
            size = 32;
        }
        fields[0] = 0x02;
        memcpy(fields + 5, rgb, 3);
    }
    if (bluetooth) {
        const uint32_t crc = OutputChecksum(data, size - 4);
        for (int i = 0; i < 4; ++i)
            data[size - 4 + i] = (uint8_t)(crc >> (8 * i));
    }
    return size;
}

} // namespace Platform
