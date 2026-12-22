// Src\Joystick.cpp and the pad half of Src\DIDevices.cpp. The original also
// opens DirectInput joysticks that are not XInput pads (0x0052e6a0,
// 0x0052df90); those are TODO, so only XInput pads work.
#include "Joystick.h"
#include "Engine.h"
#include "Input.h"
#include "Log.h"
#include "platform/PlatformInput.h"

#include <windows.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>

Joystick g_pads[PAD_COUNT];
int g_padCallbacksOn = 1;   // DAT_006f9350

// 0x005049d0 (0x0052f400 registers it in the first free slot: pad i reads
// XInput user i).
Joystick::Joystick()
{
}

// 0x00504c80
void Joystick::SetButtonCallback(int button, KeyCallback fn, void* arg)
{
    if (button >= JB_MAX_BUTTONS)
        FatalError("button < JB_MAX_BUTTONS");   // an assert in the original
    m_buttonCallbacks[button].fn = fn;
    m_buttonCallbacks[button].arg = arg;
}

// 0x00504cc0
void Joystick::SetPovCallback(int pov, KeyCallback fn, void* arg)
{
    if (pov >= JB_MAX_POV)
        FatalError("pov < JB_MAX_POV");
    m_povCallbacks[pov].fn = fn;
    m_povCallbacks[pov].arg = arg;
}

// 0x00504d00
void Joystick::SaveCallbacks(void** buttons, void** povs)
{
    if (buttons == nullptr) {
        memcpy(m_savedButtons, m_buttonCallbacks, sizeof(m_buttonCallbacks));
    } else {
        void* block = malloc(sizeof(m_buttonCallbacks));
        memcpy(block, m_buttonCallbacks, sizeof(m_buttonCallbacks));
        *buttons = block;
    }
    if (povs == nullptr) {
        memcpy(m_savedPovs, m_povCallbacks, sizeof(m_povCallbacks));
    } else {
        void* block = malloc(sizeof(m_povCallbacks));
        memcpy(block, m_povCallbacks, sizeof(m_povCallbacks));
        *povs = block;
    }
    memset(m_buttonCallbacks, 0, sizeof(m_buttonCallbacks));
    memset(m_povCallbacks, 0, sizeof(m_povCallbacks));
}

// 0x00504e10
void Joystick::RestoreCallbacks(void** buttons, void** povs)
{
    if (buttons != nullptr && *buttons != nullptr) {
        memcpy(m_buttonCallbacks, *buttons, sizeof(m_buttonCallbacks));
        free(*buttons);
        *buttons = nullptr;
    } else {
        memcpy(m_buttonCallbacks, m_savedButtons, sizeof(m_buttonCallbacks));
        memset(m_savedButtons, 0, sizeof(m_savedButtons));
    }
    if (povs != nullptr && *povs != nullptr) {
        memcpy(m_povCallbacks, *povs, sizeof(m_povCallbacks));
        free(*povs);
        *povs = nullptr;
    } else {
        memcpy(m_povCallbacks, m_savedPovs, sizeof(m_povCallbacks));
        memset(m_savedPovs, 0, sizeof(m_savedPovs));
    }
}

// 0x00504db0: clears +0x04..+0xf0, so not the stick switches.
void Joystick::Reset()
{
    m_anyPressed = 0;
    memset(m_leftStick, 0, sizeof(m_leftStick));
    m_unk14 = 0;
    memset(m_rightStick, 0, sizeof(m_rightStick));
    m_unk24 = 0;
    for (KeyState& key : m_buttons)
        key = KeyState();
    for (KeyState& key : m_povs)
        key = KeyState();
    m_unkE8[0] = m_unkE8[1] = 0;
    memset(m_buttonCallbacks, 0, sizeof(m_buttonCallbacks));
    memset(m_povCallbacks, 0, sizeof(m_povCallbacks));
    memset(m_savedPovs, 0, sizeof(m_savedPovs));
    memset(m_savedButtons, 0, sizeof(m_savedButtons));
}

