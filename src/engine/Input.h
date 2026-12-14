// The input module (Src\Input.cpp, Src\DIDevices.cpp): DirectInput 8
// devices polled once per engine update.
#pragma once

// 0x00506540: creates the DirectInput interface (0x0052f230, on a hidden
// "TOMMUNISMENGINE_HELPERWIN" window) and the keyboard.
void Input_Init();
void Input_Shutdown();   // 0x0052f380

// 0x00507000 -> 0x0052f510: polls the devices. Only the keyboard
// (0x0052ecc0) is rebuilt; the mouse (0x0052eb70) and pads (0x0052ef50)
// are TODO.
void Input_Update();

// Gamepads (DAT_0070c0e4, 4 x 0x1fc bytes). TODO: until DIDevices.cpp is
// rebuilt no pad ever reports a button.
bool Input_AnyPadButton();
