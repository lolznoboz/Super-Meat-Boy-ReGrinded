// Src\XAudioWin.cpp: loaded sounds and their voices.
#include "XAudioWin.h"
#include "Audio.h"
#include "Log.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

namespace {

const int kNumVoices = 200;
VoiceSlot g_voices[kNumVoices];   // DAT_0070cb70

// 0x0052fbe0: the first slot without a voice.
VoiceSlot* FreeVoiceSlot()
{
    for (VoiceSlot& slot : g_voices) {
#if defined(SMB_ARCHIVES_ON_DISK)
        if (slot.waiting)
            continue;
#endif
        if (slot.voice == nullptr) {
            slot.finished = 0;
            return &slot;
        }
    }
    return nullptr;
}

// 0x0052fb60: destroys `voice` and frees its slot.
void DestroyVoice(Platform::AudioVoice* voice)
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    for (VoiceSlot& slot : g_voices) {
        if (slot.voice == voice) {
            Platform::Audio_DestroyVoice(voice);
            slot.voice = nullptr;
        }
    }
}

#if defined(SMB_ARCHIVES_ON_DISK)
bool g_muted = false;   // between XAudio_MuteAll and XAudio_UnmuteAll

// Music that waits for its file is not to be played after all.
void StopWaiting(VoiceSlot& slot)
{
    if (slot.instance) {
        slot.instance->playing = 0;
        slot.instance->voice = nullptr;
    }
    slot.waiting = false;
    slot.instance = nullptr;
    slot.sound = nullptr;
}
#endif

} // namespace

Platform::RecursiveMutex& XAudio_VoiceLock()
{
    static Platform::RecursiveMutex lock;
    return lock;
}

// 0x005301b0
XAudioCue::XAudioCue(const AudioCueDesc& desc)
{
    m_flags = desc.flags;

#if defined(SMB_ARCHIVES_ON_DISK)
    if (m_flags & AUDIOCUE_MUSIC) {
        std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());   // until m_wave is set
        m_wave = new WaveFile(desc, MusicReady, this);
        return;   // the format is known when it is open
    }
#endif
    WaveFile* wave = new WaveFile(desc);
    SetFormat(wave->Format());

    if ((desc.flags & AUDIOCUE_MUSIC) == 0) {
        uint32_t size = 0;
        wave->CopyData(&m_data, &size);
        m_bytes = size;
        delete wave;
    } else {
        // The first piece is fetched again when the cue plays (Rewind).
        m_wave = wave;
    }
    if ((desc.flags & AUDIOCUE_LOOP) && (desc.flags & AUDIOCUE_MUSIC) == 0) {
        m_loopCount = Platform::AUDIO_LOOP_INFINITE;
        m_loopBegin = desc.loopStart;
        uint32_t length = desc.loopLength;
        if (length == 0 && m_format.bitsPerSample)
            length = (m_bytes * 8) / m_format.bitsPerSample >> 1;
        m_loopLength = length;
    }
}

void XAudioCue::SetFormat(const WaveFormat& f)
{
    // Every sound is MS-ADPCM; the format is rebuilt with the standard
    // coefficient table. (The original's table writes its last pair one
    // field early, leaving (-232, 0); XAudio2 2.9 checks the table, so the
    // standard values are used.)
    m_format.formatTag = 2;   // WAVE_FORMAT_ADPCM
    m_format.channels = f.channels;
    m_format.samplesPerSec = f.samplesPerSec;
    m_format.avgBytesPerSec = f.avgBytesPerSec;
    m_format.blockAlign = f.blockAlign;
    m_format.bitsPerSample = f.bitsPerSample;
    m_format.numCoef = 7;
    static const int16_t kCoef[7][2] = {
        { 256, 0 }, { 512, -256 }, { 0, 0 }, { 192, 64 }, { 240, 0 }, { 460, -208 }, { 392, -232 },
    };
    memcpy(m_format.coef, kCoef, sizeof(kCoef));
    if (f.channels)
        m_format.samplesPerBlock = (uint16_t)((f.blockAlign * 2u) / f.channels - 12);
}

#if defined(SMB_ARCHIVES_ON_DISK)
// On the music's own thread.
void XAudioCue::MusicReady(void* cue)
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    // The cue may be gone by now; its destructor has the same lock.
    for (VoiceSlot& slot : g_voices) {
        if (slot.waiting && slot.sound == cue) {
            slot.sound->StartWaiting();
            return;
        }
    }
}

