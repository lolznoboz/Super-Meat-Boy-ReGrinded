// pthreads backend of PlatformThread.h: Linux, PS4 and PS3.
#include "platform/PlatformThread.h"

#include <sched.h>
#include <time.h>
#include <unistd.h>

namespace Platform {

CriticalSection::CriticalSection()
{
    pthread_mutexattr_t attributes;
    pthread_mutexattr_init(&attributes);
    pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&m_mutex, &attributes);
    pthread_mutexattr_destroy(&attributes);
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

ThreadHandle* StartFunction(std::function<void()> run)
{
    ThreadHandle* thread = new ThreadHandle;
    thread->run = std::move(run);
    pthread_mutex_init(&thread->lock, nullptr);
    pthread_cond_init(&thread->ended, nullptr);
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    // As much as a Windows thread has. The consoles' default is far less.
    pthread_attr_setstacksize(&attributes, 1024 * 1024);
    pthread_t id;
    int error = pthread_create(&id, &attributes, Main, thread);
    pthread_attr_destroy(&attributes);
    if (error != 0) {
        thread->references = 1;
        Drop(thread);
        return nullptr;
    }
    return thread;
}

} // namespace

// The priority is a hint: an unprivileged thread cannot change its own on
// Linux, and the consoles have cores to spare for loading.
ThreadHandle* Thread_Start(void (*func)(void*), void* arg, ThreadPriority)
{
    return StartFunction([func, arg] { func(arg); });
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

void Thread_Yield() { sched_yield(); }

Thread::Thread(std::function<void()> run)
{
    std::function<void()> here = run;
    m_handle = StartFunction(std::move(run));
    if (!m_handle)
        here();   // no thread to be had: the work still gets done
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
