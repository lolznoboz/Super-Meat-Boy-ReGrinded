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
    m_format.extraSize = 0x24;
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

} // namespace SMB_1
