// Src\Audio.cpp: the audio device, cues and playing sounds.
#include "Audio.h"
#include "XAudioWin.h"
#include "Log.h"
#include "platform/PlatformAudio.h"
#include "platform/PlatformThread.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace SMB_1 {

Audio* g_audio = nullptr;
const float* const kNoSoundPosition = (const float*)(intptr_t)-1;

// DAT_0070c020: guards the device's lists, and the list of the music.
Platform::RecursiveMutex& Audio_DeviceLock()
{
    static Platform::RecursiveMutex lock;
    return lock;
}

namespace {

int g_audioHeld = 0;   // DAT_0070bf98

Platform::RecursiveMutex& DeviceLock() { return Audio_DeviceLock(); }

// Loaded sounds by path (0x88-byte records at DAT_0070c014, guarded by
// DAT_0070bfa0).
struct LoadedSound
{
    char       path[0x80];
    XAudioCue* sound;
    int        refCount;
};

struct SoundTable
{
    Platform::Mutex               lock;
    std::vector<LoadedSound> sounds;
};

SoundTable& Sounds()
{
    static SoundTable table;
    return table;
}

// The music instances played so far (DAT_0070bfe0), for SetMusicVolume.
std::vector<SoundInstance*>& MusicInstances()
{
    static std::vector<SoundInstance*> list;
    return list;
}

// 0x004fc010 (on the music list)
void ForgetMusicInstance(SoundInstance* instance)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    std::vector<SoundInstance*>& list = MusicInstances();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i] == instance) {
            list.erase(list.begin() + i);
            return;
        }
    }
}

// 0x004fb250: the loaded sound for `path`, with its count raised.
XAudioCue* FindSound(const char* path)
{
    SoundTable& t = Sounds();
    std::lock_guard<Platform::Mutex> lock(t.lock);
    for (LoadedSound& s : t.sounds) {
        if (strcmp(s.path, path) == 0) {
            ++s.refCount;
            return s.sound;
        }
    }
    return nullptr;
}

// 0x004fa730
void AddSound(XAudioCue* sound, const char* path)
{
    SoundTable& t = Sounds();
    std::lock_guard<Platform::Mutex> lock(t.lock);
    LoadedSound s = {};
    s.sound = sound;
    s.refCount = 1;
    size_t n = strlen(path) + 1;
    memcpy(s.path, path, n < sizeof(s.path) ? n : sizeof(s.path));
    s.path[sizeof(s.path) - 1] = '\0';
    t.sounds.push_back(s);
}

// 0x004faeb0: one cue less holds `sound`; with none left it is freed
// (0x005306a0 stops its voices).
void ReleaseSound(XAudioCue* sound)
{
    SoundTable& t = Sounds();
    XAudioCue* dead = nullptr;
    {
        std::lock_guard<Platform::Mutex> lock(t.lock);
        for (size_t i = 0; i < t.sounds.size(); ++i) {
            LoadedSound& s = t.sounds[i];
            if (s.sound != sound)
                continue;
            if (--s.refCount < 1) {
                dead = sound;
                t.sounds.erase(t.sounds.begin() + i);
            }
            break;
        }
    }
    delete dead;
}

} // namespace

// ---------------------------------------------------------------------------
// The device

// 0x004f9c80
Audio::Audio()
{
    assert(!g_audio && "Audio device already created");
    // 0x005305e0
    switch (Platform::Audio_Open()) {
    case Platform::AUDIO_OPEN_NO_DEVICE:
        FatalError("Could not create XAudio2 Device");
        break;
    case Platform::AUDIO_OPEN_NO_OUTPUT:
        FatalError("Could not create mastering voice");
        break;
    default:
        break;
    }
    g_audio = this;
}

// 0x004fa100 / 0x005307c0
Audio::~Audio()
{
    XAudio_DestroyAllVoices();
    for (AudioEffect* effect : m_effects)
        if (effect->m_flags & 1)
            delete effect;
    m_effects.clear();
    for (Entry& e : m_instances)
        if (e.flags & 1)
            delete e.instance;
    m_instances.clear();
#if defined(SMB_ARCHIVES_ON_DISK)
    WaveFile::WaitForClosed();
#endif
    Platform::Audio_Close();
    if (g_audio == this)
        g_audio = nullptr;
}

