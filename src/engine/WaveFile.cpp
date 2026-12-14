// Src\WaveFile.cpp
#include "WaveFile.h"
#include "Log.h"
#include "Win32/File.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace SMB_1 {

extern int g_oldSaveFound;   // DAT_0070c168 (SuperMeatBoy.cpp)

static const uint32_t kTagRIFF = 0x46464952;   // "RIFF"
static const uint32_t kTagOggS = 0x5367674f;   // "OggS"
static const uint32_t kTagFmt  = 0x20746d66;   // "fmt "
static const uint32_t kTagData = 0x61746164;   // "data"

// The path with or without the new soundtrack's folder.
static std::string SoundtrackPath(const char* path, bool newSoundtrack)
{
    std::string full = newSoundtrack ? "newost/" : "";
    full += path;
    return full;
}

// 0x00507880
WaveFile::WaveFile(const AudioCueDesc& desc)
{
    m_flags = desc.flags;
    memset(m_buffers, 0, sizeof(m_buffers));

    // Players with an old savegame keep the original soundtrack; others get
    // the new one. Whichever is missing falls back to the other.
    std::string path = SoundtrackPath(desc.path, g_oldSaveFound == 0);
    if (!File::Exists(path.c_str(), 0))
        path = SoundtrackPath(desc.path, g_oldSaveFound != 0);

    FileDesc fd;
    fd.path = path.c_str();
    m_file = new File(fd);   // 0x00453e90 logs "Loading file: ..."

    uint32_t magic = 0;
    m_file->Read(&magic, 4);
    m_file->Rewind();
    if (magic == kTagRIFF) {
        Log_Printf(g_engineLog, "File Recongnized as WAV");   // sic
        m_type = TYPE_WAV;
    } else if (magic == kTagOggS) {
        Log_Printf(g_engineLog, "File Recognized as OGG");
        m_type = TYPE_OGG;
    } else {
        m_type = TYPE_OTHER;
    }

    auto readFormat = [this]() {
        uint32_t fmtSize = 0;
        if (FindChunk(kTagFmt, &fmtSize)) {
            m_file->Read(&m_format.formatTag, 2);
            m_file->Read(&m_format.channels, 2);
            m_file->Read(&m_format.samplesPerSec, 4);
            m_file->Read(&m_format.avgBytesPerSec, 4);
            m_file->Read(&m_format.blockAlign, 2);
            m_file->Read(&m_format.bitsPerSample, 2);
            m_file->Read(&m_format.extraSize, 2);
            m_file->Rewind();
        }
        m_file->Rewind();
    };

    if (m_flags & AUDIOCUE_HEADERONLY) {
        readFormat();
        if (FindChunk(kTagData, &m_dataSize))
            m_streamStart = m_file->Tell();
        return;   // the file stays open, as in the original
    }

    if (m_type == TYPE_OGG) {
        // TODO: the Vorbis decoder (0x0052bf70); no .ogg ships with the PC
        // version.
        FatalError("OGG sounds are not supported");
    } else if (m_type == TYPE_WAV) {
        readFormat();
        if (!FindChunk(kTagData, &m_dataSize)) {
            Log_Printf(g_engineLog, "ERROR: Could not read to tag while reading %s", desc.path);
            return;
        }
        if (m_flags & AUDIOCUE_MUSIC) {
            Log_Printf(g_engineLog, "Creating Streaming File");
            m_streamStart = m_file->Tell();
            m_data = (uint8_t*)malloc(STREAM_BUFFER * NUM_STREAM_BUFFERS);   // 0x005301a0
            uint32_t got = m_file->Read(m_data, STREAM_BUFFER * NUM_STREAM_BUFFERS);
            for (int i = 0; i < NUM_STREAM_BUFFERS; ++i) {
                uint32_t left = got > (uint32_t)(i * STREAM_BUFFER) ? got - i * STREAM_BUFFER : 0;
                m_buffers[i].data = m_data + i * STREAM_BUFFER;
                m_buffers[i].size = left < STREAM_BUFFER ? left : STREAM_BUFFER;
            }
            m_streamed += m_buffers[0].size;
            m_streaming = 1;
            // TODO: starts the refill thread (0x0044c1e0 with 0x00508090),
            // which keeps the buffers ahead of playback.
            return;   // streaming keeps the file open
        }
        Log_Printf(g_engineLog, "Creating Non Streaming File");
        m_data = (uint8_t*)malloc(m_dataSize);
        m_file->Read(m_data, m_dataSize);
    } else {
        // TODO: 0x004fad50 reads other containers; none ship with the game.
        m_flags &= ~AUDIOCUE_MUSIC;
    }
    if ((m_flags & AUDIOCUE_KEEPFILE) == 0) {
        delete m_file;
        m_file = nullptr;
    }
}

// 0x00507f70
WaveFile::~WaveFile()
{
    // TODO: stops the refill thread for streaming files.
    free(m_data);
    delete m_file;
}

// 0x00508150
void WaveFile::CopyData(void** data, uint32_t* size) const
{
    assert((m_flags & AUDIOCUE_MUSIC) == 0 && "Attempting to grab data from streaming file");
    void* copy = malloc(m_dataSize);
    memcpy(copy, m_data, m_dataSize);
    *data = copy;
    *size = m_dataSize;
}

// 0x00508210
void WaveFile::NextStreamBuffer(const void** data, uint32_t* size)
{
    assert((m_flags & AUDIOCUE_MUSIC) && "Attempting to stream data from a non-streaming file");
    *data = m_buffers[m_nextBuffer].data;
    *size = m_buffers[m_nextBuffer].size;
    if (++m_nextBuffer >= NUM_STREAM_BUFFERS)
        m_nextBuffer = 0;
}

// 0x00508310
bool WaveFile::FindChunk(uint32_t tag, uint32_t* size)
{
    uint32_t pos = 0;
    while (pos < m_file->Size()) {
        uint32_t value = 0;
        m_file->Read(&value, 4);
        if (value == tag) {
            m_file->Read(size, 4);
            return true;
        }
        pos += 2;
        m_file->Seek(pos);
    }
    return false;
}

} // namespace SMB_1
