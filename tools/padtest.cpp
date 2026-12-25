// Checks the Sony pad report decoder with made-up reports, laid out as the
// pads send them, and the decoder of the pads DirectInput reads.
#include "platform/JoystickReport.h"
#include "platform/SonyPadReport.h"

#include <stdio.h>
#include <string.h>

using namespace Platform;

static int g_failed = 0;

static void Check(const char* name, bool ok)
{
    printf("%s %s\n", ok ? "ok    " : "FAILED", name);
    if (!ok)
        ++g_failed;
}

// One pad's reports: report number, size, and where the sticks, buttons and
// triggers are.
struct Layout { const char* name; PadKind kind; uint8_t report; size_t size, sticks, buttons, triggers; };

static void CheckJoystick()
{
    PadState state;
    JoystickReading rest;
    Joystick_Decode(rest, &state);
    Check("joystick at rest", state.buttons == 0 && state.leftTrigger == 0 && state.rightTrigger == 0 &&
          state.leftX == 0 && state.leftY == 0 && state.rightX == 0 && state.rightY == 0);

    static const uint16_t kButtons[12] = {
        PAD_X, PAD_A, PAD_B, PAD_Y, PAD_LEFT_SHOULDER, PAD_RIGHT_SHOULDER, 0, 0,
        PAD_BACK, PAD_START, PAD_LEFT_THUMB, PAD_RIGHT_THUMB,
    };
    bool ok = true;
    for (int i = 0; i < 32; ++i) {
        JoystickReading reading;
        reading.buttons[i] = true;
        Joystick_Decode(reading, &state);
        ok = ok && state.buttons == (i < 12 ? kButtons[i] : 0);
        ok = ok && state.leftTrigger == (i == 6 ? 255 : 0) && state.rightTrigger == (i == 7 ? 255 : 0);
    }
    Check("joystick buttons", ok);

    static const uint16_t kHat[8] = {
        PAD_DPAD_UP, PAD_DPAD_UP | PAD_DPAD_RIGHT, PAD_DPAD_RIGHT, PAD_DPAD_RIGHT | PAD_DPAD_DOWN,
        PAD_DPAD_DOWN, PAD_DPAD_DOWN | PAD_DPAD_LEFT, PAD_DPAD_LEFT, PAD_DPAD_LEFT | PAD_DPAD_UP,
    };
    ok = true;
    for (int i = 0; i < 8; ++i) {
        JoystickReading reading;
        reading.hat = i * 4500;
        Joystick_Decode(reading, &state);
        ok = ok && state.buttons == kHat[i];
    }
    JoystickReading letGo;
    letGo.hat = 0xffff;   // some drivers' centre
    Joystick_Decode(letGo, &state);
    Check("joystick hat", ok && state.buttons == 0);

    JoystickReading ends;
    ends.x = 65535;
    ends.y = 0;
    ends.rightX = 0;
    ends.rightY = 65535;
    Joystick_Decode(ends, &state);
    Check("joystick sticks", state.leftX == 32767 && state.leftY == 32767 && state.rightX == -32767 &&
          state.rightY == -32767);
}

// The light reports: sizes, where the colour is, and the checksum. The
// expected checksums come from Python's zlib.crc32.
static void CheckLights()
{
    static const uint8_t kRgb[3] = { 0xff, 0x20, 0x10 };
    struct Light { const char* name; PadKind kind; bool bluetooth, setup; size_t size, colour; int flag; uint8_t flagValue;
                   uint32_t crc; };
    static const Light kLights[] = {
        { "DualShock 4 light USB", PAD_KIND_DUALSHOCK4, false, false, 32, 6, 1, 0x02, 0 },
        { "DualShock 4 light Bluetooth", PAD_KIND_DUALSHOCK4, true, false, 78, 8, 3, 0x02, 0x229b4b5eu },
        { "DualSense light USB", PAD_KIND_DUALSENSE, false, false, 48, 45, 2, 0x04, 0 },
        { "DualSense light Bluetooth", PAD_KIND_DUALSENSE, true, false, 78, 47, 4, 0x04, 0x0024faf1u },
        { "DualSense light setup Bluetooth", PAD_KIND_DUALSENSE, true, true, 78, 0, 41, 0x02, 0xb274fbb8u },
    };
    for (const Light& light : kLights) {
        uint8_t data[SONYREPORT_LIGHT_MAX];
        const size_t size = SonyPad_EncodeLight(light.kind, light.bluetooth, light.setup, 3, kRgb, data);
        bool ok = size == light.size && data[light.flag] == light.flagValue;
        if (light.colour)
            ok = ok && memcmp(data + light.colour, kRgb, 3) == 0;
        if (light.bluetooth) {
            uint32_t crc = 0;
            for (int i = 0; i < 4; ++i)
                crc |= (uint32_t)data[size - 4 + i] << (8 * i);
            ok = ok && crc == light.crc;
        }
        Check(light.name, ok);
    }
}

