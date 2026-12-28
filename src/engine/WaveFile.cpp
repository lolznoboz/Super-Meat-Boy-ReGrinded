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
    Open(desc.path);
}

void WaveFile::Open(const char* name)
{
    // Players with an old savegame keep the original soundtrack; others get
    // the new one. Whichever is missing falls back to the other.
    std::string path = SoundtrackPath(name, g_oldSaveFound == 0);
    if (!File::Exists(path.c_str(), 0))
        path = SoundtrackPath(name, g_oldSaveFound != 0);

    FileDesc fd;
    fd.path = path.c_str();
    m_file = new File(fd);   // 0x00453e90 logs "Loading file: ..."

    uint32_t magic = 0;
    m_file->ReadU32LE(magic);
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
            // Field by field, little-endian (the original copies the
            // chunk as a struct).
            m_file->ReadU16LE(m_format.formatTag);
            m_file->ReadU16LE(m_format.channels);
            m_file->ReadU32LE(m_format.samplesPerSec);
            m_file->ReadU32LE(m_format.avgBytesPerSec);
            m_file->ReadU16LE(m_format.blockAlign);
            m_file->ReadU16LE(m_format.bitsPerSample);
            m_file->ReadU16LE(m_format.extraSize);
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
            Log_Printf(g_engineLog, "ERROR: Could not read to tag while reading %s", name);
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
#if defined(SMB_ARCHIVES_ON_DISK)
            if (m_ready)
                return;   // on the thread that streams it already
#endif
            m_stream = new Stream;
            m_stream->thread = Platform::Thread([this] { StreamThread(); });   // 0x0044c1e0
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
    if (m_stream) {
        {
            std::lock_guard<Platform::Mutex> lock(m_stream->lock);
            m_streaming = 0;
        }
        m_stream->Signal();
        m_stream->thread.join();   // 0x0044c350
        delete m_stream;
        m_stream = nullptr;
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
    if (!m_stream) {
        *data = m_buffers[m_nextBuffer].data;
        *size = m_buffers[m_nextBuffer].size;
        if (++m_nextBuffer >= NUM_STREAM_BUFFERS)
            m_nextBuffer = 0;
        return;
    }
    {
        std::lock_guard<Platform::Mutex> lock(m_stream->lock);
        *data = m_buffers[m_nextBuffer].data;
        *size = m_buffers[m_nextBuffer].size;
        if (++m_nextBuffer >= NUM_STREAM_BUFFERS)
            m_nextBuffer = 0;
    }
#if defined(SMB_ARCHIVES_ON_DISK)
    if (m_ready) {
        std::lock_guard<Platform::Mutex> l(m_stream->eventLock);
        m_stream->atStart = false;
    }
#endif
    m_stream->Signal();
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
    if (!m_streaming || !m_stream)
        return;
    std::lock_guard<Platform::Mutex> lock(m_stream->lock);
    m_streamed = 0;
    m_nextBuffer = 0;
    m_file->Seek(m_streamStart);
    FillBuffers();
}

void WaveFile::Stream::Signal()
{
    {
        std::lock_guard<Platform::Mutex> l(eventLock);
        signaled = true;
    }
    event.notify_one();
}

void WaveFile::Stream::Wait()
{
    std::unique_lock<Platform::Mutex> l(eventLock);
    event.wait(l, [this] { return signaled; });
    signaled = false;
}

// 0x00508090
void WaveFile::StreamThread()
{
    WaveFile* wave = this;
    while (wave->m_streaming == 1) {
        wave->m_stream->Wait();
        std::lock_guard<Platform::Mutex> lock(wave->m_stream->lock);
        if (wave->m_streaming == 0)
            break;
        wave->m_file->Seek(wave->m_streamStart + wave->m_streamed);
        uint32_t want = wave->m_dataSize - wave->m_streamed;
        if (want > wave->m_chunk)
            want = wave->m_chunk;
        uint32_t got = wave->m_file->Read(wave->m_buffers[wave->m_nextBuffer].data, want);
        wave->m_buffers[wave->m_nextBuffer].size = wave->WholeBlocks(got);
        wave->m_streamed += wave->m_chunk;
        if ((wave->m_flags & AUDIOCUE_LOOP) && wave->m_dataSize <= wave->m_streamed)
            wave->m_streamed = 0;
    }
}

#if defined(SMB_ARCHIVES_ON_DISK)
namespace {

struct Background
{
    Platform::Mutex lock;
    int             closing = 0;   // files that were let go of and are still there
    Platform::Mutex disk;          // one file after the other is faster than several at once
};
Background& g_background = *new Background;   // threads may outlive all statics

} // namespace

WaveFile::WaveFile(const AudioCueDesc& desc, ReadyFunc ready, void* arg)
{
    m_flags = desc.flags;
    memset(m_buffers, 0, sizeof(m_buffers));
    m_name = desc.path;
    m_ready = ready;
    m_readyArg = arg;
    m_stream = new Stream;
    Platform::Thread thread([this] { BackgroundThread(); });
    thread.detach();
}

bool WaveFile::AtStart()
{
    {
        std::lock_guard<Platform::Mutex> l(m_stream->eventLock);
        if (m_stream->atStart)
            return true;
        if (!m_stream->opened || m_stream->rewinding)
            return false;   // `ready` comes after that
        m_stream->rewind = true;
    }
    m_stream->event.notify_one();
    return false;
}

void WaveFile::Close()
{
    {
        std::lock_guard<Platform::Mutex> lock(g_background.lock);
        ++g_background.closing;
    }
    // Its thread may delete all of this as soon as the lock is free.
    std::lock_guard<Platform::Mutex> l(m_stream->eventLock);
    m_stream->closing = true;
    m_stream->event.notify_one();
}

void WaveFile::WaitForClosed()
{
    for (;;) {
        {
            std::lock_guard<Platform::Mutex> lock(g_background.lock);
            if (g_background.closing == 0)
                return;
        }
        Platform::Thread_Sleep(1);
    }
}

void WaveFile::BackgroundThread()
{
    bool opened = false;
    for (;;) {
        bool rewind = false;
        {
            std::unique_lock<Platform::Mutex> l(m_stream->eventLock);
            if (opened)
                m_stream->event.wait(l, [this] { return m_stream->signaled || m_stream->rewind || m_stream->closing; });
            if (m_stream->closing)
                break;
            rewind = m_stream->rewind;
            m_stream->rewinding = rewind;
            m_stream->signaled = m_stream->rewind = false;
        }
        if (opened && !rewind) {
            std::lock_guard<Platform::Mutex> lock(m_stream->lock);
            if (m_streaming == 1)
                Refill();
            continue;
        }
        {
            std::lock_guard<Platform::Mutex> disk(g_background.disk);
            {
                std::lock_guard<Platform::Mutex> l(m_stream->eventLock);
                if (m_stream->closing)
                    break;   // while others had their turn
            }
            std::lock_guard<Platform::Mutex> lock(m_stream->lock);
            if (!opened) {
                Open(m_name.c_str());
            } else if (m_streaming == 1) {
                m_streamed = 0;
                m_nextBuffer = 0;
                m_file->Seek(m_streamStart);
                FillBuffers();
            }
        }
        opened = true;
        bool call;
        {
            std::lock_guard<Platform::Mutex> l(m_stream->eventLock);
            m_stream->opened = m_stream->atStart = true;
            m_stream->rewinding = false;
            call = !m_stream->closing;
        }
        if (call)
            m_ready(m_readyArg);
    }
    delete m_stream;
    m_stream = nullptr;   // the destructor would wait for its thread
    delete this;
    std::lock_guard<Platform::Mutex> lock(g_background.lock);
    --g_background.closing;
}

// StreamThread's, with the stream's lock held.
void WaveFile::Refill()
{
    m_file->Seek(m_streamStart + m_streamed);
    uint32_t want = m_dataSize - m_streamed;
    if (want > m_chunk)
        want = m_chunk;
    uint32_t got = m_file->Read(m_buffers[m_nextBuffer].data, want);
    m_buffers[m_nextBuffer].size = WholeBlocks(got);
    m_streamed += m_chunk;
    if ((m_flags & AUDIOCUE_LOOP) && m_dataSize <= m_streamed)
        m_streamed = 0;
}
#endif

// 0x00508310
bool WaveFile::FindChunk(uint32_t tag, uint32_t* size)
{
    uint32_t pos = 0;
    while (pos < m_file->Size()) {
        uint32_t value = 0;
        m_file->ReadU32LE(value);
        if (value == tag) {
            m_file->ReadU32LE(*size);
            return true;
        }
        pos += 2;
        m_file->Seek(pos);
    }
    return false;
}

} // namespace SMB_1
