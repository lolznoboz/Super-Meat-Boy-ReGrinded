// Plays the mix of common/AudioMixer.cpp through SDL 3: Linux.
#include "platform/common/AudioMixer.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <algorithm>

namespace Platform {

static SDL_AudioStream* g_stream = nullptr;

static void SDLCALL Fill(void*, SDL_AudioStream* stream, int needed, int)
{
    static float mix[1024 * 2];
    int frames = needed / (int)(sizeof(float) * 2);
    while (frames > 0) {
        const int n = std::min(frames, 1024);
        Mixer_Mix(mix, n);
        SDL_PutAudioStreamData(stream, mix, n * (int)sizeof(float) * 2);
        frames -= n;
    }
}

bool AudioOutput_Open()
{
    const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, MIXER_RATE };
    if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, Fill, nullptr);
    if (!g_stream) {
        fprintf(stderr, "SDL: no sound: %s\n", SDL_GetError());
        return false;
    }
    SDL_ResumeAudioStreamDevice(g_stream);
    return true;
}

void AudioOutput_Close()
{
    SDL_DestroyAudioStream(g_stream);
    g_stream = nullptr;
}

} // namespace Platform
