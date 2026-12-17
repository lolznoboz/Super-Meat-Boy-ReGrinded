// Src\Audio.cpp and Src\XAudioWin.cpp (device and cue loading)
#include "Audio.h"
#include "Log.h"

#include <windows.h>
#include <xaudio2.h>

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace SMB_1 {

Audio*                  g_audio = nullptr;
IXAudio2*               g_xaudio = nullptr;
IXAudio2MasteringVoice* g_masteringVoice = nullptr;
int                     g_audioHeld = 0;  // DAT_0070bf98 (TODO: what sets it)

namespace {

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
    SoundTable() { InitializeCriticalSection(&lock); }
    CRITICAL_SECTION         lock;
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

// Guards the voices (DAT_0070db10).
CRITICAL_SECTION& VoiceLock()
{
    static CRITICAL_SECTION* lock = [] {
        CRITICAL_SECTION* cs = new CRITICAL_SECTION;
        InitializeCriticalSection(cs);
        return cs;
    }();
    return *lock;
}

} // namespace

// A source voice in use (0x14 bytes; 200 of them at DAT_0070cb70).
struct VoiceSlot
{
    IXAudio2SourceVoice* voice = nullptr;   // +0x00
    XAudioCue*           sound = nullptr;   // +0x04
    SoundInstance*       instance = nullptr;// +0x08
    int                  unk0c = 0;
    int                  finished = 0;      // +0x10 a sound effect that ended
};

namespace {

const int kNumVoices = 200;
VoiceSlot g_voices[kNumVoices];

// 0x0052fbe0
VoiceSlot* FreeVoiceSlot()
{
    for (VoiceSlot& slot : g_voices) {
        if (slot.voice == nullptr) {
            slot.finished = 0;
            return &slot;
        }
    }
    // TODO: finished sound effects keep their slot until something (not
    // rebuilt yet) destroys their voices.
    return nullptr;
}

// 0x0052fb60
void DestroyVoice(IXAudio2SourceVoice* voice)
{
    EnterCriticalSection(&VoiceLock());
    for (VoiceSlot& slot : g_voices) {
        if (slot.voice == voice) {
            voice->DestroyVoice();
            slot.voice = nullptr;
        }
    }
    LeaveCriticalSection(&VoiceLock());
}

// Every platform sound (DAT_0070cb64), for the voice callbacks.
std::vector<XAudioCue*>& AllCues()
{
    static std::vector<XAudioCue*> cues;
    return cues;
}

// 0x004fb250: the loaded sound for `path`, with its count raised.
XAudioCue* FindSound(const char* path)
{
    SoundTable& t = Sounds();
    EnterCriticalSection(&t.lock);
    XAudioCue* found = nullptr;
    for (LoadedSound& s : t.sounds) {
        if (strcmp(s.path, path) == 0) {
            found = s.sound;
            ++s.refCount;
            break;
        }
    }
    LeaveCriticalSection(&t.lock);
    return found;
}

// 0x004fa730
void AddSound(XAudioCue* sound, const char* path)
{
    SoundTable& t = Sounds();
    EnterCriticalSection(&t.lock);
    LoadedSound s = {};
    s.sound = sound;
    s.refCount = 1;
    size_t n = strlen(path) + 1;
    memcpy(s.path, path, n < sizeof(s.path) ? n : sizeof(s.path));
    s.path[sizeof(s.path) - 1] = '\0';
    t.sounds.push_back(s);
    LeaveCriticalSection(&t.lock);
}

} // namespace

// 0x004f9c80
Audio::Audio()
{
    assert(!g_audio && "Audio device already created");
    // 0x005305e0. The original creates XAudio2 2.7 through COM
    // (CoCreateInstance, the DirectX redistributable); this uses the
    // XAudio2 2.9 built into Windows 10 and later.
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IXAudio2* xaudio = nullptr;
    HRESULT hr = XAudio2Create(&xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr))
        FatalError("Could not create XAudio2 Device");
    g_xaudio = xaudio;
    hr = g_xaudio->CreateMasteringVoice(&g_masteringVoice);
    if (FAILED(hr))
        FatalError("Could not create mastering voice");
    g_audio = this;
}

Audio::~Audio()
{
    if (g_masteringVoice) {
        g_masteringVoice->DestroyVoice();
        g_masteringVoice = nullptr;
    }
    if (g_xaudio) {
        g_xaudio->Release();
        g_xaudio = nullptr;
    }
    if (g_audio == this)
        g_audio = nullptr;
}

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
        // The original reserves a loader group here but loads inline.
        cue->m_sound = new XAudioCue(cue->m_desc);
        AddSound(cue->m_sound, cue->m_desc.path);
    }
    cue->m_loaderGroup = -1;
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Creating Cue %s", desc.path);
    return cue;
}

