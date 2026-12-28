// Src\XAudioWin.cpp: the loaded sounds and the voices that play them, on
// top of the platform audio layer (platform/PlatformAudio.h).
//
// A loaded sound (XAudioCue) is a callback object (0x14 bytes,
// SMB_1::XAudioCueCallback) holding the cue data (0xe8 bytes): the wave
// data, or for music the streaming file, the buffer description and the
// ADPCM format. Voices come from a table of 200 slots.
#pragma once

#include "WaveFile.h"
#include "platform/PlatformAudio.h"
#include "platform/PlatformThread.h"

#include <stdint.h>

namespace SMB_1 {

struct SoundInstance;
class XAudioCue;

// A voice in use (0x14 bytes; 200 of them at DAT_0070cb70).
struct VoiceSlot
{
    Platform::AudioVoice* voice = nullptr;    // +0x00
    XAudioCue*            sound = nullptr;    // +0x04
    SoundInstance*        instance = nullptr; // +0x08
    float                 savedVolume = 0;    // +0x0c kept by Audio_MuteAll
    std::atomic<int>      finished{ 0 };      // +0x10 a sound effect that ended
#if defined(SMB_ARCHIVES_ON_DISK)
    bool                  waiting = false;    // music whose file isn't ready yet: no voice
    float                 volume = 0;         // what it will start with
#endif
};

class XAudioCue : public Platform::AudioVoiceListener
{
public:
    // 0x005301b0: loads the wave file and fills in the buffer and format.
    explicit XAudioCue(const AudioCueDesc& desc);
    // 0x005306a0
    ~XAudioCue();

    // 0x00530ad0: a voice for the sound at `volume`, started now.
    void Play(int volume, SoundInstance* instance);

    // 0x0052fd50: music gets its next stream buffer; a sound effect stops
    // (and its voice is destroyed on the next XAudio_ReapFinished).
    void OnBufferEnd(void* context) override;

    uint32_t m_flags = 0;   // +0x08 of the callback: AudioCueFlags

private:
    void SetFormat(const WaveFormat& f);
#if defined(SMB_ARCHIVES_ON_DISK)
    // Starts what waits for the music's file. With the voice lock held.
    void StartWaiting();
    static void MusicReady(void* cue);
    friend void XAudio_StopInstance(SoundInstance* instance);
#endif
    void FillBuffer(Platform::AudioBuffer* buffer, VoiceSlot* slot, const void* data, uint32_t size) const;

    float     m_volume = 1.0f;     // +0x0c
    void*     m_data = nullptr;    // cue data +0x04 (owned copy)
    uint32_t  m_bytes = 0;         // buffer +0x04
    uint32_t  m_loopBegin = 0;     // buffer +0x14
    uint32_t  m_loopLength = 0;    // buffer +0x18
    uint32_t  m_loopCount = 0;     // buffer +0x1c
    WaveFile* m_wave = nullptr;    // cue data +0x2c (streaming only)
    Platform::AudioFormat m_format;   // cue data +0x30
};

// DAT_0070db10: guards the voice table.
Platform::RecursiveMutex& XAudio_VoiceLock();

// 0x005308e0: takes the voice from `instance` (if it still has it),
// stopped and destroyed.
void XAudio_ReleaseInstance(SoundInstance* instance);
// 0x00530d10: stops `instance`'s voice and destroys it.
void XAudio_StopInstance(SoundInstance* instance);
// 0x00530c70: the voice's volume, `volume` 0..100.
void XAudio_SetInstanceVolume(SoundInstance* instance, int volume);
// 0x00530e40: destroys the voices of sound effects that have ended.
void XAudio_ReapFinished();
// 0x00530a40 / 0x00530db0
void XAudio_MuteAll();
void XAudio_UnmuteAll();
// 0x005307c0: every voice destroyed (the device's destructor).
void XAudio_DestroyAllVoices();

} // namespace SMB_1
