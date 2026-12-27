// .dat archive (gamedata.dat, gameaudio.dat). The reader is at 0x00458f70;
// the original file is probably Src\FilePackage.cpp (named in the exe's
// strings), but its functions carry Src\Win32\File.cpp asserts because the
// File read helper is inlined into them.
//
// On disk (little-endian):
//   u32 dirCount;   dirCount  x { u32 dirIndex; u32 firstFile; }
//   u32 fileCount;  fileCount x { u32 offset; u32 size; u32 dir; }
//   u32 dirNamesSize; u32 fileNamesSize;
//   char dirNames[];  char fileNames[];   (NUL separated, full paths)
//   file data at absolute offsets
// The whole archive is preloaded (FILE_PRELOAD), so files inside it are
// served straight from memory. The two archives are 490 MB: on a console,
// where that is too much, they stay on the disk (SMB_ARCHIVES_ON_DISK) and
// files are read from there.
#pragma once

#include <stdint.h>

class File;
namespace Platform { struct ReadFile; }

class FilePackage
{
public:
    // 0x00458f70
    explicit FilePackage(const char* path);
    ~FilePackage();

    // 0x00459ee0: finds `path` (case-insensitive, '/' or '\'). On success
    // returns true with the file's size and offset in the archive.
    bool Find(const char* path, uint32_t* size, uint32_t* offset) const;

    // Reads `size` bytes at `offset` in the archive.
    void ReadAt(uint32_t offset, void* dst, uint32_t size) const;
#if defined(SMB_ARCHIVES_ON_DISK)
    // Logs whether all of the archive is there (not in the original).
    void Check(const char* path) const;
#endif

private:
    struct DirEntry  { uint32_t dirIndex, firstFile; };
    struct FileEntry { uint32_t dir, offset, size; };   // in-memory order (read as offset, size, dir)

    DirEntry*  m_dirs;        // +0x00
    FileEntry* m_files;       // +0x04
    int32_t    m_dirCount;    // +0x08
    int32_t    m_fileCount;   // +0x0c
    File*      m_file;        // +0x10
    char*      m_fileNames;   // +0x14
    char**     m_fileNamePtrs;// +0x18
    char*      m_dirNames;    // +0x1c
    char**     m_dirNamePtrs; // +0x20  (sizeof == 0x24)
#if defined(SMB_ARCHIVES_ON_DISK)
    Platform::ReadFile* m_disk = nullptr;
#endif
};

extern FilePackage* g_gameData;    // DAT_00711e08  gamedata.dat
extern FilePackage* g_gameAudio;   // DAT_00711e04  gameaudio.dat
