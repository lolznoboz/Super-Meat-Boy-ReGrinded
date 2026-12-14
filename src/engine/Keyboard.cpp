// Src\Keyboard.cpp (key names only so far)
#include "Keyboard.h"

#include <string.h>

// 0x006f8e70: the name of each engine key code, as written in
// buttonmap.cfg. Unnamed codes are NULL. Copied from the executable.
const char* const g_keyNames[KEY_COUNT] = {
    "0", "1", "2", "3", "4", "5", "6", "7",  // 0
    "8", "9", "a", nullptr, nullptr, "+", "'", nullptr,  // 8
    nullptr, nullptr, "b", "back", "/", "c", nullptr, nullptr,  // 16
    ";", ",", nullptr, "d", nullptr, "delete", nullptr, "down",  // 24
    "e", "end", "=", "esc", "f", "f1", "f2", "f3",  // 32
    "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11",  // 40
    "f12", "f13", "f14", "f15", "g", "`", "h", "home",  // 48
    "i", "insert", "j", "k", nullptr, nullptr, "l", "[",  // 56
    "control", "left", nullptr, "shift", nullptr, "m", nullptr, nullptr,  // 64
    nullptr, "-", "*", nullptr, nullptr, "n", nullptr, nullptr,  // 72
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,  // 80
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "o",  // 88
    nullptr, "p", "pause", ".", nullptr, nullptr, nullptr, nullptr,  // 96
    "q", "r", "]", "rcontrol", "return", "right", nullptr, "rshift",  // 104
    nullptr, "s", nullptr, ";", "/", nullptr, "space", nullptr,  // 112
    nullptr, nullptr, "t", "tab", "u", nullptr, nullptr, "up",  // 120
    "v", nullptr, nullptr, "w", nullptr, nullptr, nullptr, nullptr,  // 128
    nullptr, nullptr, nullptr, nullptr, "x", "y", nullptr, "z",  // 136
};

// 0x004f6b40
int Keyboard_KeyFromName(const char* name)
{
    for (int i = 0; i < KEY_COUNT; ++i)
        if (g_keyNames[i] && strcmp(name, g_keyNames[i]) == 0)
            return i;
    return 0;
}