// 0x004fbba0
void Audio::AddInstance(SoundInstance* instance, uint32_t flags)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    m_instances.push_back(Entry{ flags, instance, m_player });
}

// 0x004fbad0
void Audio::AddEffect(AudioEffect* effect)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    m_effects.push_back(effect);
}

// 0x004fb730
void Audio::DropEffectsOn(const SoundInstance* instance)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    if (!instance)
        return;
    for (size_t i = 0; i < m_effects.size();) {
        AudioEffect* effect = m_effects[i];
        if (!effect->Uses(instance)) {
            ++i;
            continue;
        }
        m_effects.erase(m_effects.begin() + i);
        if (effect->m_flags & 1)
            delete effect;
    }
    for (Entry& e : m_instances)
        if (e.instance == instance)
            e.instance->voice = nullptr;
}

// The block each Stop* repeats for an owned sound: the voice is taken
// back (0x005308e0), stopped if it still plays (0x00530d10), and the
// instance freed.
void Audio::FreeInstance(SoundInstance* instance)
{
    XAudio_ReleaseInstance(instance);
    if (instance->voice) {
        XAudio_StopInstance(instance);
        instance->voice = nullptr;
        ForgetMusicInstance(instance);
    }
    // Not in the original: a music instance whose voice is already gone
    // would stay on the music list, freed.
    ForgetMusicInstance(instance);
    delete instance;
}

// 0x004fb090. (The Ghidra export stops at the free; the entry is taken
// off the list as in the other Stop* functions.)
void Audio::StopSounds(int positionedOnly)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    for (size_t i = 0; i < m_instances.size();) {
        Entry e = m_instances[i];
        bool stop;
        if ((e.flags & 1) && e.instance && positionedOnly == 1)
            stop = e.instance->fixedVolume == 0 && e.instance->position != kNoSoundPosition;
        else
            stop = positionedOnly == 0;
        if (!stop || e.player != m_player) {
            ++i;
            continue;
        }
        m_instances.erase(m_instances.begin() + i);
        if (e.instance)
            FreeInstance(e.instance);
    }
}

// 0x004fc420
void Audio::StopOwner(const void* owner)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    for (size_t i = 0; i < m_instances.size();) {
        Entry e = m_instances[i];
        if (!e.instance || e.instance->owner != owner) {
            ++i;
            continue;
        }
        m_instances.erase(m_instances.begin() + i);
        if (e.flags & 1)
            FreeInstance(e.instance);
    }
}

// 0x004fc590
void Audio::StopAtPosition(const float* position)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    for (size_t i = 0; i < m_instances.size();) {
        Entry e = m_instances[i];
        if (!e.instance || e.instance->position != position) {
            ++i;
            continue;
        }
        m_instances.erase(m_instances.begin() + i);
        if (e.flags & 1)
            FreeInstance(e.instance);
    }
}

// 0x004fc8e0
void Audio::SetListener(const float* position)
{
    for (int i = 0; i < 4; ++i)
        m_listener[m_player][i] = position[i];
}

// 0x004fca80
void Audio::Update()
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    XAudio_ReapFinished();   // 0x00530e40

    // The effects; finished ones the device owns are dropped.
    for (size_t i = 0; i < m_effects.size();) {
        AudioEffect* effect = m_effects[i];
        effect->Update();      // slot 0
        if (effect->IsDone() && (effect->m_flags & 1)) {   // slot 1
            m_effects.erase(m_effects.begin() + i);
            delete effect;
            continue;
        }
        ++i;
    }

    // Sounds that have stopped leave the list (the owned ones are freed).
    for (size_t i = 0; i < m_instances.size();) {
        Entry e = m_instances[i];
        if (e.instance->voice != nullptr) {
            ++i;
            continue;
        }
        m_instances.erase(m_instances.begin() + i);
        if (e.flags & 1)
            FreeInstance(e.instance);
    }

    // Volumes: by the distance from the listener while attenuation is on;
    // fixed sounds keep the volume they were given.
    for (Entry& e : m_instances) {
        SoundInstance* inst = e.instance;
        if (!inst)
            continue;
        if (inst->fixedVolume == 0 && inst->position != nullptr) {
            if (!inst->voice)
                continue;
            if (m_attenuate[e.player] == 1 && inst->position != kNoSoundPosition) {
                const float* p = inst->position;
                float d[4];
                for (int k = 0; k < 4; ++k)
                    d[k] = m_listener[e.player][k] - p[k];   // 0x00450160
                float full = (float)inst->volume;
                float distSq = d[0] * d[0] + d[1] * d[1] + d[2] * d[2] + d[3] * d[3];
                int volume = (int)(full - (distSq / m_maxDistanceSq) * full);
                if (volume < 0)
                    volume = 0;
                if ((unsigned)inst->volume < (unsigned)volume)
                    volume = inst->volume;
                XAudio_SetInstanceVolume(inst, volume);
                continue;
            }
        }
        if (inst->voice && inst->fixedVolume == 1)
            XAudio_SetInstanceVolume(inst, inst->volume);
    }

    // The music, silent while held.
    for (SoundInstance* inst : MusicInstances()) {
        if (!inst)
            continue;
        if (g_audioHeld == 1)
            XAudio_SetInstanceVolume(inst, 0);
        else if (inst->voice && inst->held == 0)
            XAudio_SetInstanceVolume(inst, inst->volume);
    }
}

