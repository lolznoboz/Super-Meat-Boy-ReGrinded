// Plays the mix of common/AudioMixer.cpp: PS3 (libaudio of PSL1GHT).
#include "platform/common/AudioMixer.h"
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include "platform/ps3/Ps3Video.h"

#include <audio/audio.h>
#include <string.h>
#include <sys/event_queue.h>
#include <atomic>

namespace Platform {

static u32               g_port = 0;
static bool              g_opened = false;
static audioPortConfig   g_config;
static sys_event_queue_t g_queue;
static sys_ipc_key_t     g_key;
static volatile bool     g_running = false;
static ThreadHandle*     g_thread = nullptr;
static std::atomic<uint32_t> g_mixed(0);   // ticks the mixing took

uint32_t Ps3Sound_TakeTicks() { return g_mixed.exchange(0); }

static void Play(void*)
{
    sysThreadSetPriority(pthread_self(), 500);   // before the game and its loading
    float* const blocks = (float*)(uintptr_t)g_config.audioDataStart;
    volatile u64* const reading = (volatile u64*)(uintptr_t)g_config.readIndex;
    const uint32_t count = (uint32_t)g_config.numBlocks;
    uint32_t next = ((uint32_t)*reading + 1) % count;
    while (g_running) {
        // Woken for each block the system has read (5.3 ms).
        sys_event_t event;
        sysEventQueueReceive(g_queue, &event, 20 * 1000);
        // Three blocks ahead of it.
        const uint32_t end = ((uint32_t)*reading + 4) % count;
        while (next != end) {
            float* block = blocks + next * AUDIO_BLOCK_SAMPLES * 2;
            const int64_t start = Time_Ticks();
            Mixer_Mix(block, AUDIO_BLOCK_SAMPLES);
            g_mixed += (uint32_t)(Time_Ticks() - start);
            for (int i = 0; i < AUDIO_BLOCK_SAMPLES * 2; ++i)
                block[i] = block[i] < -1.0f ? -1.0f : block[i] > 1.0f ? 1.0f : block[i];
            next = (next + 1) % count;
        }
    }
}

bool AudioOutput_Open()
{
    if (audioInit() != 0)
        return false;
    audioPortParam params;
    memset(&params, 0, sizeof(params));
    params.numChannels = AUDIO_PORT_2CH;
    params.numBlocks = AUDIO_BLOCK_16;
    params.attrib = AUDIO_PORT_INITLEVEL;
    params.level = 1.0f;
    if (audioPortOpen(&params, &g_port) != 0) {
        audioQuit();
        return false;
    }
    g_opened = true;
    audioGetPortConfig(g_port, &g_config);
    memset((void*)(uintptr_t)g_config.audioDataStart, 0, g_config.portSize);
    audioCreateNotifyEventQueue(&g_queue, &g_key);
    audioSetNotifyEventQueue(g_key);
    sysEventQueueDrain(g_queue);
    audioPortStart(g_port);
    g_running = true;
    g_thread = Thread_Start(Play, nullptr, THREAD_NORMAL);
    return g_thread != nullptr;
}

void AudioOutput_Close()
{
    g_running = false;
    if (g_thread) {
        Thread_Wait(g_thread);
        Thread_Release(g_thread);
        g_thread = nullptr;
    }
    if (!g_opened)
        return;
    g_opened = false;
    audioPortStop(g_port);
    audioRemoveNotifyEventQueue(g_key);
    audioPortClose(g_port);
    sysEventQueueDestroy(g_queue, 0);
    audioQuit();
}

} // namespace Platform
