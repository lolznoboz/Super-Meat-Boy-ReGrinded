// Src\Loader.cpp
#include "Loader.h"

#include <vector>

namespace {

// 0x24 bytes in the original.
struct LoaderJob
{
    void (*func)(void*) = nullptr;   // +0x04
    void*  arg = nullptr;            // +0x08
    HANDLE doneEvent = nullptr;      // +0x0c (event object 0x0044c440)
    int    doneFlag = 0;             // +0x10
    HANDLE thread = nullptr;         // +0x14
    int    group = -1;               // +0x18
    int    blocking = 0;             // +0x1c
    volatile LONG finished = 0;      // +0x20
};

struct LoaderState
{
    LoaderState()  { InitializeCriticalSection(&lock); }
    CRITICAL_SECTION         lock;   // DAT_0070c1d4
    std::vector<LoaderJob*>  jobs;   // DAT_0070c204 (count) / DAT_0070c214 (data)
};

LoaderState& State()
{
    static LoaderState s;
    return s;
}

volatile LONG g_loaderGroup = 0;   // DAT_0070c220

// 0x00510af0
DWORD WINAPI JobThread(LPVOID param)
{
    LoaderJob* job = (LoaderJob*)param;
    job->func(job->arg);
    job->doneFlag = 1;
    SetEvent(job->doneEvent);
    EnterCriticalSection(&State().lock);
    job->finished = 1;
    LeaveCriticalSection(&State().lock);
    return 0;
}

// 0x00510940: allocates a job record and adds it to the list.
LoaderJob* NewJob()
{
    LoaderState& s = State();
    EnterCriticalSection(&s.lock);
    LoaderJob* job = new LoaderJob;
    job->doneEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    s.jobs.push_back(job);
    LeaveCriticalSection(&s.lock);
    return job;
}

} // namespace

// 0x00510850
int Loader_NewGroup()
{
    return (int)InterlockedIncrement(&g_loaderGroup);
}

// 0x00510690
void Loader_Start(const LoaderJobDesc& desc)
{
    LoaderJob* job = NewJob();
    job->func = desc.func;
    job->arg = desc.arg;
    job->doneFlag = 0;
    ResetEvent(job->doneEvent);
    job->group = desc.group;
    job->blocking = desc.blocking;
    // TODO: 0x00510690 also widens a range kept at DAT_0070c1cc when one is
    // set; nothing sets it on the paths rebuilt so far.

    // 0x0044c1e0 with priority class 0: THREAD_PRIORITY_LOWEST.
    DWORD id = 0;
    job->thread = CreateThread(nullptr, 0, JobThread, job, 0, &id);
    if (job->thread)
        SetThreadPriority(job->thread, THREAD_PRIORITY_LOWEST);
    else {
        job->func(job->arg);
        job->doneFlag = 1;
        SetEvent(job->doneEvent);
        EnterCriticalSection(&State().lock);
        job->finished = 1;
        LeaveCriticalSection(&State().lock);
    }
}

// Waits for copies of the jobs' thread handles, so that Loader_Update can
// free a job meanwhile. The original waits while still holding the lock;
// waiting outside it lets a finishing job take the lock to mark itself done.
static void WaitFor(const std::vector<HANDLE>& waits)
{
    for (HANDLE h : waits) {
        WaitForSingleObject(h, INFINITE);
        CloseHandle(h);
    }
}

static void AddWait(std::vector<HANDLE>& waits, const LoaderJob* job)
{
    HANDLE copy = nullptr;
    if (DuplicateHandle(GetCurrentProcess(), job->thread, GetCurrentProcess(), &copy, SYNCHRONIZE, FALSE, 0))
        waits.push_back(copy);
}

// 0x00510ff0
void Loader_WaitGroup(int group, int waitAll)
{
    LoaderState& s = State();
    EnterCriticalSection(&s.lock);
    std::vector<HANDLE> waits;
    for (LoaderJob* job : s.jobs) {
        if (job->thread && !job->finished && job->group == group && (job->blocking == 1 || waitAll == 1))
            AddWait(waits, job);
    }
    LeaveCriticalSection(&s.lock);
    WaitFor(waits);
}

// 0x00511180. The original first sleeps 30 ms.
void Loader_WaitAll()
{
    LoaderState& s = State();
    EnterCriticalSection(&s.lock);
    std::vector<HANDLE> waits;
    for (const LoaderJob* job : s.jobs)
        if (job->thread && !job->finished)
            AddWait(waits, job);
    LeaveCriticalSection(&s.lock);
    WaitFor(waits);
}

// 0x00510e70
void Loader_Update()
{
    LoaderState& s = State();
    EnterCriticalSection(&s.lock);
    for (size_t i = 0; i < s.jobs.size();) {
        LoaderJob* job = s.jobs[i];
        if (!job->finished) {
            ++i;
            continue;
        }
        if (job->thread)
            CloseHandle(job->thread);
        CloseHandle(job->doneEvent);
        delete job;
        s.jobs.erase(s.jobs.begin() + i);
    }
    LeaveCriticalSection(&s.lock);
}
