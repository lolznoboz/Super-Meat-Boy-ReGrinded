// Src\WaveFile.cpp
#include "WaveFile.h"
#include "Log.h"
#include "Win32/File.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <windows.h>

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
            // The original streams 0x19000-byte pieces; XAudio2 2.9 only
            // takes buffers of whole ADPCM blocks, so the pieces are cut
            // down to a multiple of the block size.
            m_chunk = STREAM_BUFFER;
            if (m_format.blockAlign)
                m_chunk -= STREAM_BUFFER % m_format.blockAlign;
            m_data = (uint8_t*)malloc(STREAM_BUFFER * NUM_STREAM_BUFFERS);   // 0x005301a0
            FillBuffers();
            m_streaming = 1;
            CRITICAL_SECTION* lock = new CRITICAL_SECTION;
            InitializeCriticalSection(lock);
            m_lock = lock;
            m_refill = CreateEventA(nullptr, FALSE, FALSE, nullptr);
            DWORD id = 0;
            m_streamThread = CreateThread(nullptr, 0, &WaveFile::StreamThread, this, 0, &id);   // 0x0044c1e0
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
    if (m_streamThread) {
        m_streaming = 0;
        SetEvent(m_refill);
        WaitForSingleObject(m_streamThread, INFINITE);   // 0x0044c350
        CloseHandle(m_streamThread);
        CloseHandle(m_refill);
        DeleteCriticalSection((CRITICAL_SECTION*)m_lock);
        delete (CRITICAL_SECTION*)m_lock;
    }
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
    if (m_lock)
        EnterCriticalSection((CRITICAL_SECTION*)m_lock);
    *data = m_buffers[m_nextBuffer].data;
    *size = m_buffers[m_nextBuffer].size;
    if (++m_nextBuffer >= NUM_STREAM_BUFFERS)
        m_nextBuffer = 0;
    if (m_lock) {
        LeaveCriticalSection((CRITICAL_SECTION*)m_lock);
        SetEvent(m_refill);
    }
}

// The first three pieces of the data, read from the file's position.
void WaveFile::FillBuffers()
{
    uint32_t want = m_dataSize < m_chunk * NUM_STREAM_BUFFERS ? m_dataSize : m_chunk * NUM_STREAM_BUFFERS;
    uint32_t got = m_file->Read(m_data, want);
    for (int i = 0; i < NUM_STREAM_BUFFERS; ++i) {
        uint32_t left = got > i * m_chunk ? got - i * m_chunk : 0;
        m_buffers[i].data = m_data + i * m_chunk;
        m_buffers[i].size = WholeBlocks(left < m_chunk ? left : m_chunk);
    }
    m_streamed += m_buffers[0].size;
}

uint32_t WaveFile::WholeBlocks(uint32_t size) const
{
    return m_format.blockAlign ? size - size % m_format.blockAlign : size;
}

// 0x00508380
void WaveFile::Rewind()
{
    if (!m_streaming)
        return;
    EnterCriticalSection((CRITICAL_SECTION*)m_lock);
    m_streamed = 0;
    m_nextBuffer = 0;
    m_file->Seek(m_streamStart);
    FillBuffers();
    LeaveCriticalSection((CRITICAL_SECTION*)m_lock);
}

// 0x00508090
unsigned long __stdcall WaveFile::StreamThread(void* param)
{
    WaveFile* wave = static_cast<WaveFile*>(param);
    while (wave->m_streaming == 1) {
        WaitForSingleObject(wave->m_refill, INFINITE);
        if (wave->m_streaming == 0)
            break;
        EnterCriticalSection((CRITICAL_SECTION*)wave->m_lock);
        wave->m_file->Seek(wave->m_streamStart + wave->m_streamed);
        uint32_t want = wave->m_dataSize - wave->m_streamed;
        if (want > wave->m_chunk)
            want = wave->m_chunk;
        uint32_t got = wave->m_file->Read(wave->m_buffers[wave->m_nextBuffer].data, want);
        wave->m_buffers[wave->m_nextBuffer].size = wave->WholeBlocks(got);
        wave->m_streamed += wave->m_chunk;
        if ((wave->m_flags & AUDIOCUE_LOOP) && wave->m_dataSize <= wave->m_streamed)
            wave->m_streamed = 0;
        LeaveCriticalSection((CRITICAL_SECTION*)wave->m_lock);
    }
    return 0;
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
