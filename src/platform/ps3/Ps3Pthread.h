// The parts of pthreads that PlatformThread.h and posix/ use, made of the
// PS3's own threads and locks: PSL1GHT's pthreads library has no C++ header
// and wants to be set up before main, which is too late for the locks of
// global objects.
#pragma once

#include <lv2/cond.h>
#include <lv2/mutex.h>
#include <lv2/thread.h>
#include <string.h>
#include <sys/thread.h>

typedef sys_lwmutex_t pthread_mutex_t;
struct pthread_mutexattr_t { bool recursive; };
enum { PTHREAD_MUTEX_RECURSIVE = 1 };
inline int pthread_mutexattr_init(pthread_mutexattr_t* a) { a->recursive = false; return 0; }
inline int pthread_mutexattr_settype(pthread_mutexattr_t* a, int type) { a->recursive = type == PTHREAD_MUTEX_RECURSIVE; return 0; }
inline int pthread_mutexattr_destroy(pthread_mutexattr_t*) { return 0; }
inline int pthread_mutex_init(pthread_mutex_t* mutex, const pthread_mutexattr_t* a)
{
    sys_lwmutex_attr_t attributes;
    memset(&attributes, 0, sizeof(attributes));
    attributes.attr_protocol = SYS_LWMUTEX_PROTOCOL_PRIO;
    attributes.attr_recursive = a && a->recursive ? SYS_LWMUTEX_ATTR_RECURSIVE : SYS_LWMUTEX_ATTR_NOT_RECURSIVE;
    return sysLwMutexCreate(mutex, &attributes);
}
inline int pthread_mutex_destroy(pthread_mutex_t* mutex) { return sysLwMutexDestroy(mutex); }
inline int pthread_mutex_lock(pthread_mutex_t* mutex) { return sysLwMutexLock(mutex, 0); }
inline int pthread_mutex_unlock(pthread_mutex_t* mutex) { return sysLwMutexUnlock(mutex); }

// The PS3's belongs to one mutex from the start; this one learns which at
// the first wait. A signal before that has no one to wake.
struct pthread_cond_t
{
    sys_lwcond_t  cond;
    volatile bool made;
};
inline int pthread_cond_init(pthread_cond_t* c, const void*) { c->made = false; return 0; }
inline int pthread_cond_destroy(pthread_cond_t* c) { return c->made ? sysLwCondDestroy(&c->cond) : 0; }
inline int pthread_cond_signal(pthread_cond_t* c) { return c->made ? sysLwCondSignal(&c->cond) : 0; }
inline int pthread_cond_broadcast(pthread_cond_t* c) { return c->made ? sysLwCondSignalAll(&c->cond) : 0; }
inline int pthread_cond_wait(pthread_cond_t* c, pthread_mutex_t* mutex)
{
    if (!c->made) {   // the mutex is held
        sys_lwcond_attr_t attributes;
        memset(&attributes, 0, sizeof(attributes));
        sysLwCondCreate(&c->cond, mutex, &attributes);
        c->made = true;
    }
    return sysLwCondWait(&c->cond, 0);
}

typedef sys_ppu_thread_t pthread_t;
inline pthread_t pthread_self()
{
    sys_ppu_thread_t id = 0;
    sysThreadGetId(&id);
    return id;
}
inline bool pthread_equal(pthread_t a, pthread_t b) { return a == b; }
