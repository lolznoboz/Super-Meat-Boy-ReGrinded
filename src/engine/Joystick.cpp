// Src\Joystick.cpp and the pad half of Src\DIDevices.cpp. XInput
// pads, the other pads DirectInput knows and Sony's all come through
// platform/PlatformInput.h.
#include "Joystick.h"
#include "Engine.h"
#include "Input.h"
#include "Log.h"
#include "platform/PlatformInput.h"

#include "platform/PlatformTime.h"
#include <stdlib.h>
#include <string.h>

Joystick g_pads[PAD_COUNT];
int g_padCallbacksOn = 1;   // DAT_006f9350
int g_padAcceptWithO = 0;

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
    m_buttonCallbacks[button].fixed = 0;
    m_buttonCallbacks[button].with = 0;
}

void Joystick::SetMoveCallback(int button, KeyCallback fn, void* arg)
{
    SetButtonCallback(button, fn, arg);
    m_buttonCallbacks[button].fixed = 1;
}

void Joystick::SetMoveCallback(int button, int second, KeyCallback fn, void* arg)
{
    SetMoveCallback(button, fn, arg);
    SetMoveCallback(second, fn, arg);
    m_buttonCallbacks[button].with = second + 1;
    m_buttonCallbacks[second].with = button + 1;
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

// The plugged-in pads (in the original the four slots at DAT_0070ca74, 0x28
// bytes each, shared by XInput and DirectInput).
struct PadSource
{
    bool     connected = false;
    uint32_t held = 0;      // what is held: buttons, triggers and stick directions
    uint32_t pressed = 0;   // of those, what was not on the last poll
};
static PadSource g_padSources[Platform::PAD_MAX];
static int   g_padPolls = 0;        // DAT_0070ca58
static int   g_padInUse = -1;       // the source read into g_pads[0]
static bool  g_padChosen = false;   // it was used, not just plugged in
static uint32_t g_padLastPress = 0;    // when a button of it last went down
static int   g_padNext = -1;        // a source about to take over
static uint32_t g_padNextSince = 0;
static bool  g_promptPad = false;   // the menus show the pad, not the keyboard
static int   g_padReading = -1;     // the source a pad is being read from

// Two players (Input_Split): each one's pad, -1 for none, and what they used
// last.
static bool  g_split = false;
static int   g_splitPad[2] = { -1, -1 };
static bool  g_splitPrompt[2] = {};
static Platform::PadState g_padStates[Platform::PAD_MAX];

// Programs that turn a Sony pad into an Xbox pad leave both in sight, and
// both report each press. A second pad takes over only when the one in use
// is not pressed within this many milliseconds.
static const uint32_t kTwinPadMs = 80;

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

static bool IsSonyPad(int source)
{
    if (source < 0)
        return false;
    Platform::PadKind kind = Platform::Pad_Kind(source);
    return kind == Platform::PAD_KIND_DUALSHOCK3 || kind == Platform::PAD_KIND_DUALSHOCK4 ||
           kind == Platform::PAD_KIND_DUALSENSE;
}

// The state of a move on two buttons.
static KeyState EitherKey(const KeyState& a, const KeyState& b)
{
    for (int state : { KEYSTATE_PRESSED, KEYSTATE_HELD, KEYSTATE_RELEASED }) {
        if (a.state != state && b.state != state)
            continue;
        KeyState either = a.state == state ? a : b;
        if (a.state == state && b.state == state && b.heldMs > a.heldMs)
            either.heldMs = b.heldMs;
        return either;
    }
    return KeyState();
}

// `waiting`: the buttons (a bit each) whose move is called at its second
// button, when both have been read. A move bound in between, as when A
// closes the pause menu, is not called for a button already read.
static void CallButton(Joystick& pad, int index, KeyState& key, uint32_t* waiting)
{
    if (key.state == KEYSTATE_PRESSED)
        pad.m_anyPressed = 1;
    if (g_padCallbacksOn != 1)
        return;
    const int other = pad.m_buttonCallbacks[index].with - 1;
    if (other >= 0 && pad.m_buttonCallbacks[other].with == index + 1) {
        if (index < other) {
            *waiting |= 1u << index;
            return;
        }
        if (*waiting & (1u << other)) {
            KeyState either = EitherKey(pad.m_buttons[other], key);
            const Joystick::Callback move = pad.m_buttonCallbacks[index];
            if (either.state != KEYSTATE_UP && move.fn)
                move.fn(&either, move.arg);
            return;
        }
    }
    if (key.state == KEYSTATE_UP)
        return;
    // Both are looked up first: a callback may bind others or change the
    // setting.
    Joystick::Callback own = pad.m_buttonCallbacks[index];
    Joystick::Callback traded = {};
    if (g_padAcceptWithO == 1 && (index == PADBUTTON_A || index == PADBUTTON_B) && IsSonyPad(g_padReading)) {
        traded = pad.m_buttonCallbacks[index == PADBUTTON_A ? PADBUTTON_B : PADBUTTON_A];
        if (traded.fixed)
            traded.fn = nullptr;
        if (!own.fixed)
            own.fn = nullptr;
    }
    if (own.fn)
        own.fn(&key, own.arg);
    if (traded.fn)
        traded.fn(&key, traded.arg);
}

// 0x0052e350: one XInput reading into the pad, calling its callbacks.
static void ApplyReading(int source, Joystick& pad, int player)
{
    static const Platform::PadState none;
    const Platform::PadState& in = source >= 0 ? g_padStates[source] : none;
    g_padReading = source;
    pad.m_connected = source >= 0 ? 1 : 0;
    ReadStick(in.leftX, in.leftY, pad.m_leftStick);
    ReadStick(in.rightX, in.rightY, pad.m_rightStick);
    // DAT_0070cb10: one clock for all the pads, as in the original.
    // (One for each player.)
    static uint32_t lastPolls[2] = { Platform::Time_Ms(), Platform::Time_Ms() };
    uint32_t& lastPoll = lastPolls[player];
    uint32_t now = Platform::Time_Ms();
    int elapsed = (int)(now - lastPoll);
    // TODO: DAT_0070b3fc (a fixed step) replaces `elapsed` when set.

    pad.m_anyPressed = 0;
    uint32_t waiting = 0;
    for (int i = 0; i < 10; ++i) {
        Input_StepKey(pad.m_buttons[i], (in.buttons & kButtonMasks[i]) != 0, elapsed);
        CallButton(pad, i, pad.m_buttons[i], &waiting);
    }
    pad.m_buttons[PADBUTTON_LT].unk08 = in.leftTrigger;
    Input_StepKey(pad.m_buttons[PADBUTTON_LT], in.leftTrigger != 0, elapsed);
    pad.m_buttons[PADBUTTON_RT].unk08 = in.rightTrigger;
    Input_StepKey(pad.m_buttons[PADBUTTON_RT], in.rightTrigger != 0, elapsed);
    CallButton(pad, PADBUTTON_LT, pad.m_buttons[PADBUTTON_LT], &waiting);
    CallButton(pad, PADBUTTON_RT, pad.m_buttons[PADBUTTON_RT], &waiting);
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

// What is held on a pad, for telling which one is in use: the buttons, the
// triggers past a third and the sticks past a half.
static uint32_t HeldMask(const Platform::PadState& in)
{
    uint32_t held = in.buttons;
    if (in.leftTrigger > 85)
        held |= 1u << 16;
    if (in.rightTrigger > 85)
        held |= 1u << 17;
    const int16_t axes[4] = { in.leftX, in.leftY, in.rightX, in.rightY };
    for (int i = 0; i < 4; ++i) {
        if (axes[i] >= 16384)
            held |= 1u << (18 + i * 2);
        else if (axes[i] <= -16384)
            held |= 1u << (19 + i * 2);
    }
    return held;
}

static const char* PadKindName(Platform::PadKind kind)
{
    switch (kind) {
    case Platform::PAD_KIND_XBOXONE:    return "Xbox One";
    case Platform::PAD_KIND_DUALSHOCK3: return "DualShock 3";
    case Platform::PAD_KIND_DUALSHOCK4: return "DualShock 4";
    case Platform::PAD_KIND_DUALSENSE:  return "DualSense";
    default:                            return "Xbox 360";
    }
}

static void UsePad(int source, uint32_t now)
{
    g_padInUse = source;
    g_padChosen = true;
    g_padLastPress = now;
    g_padNext = -1;
    g_promptPad = true;
}

// Which pad is in use, after a reading of all of them.
static void ChoosePad(uint32_t now)
{
    if (g_padInUse >= 0 && !g_padSources[g_padInUse].connected) {
        g_padInUse = -1;
        g_padChosen = false;
    }
    if (g_padNext >= 0 && !g_padSources[g_padNext].connected)
        g_padNext = -1;
    for (int i = 0; i < Platform::PAD_MAX && g_padInUse < 0; ++i)
        if (g_padSources[i].connected)
            g_padInUse = i;
    if (g_padInUse < 0)
        return;

    if (g_padSources[g_padInUse].pressed != 0) {
        UsePad(g_padInUse, now);
        return;
    }
    for (int i = 0; i < Platform::PAD_MAX && g_padNext < 0; ++i) {
        if (i == g_padInUse || g_padSources[i].pressed == 0)
            continue;
        if (!g_padChosen) {
            UsePad(i, now);
            return;
        }
        if (now - g_padLastPress >= kTwinPadMs) {
            g_padNext = i;
            g_padNextSince = now;
        }
    }
    if (g_padNext >= 0 && now - g_padNextSince >= kTwinPadMs)
        UsePad(g_padNext, now);
}

// The same with two players: a pad nobody has goes to the one without, when
// a button of it is pressed. One that only repeats the presses of a pad
// already taken is left alone (see kTwinPadMs).
static void ChoosePads(uint32_t now)
{
    static uint32_t lastPress[2] = {};
    static uint32_t lastMask[2] = {};
    for (int p = 0; p < 2; ++p) {
        int& pad = g_splitPad[p];
        if (pad >= 0 && !g_padSources[pad].connected)
            pad = -1;
        if (pad >= 0 && g_padSources[pad].pressed != 0) {
            lastPress[p] = now;
            lastMask[p] = g_padSources[pad].pressed;
            g_splitPrompt[p] = true;
        }
    }
    static uint32_t nextMask = 0;
    if (g_padNext >= 0 && !g_padSources[g_padNext].connected)
        g_padNext = -1;
    if (g_splitPad[0] >= 0 && g_splitPad[1] >= 0) {
        g_padNext = -1;
        return;
    }
    auto twin = [&]() {
        for (int p = 0; p < 2; ++p)
            if (g_splitPad[p] >= 0 && now - lastPress[p] <= kTwinPadMs * 2 && (lastMask[p] & nextMask) != 0)
                return true;
        return false;
    };
    if (g_padNext >= 0) {
        if (twin()) {
            g_padNext = -1;
        } else if (now - g_padNextSince >= kTwinPadMs) {
            const int player = g_splitPad[1] < 0 ? 1 : 0;
            g_splitPad[player] = g_padNext;
            g_splitPrompt[player] = true;
            g_padNext = -1;
        }
        return;
    }
    for (int i = 0; i < Platform::PAD_MAX; ++i) {
        if (i == g_splitPad[0] || i == g_splitPad[1] || g_padSources[i].pressed == 0)
            continue;
        nextMask = g_padSources[i].pressed;
        if (twin())
            continue;
        g_padNext = i;
        g_padNextSince = now;
        return;
    }
}

// 0x0052eb70. The original reads each XInput user into the pad of the same
// number, calling the callbacks of all four.
void Input_PollPads()
{
    ++g_padPolls;
    for (int i = 0; i < Platform::PAD_MAX; ++i) {
        PadSource& source = g_padSources[i];
        bool connected = Platform::Pad_Read(i, &g_padStates[i]);
        uint32_t held = connected ? HeldMask(g_padStates[i]) : 0;
        if (connected && !source.connected) {
            // TODO: 0x00506c70 (a "pad plugged in" hook).
            if (g_engineLog)
                Log_Printf(g_engineLog, "Gamepad plugged in: %s", PadKindName(Platform::Pad_Kind(i)));
            g_promptPad = true;
            source.pressed = 0;
        } else {
            source.pressed = held & ~source.held;
        }
        source.connected = connected;
        source.held = held;
    }
    // Without a pad the buttons still held are let go.
    if (g_split) {
        ChoosePads(Platform::Time_Ms());
        ApplyReading(g_splitPad[0], g_pads[0], 0);
        return;
    }
    ChoosePad(Platform::Time_Ms());
    ApplyReading(g_padInUse, g_pads[0], 0);
}

void Input_ReadSecondPad(Joystick& pad)
{
    ApplyReading(g_split ? g_splitPad[1] : -1, pad, 1);
}

bool Input_CanSplit()
{
    for (const PadSource& source : g_padSources)
        if (source.connected)
            return true;
    return false;
}

bool Input_IsSplit()
{
    return g_split;
}

void Input_Split(bool on)
{
    if (g_split == on)
        return;
    g_split = on;
    g_padNext = -1;
    if (on) {
        // Who starts the race is the first player.
        g_splitPad[g_promptPad ? 0 : 1] = g_padInUse;
        g_splitPad[g_promptPad ? 1 : 0] = -1;
        g_splitPrompt[0] = g_promptPad;
        g_splitPrompt[1] = !g_promptPad;
        return;
    }
    // The first player's go on as the ones in use.
    if (g_splitPad[0] >= 0)
        g_padInUse = g_splitPad[0];
    g_promptPad = g_splitPrompt[0];
}

int Input_KeyboardPlayer()
{
    return g_split && g_splitPad[0] >= 0 && g_splitPad[1] < 0 ? 1 : 0;
}

int Input_PromptPad(int player)
{
    if (g_split) {
        const int pad = g_splitPad[player];
        return g_splitPrompt[player] && pad >= 0 ? (int)Platform::Pad_Kind(pad) : -1;
    }
    if (!g_promptPad || g_padInUse < 0)
        return -1;
    return Platform::Pad_Kind(g_padInUse);
}

void Input_KeyboardUsed(int player)
{
    if (g_split)
        g_splitPrompt[player] = false;
    else
        g_promptPad = false;
}
