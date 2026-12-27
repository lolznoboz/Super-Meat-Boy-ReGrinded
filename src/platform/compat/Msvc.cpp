#include "platform/compat/Msvc.h"

// Microsoft keeps one state a thread, which starts at 1.
static __thread uint32_t t_state = 1;

void Compat_Srand(unsigned seed) { t_state = seed; }

int Compat_Rand()
{
    t_state = t_state * 214013u + 2531011u;
    return (int)((t_state >> 16) & 0x7fff);
}
