#include "platform/common/AudioMixer.h"
#include "platform/PlatformAudio.h"
#include "platform/PlatformThread.h"

#include <string.h>
#include <algorithm>
#include <deque>
#include <vector>

namespace Platform {

namespace {

const int kPassFrames = 480;   // 10 ms, as XAudio2's

struct Block
{
    const uint8_t*       source = nullptr;   // what is decoded in `samples`
    int                  count = 0;
    std::vector<int16_t> samples;            // interleaved
};

int16_t S16(const uint8_t* p) { return (int16_t)(p[0] | p[1] << 8); }

int16_t Expand(int nibble, int& delta, int& sample1, int& sample2, int coef1, int coef2)
{
    static const int kAdapt[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230 };
    const int value = nibble >= 8 ? nibble - 16 : nibble;
    int sample = (sample1 * coef1 + sample2 * coef2) / 256 + value * delta;
    sample = std::min(32767, std::max(-32768, sample));
    delta = std::max(16, kAdapt[nibble] * delta / 256);
    sample2 = sample1;
    sample1 = sample;
    return (int16_t)sample;
}

} // namespace

struct AudioVoice
{
    AudioFormat             format;
    AudioVoiceListener*     listener = nullptr;
    std::deque<AudioBuffer> queue;
    bool                    playing = false;
    float                   volume = 1.0f;
    float                   volumeNow = 1.0f;   // moves to `volume` within a pass
    bool                    volumeFresh = true;

    // Where it is in the first buffer.
    bool     begun = false;
    uint32_t position = 0, end = 0;        // samples
    uint32_t loopBegin = 0, loopEnd = 0;
    uint32_t loopsLeft = 0;
    Block    block;

    // The last four source samples of both sides, and how far the output is
    // from the second to the third (1 = 2^32).
    float    history[4][2] = {};
    uint32_t fraction = 0;
    uint32_t pull = 2;    // source samples still to take before the next output
    int      tail = 0;    // samples of silence taken after the end

    uint32_t SamplesIn(uint32_t bytes) const
    {
        const uint32_t whole = bytes / format.blockAlign, rest = bytes % format.blockAlign;
        uint32_t samples = whole * format.samplesPerBlock;
        const uint32_t header = 7u * format.channels;
        if (rest > header)
            samples += 2 + (rest - header) * 2 / format.channels;
        return samples;
    }

    void Begin(const AudioBuffer& buffer)
    {
        const uint32_t total = SamplesIn(buffer.bytes);
        position = std::min(buffer.playBegin, total);
        end = buffer.playLength ? std::min(total, position + buffer.playLength) : total;
        loopsLeft = buffer.loopCount;
        loopBegin = loopsLeft ? std::min(buffer.loopBegin, end) : 0;
        loopEnd = buffer.loopLength ? std::min(end, loopBegin + buffer.loopLength) : end;
        if (loopEnd <= loopBegin)
            loopsLeft = 0;
        begun = true;
    }

    void Decode(const AudioBuffer& buffer, uint32_t index)
    {
        const uint8_t* source = (const uint8_t*)buffer.data + (size_t)index * format.blockAlign;
        if (block.source == source)
            return;
        block.source = source;
        const int channels = format.channels;
        const uint32_t bytes = std::min<uint32_t>(format.blockAlign, buffer.bytes - index * format.blockAlign);
        block.samples.assign((size_t)format.samplesPerBlock * channels, 0);
        block.count = format.samplesPerBlock;
        if (bytes < 7u * channels)
            return;
        int coef1[2], coef2[2], delta[2], sample1[2], sample2[2];
        for (int c = 0; c < channels; ++c) {
            const int predictor = std::min<int>(source[c], 6);
            coef1[c] = format.coef[predictor][0];
            coef2[c] = format.coef[predictor][1];
            delta[c] = S16(source + channels + c * 2);
            sample1[c] = S16(source + channels * 3 + c * 2);
            sample2[c] = S16(source + channels * 5 + c * 2);
            block.samples[c] = (int16_t)sample2[c];
            block.samples[channels + c] = (int16_t)sample1[c];
        }
        size_t at = (size_t)channels * 2;
        int channel = 0;
        for (uint32_t i = 7u * channels; i < bytes; ++i) {
            for (int nibble : { source[i] >> 4, source[i] & 15 }) {
                if (at >= block.samples.size())
                    return;
                block.samples[at++] = Expand(nibble, delta[channel], sample1[channel], sample2[channel],
                                             coef1[channel], coef2[channel]);
                channel = channels == 2 ? channel ^ 1 : 0;
            }
        }
    }