// ---------------------------------------------------------------------------
// Cues

// 0x004fab20
AudioCue* AudioCue::Create(const AudioCueDesc& desc)
{
    Log_Printf(g_engineLog, "Creating Audio Cue from %s", desc.path);
    Log::Indent(g_engineLog);
    AudioCue* cue = new AudioCue;
    cue->m_desc = desc;
    cue->m_path = desc.path;
    cue->m_desc.path = cue->m_path.c_str();
    cue->m_sound = FindSound(cue->m_desc.path);
    if (!cue->m_sound) {
        // The original reserves a loader group here but loads inline
        // (0x004fad20).
        cue->m_sound = new XAudioCue(cue->m_desc);
        AddSound(cue->m_sound, cue->m_desc.path);
    }
    cue->m_loaderGroup = -1;
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Creating Cue %s", desc.path);
    return cue;
}

// 0x004fa200
AudioCue::~AudioCue()
{
    if (m_sound)
        ReleaseSound(m_sound);
    m_sound = nullptr;
}

// 0x004fbd00
SoundInstance* AudioCue::Play(int mode, int volume, int flags, SoundInstance* instance)
{
    // Not in the original: Audio::Update on another thread would free an
    // instance that is listed but has no voice yet.
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    if (instance == nullptr && (flags & 1)) {
        instance = new SoundInstance;   // 0x004fac80
        if (g_audio)
            g_audio->AddInstance(instance, 1);
    }
    bool music = IsMusic();
    if (mode == 2) {
        if (!music) {
            m_sound->Play(volume, instance);
            return instance;
        }
    } else {
        m_sound->Play(volume, instance);
        if (!music)
            return instance;
    }
    MusicInstances().push_back(instance);
    if (g_audioHeld == 1 && instance)
        instance->held = 1;
    return instance;
}

// ---------------------------------------------------------------------------
// Sound instances

// 0x004fca30 -> 0x00530d10. The original leaves `voice` pointing at the
// slot; it is cleared here so that a later SetVolume cannot reach a
// slot another sound has taken.
void SoundInstance::Stop()
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    if (playing != 1 || voice == nullptr)
        return;
    ForgetMusicInstance(this);   // 0x004fc010
    XAudio_StopInstance(this);
    voice = nullptr;
}

// 0x004fca00
void SoundInstance::SetVolume(int value)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    if (voice == nullptr)
        return;
    volume = value;
    if (held == 0)
        XAudio_SetInstanceVolume(this, value);   // 0x00530c70
}

// 0x004fc910
void Audio_SetMusicVolume(int volume)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    for (SoundInstance* instance : MusicInstances()) {
        if (!instance)
            continue;
        if (g_audioHeld == 0)
            instance->SetVolume(volume);
        else
            instance->volume = volume;
    }
}

// 0x004fbc90
void Audio_SetHeld(int held)
{
    std::lock_guard<Platform::RecursiveMutex> lock(DeviceLock());
    g_audioHeld = held;
    for (SoundInstance* instance : MusicInstances())
        if (instance)
            instance->held = held;
}

void Audio_MuteAll()   { XAudio_MuteAll(); }
void Audio_UnmuteAll() { XAudio_UnmuteAll(); }

} // namespace SMB_1
