// Src\Loader.cpp
#include "Loader.h"
#include "platform/PlatformThread.h"

#include <atomic>
#include <vector>

namespace {

// 0x24 bytes in the original.
struct LoaderJob
{
    void (*func)(void*) = nullptr;   // +0x04
    void*  arg = nullptr;            // +0x08
    // +0x0c, +0x10: an event object (0x0044c440) and a flag, set when the
    // job is done; nothing waits for them.
    Platform::ThreadHandle* thread = nullptr;   // +0x14
    int    group = -1;               // +0x18
    int    blocking = 0;             // +0x1c
    std::atomic<int> finished{ 0 };  // +0x20
};

struct LoaderState
{
    Platform::CriticalSection lock;   // DAT_0070c1d4
    std::vector<LoaderJob*>   jobs;   // DAT_0070c204 (count) / DAT_0070c214 (data)
};

LoaderState& State()
{
    static LoaderState s;
    return s;
}

std::atomic<int> g_loaderGroup{ 0 };   // DAT_0070c220

// 0x00510af0
void JobThread(void* param)
{
    LoaderJob* job = (LoaderJob*)param;
    job->func(job->arg);
    State().lock.Enter();
    job->finished = 1;
    State().lock.Leave();
}

} // namespace

// 0x00510850
int Loader_NewGroup()
{
    return ++g_loaderGroup;
}

// 0x00510690
void Loader_Start(const LoaderJobDesc& desc)
{
    LoaderJob* job = new LoaderJob;
    job->func = desc.func;
    job->arg = desc.arg;
    job->group = desc.group;
    job->blocking = desc.blocking;
    // TODO: 0x00510690 also widens a range kept at DAT_0070c1cc when one is
    // set; nothing sets it on the paths rebuilt so far.

    // 0x0044c1e0 with priority class 0: THREAD_PRIORITY_LOWEST.
    // The original lists the record first (0x00510940) and fills it in
    // without the lock; other threads that wait or clean up could come upon
    // it half filled in, or free it before its thread was noted.
    LoaderState& s = State();
    s.lock.Enter();
    s.jobs.push_back(job);
    job->thread = Platform::Thread_Start(JobThread, job, Platform::THREAD_LOWEST);
    const bool started = job->thread != nullptr;
    s.lock.Leave();
    if (!started) {
        job->func(job->arg);
        State().lock.Enter();
        job->finished = 1;
        State().lock.Leave();
    }
}

// Waits for copies of the jobs' thread handles, so that Loader_Update can
// free a job meanwhile. The original waits while still holding the lock;
// waiting outside it lets a finishing job take the lock to mark itself done.
static void WaitFor(const std::vector<Platform::ThreadHandle*>& waits)
{
    for (Platform::ThreadHandle* h : waits) {
        Platform::Thread_Wait(h);
        Platform::Thread_Release(h);
    }
}

static void AddWait(std::vector<Platform::ThreadHandle*>& waits, const LoaderJob* job)
{
    if (Platform::ThreadHandle* copy = Platform::Thread_Share(job->thread))
        waits.push_back(copy);
}

// 0x00510ff0
void Loader_WaitGroup(int group, int waitAll)
{
    LoaderState& s = State();
    s.lock.Enter();
    std::vector<Platform::ThreadHandle*> waits;
    for (LoaderJob* job : s.jobs) {
        if (job->thread && !job->finished && job->group == group && (job->blocking == 1 || waitAll == 1))
            AddWait(waits, job);
    }
    s.lock.Leave();
    WaitFor(waits);
}

// 0x00511180. The original first sleeps 30 ms.
void Loader_WaitAll()
{
    LoaderState& s = State();
    s.lock.Enter();
    std::vector<Platform::ThreadHandle*> waits;
    for (const LoaderJob* job : s.jobs)
        if (job->thread && !job->finished)
            AddWait(waits, job);
    s.lock.Leave();
    WaitFor(waits);
}

// 0x00510e70
void Loader_Update()
{
    LoaderState& s = State();
    s.lock.Enter();
    for (size_t i = 0; i < s.jobs.size();) {
        LoaderJob* job = s.jobs[i];
        if (!job->finished) {
            ++i;
            continue;
        }
        if (job->thread)
            Platform::Thread_Release(job->thread);
        delete job;
        s.jobs.erase(s.jobs.begin() + i);
    }
    s.lock.Leave();
}
