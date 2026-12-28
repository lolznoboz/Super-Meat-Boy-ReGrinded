// Platform threads: threads, locks and events. On Windows they are the
// calls the original makes (critical sections, CreateThread) or the C++
// library's; elsewhere pthreads (posix/PlatformThread_Posix.cpp), since the
// PS3's C++ library comes without std::thread and std::mutex.
#pragma once

#include <stdint.h>
#include <functional>
#include <mutex>

#if defined(_WIN32)
#include <condition_variable>
#include <thread>
#elif defined(SMB_PLATFORM_PS3)
#include "platform/ps3/Ps3Pthread.h"
#else
#include <pthread.h>
#endif

namespace Platform {

// A lock the thread that holds it may take again: a critical section.
class CriticalSection
{
public:
    CriticalSection();
    ~CriticalSection();
    void Enter();
    void Leave();
    // For std::lock_guard.
    void lock() { Enter(); }
    void unlock() { Leave(); }

    CriticalSection(const CriticalSection&) = delete;
    CriticalSection& operator=(const CriticalSection&) = delete;

private:
#if defined(_WIN32)
    // A CRITICAL_SECTION, kept out of this header with windows.h.
    void* m_storage[6];
#else
    pthread_mutex_t m_mutex;
#endif
};

typedef std::lock_guard<CriticalSection> ScopedLock;

// A thread started with a function and its argument.
struct ThreadHandle;

enum ThreadPriority { THREAD_NORMAL = 0, THREAD_LOWEST = 1 };

// Null when the thread could not be started.
ThreadHandle* Thread_Start(void (*func)(void*), void* arg, ThreadPriority priority);
// Waits for the thread to end. Several threads may wait for the same one.
void Thread_Wait(ThreadHandle* thread);
// Another handle to the same thread, for a wait that outlives the first.
ThreadHandle* Thread_Share(ThreadHandle* thread);
// Lets go of a handle; the thread runs on.
void Thread_Release(ThreadHandle* thread);

void Thread_Sleep(uint32_t milliseconds);
// Lets another thread run, if one is ready (Sleep(0)).
void Thread_Yield();

#if defined(_WIN32)

using Mutex = std::mutex;
using RecursiveMutex = std::recursive_mutex;
using ConditionVariable = std::condition_variable;
using Thread = std::thread;
inline Thread Thread_ForLoading(std::function<void()> run) { return Thread(std::move(run)); }

#else

class Mutex
{
public:
    Mutex()  { pthread_mutex_init(&m_mutex, nullptr); }
    ~Mutex() { pthread_mutex_destroy(&m_mutex); }
    void lock()   { pthread_mutex_lock(&m_mutex); }
    void unlock() { pthread_mutex_unlock(&m_mutex); }
    pthread_mutex_t* Native() { return &m_mutex; }

    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

private:
    pthread_mutex_t m_mutex;
};

using RecursiveMutex = CriticalSection;

// The parts of std::condition_variable the engine uses.
class ConditionVariable
{
public:
    ConditionVariable()  { pthread_cond_init(&m_cond, nullptr); }
    ~ConditionVariable() { pthread_cond_destroy(&m_cond); }
    void notify_one() { pthread_cond_signal(&m_cond); }
    void notify_all() { pthread_cond_broadcast(&m_cond); }
    template <class Ready> void wait(std::unique_lock<Mutex>& lock, Ready ready)
    {
        while (!ready())
            pthread_cond_wait(&m_cond, lock.mutex()->Native());
    }

    ConditionVariable(const ConditionVariable&) = delete;
    ConditionVariable& operator=(const ConditionVariable&) = delete;

private:
    pthread_cond_t m_cond;
};

// The parts of std::thread the engine uses.
class Thread
{
public:
    Thread() {}
    explicit Thread(std::function<void()> run);
    Thread(Thread&& other) : m_handle(other.m_handle) { other.m_handle = nullptr; }
    Thread& operator=(Thread&& other)
    {
        ThreadHandle* handle = other.m_handle;
        other.m_handle = nullptr;
        m_handle = handle;
        return *this;
    }
    bool joinable() const { return m_handle != nullptr; }
    void join();
    void detach();

private:
    friend Thread Thread_ForLoading(std::function<void()> run);
    ThreadHandle* m_handle = nullptr;
};

// A thread that gives way to the game (on the PS3, which has room for two at
// a time), for what is loaded while it runs.
Thread Thread_ForLoading(std::function<void()> run);

#endif

} // namespace Platform
