// Keyboard (Src\Keyboard.cpp). Key codes are the engine's own numbering,
// an index into g_keyNames: for example 31 "down", 65 "left", 67 "shift",
// 109 "right", 118 "space", 127 "up".
#pragma once

enum { KEY_COUNT = 0x90 };

extern const char* const g_keyNames[KEY_COUNT];

// 0x004f6b40: the key code for a buttonmap.cfg name, 0 if unknown.
int Keyboard_KeyFromName(const char* name);

// TODO: 0x004f6a60 registers a key-press callback (code, function, arg).
