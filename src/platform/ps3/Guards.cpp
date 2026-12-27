// The toolchain's C++ library is made for programs with one thread. When two
// threads come to a function's static object at once, it ends the program;
// this one lets the second wait, as everywhere else.
#include <stdint.h>
#include <sys/systime.h>

// The first byte says that the object is made (the compiler looks at it),
// the second half here that a thread is at it.
static volatile uint8_t* Made(uint64_t* guard) { return (volatile uint8_t*)guard; }
static volatile uint32_t* Busy(uint64_t* guard) { return (volatile uint32_t*)guard + 1; }

extern "C" int __cxa_guard_acquire(uint64_t* guard)
{
    for (;;) {
        if (*Made(guard)) {
            __sync_synchronize();
            return 0;
        }
        if (__sync_bool_compare_and_swap(Busy(guard), 0u, 1u)) {
            if (!*Made(guard))
                return 1;
            __sync_lock_release(Busy(guard));   // made just now
            continue;
        }
        sysUsleep(50);
    }
}

extern "C" void __cxa_guard_release(uint64_t* guard)
{
    __sync_synchronize();
    *Made(guard) = 1;
    __sync_lock_release(Busy(guard));
}

extern "C" void __cxa_guard_abort(uint64_t* guard) { __sync_lock_release(Busy(guard)); }