void XAudioCue::StartWaiting()
{
    if (!m_wave->AtStart())
        return;   // it was stopped and played again; this comes again too
    SetFormat(m_wave->Format());
    for (VoiceSlot& slot : g_voices) {
        if (!slot.waiting || slot.sound != this)
            continue;
        int32_t error = 0;
        Platform::AudioVoice* voice = Platform::Audio_CreateVoice(m_format, this, &error);
        if (!voice) {
            Log_Printf(g_engineLog, "ERROR: Could not create source voice (%08x)", (unsigned)error);
            StopWaiting(slot);
            continue;
        }
        slot.waiting = false;
        slot.voice = voice;
        const void* data = nullptr;
        uint32_t size = 0;
        m_wave->NextStreamBuffer(&data, &size);
        Platform::AudioBuffer buffer;
        FillBuffer(&buffer, &slot, data, size);
        Platform::Audio_SubmitBuffer(voice, buffer);
        slot.savedVolume = slot.volume;
        Platform::Audio_SetVoiceVolume(voice, g_muted ? 0.0f : slot.volume);
        Platform::Audio_StartVoice(voice);
    }
}
#endif

// 0x005306a0: the sound's voices go with it.
XAudioCue::~XAudioCue()
{
    {
        std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
        for (VoiceSlot& slot : g_voices) {
#if defined(SMB_ARCHIVES_ON_DISK)
            if (slot.sound == this && slot.waiting)
                StopWaiting(slot);
#endif
            if (slot.sound != this || !slot.voice)
                continue;
            Platform::Audio_StopVoice(slot.voice);
            Platform::Audio_DestroyVoice(slot.voice);
            slot.voice = nullptr;
            if (slot.instance) {
                slot.instance->playing = 0;
                slot.instance->voice = nullptr;
            }
            slot.instance = nullptr;
            slot.sound = nullptr;
        }
    }
#if defined(SMB_ARCHIVES_ON_DISK)
    if (m_wave)
        m_wave->Close();   // it deletes itself
#else
    delete m_wave;
#endif
    free(m_data);
}

void XAudioCue::FillBuffer(Platform::AudioBuffer* buffer, VoiceSlot* slot, const void* data, uint32_t size) const
{
    buffer->data = data;
    buffer->bytes = size;
    buffer->loopBegin = m_loopBegin;
    buffer->loopLength = m_loopLength;
    buffer->loopCount = m_loopCount;
    // Every buffer ends the stream: XAUDIO2_END_OF_STREAM (0x40) is the
    // only flag the original sets.
    buffer->endOfStream = true;
    buffer->context = slot;
}

// 0x00530ad0
void XAudioCue::Play(int volume, SoundInstance* instance)
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    if (!Platform::Audio_IsOpen())
        return;
#if !defined(SMB_ARCHIVES_ON_DISK)
    if (m_flags & AUDIOCUE_MUSIC)
        m_wave->Rewind();   // 0x00508380
#endif
    VoiceSlot* slot = FreeVoiceSlot();
    if (!slot)
        return;
#if defined(SMB_ARCHIVES_ON_DISK)
    if (m_flags & AUDIOCUE_MUSIC) {
        slot->waiting = true;
        slot->sound = this;
        slot->instance = instance;
        slot->volume = (float)volume / 100.0f;
        if (instance) {
            instance->playing = 1;
            instance->voice = slot;
            instance->volume = volume;
        }
        StartWaiting();   // now, if the file is ready
        return;
    }
#endif
    int32_t error = 0;
    Platform::AudioVoice* voice = Platform::Audio_CreateVoice(m_format, this, &error);
    if (!voice) {
        // The original asserts here ("It Died Here").
        Log_Printf(g_engineLog, "ERROR: Could not create source voice (%08x)", (unsigned)error);
        return;
    }
    slot->voice = voice;
    slot->sound = this;
    Platform::AudioBuffer buffer;
    if (m_flags & AUDIOCUE_MUSIC) {
        const void* data = nullptr;
        uint32_t size = 0;
        m_wave->NextStreamBuffer(&data, &size);   // 0x00508210
        FillBuffer(&buffer, slot, data, size);
    } else {
        FillBuffer(&buffer, slot, m_data, m_bytes);
    }
    Platform::Audio_SubmitBuffer(voice, buffer);
    Platform::Audio_SetVoiceVolume(voice, (float)volume / 100.0f);
    Platform::Audio_StartVoice(voice);
    if (instance)
        instance->playing = 1;
    slot->instance = instance;
    if (instance) {
        instance->voice = slot;
        instance->volume = volume;
    }
}

// 0x0052fd50 (on the audio thread)
void XAudioCue::OnBufferEnd(void* context)
{
    VoiceSlot* slot = (VoiceSlot*)context;
    if (m_flags & AUDIOCUE_MUSIC) {
        const void* data = nullptr;
        uint32_t size = 0;
        m_wave->NextStreamBuffer(&data, &size);
        Platform::AudioBuffer buffer;
        FillBuffer(&buffer, slot, data, size);
        if (slot && slot->voice && size)
            Platform::Audio_SubmitBuffer(slot->voice, buffer);
    } else if ((m_flags & AUDIOCUE_SFX) && slot) {
        if (slot->voice)
            Platform::Audio_StopVoice(slot->voice);
        slot->finished = 1;
    }
}

