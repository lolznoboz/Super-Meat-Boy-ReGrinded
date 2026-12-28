// pthreads backend of PlatformThread.h: Linux, PS4 and (see
// ps3/Ps3Pthread.h) PS3.
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"

#include <sched.h>
#if defined(SMB_PLATFORM_PS3)
#include <sys/systime.h>
#endif
#include <time.h>
#include <unistd.h>
#include <atomic>

namespace Platform {

CriticalSection::CriticalSection()
{
    // The PS4's calls keep a pointer in the attributes, for which the type
    // of OpenOrbis is too small, and number the kinds as FreeBSD does.
    union { pthread_mutexattr_t attributes; void* pointer; } room = {};
#if defined(SMB_PLATFORM_PS4)
    const int recursive = 2;
#else
    const int recursive = PTHREAD_MUTEX_RECURSIVE;
#endif
    pthread_mutexattr_init(&room.attributes);
    pthread_mutexattr_settype(&room.attributes, recursive);
    pthread_mutex_init(&m_mutex, &room.attributes);
    pthread_mutexattr_destroy(&room.attributes);
}

CriticalSection::~CriticalSection() { pthread_mutex_destroy(&m_mutex); }
void CriticalSection::Enter() { pthread_mutex_lock(&m_mutex); }
void CriticalSection::Leave() { pthread_mutex_unlock(&m_mutex); }

// Counts its handles and the running thread itself, so that any number of
// threads can wait for it (pthread_join allows one).
struct ThreadHandle
{
    std::function<void()> run;
    pthread_mutex_t lock;
    pthread_cond_t  ended;
    bool            done = false;
    int             references = 2;
};

namespace {

void Drop(ThreadHandle* thread)
{
    pthread_mutex_lock(&thread->lock);
    bool last = --thread->references == 0;
    pthread_mutex_unlock(&thread->lock);
    if (last) {
        pthread_cond_destroy(&thread->ended);
        pthread_mutex_destroy(&thread->lock);
        delete thread;
    }
}

void* Main(void* param)
{
    ThreadHandle* thread = static_cast<ThreadHandle*>(param);
    thread->run();
    thread->run = nullptr;
    pthread_mutex_lock(&thread->lock);
    thread->done = true;
    pthread_cond_broadcast(&thread->ended);
    pthread_mutex_unlock(&thread->lock);
    Drop(thread);
    return nullptr;
}

#if defined(SMB_PLATFORM_PS3)
void Ps3Main(void* param)
{
    Main(param);
    sysThreadExit(0);
}
#endif

ThreadHandle* StartFunction(std::function<void()> run, ThreadPriority priority = THREAD_NORMAL)
{
    ThreadHandle* thread = new ThreadHandle;
    thread->run = std::move(run);
    pthread_mutex_init(&thread->lock, nullptr);
    pthread_cond_init(&thread->ended, nullptr);
#if defined(SMB_PLATFORM_PS3)
    // A thread runs until it waits, unless one that is more urgent (a
    // smaller number) is ready. The main one is 1001 (PlatformWindow_PS3.cpp).
    sys_ppu_thread_t id;
    char name[] = "SMB";
    int error = sysThreadCreate(&id, Ps3Main, thread, priority == THREAD_LOWEST ? 2000 : 1000, 256 * 1024, 0, name);
#else
    (void)priority;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    // As much as a Windows thread has. The consoles' default is far less.
    pthread_attr_setstacksize(&attributes, 1024 * 1024);
    pthread_t id;
    int error = pthread_create(&id, &attributes, Main, thread);
    pthread_attr_destroy(&attributes);
#endif
    if (error != 0) {
        thread->references = 1;
        Drop(thread);
        return nullptr;
    }
    return thread;
}

} // namespace

// The priority is a hint: an unprivileged thread cannot change its own on
// Linux, and the PS4 has cores to spare for loading.
ThreadHandle* Thread_Start(void (*func)(void*), void* arg, ThreadPriority priority)
{
    return StartFunction([func, arg] { func(arg); }, priority);
}

void Thread_Wait(ThreadHandle* thread)
{
    pthread_mutex_lock(&thread->lock);
    while (!thread->done)
        pthread_cond_wait(&thread->ended, &thread->lock);
    pthread_mutex_unlock(&thread->lock);
}

ThreadHandle* Thread_Share(ThreadHandle* thread)
{
    pthread_mutex_lock(&thread->lock);
    ++thread->references;
    pthread_mutex_unlock(&thread->lock);
    return thread;
}

void Thread_Release(ThreadHandle* thread) { Drop(thread); }

void Thread_Sleep(uint32_t milliseconds) { usleep(milliseconds * 1000); }

// When the engine last had time to spare, for the log (see
// ps3/PlatformGraphics_RSX.cpp and gl/PlatformGraphics_GLES2.cpp).
std::atomic<int64_t> g_lastYield{ 0 };

void Thread_Yield()
{
#if defined(SMB_PLATFORM_PS3)
    // Giving way only helps threads as urgent as this one, and those that load
    // are less so. The game's loops look again and again, so a moment is enough.
    sysUsleep(50);
#else
    sched_yield();
#endif
    g_lastYield = Time_Ticks();
}

Thread::Thread(std::function<void()> run)
{
    std::function<void()> here = run;
    m_handle = StartFunction(std::move(run));
    if (!m_handle)
        here();   // no thread to be had: the work still gets done
}

Thread Thread_ForLoading(std::function<void()> run)
{
    std::function<void()> here = run;
    Thread thread;
    thread.m_handle = StartFunction(std::move(run), THREAD_LOWEST);
    if (!thread.m_handle)
        here();
    return thread;
}

void Thread::join()
{
    if (!m_handle)
        return;
    Thread_Wait(m_handle);
    detach();
}

void Thread::detach()
{
    if (m_handle)
        Thread_Release(m_handle);
    m_handle = nullptr;
}

} // namespace Platform
