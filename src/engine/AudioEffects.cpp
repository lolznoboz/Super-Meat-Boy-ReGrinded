// Src\AudioEffects.cpp
#include "AudioEffects.h"
#include "Engine.h"

#include <assert.h>

namespace SMB_1 {

// 0x00517520
AudioEffectFade* AudioEffectFade::Create(const AudioEffectFadeDesc& desc)
{
    assert(desc.source1 != nullptr && "Invalid Source for AudioEffectFade");
    AudioEffectFade* fade = new AudioEffectFade;   // 0x00517340
    fade->m_flags = desc.flags;
    fade->m_source1 = desc.source1;
    fade->m_source2 = desc.source2;
    fade->m_volume1 = desc.volume1;
    fade->m_volume2 = desc.volume2;
    fade->m_value = 1.0f;
    fade->m_duration = desc.duration;
    return fade;
}

// 0x005176c0. The tween (Tweening::Basic<float>) is taken as linear from
// 1 to 0 over the duration: its own update was not traced.
void AudioEffectFade::Update()
{
    float step = g_engine ? g_engine->TimeStepF() : 0.0f;   // 0x004f9950
    if (m_duration > 0.0f)
        m_value -= step / m_duration;
    else
        m_value = 0.0f;
    if (m_value < 0.0f)
        m_value = 0.0f;
    float v = m_value;
    // 0x005cf920 truncates.
    m_source1->SetVolume((int)((1.0f - v) * (float)m_volume1 + v * (float)m_volume2));
    if (m_source2)
        m_source2->SetVolume((int)(v * (float)m_volume1 + (1.0f - v) * (float)m_volume2));
}

} // namespace SMB_1
