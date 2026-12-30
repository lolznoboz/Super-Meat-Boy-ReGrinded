#include "platform/common/AudioMixer.h"
#include "platform/PlatformAudio.h"
#include "platform/PlatformThread.h"

#include <string.h>
#include <algorithm>
#include <deque>
#include <vector>
#if defined(__ALTIVEC__)
#include <altivec.h>
#undef bool
#undef vector
#undef pixel
#endif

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

// One channel of a block while it is decoded. (Kept in local variables: a PS3
// also waits long for what it has only just written to memory.)
struct Channel
{
    int coef1, coef2, delta, sample1, sample2;

    int16_t Expand(int nibble)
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
};

// ---- What is done for every sample ----
//
// A level can have more than 70 sounds at once (5-12, where each of the 50
// blocks that come and go has its own), and a PS3 mixes them beside the game.
// Its processor waits long whenever a number goes from its integers to its
// floats or back, so there this is done four at a time, where it doesn't.

#if defined(__ALTIVEC__)
typedef __vector float        Float4;
typedef __vector unsigned int Uint4;

// Four numbers from any address.
inline Float4 Load(const float* p)
{
    return vec_perm(vec_ld(0, p), vec_ld(15, p), vec_lvsl(0, p));
}
#endif

void ToFloat(const int16_t* from, float* to, int count)
{
    int i = 0;
#if defined(__ALTIVEC__)
    for (; i < count && ((uintptr_t)(to + i) & 15); ++i)
        to[i] = (float)from[i] / 32768.0f;
    for (; i + 8 <= count; i += 8) {
        const __vector signed short s = vec_perm(vec_ld(0, from + i), vec_ld(15, from + i), vec_lvsl(0, from + i));
        vec_st(vec_ctf(vec_unpackh(s), 15), 0, to + i);
        vec_st(vec_ctf(vec_unpackl(s), 15), 16, to + i);
    }
#endif
    for (; i < count; ++i)
        to[i] = (float)from[i] / 32768.0f;
}

void ToFloat2(const int16_t* from, float* left, float* right, int count)
{
    while (count > 0) {
        alignas(16) float both[128];
        const int n = std::min(count, 64);
        ToFloat(from, both, n * 2);
        for (int i = 0; i < n; ++i) {
            left[i] = both[i * 2];
            right[i] = both[i * 2 + 1];
        }
        from += n * 2;
        left += n;
        right += n;
        count -= n;
    }
}

// `count` points of the curve (Catmull-Rom) through the samples of `line`,
// `step` apart; the first is `at` from its second sample. 1 = 2^32. `out` is
// aligned to 16 bytes and has room for a multiple of four.
void Curve(const float* line, uint64_t at, uint64_t step, float* out, int count)
{
    int i = 0;
#if defined(__ALTIVEC__)
    alignas(16) const uint32_t first[4] = { (uint32_t)at, (uint32_t)(at + step), (uint32_t)(at + step * 2), (uint32_t)(at + step * 3) };
    alignas(16) const uint32_t steps[4] = { (uint32_t)(step * 4), (uint32_t)(step * 4), (uint32_t)(step * 4), (uint32_t)(step * 4) };
    Uint4 fraction = vec_ld(0, first);
    const Uint4 further = vec_ld(0, steps);
    const Float4 none = (Float4)vec_splat_u32(0);
    const Float4 half = vec_ctf(vec_splat_u32(1), 1), two = vec_ctf(vec_splat_u32(2), 0), three = vec_ctf(vec_splat_u32(3), 0),
                 four = vec_ctf(vec_splat_u32(4), 0), five = vec_ctf(vec_splat_u32(5), 0);
    for (; i < count; i += 4) {
        const Float4 p0 = Load(line + (at >> 32)), p1 = Load(line + ((at + step) >> 32)),
                     p2 = Load(line + ((at + step * 2) >> 32)), p3 = Load(line + ((at + step * 3) >> 32));
        at += step * 4;
        const Float4 h0 = vec_mergeh(p0, p2), h1 = vec_mergeh(p1, p3), l0 = vec_mergel(p0, p2), l1 = vec_mergel(p1, p3);
        const Float4 a = vec_mergeh(h0, h1), b = vec_mergel(h0, h1), d = vec_mergeh(l0, l1), e = vec_mergel(l0, l1);
        const Float4 t = vec_madd(vec_ctf(fraction, 31), half, none);
        fraction = vec_add(fraction, further);
        Float4 v = vec_add(vec_madd(three, vec_sub(b, d), e), none);
        v = vec_sub(v, a);
        const Float4 middle = vec_sub(vec_madd(four, d, vec_nmsub(five, b, vec_madd(two, a, none))), e);
        v = vec_madd(t, v, middle);
        v = vec_madd(t, v, vec_sub(d, a));
        vec_st(vec_madd(vec_madd(half, t, none), v, b), 0, out + i);
    }
#endif
    for (; i < count; ++i, at += step) {
        const float* p = line + (at >> 32);
        const float a = p[0], b = p[1], d = p[2], e = p[3];
        const float t = (float)(uint32_t)at * (1.0f / 4294967296.0f);
        out[i] = b + 0.5f * t * (d - a + t * (2.0f * a - 5.0f * b + 4.0f * d - e + t * (3.0f * (b - d) + e - a)));
    }
}

