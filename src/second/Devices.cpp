// The second player's devices: a keyboard and pads that take the place of
// g_keyboard and g_pads in their copy of the game. What they read is up to
// the input module (Input_Split in engine/Input.h).
#include "second/SecondGame.h"
#include "second/RaceLink.h"
#include "engine/Input.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"
#include "engine/Mouse.h"

RaceLink g_raceLink;

namespace Player2 {

#include "second/Devices.h"

static Joystick s_pads[PAD_COUNT];   // only the first is ever read
Joystick (&g_pads)[PAD_COUNT] = s_pads;
Keyboard* g_keyboard = nullptr;
Mouse*    g_mouse = nullptr;         // there is none: only the editor and the browser use it

void Devices_Create()
{
    if (!g_keyboard)
        g_keyboard = new Keyboard(true);
}

void Devices_Read()
{
    if (g_keyboard)
        Input_ReadSecondPlayer(g_pads[0], *g_keyboard);
}

void Input_SetPadCallbacks(int) {}
void PlayerPad_Reset() {}

Joystick* PlayerPad()
{
    return &g_pads[0];
}

bool PlayerPad_Claimed()
{
    return true;
}

bool PlayerPad_Claim(Joystick*)
{
    return false;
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

bool Input_AnyPadButton()
{
    return g_pads[0].m_anyPressed == 1;
}

#undef Input_PromptPad
int Second_PromptPad()
{
    return ::Input_PromptPad(1);
}

} // namespace Player2
