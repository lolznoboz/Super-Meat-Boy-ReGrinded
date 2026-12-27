// The picture the PS3 sends to the television: chosen by
// PlatformWindow_PS3.cpp, shown by PlatformGraphics_RSX.cpp.
#pragma once

#include <stdint.h>

namespace Platform {

struct Ps3Video
{
    int      id = 0;       // VIDEO_RESOLUTION_*
    uint32_t width = 0;
    uint32_t height = 0;
};
const Ps3Video& Ps3Video_Mode();

// Before the program ends: waits until the RSX has nothing left to do. It would
// go on reading memory that is gone, and take the whole console down.
void Ps3Graphics_End();

} // namespace Platform
