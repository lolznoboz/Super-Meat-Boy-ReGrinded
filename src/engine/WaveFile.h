// Sound files (Src\WaveFile.cpp). SMB_1::WaveFile, 0x70 bytes.
//
// The game's sounds are .wav files (in gameaudio.dat) holding MS-ADPCM
// data. Short sounds are read whole; music (AUDIOCUE_MUSIC) streams
// through three 100 KB buffers.
#pragma once

#include "platform/PlatformThread.h"

#include <stdint.h>
#include <atomic>
#include <string>

class File;

namespace SMB_1 {

// AudioCueDesc::flags
enum AudioCueFlags : uint32_t
{
    AUDIOCUE_MUSIC      = 0x01,   // streamed
    AUDIOCUE_SFX        = 0x02,
    AUDIOCUE_LOOP       = 0x04,   // loop region from loopStart / loopLength
    AUDIOCUE_HEADERONLY = 0x08,   // read the format and data size only
    AUDIOCUE_KEEPFILE   = 0x10,   // keep the file open after loading
};

// What a cue is created from (0x10 bytes, on the caller's stack).
struct AudioCueDesc
{
    uint32_t    flags = 0;        // AudioCueFlags
    const char* path = nullptr;
    uint32_t    loopStart = 0;    // samples
    uint32_t    loopLength = 0;   // samples; 0 = to the end
};

// The fmt chunk fields (copied out by 0x00508290).
#pragma pack(push, 2)
struct WaveFormat
{
    uint16_t formatTag;        // +0x0c
    uint16_t channels;         // +0x0e
    uint32_t samplesPerSec;    // +0x10
    uint32_t avgBytesPerSec;   // +0x14
    uint16_t blockAlign;       // +0x18
    uint16_t bitsPerSample;    // +0x1a
    uint16_t extraSize;        // +0x1c
};
#pragma pack(pop)

class WaveFile
{
public:
    enum Type { TYPE_WAV = 0, TYPE_OGG = 1, TYPE_OTHER = 2 };
    enum { STREAM_BUFFER = 0x19000, NUM_STREAM_BUFFERS = 3 };

    // 0x00507880: opens desc.path ("newost/" + path first when the player
    // has no old savegame, then the other soundtrack), logs "File
    // Recongnized as WAV", and reads the data, or the first three stream
    // buffers for music.
    explicit WaveFile(const AudioCueDesc& desc);
    // 0x00507f70
    ~WaveFile();

#if defined(SMB_ARCHIVES_ON_DISK)
    // Not in the original. Where the archives are read from the disk a
    // console takes up to a quarter of a second to open some music, and a
    // tenth to start it again, during which the picture would stand still.
    // There the thread that streams a file also opens and rewinds it, and
    // calls `ready` each time it can be played from the start.
    typedef void (*ReadyFunc)(void* arg);
    WaveFile(const AudioCueDesc& desc, ReadyFunc ready, void* arg);
    // True once the file is at its start; else it goes there, and `ready`
    // is called.
    bool AtStart();
    // Lets go of the file (which its thread then deletes) without waiting.
    // The caller sees to it that `ready` isn't running and won't.
    void Close();
    // Waits for the files that are still being closed.
    static void WaitForClosed();
#endif

    // 0x00508290
    const WaveFormat& Format() const { return m_format; }
    uint32_t DataSize() const { return m_dataSize; }

    // 0x00508150: a malloc'd copy of the data (not for streaming files).
    void CopyData(void** data, uint32_t* size) const;
    // 0x00508210: the next stream buffer, cycling through the three, and
    // wakes the refill thread to read the one after it.
    void NextStreamBuffer(const void** data, uint32_t* size);
    // 0x00508380: back to the start of the sound: reads the first three
    // buffers again (when a music cue starts playing).
    void Rewind();

private:
    // The constructor's work.
    void Open(const char* name);
    // 0x00508310: scans the file two bytes at a time for the chunk tag
    // `tag` and reads the size that follows it.
    bool FindChunk(uint32_t tag, uint32_t* size);
    // 0x00508090: the refill thread. Each time a buffer is handed out it
    // reads the next part of the file into the following buffer, starting
    // over at the end when the sound loops.
    void StreamThread();
    void FillBuffers();
    uint32_t WholeBlocks(uint32_t size) const;

    int        m_type = TYPE_WAV;     // +0x00
    uint8_t*   m_data = nullptr;      // +0x04 sound data, or the stream buffers
    uint32_t   m_dataSize = 0;        // +0x08
    WaveFormat m_format = {};         // +0x0c
    std::atomic<int> m_streaming{ 0 };   // +0x24
    uint32_t   m_flags = 0;           // +0x28 AudioCueFlags
    uint32_t   m_streamStart = 0;     // +0x2c file offset of the data
    uint32_t   m_streamed = 0;        // +0x30 bytes read so far
    int        m_nextBuffer = 0;      // +0x34
    uint32_t   m_chunk = STREAM_BUFFER;   // bytes read into each buffer (see FillBuffers)
    struct { uint8_t* data; uint32_t size; } m_buffers[NUM_STREAM_BUFFERS];   // +0x38
    // +0x58 / +0x5c / +0x60: the original's lock, "buffer taken" event
    // and refill thread (Win32 events), here standard C++ ones.
    struct Stream
    {
        Platform::Mutex              lock;
        Platform::Mutex              eventLock;
        Platform::ConditionVariable event;
        bool                    signaled = false;   // an auto-reset event
#if defined(SMB_ARCHIVES_ON_DISK)
        bool                    opened = false, atStart = false, closing = false;
        bool                    rewind = false, rewinding = false;
#endif
        Platform::Thread             thread;
        void Signal();
        void Wait();
    };
    Stream*    m_stream = nullptr;
    File*      m_file = nullptr;      // +0x68
#if defined(SMB_ARCHIVES_ON_DISK)
    void BackgroundThread();
    void Refill();
    std::string m_name;
    ReadyFunc   m_ready = nullptr;   // set: BackgroundThread runs
    void*       m_readyArg = nullptr;
#endif
};

} // namespace SMB_1
