// Audio (Src\Audio.cpp, Src\XAudioWin.cpp).
//
// An AudioCue is a loaded sound: its wave data and the XAudio2 buffer
// description to play it with. Cues are shared by path: creating a cue for
// a path already loaded returns a new AudioCue around the same sound.
// Playback: AudioCue::Play starts an XAudio2 source voice for the cue;
// music cues stream from their file. (3D panning and the effects, such as
// the menu's music crossfade, are not rebuilt yet.)
#pragma once

#include "WaveFile.h"

#include <windows.h>
#include <xaudio2.h>

#include <stdint.h>
#include <string>


namespace SMB_1 {

class XAudioCue;
struct VoiceSlot;

// A playing sound that the game keeps to change or stop it later (0x20
// bytes, often a member of the object that plays it).
struct SoundInstance
{
    VoiceSlot* voice = nullptr;   // +0x00
    int        volume = 100;      // +0x04 0..100
    int        unk08 = 0;
    int        playing = 0;       // +0x0c
    int        unk10 = 0;
    int        held = 0;          // +0x14 volume changes wait (DAT_0070bf98)

    // 0x004fb900
    bool IsPlaying() const { return playing != 0; }
    // 0x004fca30
    void Stop();
    // 0x004fca00
    void SetVolume(int volume);
};

// One cue (0x34 bytes).
class AudioCue
{
public:
    // 0x004fab20: logs "Creating Audio Cue from %s" ... "Finished Creating
    // Cue %s". Loads the sound unless a cue with this path exists.
    static AudioCue* Create(const AudioCueDesc& desc);
    // 0x004fa200: lets go of the shared sound (0x004faeb0), which goes
    // once no cue holds it.
    ~AudioCue();

    // 0x004fbd00: plays the cue at `volume` (0..100). `mode` 2 does not
    // play music cues. Music cues are remembered so that SetMusicVolume
    // reaches them. Returns `instance`, or for `flags` 1 a new instance
    // when none was given.
    SoundInstance* Play(int mode, int volume, int flags, SoundInstance* instance);

    XAudioCue*   m_sound = nullptr;   // +0x00 shared sound
    int          m_volume = 100;      // +0x04
    int          m_loaderGroup = -1;  // +0x08
    std::string  m_path;              // +0x0c
    AudioCueDesc m_desc;              // +0x24 (desc.path points at m_path)
};

// The platform sound (XAudioWin.cpp): a callback object (0x14 bytes,
// SMB_1::XAudioCueCallback) holding the cue data (0xe8 bytes) with the
// XAUDIO2_BUFFER and the ADPCM format.
class XAudioCue : public IXAudio2VoiceCallback
{
public:
    // 0x005301b0: loads the wave file and fills in the buffer and format.
    explicit XAudioCue(const AudioCueDesc& desc);
    virtual ~XAudioCue();

    // 0x00530ad0: a source voice for the sound at `volume`, started now.
    void Play(int volume, SoundInstance* instance);

    // IXAudio2VoiceCallback (vtable 0x006956a8)
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    // 0x0052fd50: music gets its next stream buffer; a sound effect stops.
    void STDMETHODCALLTYPE OnBufferEnd(void* context) override;
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {}

    struct Buffer   // XAUDIO2_BUFFER, +0x08 of the cue data
    {
        uint32_t    flags;        // XAUDIO2_END_OF_STREAM (0x40)
        uint32_t    audioBytes;
        const void* audioData;
        uint32_t    playBegin, playLength;
        uint32_t    loopBegin, loopLength, loopCount;
        void*       context;
    };

    // ADPCMWAVEFORMAT with its 7 coefficient pairs (+0x30, 0x32 bytes).
#pragma pack(push, 2)
    struct AdpcmFormat
    {
        uint16_t formatTag, channels;
        uint32_t samplesPerSec, avgBytesPerSec;
        uint16_t blockAlign, bitsPerSample, extraSize;
        uint16_t samplesPerBlock, numCoef;
        int16_t  coef[7][2];
    };
#pragma pack(pop)

    uint32_t    m_flags = 0;          // +0x08 of the callback: AudioCueFlags
    float       m_volume = 1.0f;      // +0x0c
    int         m_refCount = 1;       // cue data +0x00
    void*       m_data = nullptr;     // cue data +0x04 (owned copy)
    Buffer      m_buffer = {};        // cue data +0x08
    WaveFile*   m_wave = nullptr;     // cue data +0x2c (streaming only)
    AdpcmFormat m_format = {};        // cue data +0x30
};

// The audio device (0x80 bytes, DAT_0070bf94).
class Audio
{
public:
    // 0x004f9c80: creates XAudio2 and the mastering voice (0x005305e0).
    Audio();
    ~Audio();
};

// 0x004fc910: the volume of every music cue played so far.
void Audio_SetMusicVolume(int volume);

extern Audio*                  g_audio;          // DAT_0070bf94
extern IXAudio2*               g_xaudio;         // DAT_0070cb30
extern IXAudio2MasteringVoice* g_masteringVoice; // DAT_0070cb34

} // namespace SMB_1
