// Platform time: the clocks the engine reads.
#pragma once

#include <stdint.h>

namespace Platform {

// Milliseconds since some moment in the past (timeGetTime on Windows).
uint32_t Time_Ms();
// The fine clock, and how many of its ticks are a second
// (QueryPerformanceCounter on Windows).
int64_t Time_Ticks();
int64_t Time_TicksPerSecond();

} // namespace Platform
