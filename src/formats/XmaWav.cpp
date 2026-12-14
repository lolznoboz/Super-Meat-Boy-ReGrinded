#include "XmaWav.h"
#include "../core/ByteReader.h"
#include <string.h>

namespace smb {

bool readWavInfo(const std::vector<u8>& data, WavInfo& out, std::string* error)
{
    memset(&out, 0, sizeof(out));
    ByteReader r(data);
    char riff[4], wave[4];
    r.readBytes(riff, 4);
    r.u32_();
    r.readBytes(wave, 4);
    if (!r.ok() || memcmp(riff, "RIFF", 4) != 0 || memcmp(wave, "WAVE", 4) != 0) {
        if (error) *error = "not a RIFF/WAVE file";
        return false;
    }
    bool haveFmt = false;
    while (r.remaining() >= 8) {
        char id[4];
        r.readBytes(id, 4);
        u32 size = r.u32_();
        size_t start = r.pos();
        if (size > r.remaining()) size = (u32)r.remaining();
        if (memcmp(id, "fmt ", 4) == 0) {
            ByteReader f(r.cur(), size);
            out.formatTag = f.u16_();
            out.channels = f.u16_();
            out.sampleRate = f.u32_();
            f.u32_();                       // avg bytes/sec
            f.u16_();                       // block align
            out.bitsPerSample = f.u16_();
            u16 cb = f.u16_();
            if (out.formatTag == 0x0166 && cb >= 34) {
                f.u16_();                   // NumStreams
                f.u32_();                   // ChannelMask
                out.samplesEncoded = f.u32_();
                f.u32_();                   // BytesPerBlock
                out.playBegin = f.u32_();
                out.playLength = f.u32_();
                out.loopBegin = f.u32_();
                out.loopLength = f.u32_();
                out.loopCount = f.u8_();
            }
            haveFmt = true;
        } else if (memcmp(id, "data", 4) == 0) {
            out.dataOffset = (u32)start;
            out.dataSize = size;
        }
        r.seek(start + size + (size & 1));
    }
    if (!haveFmt) { if (error) *error = "missing fmt chunk"; return false; }
    return true;
}

} // namespace smb
