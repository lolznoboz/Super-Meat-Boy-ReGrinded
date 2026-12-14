// WAV header reader. PC audio (gameaudio.dat) is RIFF WAVE; the Xbox 360
// data used format tag
// 0x0166 (XMA2). PS3 cannot decode XMA2, so audio is converted offline (see
// tools/convert_audio.py). This reader pulls out the stream info and the
// music loop points from the XMA2WAVEFORMATEX header so they survive the
// conversion. All fields are little-endian in the shipped files.
#pragma once

#include "../core/Types.h"
#include <string>
#include <vector>

namespace smb {

struct WavInfo
{
    u16 formatTag;        // 0x0166 = XMA2, 1 = PCM
    u16 channels;
    u32 sampleRate;
    u16 bitsPerSample;
    // XMA2 only:
    u32 samplesEncoded;
    u32 playBegin, playLength;
    u32 loopBegin, loopLength;
    u8  loopCount;        // 255 = infinite
    u32 dataOffset, dataSize;

    bool isXma2() const { return formatTag == 0x0166; }
    bool loops() const  { return loopLength != 0; }
};

bool readWavInfo(const std::vector<u8>& data, WavInfo& out, std::string* error = NULL);

} // namespace smb
