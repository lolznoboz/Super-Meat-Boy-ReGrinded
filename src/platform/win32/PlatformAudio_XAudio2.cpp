// Platform audio, Windows backend: XAudio2 (the calls the original makes in
// Src\XAudioWin.cpp, 0x005305e0 and friends).
//
// The original creates XAudio2 2.7 through COM (the DirectX runtime). This
// uses XAudio2 2.9: from the XAudio2Redist package (Windows 7 SP1 and
// later) when the build finds it, else the copy built into Windows 10.
#include "platform/PlatformAudio.h"

#include <windows.h>
#include <xaudio2.h>

#include <string.h>

namespace Platform {

namespace {

IXAudio2*               g_xaudio = nullptr;          // DAT_0070cb30
IXAudio2MasteringVoice* g_masteringVoice = nullptr;  // DAT_0070cb34
bool                    g_comStarted = false;

// ADPCMWAVEFORMAT with its seven coefficient pairs (0x32 bytes).
#pragma pack(push, 2)
struct AdpcmWaveFormat
{
    WAVEFORMATEX wfx;
    uint16_t     samplesPerBlock;
    uint16_t     numCoef;
    int16_t      coef[7][2];
};
#pragma pack(pop)

// Hands XAudio2's buffer callbacks to the engine's listener.
class VoiceCallback : public IXAudio2VoiceCallback
{
public:
    explicit VoiceCallback(AudioVoiceListener* listener) : m_listener(listener) {}

    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnBufferEnd(void* context) override
    {
        if (m_listener)
            m_listener->OnBufferEnd(context);
    }
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {}

private:
    AudioVoiceListener* m_listener;
};

} // namespace

struct AudioVoice
{
    explicit AudioVoice(AudioVoiceListener* listener) : callback(listener) {}
    IXAudio2SourceVoice* voice = nullptr;
    VoiceCallback        callback;
};

AudioOpenResult Audio_Open()
{
    // The original passes 0 (COINIT_MULTITHREADED) and ignores the result.
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    g_comStarted = SUCCEEDED(hr);
    IXAudio2* xaudio = nullptr;
    hr = XAudio2Create(&xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr))
        return AUDIO_OPEN_NO_DEVICE;
    g_xaudio = xaudio;
    hr = g_xaudio->CreateMasteringVoice(&g_masteringVoice);
    if (FAILED(hr)) {
        g_masteringVoice = nullptr;
        return AUDIO_OPEN_NO_OUTPUT;
    }
    return AUDIO_OPEN_OK;
}

void Audio_Close()
{
    if (g_masteringVoice) {
        g_masteringVoice->DestroyVoice();
        g_masteringVoice = nullptr;
    }
    if (g_xaudio) {
        g_xaudio->Release();
        g_xaudio = nullptr;
    }
    if (g_comStarted) {
        CoUninitialize();
        g_comStarted = false;
    }
}

bool Audio_IsOpen()
{
    return g_masteringVoice != nullptr;
}

AudioVoice* Audio_CreateVoice(const AudioFormat& format, AudioVoiceListener* listener, int32_t* error)
{
    if (error)
        *error = 0;
    if (!g_xaudio)
        return nullptr;
    AdpcmWaveFormat wf;
    memset(&wf, 0, sizeof(wf));
    wf.wfx.wFormatTag = format.formatTag;
    wf.wfx.nChannels = format.channels;
    wf.wfx.nSamplesPerSec = format.samplesPerSec;
    wf.wfx.nAvgBytesPerSec = format.avgBytesPerSec;
    wf.wfx.nBlockAlign = format.blockAlign;
    wf.wfx.wBitsPerSample = format.bitsPerSample;
    // The original writes 0x24; XAudio2 2.9 refuses an ADPCM format whose
    // extra size is not the 0x20 bytes the 7 coefficient pairs take.
    wf.wfx.cbSize = 0x20;
    wf.samplesPerBlock = format.samplesPerBlock;
    wf.numCoef = format.numCoef;
    memcpy(wf.coef, format.coef, sizeof(wf.coef));

    AudioVoice* v = new AudioVoice(listener);
    // Maximum frequency ratio 2.0 (0x40000000), as in the original.
    HRESULT hr = g_xaudio->CreateSourceVoice(&v->voice, &wf.wfx, 0, 2.0f, &v->callback, nullptr, nullptr);
    if (FAILED(hr) || !v->voice) {
        if (error)
            *error = (int32_t)hr;
        delete v;
        return nullptr;
    }
    return v;
}

void Audio_DestroyVoice(AudioVoice* voice)
{
    if (!voice)
        return;
    if (voice->voice)
        voice->voice->DestroyVoice();
    delete voice;
}

bool Audio_SubmitBuffer(AudioVoice* voice, const AudioBuffer& buffer)
{
    if (!voice || !voice->voice)
        return false;
    XAUDIO2_BUFFER b = {};
    b.Flags = buffer.endOfStream ? XAUDIO2_END_OF_STREAM : 0;
    b.AudioBytes = buffer.bytes;
    b.pAudioData = (const BYTE*)buffer.data;
    b.PlayBegin = buffer.playBegin;
    b.PlayLength = buffer.playLength;
    b.LoopBegin = buffer.loopBegin;
    b.LoopLength = buffer.loopLength;
    b.LoopCount = buffer.loopCount == AUDIO_LOOP_INFINITE ? XAUDIO2_LOOP_INFINITE : buffer.loopCount;
    b.pContext = buffer.context;
    return SUCCEEDED(voice->voice->SubmitSourceBuffer(&b, nullptr));
}

void Audio_StartVoice(AudioVoice* voice)
{
    if (voice && voice->voice)
        voice->voice->Start(0, 0);
}

void Audio_StopVoice(AudioVoice* voice)
{
    if (voice && voice->voice)
        voice->voice->Stop(0, 0);
}

void Audio_SetVoiceVolume(AudioVoice* voice, float volume)
{
    if (voice && voice->voice)
        voice->voice->SetVolume(volume, 0);
}

float Audio_GetVoiceVolume(AudioVoice* voice)
{
    float volume = 0.0f;
    if (voice && voice->voice)
        voice->voice->GetVolume(&volume);
    return volume;
}

} // namespace Platform
