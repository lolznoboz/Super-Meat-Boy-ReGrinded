// Audio (Src\Audio.cpp, Src\XAudioWin.cpp).
//
// An AudioCue is a loaded sound: its wave data and the XAudio2 buffer
// description to play it with. Cues are shared by path: creating a cue for
// a path already loaded returns a new AudioCue around the same sound.
// Playback (voices, 3D panning, music streaming) is not rebuilt yet.
#pragma once

#include "WaveFile.h"

#include <stdint.h>
#include <string>

struct IXAudio2;
struct IXAudio2MasteringVoice;

namespace SMB_1 {

class XAudioCue;

// One cue (0x34 bytes).
class AudioCue
{
public:
    // 0x004fab20: logs "Creating Audio Cue from %s" ... "Finished Creating
    // Cue %s". Loads the sound unless a cue with this path exists.
    static AudioCue* Create(const AudioCueDesc& desc);

    XAudioCue*   m_sound = nullptr;   // +0x00 shared sound
    int          m_volume = 100;      // +0x04
    int          m_loaderGroup = -1;  // +0x08
    std::string  m_path;              // +0x0c
    AudioCueDesc m_desc;              // +0x24 (desc.path points at m_path)
};

// The platform sound (XAudioWin.cpp): a callback object (0x14 bytes,
// SMB_1::XAudioCueCallback) holding the cue data (0xe8 bytes) with the
// XAUDIO2_BUFFER and the ADPCM format.
class XAudioCue
{
public:
    // 0x005301b0: loads the wave file and fills in the buffer and format.
    explicit XAudioCue(const AudioCueDesc& desc);
    ~XAudioCue();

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

extern Audio*                  g_audio;          // DAT_0070bf94
extern IXAudio2*               g_xaudio;         // DAT_0070cb30
extern IXAudio2MasteringVoice* g_masteringVoice; // DAT_0070cb34

} // namespace SMB_1
