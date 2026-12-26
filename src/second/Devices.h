// The second player's own devices (see Devices.cpp), declared inside their
// copy of the game: there the names of engine/Keyboard.h, Mouse.h and
// Joystick.h mean these. The first player's are the ones outside the copy.
#pragma once

extern Keyboard* g_keyboard;
extern Mouse*    g_mouse;
extern Joystick (&g_pads)[PAD_COUNT];

// The functions need names of their own: a call finds the ones outside the
// copy too, through the type of its arguments.
#define Input_SetPadCallbacks  Second_SetPadCallbacks
#define PlayerPad_Reset        Second_PlayerPadReset
#define PlayerPad              Second_PlayerPad
#define PlayerPad_Claimed      Second_PlayerPadClaimed
#define PlayerPad_Claim        Second_PlayerPadClaim
#define Pads_SetButtonCallback Second_SetButtonCallback
#define Pads_SetPovCallback    Second_SetPovCallback
#define Pads_Reset             Second_PadsReset
#define Input_AnyPadButton     Second_AnyPadButton
#define Input_PromptPad        Second_PromptPad

void Input_SetPadCallbacks(int on);
void PlayerPad_Reset();
Joystick* PlayerPad();
bool PlayerPad_Claimed();
bool PlayerPad_Claim(Joystick* pad);
void Pads_SetButtonCallback(int button, KeyCallback fn, void* arg);
void Pads_SetPovCallback(int pov, KeyCallback fn, void* arg);
void Pads_Reset();
bool Input_AnyPadButton();
int  Input_PromptPad();
