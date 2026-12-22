// Game pads (Src\Joystick.cpp, Src\DIDevices.cpp). The input module keeps
// four (DAT_0070c0e4, 0x1fc bytes each) and fills them from XInput each
// poll; a pad calls its callbacks the way the keyboard does, with the
// button's KeyState.
#pragma once

#include "Keyboard.h"

// The pad's buttons, in the order of the original's mask table
// (DAT_006fa8a0) and the triggers after them.
enum PadButtonIndex
{
    PADBUTTON_A = 0,
    PADBUTTON_B = 1,
    PADBUTTON_X = 2,
    PADBUTTON_Y = 3,
    PADBUTTON_LB = 4,
    PADBUTTON_RB = 5,
    PADBUTTON_BACK = 6,
    PADBUTTON_START = 7,
    PADBUTTON_LTHUMB = 8,
    PADBUTTON_RTHUMB = 9,
    PADBUTTON_LT = 10,
    PADBUTTON_RT = 11,
    JB_MAX_BUTTONS = 12,
};

// The four directions of the d-pad (DAT_006fa8c8), which the sticks can
// stand in for.
enum PadPov
{
    PADPOV_UP = 0,
    PADPOV_RIGHT = 1,
    PADPOV_DOWN = 2,
    PADPOV_LEFT = 3,
    JB_MAX_POV = 4,
};

class Joystick
{
public:
    Joystick();   // 0x005049d0

    // 0x00504c70: called whenever a button goes down.
    void SetAnyButtonCallback(void (*fn)(int, int)) { m_anyCallback = fn; }
    // 0x00504c80
    void SetButtonCallback(int button, KeyCallback fn, void* arg);
    // 0x00504cc0
    void SetPovCallback(int pov, KeyCallback fn, void* arg);
    // 0x00504d00: takes every callback off, keeping them in new blocks
    // (*buttons, *povs) or, with NULL, in the pad.
    void SaveCallbacks(void** buttons, void** povs);
    // 0x00504e10: puts back what SaveCallbacks kept.
    void RestoreCallbacks(void** buttons, void** povs);
    // 0x00504db0: the state and every callback cleared.
    void Reset();

    struct Callback { KeyCallback fn; void* arg; };

    int      m_connected = 0;            // +0x00
    // +0x04..+0xf0: what the poll fills in.
    int      m_anyPressed = 0;           // +0x04 a button went down this poll
    float    m_leftStick[3] = {};        // +0x08 x, y (-1..1, up positive), 0
    int      m_unk14 = 0;                // +0x14
    float    m_rightStick[3] = {};       // +0x18
    int      m_unk24 = 0;                // +0x24
    // +0x28: the buttons; a trigger keeps its value (0..255) in unk08.
    KeyState m_buttons[JB_MAX_BUTTONS];
    KeyState m_povs[JB_MAX_POV];         // +0xb8
    int      m_unkE8[2] = {};            // +0xe8
    int      m_rightStickAsPov = 0;      // +0xf0 the right stick works the d-pad too
    int      m_leftStickAsPov = 1;       // +0xf4 the left stick works the d-pad too ("useanalog")
    Callback m_buttonCallbacks[JB_MAX_BUTTONS] = {};   // +0xf8
    Callback m_savedButtons[JB_MAX_BUTTONS] = {};      // +0x158
    Callback m_povCallbacks[JB_MAX_POV] = {};          // +0x1b8
    Callback m_savedPovs[JB_MAX_POV] = {};             // +0x1d8
    void (*m_anyCallback)(int, int) = nullptr;         // +0x1f8
};

enum { PAD_COUNT = 4 };
extern Joystick g_pads[PAD_COUNT];   // DAT_0070c0e4 (DAT_0070c0e8 = 4)

// DAT_006f9350: whether the pads call their callbacks (0x005069f0 sets it).
// The title's "press start" turns it off until a pad takes the player.
extern int g_padCallbacksOn;
inline void Input_SetPadCallbacks(int on) { g_padCallbacksOn = on; }

// The player's pad (0x0070c0f8: one entry of { index, pad, claimed }).
// 0x00505040: back to pad 0, unclaimed.
void PlayerPad_Reset();
// 0x00505010: the player's pad.
Joystick* PlayerPad();
// 0x00505000: whether the player's pad was claimed.
bool PlayerPad_Claimed();
// 0x00504f00: `pad` pressed a button while the player had none: it takes
// the player when it is the player's pad. Either way the claiming is over.
bool PlayerPad_Claim(Joystick* pad);

// The loops over every pad (0 .. DAT_0070c0e8) many binders run.
void Pads_SetButtonCallback(int button, KeyCallback fn, void* arg);
void Pads_SetPovCallback(int pov, KeyCallback fn, void* arg);
// 0x00504db0 on each pad.
void Pads_Reset();

// 0x0052eb70: reads the four pads and calls their callbacks.
void Input_PollPads();
