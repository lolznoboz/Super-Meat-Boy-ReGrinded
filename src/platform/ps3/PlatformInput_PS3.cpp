// PS3 backend (PSL1GHT) of PlatformInput.h: the pads of ports 1 to 7.
#include "platform/PlatformInput.h"

#include <io/pad.h>
#include <string.h>

namespace Platform {

static bool     g_started = false;
static padInfo2 g_info;
static PadState g_states[MAX_PORT_NUM];

// 0..255, 128 in the middle, to -32768..32767.
static int16_t Axis(uint16_t v) { return (int16_t)((int)(v & 255) * 257 - 32768); }

bool Pad_Read(int index, PadState* state)
{
    if (index == 0) {
        if (!g_started)
            ioPadInit(MAX_PORT_NUM);
        g_started = true;
        memset(&g_info, 0, sizeof(g_info));
        ioPadGetInfo2(&g_info);
    }
    if (!g_started || index >= MAX_PORT_NUM)
        return false;
    PadState& s = g_states[index];
    if (!(g_info.port_status[index] & 1)) {
        s = PadState();
        return false;
    }
    padData data;
    memset(&data, 0, sizeof(data));
    // No length: nothing changed since the last time.
    if (ioPadGetData((u32)index, &data) == 0 && data.len > 0) {
        s = PadState();
        const uint16_t one = data.button[PAD_BUTTON_OFFSET_DIGITAL1], two = data.button[PAD_BUTTON_OFFSET_DIGITAL2];
        static const uint16_t kOne[][2] = {
            { PAD_CTRL_UP, PAD_DPAD_UP }, { PAD_CTRL_DOWN, PAD_DPAD_DOWN }, { PAD_CTRL_LEFT, PAD_DPAD_LEFT },
            { PAD_CTRL_RIGHT, PAD_DPAD_RIGHT }, { PAD_CTRL_START, PAD_START }, { PAD_CTRL_SELECT, PAD_BACK },
            { PAD_CTRL_L3, PAD_LEFT_THUMB }, { PAD_CTRL_R3, PAD_RIGHT_THUMB },
        };
        static const uint16_t kTwo[][2] = {
            { PAD_CTRL_L1, PAD_LEFT_SHOULDER }, { PAD_CTRL_R1, PAD_RIGHT_SHOULDER }, { PAD_CTRL_CROSS, PAD_A },
            { PAD_CTRL_CIRCLE, PAD_B }, { PAD_CTRL_SQUARE, PAD_X }, { PAD_CTRL_TRIANGLE, PAD_Y },
        };
        for (const auto& button : kOne)
            if (one & button[0])
                s.buttons |= button[1];
        for (const auto& button : kTwo)
            if (two & button[0])
                s.buttons |= button[1];
        s.leftTrigger = two & PAD_CTRL_L2 ? 255 : 0;
        s.rightTrigger = two & PAD_CTRL_R2 ? 255 : 0;
        s.leftX = Axis(data.button[PAD_BUTTON_OFFSET_ANALOG_LEFT_X]);
        s.leftY = (int16_t)~Axis(data.button[PAD_BUTTON_OFFSET_ANALOG_LEFT_Y]);
        s.rightX = Axis(data.button[PAD_BUTTON_OFFSET_ANALOG_RIGHT_X]);
        s.rightY = (int16_t)~Axis(data.button[PAD_BUTTON_OFFSET_ANALOG_RIGHT_Y]);
    }
    *state = s;
    return true;
}

PadKind Pad_Kind(int) { return PAD_KIND_DUALSHOCK3; }

void Pad_SetLight(uint8_t, uint8_t, uint8_t) {}

void Pad_Shutdown()
{
    if (g_started)
        ioPadEnd();
    g_started = false;
}

} // namespace Platform
