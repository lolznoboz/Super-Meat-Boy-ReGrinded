// Platform audio: the small layer between the engine's sound code and the
// system's audio API. win32/PlatformAudio_XAudio2.cpp behaves as the original
// game's direct XAudio2 calls did; the other systems share a mixer
// (common/AudioMixer.cpp) and only play what it makes.
//
// The engine plays MS-ADPCM sounds through source voices: a voice takes
// buffers of encoded data and calls its listener back (on the audio
// thread) each time one has been played.
#pragma once

#include <stdint.h>

namespace Platform {

// A source voice (opaque to the engine).
struct AudioVoice;

// The format of the sounds a voice plays: MS-ADPCM (WAVE_FORMAT_ADPCM, 2)
// with its coefficient table.
struct AudioFormat
{
    uint16_t formatTag = 2;
    uint16_t channels = 0;
    uint32_t samplesPerSec = 0;
    uint32_t avgBytesPerSec = 0;
    uint16_t blockAlign = 0;
    uint16_t bitsPerSample = 0;
    uint16_t samplesPerBlock = 0;
    uint16_t numCoef = 0;
    int16_t  coef[7][2] = {};
};

enum { AUDIO_LOOP_INFINITE = 255 };

// A piece of encoded data to play. `data` must stay valid until the voice
// has played it (or is destroyed).
struct AudioBuffer
{
    const void* data = nullptr;
    uint32_t    bytes = 0;
    uint32_t    playBegin = 0, playLength = 0;   // samples; 0 = all
    uint32_t    loopBegin = 0, loopLength = 0;   // samples
    uint32_t    loopCount = 0;                   // 0 none, AUDIO_LOOP_INFINITE forever
    bool        endOfStream = false;             // no buffer follows this one
    void*       context = nullptr;               // handed back to OnBufferEnd
};

// Told when a voice has finished a buffer. Runs on the audio thread: it
// may submit, stop or change the voice's volume, but not destroy voices.
class AudioVoiceListener
{
public:
    virtual void OnBufferEnd(void* context) = 0;

protected:
    ~AudioVoiceListener() {}
};

enum AudioOpenResult
{
    AUDIO_OPEN_OK = 0,
    AUDIO_OPEN_NO_DEVICE = 1,     // "Could not create XAudio2 Device"
    AUDIO_OPEN_NO_OUTPUT = 2,     // "Could not create mastering voice"
};

// Starts the audio system and its output (the default device).
AudioOpenResult Audio_Open();
// Destroys the output and the audio system. Every voice must be gone.
void Audio_Close();
bool Audio_IsOpen();

// A stopped voice for `format`, or NULL (with *error set to the system's
// error code) if the system refuses it.
AudioVoice* Audio_CreateVoice(const AudioFormat& format, AudioVoiceListener* listener, int32_t* error);
// Stops the voice and frees it. Not from inside a listener call.
void Audio_DestroyVoice(AudioVoice* voice);

bool  Audio_SubmitBuffer(AudioVoice* voice, const AudioBuffer& buffer);
void  Audio_StartVoice(AudioVoice* voice);
void  Audio_StopVoice(AudioVoice* voice);
// 1.0 = as recorded, 0.0 = silent.
void  Audio_SetVoiceVolume(AudioVoice* voice, float volume);
float Audio_GetVoiceVolume(AudioVoice* voice);

} // namespace Platform