// 0x005301b0
XAudioCue::XAudioCue(const AudioCueDesc& desc)
{
    m_flags = desc.flags;
    AllCues().push_back(this);

    WaveFile* wave = new WaveFile(desc);
    const WaveFormat& f = wave->Format();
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
    // The original writes 0x24; XAudio2 2.9 refuses any ADPCM format whose
    // extra size is not the 0x20 bytes the 7 coefficient pairs take.
    m_format.extraSize = 0x20;
    m_format.numCoef = 7;
    static const int16_t kCoef[7][2] = {
        { 256, 0 }, { 512, -256 }, { 0, 0 }, { 192, 64 }, { 240, 0 }, { 460, -208 }, { 392, -232 },
    };
    memcpy(m_format.coef, kCoef, sizeof(kCoef));
    if (f.channels)
        m_format.samplesPerBlock = (uint16_t)((f.blockAlign * 2u) / f.channels - 12);

    m_buffer.flags = XAUDIO2_END_OF_STREAM;
    if ((desc.flags & AUDIOCUE_MUSIC) == 0) {
        uint32_t size = 0;
        wave->CopyData(&m_data, &size);
        m_buffer.audioBytes = size;
        m_buffer.audioData = m_data;
        delete wave;
    } else {
        const void* data = nullptr;
        uint32_t size = 0;
        wave->NextStreamBuffer(&data, &size);
        m_buffer.audioBytes = size;
        m_buffer.audioData = data;
        m_wave = wave;
    }
    if ((desc.flags & AUDIOCUE_LOOP) && (desc.flags & AUDIOCUE_MUSIC) == 0) {
        m_buffer.loopCount = XAUDIO2_LOOP_INFINITE;
        m_buffer.loopBegin = desc.loopStart;
        uint32_t length = desc.loopLength;
        if (length == 0 && m_format.bitsPerSample)
            length = (m_buffer.audioBytes * 8) / m_format.bitsPerSample >> 1;
        m_buffer.loopLength = length;
    }
}

XAudioCue::~XAudioCue()
{
    delete m_wave;
    free(m_data);
    std::vector<XAudioCue*>& all = AllCues();
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i] == this) {
            all.erase(all.begin() + i);
            break;
        }
    }
}

// 0x004faeb0: one cue less holds `sound`; with none left its voices
// stop and it is freed (0x005306a0).
static void ReleaseSound(XAudioCue* sound)
{
    SoundTable& t = Sounds();
    EnterCriticalSection(&t.lock);
    for (size_t i = 0; i < t.sounds.size(); ++i) {
        LoadedSound& s = t.sounds[i];
        if (s.sound != sound)
            continue;
        if (--s.refCount < 1) {
            EnterCriticalSection(&VoiceLock());
            for (VoiceSlot& slot : g_voices) {
                if (slot.sound != sound || !slot.voice)
                    continue;
                slot.voice->Stop(0, 0);
                slot.voice->DestroyVoice();
                slot.voice = nullptr;
                if (slot.instance) {
                    slot.instance->playing = 0;
                    slot.instance->voice = nullptr;
                }
                slot.instance = nullptr;
            }
            LeaveCriticalSection(&VoiceLock());
            delete sound;
            t.sounds.erase(t.sounds.begin() + i);
        }
        break;
    }
    LeaveCriticalSection(&t.lock);
}

// 0x004fa200
AudioCue::~AudioCue()
{
    // TODO: m_loaderGroup != -1 waits for the loader (0x00510ff0).
    if (m_sound)
        ReleaseSound(m_sound);
    m_sound = nullptr;
}

// 0x004fac80
static SoundInstance* NewInstance()
{
    return new SoundInstance;
}

// 0x004fbd00
SoundInstance* AudioCue::Play(int mode, int volume, int flags, SoundInstance* instance)
{
    // TODO: m_loaderGroup != -1 waits for the loader (0x00510ff0).
    if (instance == nullptr && (flags & 1)) {
        instance = NewInstance();
        // TODO: 0x004fbba0 also lists it with the audio device's effects.
    }
    bool music = (m_desc.flags & (AUDIOCUE_MUSIC | AUDIOCUE_LOOP)) != 0;
    if (mode == 2) {
        if (music)
            return instance;   // TODO: the original still lists it below
        m_sound->Play(volume, instance);
        return instance;
    }
    m_sound->Play(volume, instance);
    if (!music)
        return instance;
    std::vector<SoundInstance*>& list = MusicInstances();
    list.push_back(instance);
    if (instance && g_audioHeld == 1)
        instance->held = 1;
    return instance;
}

