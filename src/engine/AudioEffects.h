// Src\AudioEffects.cpp: effects that change playing sounds over time.
#pragma once

#include "Audio.h"

namespace SMB_1 {

// What 0x00517520 makes a fade from (on the caller's stack, 0x18 bytes).
struct AudioEffectFadeDesc
{
    uint32_t       flags = 1;            // +0x00 AudioEffect::m_flags (1: the device deletes it)
    SoundInstance* source1 = nullptr;    // +0x04 goes from volume2 to volume1
    SoundInstance* source2 = nullptr;    // +0x08 goes from volume1 to volume2 (may be NULL)
    int            volume1 = 100;        // +0x0c
    int            volume2 = 0;          // +0x10
    float          duration = 1.0f;      // +0x14 seconds
};

// SMB_1::AudioEffectFade (0x4c bytes): a crossfade between two sounds. A
// tween (Tweening::Basic<float>, at +0x1c) takes `m_value` from 1 to 0
// over the duration, on the engine's real-time step.
class AudioEffectFade : public AudioEffect
{
public:
    // 0x00517520: asserts "Invalid Source for AudioEffectFade" without
    // source1.
    static AudioEffectFade* Create(const AudioEffectFadeDesc& desc);

    // 0x005176c0
    void Update() override;
    // 0x005176b0: the tween has finished.
    bool IsDone() override { return m_value <= 0.0f; }
    // 0x00517500
    bool Uses(const SoundInstance* instance) const override
    {
        return m_source1 == instance || m_source2 == instance;
    }

private:
    SoundInstance* m_source1 = nullptr;   // +0x08
    SoundInstance* m_source2 = nullptr;   // +0x0c
    int            m_volume1 = 0;         // +0x10
    int            m_volume2 = 0;         // +0x14
    float          m_value = 1.0f;        // +0x18 the tweened value
    float          m_duration = 1.0f;     // +0x34
};

} // namespace SMB_1