void Pads_SetButtonCallback(int button, KeyCallback fn, void* arg)
{
    for (Joystick& pad : g_pads)
        pad.SetButtonCallback(button, fn, arg);
}

void Pads_SetPovCallback(int pov, KeyCallback fn, void* arg)
{
    for (Joystick& pad : g_pads)
        pad.SetPovCallback(pov, fn, arg);
}

void Pads_Reset()
{
    for (Joystick& pad : g_pads)
        pad.Reset();
}

// --- The player's pad (0x0070c0f8) ---

static struct
{
    int       index = 0;           // DAT_0070c0f8
    Joystick* pad = &g_pads[0];    // DAT_0070c0fc
    int       claimed = 0;         // DAT_0070c100
} g_playerPad;
static int g_playerPadsDone = 0;   // DAT_0070c0f0: players whose claiming is over

// 0x00505040. TODO: the profile's vtable +0x30 (DAT_00711e10).
void PlayerPad_Reset()
{
    g_playerPad.index = 0;
    g_playerPad.pad = &g_pads[0];
    g_playerPad.claimed = 0;
    g_playerPadsDone = 0;
}

// 0x00505010
Joystick* PlayerPad()
{
    return g_playerPad.pad;
}

// 0x00505000
bool PlayerPad_Claimed()
{
    return g_playerPadsDone == 1;
}

// 0x00466a90: every pad's left stick works the d-pad again. TODO: the
// profile's +0x14 = 0x1ca8.
static void OnPlayerPadClaimed()
{
    for (Joystick& pad : g_pads)
        pad.m_leftStickAsPov = 1;
}

// 0x00504f00. The table has room for one player, so only the pad that is
// already the player's can take it (the swap the original does for more
// players never happens); any other pad just ends the claiming.
bool PlayerPad_Claim(Joystick* pad)
{
    if (g_playerPadsDone == 1)
        return false;
    bool claimed = false;
    if (g_playerPad.pad == pad) {
        g_playerPad.claimed = 1;
        OnPlayerPadClaimed();
        claimed = true;
    }
    ++g_playerPadsDone;
    return claimed;
}

// --- Polling (0x0052eb70) ---

// The XInput slots (DAT_0070ca74, 0x28 bytes each).
static int g_padSlotConnected[PAD_COUNT] = {};
static int g_padPolls = 0;   // DAT_0070ca58

// 0x0052dc90: a stick's reading, nothing inside XInput's dead zone of
// 7849 (the original compares the square, 6.16068e7).
static void ReadStick(int x, int y, float* out)
{
    float xRange = x < 0 ? 32768.0f : 32767.0f;
    float yRange = y < 0 ? 32768.0f : 32767.0f;
    long long dx = x - 1, dy = y - 1;
    out[2] = 0.0f;
    if ((float)(dx * dx + dy * dy) >= 61606801.0f) {
        out[0] = (float)x / xRange;
        out[1] = (float)y / yRange;
        return;
    }
    out[0] = 0.0f;
    out[1] = 0.0f;
}

// DAT_006fa8a0 / DAT_006fa8c8
static const uint16_t kButtonMasks[10] = {
    Platform::PAD_A, Platform::PAD_B, Platform::PAD_X, Platform::PAD_Y,
    Platform::PAD_LEFT_SHOULDER, Platform::PAD_RIGHT_SHOULDER, Platform::PAD_BACK,
    Platform::PAD_START, Platform::PAD_LEFT_THUMB, Platform::PAD_RIGHT_THUMB,
};
static const uint16_t kPovMasks[JB_MAX_POV] = {
    Platform::PAD_DPAD_UP, Platform::PAD_DPAD_RIGHT, Platform::PAD_DPAD_DOWN, Platform::PAD_DPAD_LEFT,
};

