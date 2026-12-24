// The input module (Src\Input.cpp, Src\DIDevices.cpp): DirectInput 8
// devices polled once per engine update.
#pragma once

// 0x00506540: creates the DirectInput interface (0x0052f230, on a hidden
// "TOMMUNISMENGINE_HELPERWIN" window) and the keyboard and mouse.
void Input_Init();
void Input_Shutdown();   // 0x0052f380

// 0x00507000 -> 0x0052f510: polls the devices: the pads (0x0052eb70,
// engine/Joystick.h), the mouse (0x0052ef50, engine/Mouse.h) and the
// keyboard (0x0052ecc0).
void Input_Update();

// Whether a button of any pad went down this poll (as 0x00461c90 checks).
bool Input_AnyPadButton();

struct KeyState;
// 0x00506aa0: one poll of a key or button: down or not, and the
// milliseconds since the last poll.
void Input_StepKey(KeyState& key, bool down, int elapsedMs);