    // The next source sample. False at the end of the first buffer: it is
    // done, and nothing was taken.
    bool Next(float out[2])
    {
        AudioBuffer& buffer = queue.front();
        if (!begun)
            Begin(buffer);
        if (loopsLeft && position >= loopEnd) {
            position = loopBegin;
            if (loopsLeft != AUDIO_LOOP_INFINITE)
                --loopsLeft;
        }
        if (position >= end)
            return false;
        Decode(buffer, position / format.samplesPerBlock);
        const int16_t* s = &block.samples[(size_t)(position % format.samplesPerBlock) * format.channels];
        out[0] = (float)s[0] / 32768.0f;
        out[1] = format.channels == 2 ? (float)s[1] / 32768.0f : out[0];
        ++position;
        return true;
    }
};

namespace {

Mutex             g_lock;       // everything below, and the voices
ConditionVariable g_callDone;
bool              g_open = false;
std::vector<AudioVoice*> g_voices;
AudioVoice*       g_calling = nullptr;   // whose listener is running

bool Alive(const AudioVoice* voice)
{
    return std::find(g_voices.begin(), g_voices.end(), voice) != g_voices.end();
}

// Adds one pass of `voice`. The lock is let go while its listener runs,
// since that may take the engine's locks, which the engine holds while it
// calls the functions below.
void MixVoice(std::unique_lock<Mutex>& lock, AudioVoice* voice, float* out, int frames)
{
    const uint64_t step = ((uint64_t)voice->format.samplesPerSec << 32) / MIXER_RATE;
    if (voice->volumeFresh)
        voice->volumeNow = voice->volume;
    voice->volumeFresh = false;
    const float volumeStep = (voice->volume - voice->volumeNow) / (float)frames;
    float volume = voice->volumeNow;
    voice->volumeNow = voice->volume;
    for (int i = 0; i < frames; ++i) {
        while (voice->pull > 0) {
            float next[2] = { 0.0f, 0.0f };
            if (voice->queue.empty()) {
                if (++voice->tail > 4)
                    return;   // nothing left, not even an echo in the history
            } else if (!voice->Next(next)) {
                AudioVoiceListener* listener = voice->listener;
                void* context = voice->queue.front().context;
                voice->queue.pop_front();
                voice->begun = false;
                voice->block.source = nullptr;
                if (listener) {
                    g_calling = voice;
                    lock.unlock();
                    listener->OnBufferEnd(context);
                    lock.lock();
                    g_calling = nullptr;
                    g_callDone.notify_all();
                    if (!Alive(voice) || !voice->playing)
                        return;
                }
                continue;
            } else {
                voice->tail = 0;
            }
            memmove(voice->history[0], voice->history[1], sizeof(float) * 6);
            voice->history[3][0] = next[0];
            voice->history[3][1] = next[1];
            --voice->pull;
        }
        const float t = (float)voice->fraction * (1.0f / 4294967296.0f);
        for (int c = 0; c < 2; ++c) {
            // A curve through the four samples (Catmull-Rom).
            const float a = voice->history[0][c], b = voice->history[1][c];
            const float d = voice->history[2][c], e = voice->history[3][c];
            const float v = b + 0.5f * t * (d - a + t * (2.0f * a - 5.0f * b + 4.0f * d - e + t * (3.0f * (b - d) + e - a)));
            out[i * 2 + c] += v * volume;
        }
        volume += volumeStep;
        const uint64_t next = voice->fraction + step;
        voice->fraction = (uint32_t)next;
        voice->pull = (uint32_t)(next >> 32);
    }
}

} // namespace

void Mixer_Mix(float* stereo, int frames)
{
    memset(stereo, 0, sizeof(float) * 2 * frames);
    std::unique_lock<Mutex> lock(g_lock);
    static std::vector<AudioVoice*> pass;
    while (frames > 0) {
        const int n = std::min(frames, kPassFrames);
        pass = g_voices;
        for (AudioVoice* voice : pass)
            if (Alive(voice) && voice->playing)
                MixVoice(lock, voice, stereo, n);
        stereo += n * 2;
        frames -= n;
    }
}

void Mixer_Mix16(short* stereo, int frames)
{
    static float mix[kPassFrames * 2];
    while (frames > 0) {
        const int n = std::min(frames, kPassFrames);
        Mixer_Mix(mix, n);
        for (int i = 0; i < n * 2; ++i)
            stereo[i] = (short)(std::min(1.0f, std::max(-1.0f, mix[i])) * 32767.0f);
        stereo += n * 2;
        frames -= n;
    }
}

// ---- PlatformAudio.h ----

AudioOpenResult Audio_Open()
{
    if (!AudioOutput_Open())
        return AUDIO_OPEN_NO_OUTPUT;
    std::lock_guard<Mutex> lock(g_lock);
    g_open = true;
    return AUDIO_OPEN_OK;
}

void Audio_Close()
{
    {
        std::lock_guard<Mutex> lock(g_lock);
        if (!g_open)
            return;
        g_open = false;
    }
    AudioOutput_Close();
}

bool Audio_IsOpen()
{
    std::lock_guard<Mutex> lock(g_lock);
    return g_open;
}

AudioVoice* Audio_CreateVoice(const AudioFormat& format, AudioVoiceListener* listener, int32_t* error)
{
    const bool fine = format.formatTag == 2 && (format.channels == 1 || format.channels == 2) && format.samplesPerSec &&
                      format.blockAlign > 7 * format.channels && format.samplesPerBlock >= 2;
    if (error)
        *error = fine ? 0 : -1;
    std::lock_guard<Mutex> lock(g_lock);
    if (!fine || !g_open)
        return nullptr;
    AudioVoice* voice = new AudioVoice;
    voice->format = format;
    voice->listener = listener;
    g_voices.push_back(voice);
    return voice;
}

void Audio_DestroyVoice(AudioVoice* voice)
{
    if (!voice)
        return;
    {
        std::unique_lock<Mutex> lock(g_lock);
        g_voices.erase(std::remove(g_voices.begin(), g_voices.end(), voice), g_voices.end());
        // As with XAudio2, a running listener call comes to its end first.
        g_callDone.wait(lock, [voice] { return g_calling != voice; });
    }
    delete voice;
}

bool Audio_SubmitBuffer(AudioVoice* voice, const AudioBuffer& buffer)
{
    if (!voice)
        return false;
    std::lock_guard<Mutex> lock(g_lock);
    voice->queue.push_back(buffer);
    return true;
}

void Audio_StartVoice(AudioVoice* voice)
{
    if (!voice)
        return;
    std::lock_guard<Mutex> lock(g_lock);
    voice->playing = true;
}

void Audio_StopVoice(AudioVoice* voice)
{
    if (!voice)
        return;
    std::lock_guard<Mutex> lock(g_lock);
    voice->playing = false;
}

void Audio_SetVoiceVolume(AudioVoice* voice, float volume)
{
    if (!voice)
        return;
    std::lock_guard<Mutex> lock(g_lock);
    voice->volume = volume;
}

float Audio_GetVoiceVolume(AudioVoice* voice)
{
    if (!voice)
        return 0.0f;
    std::lock_guard<Mutex> lock(g_lock);
    return voice->volume;
}

} // namespace Platform
