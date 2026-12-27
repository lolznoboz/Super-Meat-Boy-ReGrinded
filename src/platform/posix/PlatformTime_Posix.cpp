// Linux and PS4 backend of PlatformTime.h.
#include "platform/PlatformTime.h"

#include <time.h>

namespace Platform {

int64_t Time_Ticks()
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

int64_t Time_TicksPerSecond() { return 1000000000; }

uint32_t Time_Ms() { return (uint32_t)(Time_Ticks() / 1000000); }

} // namespace Platform
