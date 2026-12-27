// Plays the mix of common/AudioMixer.cpp: PS4 (OpenOrbis).
#include "platform/common/AudioMixer.h"
#include "platform/PlatformThread.h"

#include <orbis/AudioOut.h>

namespace Platform {

enum { BLOCK = 256 };   // frames; the smallest the system takes
static int32_t       g_port = -1;
static volatile bool g_running = false;
static ThreadHandle* g_thread = nullptr;

static void Play(void*)
{
    // The system reads a block while the next one is made.
    static int16_t blocks[2][BLOCK * 2];
    for (int i = 0; g_running; i ^= 1) {
        Mixer_Mix16(blocks[i], BLOCK);
        sceAudioOutOutput(g_port, blocks[i]);   // waits for the one before
    }
    sceAudioOutOutput(g_port, nullptr);         // and for the last
}

bool AudioOutput_Open()
{
    sceAudioOutInit();
    g_port = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, BLOCK, MIXER_RATE,
                             ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    if (g_port <= 0)
        return false;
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
    if (g_port > 0)
        sceAudioOutClose(g_port);
    g_port = -1;
}

} // namespace Platform
