// Which console this is: a PS4, a PS4 Pro or a PS5, and what it can show.
#pragma once

#include <stdint.h>

namespace Platform {

bool Console_IsPs5();

// The size of the screen: 1920 x 1080. With a file 2160p.txt in
// /data/SuperMeatBoy/ it is 3840 x 2160 where the game runs as a PS4 Pro's (a
// PS5 does so too).
void Console_ScreenSize(uint32_t* width, uint32_t* height);
// 2160p could not be had.
void Console_NoLargeScreen();
// Before 2160p is tried, and when it has been shown for a while. In between
// the file's name is 2160p_failed.txt. Should the program not get that far, it
// still is the next time, and that is in 1080p.
void Console_TryLargeScreen();
void Console_LargeScreenWorks();

} // namespace Platform
