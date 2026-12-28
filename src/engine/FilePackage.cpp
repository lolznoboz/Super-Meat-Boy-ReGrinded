// .dat archives. See FilePackage.h for the format.
#include "FilePackage.h"
#include "Log.h"
#include "Win32/File.h"
#include "platform/PlatformFile.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>

FilePackage* g_gameData = nullptr;    // DAT_00711e08
FilePackage* g_gameAudio = nullptr;   // DAT_00711e04

// 0x00458f70
FilePackage::FilePackage(const char* path)
{
    FileDesc desc;
    desc.path = path;
    desc.mode = "rb";
#if defined(SMB_ARCHIVES_ON_DISK)
    desc.flags = 2;
    m_disk = Platform::File_OpenRead(path);
#else
    desc.flags = 0x42;   // 2 | FILE_PRELOAD: the whole archive is read into memory
#endif
    desc.noPackage = 0;
    m_file = new File(desc);

    m_file->ReadValue(m_dirCount);
    m_dirs = (DirEntry*)malloc(sizeof(DirEntry) * m_dirCount);
    for (int i = 0; i < m_dirCount; ++i) {
        m_file->ReadValue(m_dirs[i].dirIndex);
        m_file->ReadValue(m_dirs[i].firstFile);
    }

    m_file->ReadValue(m_fileCount);
    m_files = (FileEntry*)malloc(sizeof(FileEntry) * m_fileCount);
    for (int i = 0; i < m_fileCount; ++i) {
        m_file->ReadValue(m_files[i].offset);
        m_file->ReadValue(m_files[i].size);
        m_file->ReadValue(m_files[i].dir);
    }

    uint32_t dirNamesSize = 0, fileNamesSize = 0;
    m_file->ReadValue(dirNamesSize);
    m_file->ReadValue(fileNamesSize);
    m_dirNames = (char*)malloc(dirNamesSize);
    m_dirNamePtrs = (char**)malloc(sizeof(char*) * m_dirCount);
    m_fileNames = (char*)malloc(fileNamesSize);
    m_fileNamePtrs = (char**)malloc(sizeof(char*) * m_fileCount);
    m_file->Read(m_dirNames, dirNamesSize);
    m_file->Read(m_fileNames, fileNamesSize);

    char* p = m_dirNames;
    for (int i = 0; i < m_dirCount; ++i) {
        m_dirNamePtrs[i] = p;
        p += strlen(p) + 1;
    }
    p = m_fileNames;
    for (int i = 0; i < m_fileCount; ++i) {
        m_fileNamePtrs[i] = p;
        p += strlen(p) + 1;
    }
#if defined(SMB_ARCHIVES_ON_DISK)
    Check(path);
#endif
}

#if defined(SMB_ARCHIVES_ON_DISK)
void FilePackage::Check(const char* path) const
{
    uint64_t end = 0;
    for (int i = 0; i < m_fileCount; ++i)
        end = std::max(end, (uint64_t)m_files[i].offset + m_files[i].size);
    const uint64_t size = m_disk ? Platform::File_Size(m_disk) : 0;
    uint8_t last = 0;
    const bool there = size >= end && (end == 0 || Platform::File_ReadAt(m_disk, end - 1, &last, 1) == 1);
    Log_Printf(g_engineLog, there ? "%s: %u of %u bytes" : "ERROR: %s is not complete: %u of %u bytes, or they can't be read",
               path, (unsigned)size, (unsigned)end);
}
#endif

FilePackage::~FilePackage()
{
    free(m_dirs);
    free(m_files);
    free(m_dirNames);
    free(m_dirNamePtrs);
    free(m_fileNames);
    free(m_fileNamePtrs);
    delete m_file;
#if defined(SMB_ARCHIVES_ON_DISK)
    Platform::File_Close(m_disk);
#endif
}

void FilePackage::ReadAt(uint32_t offset, void* dst, uint32_t size) const
{
#if defined(SMB_ARCHIVES_ON_DISK)
    const uint32_t got = Platform::File_ReadAt(m_disk, offset, dst, size);
    if (got != size) {
        memset((uint8_t*)dst + got, 0, size - got);
        Log_Printf(g_engineLog, "ERROR: only %u of %u bytes could be read at %u (error %i)", (unsigned)got, (unsigned)size,
                   (unsigned)offset, errno);
    }
#else
    memcpy(dst, m_file->Data() + offset, size);
#endif
}

static std::string ToLower(std::string s)
{
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = (char)tolower((unsigned char)s[i]);
    return s;
}

// Whether `name` is `lower` but for its capitals.
static bool SameName(const char* name, const std::string& lower)
{
    const char* l = lower.c_str();
    for (; *name && *l; ++name, ++l)
        if ((char)tolower((unsigned char)*name) != *l)
            return false;
    return *name == *l;
}

// 0x00459ee0: splits the path at its last '/' or '\', finds the directory,
// then scans that directory's files (from firstFile on) for the full path.
// Both compares are case-insensitive.
bool FilePackage::Find(const char* path, uint32_t* size, uint32_t* offset) const
{
    std::string full = ToLower(path);
    std::string dir;
    size_t slash = full.find_last_of("/\\");
    if (slash != std::string::npos)
        dir = full.substr(0, slash);

    int first = 0;
    for (int i = 0; i < m_dirCount; ++i) {
        if (SameName(m_dirNamePtrs[i], dir)) {
            first = (int)m_dirs[i].firstFile;
            break;
        }
    }
    for (int i = first; i < m_fileCount; ++i) {
        if (SameName(m_fileNamePtrs[i], full)) {
            *size = m_files[i].size;
            *offset = m_files[i].offset;
            return true;
        }
    }
    *size = 0;
    *offset = 0;
    return false;
}
