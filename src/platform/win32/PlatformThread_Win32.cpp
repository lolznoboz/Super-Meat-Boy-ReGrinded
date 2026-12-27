// Windows backend of PlatformThread.h.
#include "platform/PlatformThread.h"

#include <windows.h>

namespace Platform {

namespace {

CRITICAL_SECTION* Native(void** storage)
{
    return reinterpret_cast<CRITICAL_SECTION*>(storage);
}

struct Start
{
    void (*func)(void*);
    void* arg;
};

DWORD WINAPI Run(void* param)
{
    Start start = *static_cast<Start*>(param);
    delete static_cast<Start*>(param);
    start.func(start.arg);
    return 0;
}

HANDLE Native(ThreadHandle* thread)
{
    return reinterpret_cast<HANDLE>(thread);
}

} // namespace

CriticalSection::CriticalSection()
{
    static_assert(sizeof(m_storage) >= sizeof(CRITICAL_SECTION), "room for a CRITICAL_SECTION");
    InitializeCriticalSection(Native(m_storage));
}

CriticalSection::~CriticalSection() { DeleteCriticalSection(Native(m_storage)); }
void CriticalSection::Enter() { EnterCriticalSection(Native(m_storage)); }
void CriticalSection::Leave() { LeaveCriticalSection(Native(m_storage)); }

ThreadHandle* Thread_Start(void (*func)(void*), void* arg, ThreadPriority priority)
{
    Start* start = new Start{ func, arg };
    DWORD id = 0;
    HANDLE thread = CreateThread(nullptr, 0, Run, start, 0, &id);
    if (!thread) {
        delete start;
        return nullptr;
    }
    if (priority == THREAD_LOWEST)
        SetThreadPriority(thread, THREAD_PRIORITY_LOWEST);
    return reinterpret_cast<ThreadHandle*>(thread);
}

void Thread_Wait(ThreadHandle* thread)
{
    WaitForSingleObject(Native(thread), INFINITE);
}

ThreadHandle* Thread_Share(ThreadHandle* thread)
{
    HANDLE copy = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), Native(thread), GetCurrentProcess(), &copy, SYNCHRONIZE, FALSE, 0))
        return nullptr;
    return reinterpret_cast<ThreadHandle*>(copy);
}

void Thread_Release(ThreadHandle* thread) { CloseHandle(Native(thread)); }
void Thread_Sleep(uint32_t milliseconds) { Sleep(milliseconds); }
void Thread_Yield() { Sleep(0); }

} // namespace Platform
