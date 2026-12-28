// PS4 backend (OpenOrbis) of PlatformInput.h: the pads of the users who are
// logged in. The Share button belongs to the system, so the touch pad's
// button is BACK.
#include "platform/PlatformInput.h"
#include "platform/PlatformTime.h"
#include "platform/ps4/Console_PS4.h"

#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <string.h>

namespace Platform {

struct UserPad
{
    int32_t user = ORBIS_USER_SERVICE_USER_ID_INVALID;
    int32_t handle = -1;
};
static UserPad       g_pads[ORBIS_USER_SERVICE_MAX_LOGIN_USERS];
static OrbisPadColor g_light = {};
static bool          g_lightSet = false;

// Follows who logs in and out, once a second.
static void FindPads()
{
    static bool started = false;
    static uint32_t last = 0;
    const uint32_t now = Time_Ms();
    if (started && now - last < 1000)
        return;
    if (!started)
        scePadInit();
    started = true;
    last = now;
    OrbisUserServiceLoginUserIdList users;
    if (sceUserServiceGetLoginUserIdList(&users) != 0)
        return;
    for (int i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; ++i) {
        UserPad& pad = g_pads[i];
        if (pad.user == users.userId[i])
            continue;
        if (pad.handle >= 0)
            scePadClose(pad.handle);
        pad.handle = -1;
        pad.user = users.userId[i];
        if (pad.user == ORBIS_USER_SERVICE_USER_ID_INVALID)
            continue;
        pad.handle = scePadOpen(pad.user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);
        if (pad.handle >= 0 && g_lightSet)
            scePadSetLightBar(pad.handle, &g_light);
    }
}

// 0..255, 128 in the middle, to -32768..32767.
static int16_t Axis(uint8_t v) { return (int16_t)((int)v * 257 - 32768); }

bool Pad_Read(int index, PadState* state)
{
    if (index == 0)
        FindPads();
    if (index >= ORBIS_USER_SERVICE_MAX_LOGIN_USERS || g_pads[index].handle < 0)
        return false;
    OrbisPadData data;
    memset(&data, 0, sizeof(data));
    if (scePadReadState(g_pads[index].handle, &data) != 0 || !data.connected)
        return false;
    static const uint32_t kButtons[][2] = {
        { ORBIS_PAD_BUTTON_UP, PAD_DPAD_UP }, { ORBIS_PAD_BUTTON_DOWN, PAD_DPAD_DOWN },
        { ORBIS_PAD_BUTTON_LEFT, PAD_DPAD_LEFT }, { ORBIS_PAD_BUTTON_RIGHT, PAD_DPAD_RIGHT },
        { ORBIS_PAD_BUTTON_OPTIONS, PAD_START }, { ORBIS_PAD_BUTTON_TOUCH_PAD, PAD_BACK },
        { ORBIS_PAD_BUTTON_L3, PAD_LEFT_THUMB }, { ORBIS_PAD_BUTTON_R3, PAD_RIGHT_THUMB },
        { ORBIS_PAD_BUTTON_L1, PAD_LEFT_SHOULDER }, { ORBIS_PAD_BUTTON_R1, PAD_RIGHT_SHOULDER },
        { ORBIS_PAD_BUTTON_CROSS, PAD_A }, { ORBIS_PAD_BUTTON_CIRCLE, PAD_B },
        { ORBIS_PAD_BUTTON_SQUARE, PAD_X }, { ORBIS_PAD_BUTTON_TRIANGLE, PAD_Y },
    };
    *state = PadState();
    for (const auto& button : kButtons)
        if (data.buttons & button[0])
            state->buttons |= (uint16_t)button[1];
    state->leftTrigger = data.analogButtons.l2;
    state->rightTrigger = data.analogButtons.r2;
    state->leftX = Axis(data.leftStick.x);
    state->leftY = (int16_t)~Axis(data.leftStick.y);
    state->rightX = Axis(data.rightStick.x);
    state->rightY = (int16_t)~Axis(data.rightStick.y);
    return true;
}

// A PS5 has a game of the PS4 see a DualShock 4, whatever the player holds.
PadKind Pad_Kind(int) { return Console_IsPs5() ? PAD_KIND_DUALSENSE : PAD_KIND_DUALSHOCK4; }

void Pad_SetLight(uint8_t red, uint8_t green, uint8_t blue)
{
    g_light.r = red;
    g_light.g = green;
    g_light.b = blue;
    g_light.a = 255;
    g_lightSet = true;
    for (const UserPad& pad : g_pads)
        if (pad.handle >= 0)
            scePadSetLightBar(pad.handle, &g_light);
}

void Pad_Shutdown()
{
    for (UserPad& pad : g_pads) {
        if (pad.handle < 0)
            continue;
        scePadResetLightBar(pad.handle);
        scePadClose(pad.handle);
        pad = UserPad();
    }
}

} // namespace Platform
