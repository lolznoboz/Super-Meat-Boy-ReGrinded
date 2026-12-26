// Platform display: the video modes of the player's screen, and warnings.
#pragma once

#include <stdint.h>

namespace Platform {

struct DisplayMode
{
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t refreshRate = 0;   // in Hz
};

// The screen's mode number `index`; false when there are no more.
bool Display_Mode(int index, DisplayMode* mode);
// The mode the screen is in.
bool Display_CurrentMode(DisplayMode* mode);

// Shows a warning box and waits until the player closes it.
void Display_Warning(const char* title, const char* text);

} // namespace Platform