// Adds both sides to `stereo`, louder by `step` with each sample.
void Add(float* stereo, const float* left, const float* right, float volume, float step, int count)
{
    int i = 0;
#if defined(__ALTIVEC__)
    if (((uintptr_t)stereo & 15) == 0) {
        alignas(16) const float volumes[4] = { volume, volume + step, volume + step * 2, volume + step * 3 };
        alignas(16) const float steps[4] = { step * 4, step * 4, step * 4, step * 4 };
        Float4 loud = vec_ld(0, volumes);
        const Float4 louder = vec_ld(0, steps), none = (Float4)vec_splat_u32(0);
        for (; i + 4 <= count; i += 4) {
            const Float4 l = vec_madd(vec_ld(0, left + i), loud, none), r = vec_madd(vec_ld(0, right + i), loud, none);
            float* to = stereo + i * 2;
            vec_st(vec_add(vec_ld(0, to), vec_mergeh(l, r)), 0, to);
            vec_st(vec_add(vec_ld(16, to), vec_mergel(l, r)), 16, to);
            loud = vec_add(loud, louder);
        }
        volume += step * (float)i;
    }
#endif
    for (; i < count; ++i) {
        stereo[i * 2] += left[i] * volume;
        stereo[i * 2 + 1] += right[i] * volume;
        volume += step;
    }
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

    // The last four source samples of each channel, and how far the output is
    // from the second to the third (1 = 2^32).
    float    history[2][4] = {};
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
        Channel start[2];
        for (int c = 0; c < channels; ++c) {
            const int predictor = std::min<int>(source[c], 6);
            start[c] = { format.coef[predictor][0], format.coef[predictor][1], S16(source + channels + c * 2),
                         S16(source + channels * 3 + c * 2), S16(source + channels * 5 + c * 2) };
            block.samples[c] = (int16_t)start[c].sample2;
            block.samples[channels + c] = (int16_t)start[c].sample1;
        }
        // Two samples in each byte.
        const uint8_t* from = source + 7 * channels;
        int16_t* to = block.samples.data() + channels * 2;
        const size_t room = block.samples.size() - (size_t)channels * 2;
        const size_t pairs = std::min<size_t>(bytes - 7u * channels, (room + 1) / 2);
        const bool odd = pairs * 2 > room;   // the last byte's second is one too many
        const size_t whole = odd ? pairs - 1 : pairs;
        Channel first = start[0];
        if (channels == 1) {
            for (size_t i = 0; i < whole; ++i) {
                const int both = from[i];
                to[i * 2] = first.Expand(both >> 4);
                to[i * 2 + 1] = first.Expand(both & 15);
            }
        } else {
            Channel second = start[1];
            for (size_t i = 0; i < whole; ++i) {
                const int both = from[i];
                to[i * 2] = first.Expand(both >> 4);
                to[i * 2 + 1] = second.Expand(both & 15);
            }
        }
        if (odd)
            to[whole * 2] = first.Expand(from[whole] >> 4);
    }

    // Takes up to `wanted` of the next source samples, each channel to its own
    // place. 0 at the end of the first buffer: it is done. If `silent`, only
    // the time goes by.
    int Take(float* const to[2], int wanted, bool silent)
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
            return 0;
        int count = (int)std::min<uint32_t>((uint32_t)wanted, (loopsLeft ? loopEnd : end) - position);
        if (silent) {
            for (int c = 0; c < format.channels; ++c)
                std::fill(to[c], to[c] + count, 0.0f);
        } else {
            const uint32_t at = position % format.samplesPerBlock;
            Decode(buffer, position / format.samplesPerBlock);
            count = std::min(count, (int)(format.samplesPerBlock - at));
            const int16_t* from = &block.samples[(size_t)at * format.channels];
            if (format.channels == 1)
                ToFloat(from, to[0], count);
            else
                ToFloat2(from, to[0], to[1], count);
        }
        position += count;
        return count;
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
    const float volume = voice->volumeNow;
    voice->volumeNow = voice->volume;
    // One that can't be heard is neither decoded nor drawn. When it gets louder,
    // it begins from nothing.
    const bool silent = volume == 0.0f && voice->volume == 0.0f;

    // The samples for this pass, behind the last four of the one before.
    const int channels = voice->format.channels;
    const uint32_t pull = voice->pull, fraction = voice->fraction;
    const int wanted = (int)(pull + (uint32_t)((fraction + step * (uint64_t)(frames - 1)) >> 32));
    static std::vector<float> s_lines[2];
    for (int c = 0; c < channels; ++c) {
        // (With some room behind them: Curve looks at more than it needs.)
        if (s_lines[c].size() < (size_t)wanted + 32)
            s_lines[c].resize((size_t)wanted + 32);
        memcpy(s_lines[c].data(), voice->history[c], sizeof(voice->history[c]));
    }
    bool alive = true;
    int taken = 0;
    while (taken < wanted) {
        float* const to[2] = { s_lines[0].data() + 4 + taken, channels == 2 ? s_lines[1].data() + 4 + taken : nullptr };
        if (voice->queue.empty()) {
            if (++voice->tail > 4)
                break;   // nothing left, not even an echo in the last four
            for (int c = 0; c < channels; ++c)
                to[c][0] = 0.0f;
            ++taken;
        } else if (const int count = voice->Take(to, wanted - taken, silent)) {
            voice->tail = 0;
            taken += count;
        } else {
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
                alive = Alive(voice);
                if (!alive || !voice->playing)
                    break;
            }
        }
    }

    int made = frames;
    if (taken < wanted) {   // as many as there are samples for
        made = 0;
        while (pull + ((fraction + step * (uint64_t)made) >> 32) <= (uint64_t)taken)
            ++made;
    }
    if (!silent && made > 0) {
        alignas(16) static float s_curves[2][kPassFrames + 4];
        const uint64_t at = ((uint64_t)pull << 32) + fraction;
        for (int c = 0; c < channels; ++c)
            Curve(s_lines[c].data(), at, step, s_curves[c], made);
        Add(out, s_curves[0], s_curves[channels - 1], volume, volumeStep, made);
    }
    if (!alive)
        return;
    const uint64_t next = fraction + step * (uint64_t)made;
    voice->fraction = (uint32_t)next;
    voice->pull = pull + (uint32_t)(next >> 32) - (uint32_t)taken;
    for (int c = 0; c < channels; ++c)
        memcpy(voice->history[c], s_lines[c].data() + taken, sizeof(voice->history[c]));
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