static void CallButton(Joystick& pad, int index, KeyState& key)
{
    if (key.state == KEYSTATE_UP)
        return;
    if (key.state == KEYSTATE_PRESSED)
        pad.m_anyPressed = 1;
    if (pad.m_buttonCallbacks[index].fn && g_padCallbacksOn == 1)
        pad.m_buttonCallbacks[index].fn(&key, pad.m_buttonCallbacks[index].arg);
}

// 0x0052e350: one XInput reading into the pad, calling its callbacks.
static void ApplyReading(const Platform::PadState& in, Joystick& pad)
{
    ReadStick(in.leftX, in.leftY, pad.m_leftStick);
    ReadStick(in.rightX, in.rightY, pad.m_rightStick);
    // DAT_0070cb10: one clock for all the pads, as in the original.
    static DWORD lastPoll = timeGetTime();
    DWORD now = timeGetTime();
    int elapsed = (int)(now - lastPoll);
    // TODO: DAT_0070b3fc (a fixed step) replaces `elapsed` when set.

    pad.m_anyPressed = 0;
    for (int i = 0; i < 10; ++i) {
        Input_StepKey(pad.m_buttons[i], (in.buttons & kButtonMasks[i]) != 0, elapsed);
        CallButton(pad, i, pad.m_buttons[i]);
    }
    pad.m_buttons[PADBUTTON_LT].unk08 = in.leftTrigger;
    Input_StepKey(pad.m_buttons[PADBUTTON_LT], in.leftTrigger != 0, elapsed);
    pad.m_buttons[PADBUTTON_RT].unk08 = in.rightTrigger;
    Input_StepKey(pad.m_buttons[PADBUTTON_RT], in.rightTrigger != 0, elapsed);
    CallButton(pad, PADBUTTON_LT, pad.m_buttons[PADBUTTON_LT]);
    CallButton(pad, PADBUTTON_RT, pad.m_buttons[PADBUTTON_RT]);
    if (pad.m_anyPressed == 1 && pad.m_anyCallback)
        pad.m_anyCallback(0, 0);

    const float* l = pad.m_leftStick;
    const float* r = pad.m_rightStick;
    bool left[JB_MAX_POV] = { l[1] >= 0.5f, l[0] >= 0.5f, l[1] <= -0.5f, l[0] <= -0.5f };
    bool right[JB_MAX_POV] = { r[1] >= 0.5f, r[0] >= 0.5f, r[1] <= -0.5f, r[0] <= -0.5f };
    for (int i = 0; i < JB_MAX_POV; ++i) {
        bool down = (in.buttons & kPovMasks[i]) != 0;
        if (pad.m_leftStickAsPov == 1 && left[i])
            down = true;
        if (pad.m_rightStickAsPov == 1 && right[i])
            down = true;
        KeyState& key = pad.m_povs[i];
        Input_StepKey(key, down, elapsed);
        if (key.state != KEYSTATE_UP && pad.m_povCallbacks[i].fn && g_padCallbacksOn == 1)
            pad.m_povCallbacks[i].fn(&key, pad.m_povCallbacks[i].arg);
    }
    lastPoll = now;
}

// 0x0052eb70. A pad not yet seen is asked for every poll; one that goes
// away is marked unplugged and asked for again.
void Input_PollPads()
{
    ++g_padPolls;
    for (int i = 0; i < PAD_COUNT; ++i) {
        Platform::PadState state;
        Joystick& pad = g_pads[i];
        if (g_padSlotConnected[i] == 0) {
            if (Platform::Pad_Read(i, &state)) {
                g_padSlotConnected[i] = 1;
                pad.m_connected = 1;
                // TODO: 0x00506c70 (a "pad plugged in" hook).
                ApplyReading(state, pad);
            }
        } else if (Platform::Pad_Read(i, &state)) {
            pad.m_connected = 1;
            ApplyReading(state, pad);
        } else {
            g_padSlotConnected[i] = 0;
            pad.m_connected = 0;
        }
    }
}