int main()
{
    CheckJoystick();
    CheckLights();
    static const Layout kLayouts[] = {
        { "DualShock 4 USB", PAD_KIND_DUALSHOCK4, 0x01, 64, 1, 5, 8 },
        { "DualShock 4 Bluetooth, basic", PAD_KIND_DUALSHOCK4, 0x01, 10, 1, 5, 8 },
        { "DualShock 4 Bluetooth, full", PAD_KIND_DUALSHOCK4, 0x11, 547, 3, 7, 10 },
        { "DualSense USB", PAD_KIND_DUALSENSE, 0x01, 64, 1, 8, 5 },
        { "DualSense Bluetooth, basic", PAD_KIND_DUALSENSE, 0x01, 78, 1, 5, 8 },
        { "DualSense Bluetooth, full", PAD_KIND_DUALSENSE, 0x31, 78, 2, 9, 6 },
    };
    struct Button { const char* name; int byte; uint8_t value; uint16_t pad; };
    static const Button kButtons[] = {
        { "square", 0, 0x18, PAD_X }, { "cross", 0, 0x28, PAD_A }, { "circle", 0, 0x48, PAD_B },
        { "triangle", 0, 0x88, PAD_Y }, { "up", 0, 0x00, PAD_DPAD_UP }, { "right", 0, 0x02, PAD_DPAD_RIGHT },
        { "down", 0, 0x04, PAD_DPAD_DOWN }, { "left", 0, 0x06, PAD_DPAD_LEFT },
        { "L1", 1, 0x01, PAD_LEFT_SHOULDER }, { "R1", 1, 0x02, PAD_RIGHT_SHOULDER },
        { "share", 1, 0x10, PAD_BACK }, { "options", 1, 0x20, PAD_START },
        { "L3", 1, 0x40, PAD_LEFT_THUMB }, { "R3", 1, 0x80, PAD_RIGHT_THUMB },
    };
    for (const Layout& layout : kLayouts) {
        uint8_t data[600] = {};
        data[0] = layout.report;
        if (layout.report == 0x11)
            data[1] = 0xc0;
        memset(data + layout.sticks, 0x80, 4);
        data[layout.buttons] = 0x08;
        PadState state;
        bool ok = SonyPad_Decode(layout.kind, data, layout.size, &state) == SONYREPORT_STATE;
        ok = ok && state.buttons == 0 && state.leftTrigger == 0 && state.rightTrigger == 0;
        ok = ok && state.leftX > -400 && state.leftX < 400 && state.rightY > -400 && state.rightY < 400;
        for (const Button& button : kButtons) {
            data[layout.buttons] = 0x08;
            data[layout.buttons + 1] = 0;
            data[layout.buttons + button.byte] = button.value;
            SonyPad_Decode(layout.kind, data, layout.size, &state);
            if (state.buttons != button.pad) {
                printf("       %s gives %04x\n", button.name, state.buttons);
                ok = false;
            }
        }
        data[layout.buttons + 1] = 0;
        data[layout.sticks] = 0xff;       // left stick right
        data[layout.sticks + 1] = 0x00;   // and up
        data[layout.triggers] = 0xff;
        data[layout.triggers + 1] = 3;    // a worn trigger
        SonyPad_Decode(layout.kind, data, layout.size, &state);
        ok = ok && state.leftX == 32767 && state.leftY == 32767 && state.leftTrigger == 255 && state.rightTrigger == 0;
        Check(layout.name, ok);
    }
    uint8_t adapter[64] = { 0x01 };
    adapter[31] = 0x04;
    PadState state;
    Check("DualShock 4 adapter without a pad",
          SonyPad_Decode(PAD_KIND_DUALSHOCK4, adapter, 64, &state) == SONYREPORT_NO_PAD);
    return g_failed;
}