// 0x005308e0
void XAudio_ReleaseInstance(SoundInstance* instance)
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    VoiceSlot* slot = instance->voice;
    instance->position = nullptr;
    if (slot && slot->instance == instance && slot->voice) {
        Platform::Audio_StopVoice(slot->voice);
        Platform::Audio_DestroyVoice(slot->voice);
        slot->voice = nullptr;
        slot->instance = nullptr;
    }
#if defined(SMB_ARCHIVES_ON_DISK)
    if (slot && slot->instance == instance && slot->waiting) {
        slot->waiting = false;
        slot->instance = nullptr;
        slot->sound = nullptr;
    }
#endif
}

// 0x00530d10
void XAudio_StopInstance(SoundInstance* instance)
{
    // Always the device's lock first, as in Audio::Update; two threads that
    // take the two in different orders wait for each other forever.
    std::lock_guard<Platform::RecursiveMutex> device(Audio_DeviceLock());
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    VoiceSlot* slot = instance ? instance->voice : nullptr;
    if (!slot)
        return;
    instance->playing = 0;
    instance->position = nullptr;
#if defined(SMB_ARCHIVES_ON_DISK)
    if (slot->waiting) {
        if (slot->instance == instance)
            StopWaiting(*slot);
        return;
    }
#endif
    if (slot->voice) {
#if defined(SMB_ARCHIVES_ON_DISK)
        // Music goes back to its start now, so that it is there when it is
        // played the next time.
        XAudioCue* music = slot->sound && (slot->sound->m_flags & AUDIOCUE_MUSIC) ? slot->sound : nullptr;
#endif
        Platform::Audio_StopVoice(slot->voice);
        if (g_audio)
            g_audio->DropEffectsOn(slot->instance);   // 0x004fb730
        DestroyVoice(slot->voice);
        // Not in the original: a sound that ended just before would be
        // reaped later, through an instance that may be gone by then.
        slot->instance = nullptr;
        slot->finished = 0;
#if defined(SMB_ARCHIVES_ON_DISK)
        if (music)
            music->m_wave->AtStart();
#endif
    }
}

// 0x00530c70
void XAudio_SetInstanceVolume(SoundInstance* instance, int volume)
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    if (instance && instance->voice && instance->voice->voice)
        Platform::Audio_SetVoiceVolume(instance->voice->voice, (float)volume / 100.0f);
#if defined(SMB_ARCHIVES_ON_DISK)
    if (instance && instance->voice && instance->voice->waiting)
        instance->voice->volume = (float)volume / 100.0f;
#endif
}

// 0x00530e40 (the original only has the audio device's lock here; another
// thread may be deleting the sound of the same voice)
void XAudio_ReapFinished()
{
    std::lock_guard<Platform::RecursiveMutex> device(Audio_DeviceLock());
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    for (VoiceSlot& slot : g_voices) {
        if (slot.finished != 1)
            continue;
        if (g_audio)
            g_audio->DropEffectsOn(slot.instance);
        slot.sound = nullptr;
        if (slot.instance)
            slot.instance->voice = nullptr;
        if (slot.voice)
            Platform::Audio_DestroyVoice(slot.voice);
        slot.voice = nullptr;
        slot.finished = 0;
    }
}

// 0x00530a40
void XAudio_MuteAll()
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
#if defined(SMB_ARCHIVES_ON_DISK)
    g_muted = true;
#endif
    for (VoiceSlot& slot : g_voices) {
        if (!slot.voice)
            continue;
        slot.savedVolume = Platform::Audio_GetVoiceVolume(slot.voice);
        Platform::Audio_SetVoiceVolume(slot.voice, 0.0f);
    }
}

// 0x00530db0
void XAudio_UnmuteAll()
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
#if defined(SMB_ARCHIVES_ON_DISK)
    g_muted = false;
#endif
    for (VoiceSlot& slot : g_voices) {
        if (slot.voice)
            Platform::Audio_SetVoiceVolume(slot.voice, slot.savedVolume);
    }
}

// 0x005307c0
void XAudio_DestroyAllVoices()
{
    std::lock_guard<Platform::RecursiveMutex> lock(XAudio_VoiceLock());
    for (VoiceSlot& slot : g_voices) {
#if defined(SMB_ARCHIVES_ON_DISK)
        if (slot.waiting)
            StopWaiting(slot);
#endif
        if (!slot.voice)
            continue;
        Platform::Audio_StopVoice(slot.voice);
        Platform::Audio_DestroyVoice(slot.voice);
        slot.voice = nullptr;
        if (slot.instance)
            slot.instance->voice = nullptr;
        slot.instance = nullptr;
    }
}

} // namespace SMB_1
