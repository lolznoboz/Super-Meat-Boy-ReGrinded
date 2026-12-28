// Which console this is: a PS4, a PS4 Pro or a PS5, and what it can show.
#pragma once

#include <stdint.h>

namespace Platform {

bool Console_IsPs5();

// The size of the screen: 3840 x 2160 where the game runs as a PS4 Pro's (a
// PS5 does so too), else 1920 x 1080.
void Console_ScreenSize(uint32_t* width, uint32_t* height);
// 2160p could not be had.
void Console_NoLargeScreen();
// Before 2160p is tried, and when it has been shown for a while. In between
// there is a file, 1080p.txt in /data/SuperMeatBoy/. Should the program not
// get that far, the file is still there the next time, and it is 1080p. The
// player may put it there as well.
void Console_TryLargeScreen();
void Console_LargeScreenWorks();

} // namespace Platform