// 0x00530ad0
void XAudioCue::Play(int volume, SoundInstance* instance)
{
    EnterCriticalSection(&VoiceLock());
    if (g_masteringVoice) {
        if (m_flags & AUDIOCUE_MUSIC)
            m_wave->Rewind();   // 0x00508380
        if (VoiceSlot* slot = FreeVoiceSlot()) {
            IXAudio2SourceVoice* voice = nullptr;
            HRESULT hr = g_xaudio->CreateSourceVoice(&voice, (const WAVEFORMATEX*)&m_format, 0,
                                                     XAUDIO2_DEFAULT_FREQ_RATIO, this, nullptr, nullptr);
            if (FAILED(hr) || !voice) {
                Log_Printf(g_engineLog, "ERROR: Could not create source voice (%08x)", (unsigned)hr);
            } else {
                slot->voice = voice;
                slot->sound = this;
                XAUDIO2_BUFFER buffer = {};
                buffer.Flags = m_buffer.flags;
                buffer.AudioBytes = m_buffer.audioBytes;
                buffer.pAudioData = (const BYTE*)m_buffer.audioData;
                buffer.PlayBegin = m_buffer.playBegin;
                buffer.PlayLength = m_buffer.playLength;
                buffer.LoopBegin = m_buffer.loopBegin;
                buffer.LoopLength = m_buffer.loopLength;
                buffer.LoopCount = m_buffer.loopCount;
                buffer.pContext = slot;
                if (m_flags & AUDIOCUE_MUSIC) {
                    const void* data = nullptr;
                    uint32_t size = 0;
                    m_wave->NextStreamBuffer(&data, &size);   // 0x00508210
                    buffer.AudioBytes = size;
                    buffer.pAudioData = (const BYTE*)data;
                }
                voice->SubmitSourceBuffer(&buffer, nullptr);
                voice->SetVolume((float)volume / 100.0f, 0);
                voice->Start(0, 0);
                if (instance)
                    instance->playing = 1;
                slot->instance = instance;
                if (instance) {
                    instance->voice = slot;
                    instance->volume = volume;
                }
            }
        }
    }
    LeaveCriticalSection(&VoiceLock());
}

// 0x0052fd50
void XAudioCue::OnBufferEnd(void* context)
{
    VoiceSlot* slot = (VoiceSlot*)context;
    if (m_flags & AUDIOCUE_MUSIC) {
        const void* data = nullptr;
        uint32_t size = 0;
        m_wave->NextStreamBuffer(&data, &size);
        XAUDIO2_BUFFER buffer = {};
        buffer.Flags = m_buffer.flags;
        buffer.AudioBytes = size;
        buffer.pAudioData = (const BYTE*)data;
        buffer.PlayBegin = m_buffer.playBegin;
        buffer.PlayLength = m_buffer.playLength;
        buffer.LoopBegin = m_buffer.loopBegin;
        buffer.LoopLength = m_buffer.loopLength;
        buffer.LoopCount = m_buffer.loopCount;
        buffer.pContext = slot;
        if (slot && slot->voice && size)
            slot->voice->SubmitSourceBuffer(&buffer, nullptr);
    } else if ((m_flags & AUDIOCUE_SFX) && slot) {
        if (slot->voice)
            slot->voice->Stop(0, 0);
        slot->finished = 1;
    }
}

// 0x004fca30 -> 0x00530d10
void SoundInstance::Stop()
{
    if (playing != 1 || voice == nullptr)
        return;
    // 0x004fc010: out of the music list.
    std::vector<SoundInstance*>& list = MusicInstances();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i] == this) {
            list.erase(list.begin() + i);
            break;
        }
    }
    EnterCriticalSection(&VoiceLock());
    VoiceSlot* slot = voice;
    playing = 0;
    unk08 = 0;
    if (slot && slot->voice) {
        IXAudio2SourceVoice* v = slot->voice;
        v->Stop(0, 0);
        // TODO: 0x004fb730 drops the effects that act on the instance.
        DestroyVoice(v);
    }
    voice = nullptr;
    LeaveCriticalSection(&VoiceLock());
}

// 0x004fca00 -> 0x00530c70
void SoundInstance::SetVolume(int value)
{
    if (voice == nullptr)
        return;
    volume = value;
    if (held != 0)
        return;
    EnterCriticalSection(&VoiceLock());
    if (voice->voice)
        voice->voice->SetVolume((float)value / 100.0f, 0);
    LeaveCriticalSection(&VoiceLock());
}

// 0x004fc910
void Audio_SetMusicVolume(int volume)
{
    for (SoundInstance* instance : MusicInstances()) {
        if (!instance)
            continue;
        if (g_audioHeld == 0)
            instance->SetVolume(volume);
        else
            instance->volume = volume;
    }
}

} // namespace SMB_1
