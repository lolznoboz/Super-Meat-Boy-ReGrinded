// Engine file stream (Src\Win32\File.cpp).
//
// A File is one of:
//   - a Win32 handle, read with ReadFile             (no source flag)
//   - a caller-supplied memory block                 (FILE_MEMORY)
//   - the whole file read into memory at open        (FILE_PRELOADED): read
//     mode files under 5 MB, or any file opened with FILE_PRELOAD
//   - a range inside an open FilePackage             (FILE_IN_PACKAGE): read
//     mode files found in gamedata.dat / gameaudio.dat (".wav" ->
//     gameaudio.dat, everything else -> gamedata.dat)
//   - a file in a custom archive, which goes before the game's own (not in
//     the original, see OverridePackages.h): FILE_PRELOADED if small, else
//     FILE_IN_OVERRIDE
#pragma once

#include <windows.h>
#include <stdint.h>
#include <string.h>

class FilePackage;
struct OverrideFile;

enum FileFlags : uint32_t
{
    FILE_MEMORY     = 0x08,
    FILE_PRELOADED  = 0x10,
    FILE_IN_PACKAGE = 0x20,
    FILE_PRELOAD    = 0x40,
    FILE_IN_OVERRIDE = 0x80000000,   // not in the original
};

// Argument block for File::File (0x2c bytes in the original; built on the
// stack by every caller, default values from 0x0044c510).
struct FileDesc
{
    const char* path = nullptr;         // +0x00
    const char* mode = "rb";            // +0x04  'r', 'w' or 'a' first
    uint32_t    flags = 2;              // +0x08  copied into File::m_flags
    const void* memory = nullptr;       // +0x0c  FILE_MEMORY source
    uint32_t    memorySize = 0;         // +0x10
    int         unk14 = 1;              // +0x14
    int         unk18 = 1;              // +0x18
    int         noPackage = 0;          // +0x1c  1 = never look in the .dat archives
    int         unk20 = 0;
    int         unk24 = 0;
    const char* tempExt = "TMP";        // +0x28
};

class File
{
public:
    // 0x00453e90: logs "Loading file: <path>" to the engine log, then opens.
    // A file that cannot be opened is a fatal error (except sharing
    // violations, which are retried).
    explicit File(const FileDesc& desc);
    // 0x0044c610
    ~File();

    // 0x00454170: reads up to `size` bytes; returns the number read.
    uint32_t Read(void* dst, uint32_t size);
    // 0x00454460: writes to a handle file.
    void     Write(const void* src, uint32_t size);
    template <class T> bool ReadValue(T& v) { return Read(&v, sizeof(T)) == sizeof(T); }
    // Little-endian values put together byte by byte, so the reading does
    // not depend on the machine's byte order.
    bool ReadU16LE(uint16_t& v)
    {
        uint8_t b[2];
        if (Read(b, 2) != 2)
            return false;
        v = (uint16_t)(b[0] | b[1] << 8);
        return true;
    }
    bool ReadU32LE(uint32_t& v)
    {
        uint8_t b[4];
        if (Read(b, 4) != 4)
            return false;
        v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
        return true;
    }
    bool ReadF32LE(float& v)
    {
        uint32_t bits;
        if (!ReadU32LE(bits))
            return false;
        memcpy(&v, &bits, 4);
        return true;
    }

    // The same for writing.
    void WriteU8(uint8_t v) { Write(&v, 1); }
    void WriteU16LE(uint16_t v)
    {
        uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) };
        Write(b, 2);
    }
    void WriteU32LE(uint32_t v)
    {
        uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
        Write(b, 4);
    }
    void WriteF32LE(float v)
    {
        uint32_t bits;
        memcpy(&bits, &v, 4);
        WriteU32LE(bits);
    }

    uint32_t Size() const     { return m_size; }
    uint32_t Position() const { return m_pos; }
    // 0x00454140 / 0x00454120 / 0x00454100: seek, tell, rewind. Handle
    // files move the Win32 file pointer.
    void     Seek(uint32_t pos);
    uint32_t Tell() const;
    void     Rewind() { Seek(0); }
    HANDLE   Handle() const   { return m_handle; }
    uint32_t Flags() const    { return m_flags; }
    const uint8_t* Data() const { return m_data; }

    // 0x004544e0: true if the file exists on disk or in a package.
    static bool Exists(const char* path, int noPackage);

    // 0x00453e30: true if `path` ends in ".wav" (those live in gameaudio.dat).
    static bool IsAudioPath(const char* path);

private:
    HANDLE       m_handle;          // +0x00
    uint32_t     m_size;            // +0x04
    uint32_t     m_flags;           // +0x08
    uint8_t*     m_data;            // +0x0c  FILE_MEMORY / FILE_PRELOADED
    uint32_t     m_pos;             // +0x10
    uint32_t     m_packageOffset;   // +0x14  FILE_IN_PACKAGE
    FILETIME     m_writeTime;       // +0x18
    FilePackage* m_package;         // +0x20  (sizeof(File) == 0x24 in the original)
    const OverrideFile* m_override = nullptr;   // FILE_IN_OVERRIDE
};

// Serialises CreateFileA calls (DAT_00711e34).
extern CRITICAL_SECTION g_fileOpenLock;
