// Src\Win32\File.cpp: file streams.
#include "File.h"
#include "../FilePackage.h"
#include "../Log.h"
#include "../OverridePackages.h"
#include "platform/PlatformThread.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

// Lets one thread at a time open a file (DAT_00711e34).
static Platform::CriticalSection g_fileOpenLock;

// 0x00453e30
bool File::IsAudioPath(const char* path)
{
    size_t len = strlen(path);
    const char* ext = path + (len >= 4 ? len - 4 : 0);
    return strcmp(ext, ".wav") == 0;
}

#if defined(SMB_ARCHIVES_ON_DISK)
// The last few levels' files. (The original keeps those it has opened, too.)
// A level's is opened three times: once before for the pictures it needs, and
// twice when it is loaded.
namespace {

struct LevelFile
{
    uint32_t offset = 0, size = 0;
    uint8_t* data = nullptr;
};
LevelFile              g_levelFiles[6];
int                    g_nextLevelFile = 0;
Platform::CriticalSection g_levelFileLock;

bool IsLevelPath(const char* path)
{
    const size_t length = strlen(path);
    return length > 5 && strcmp(path + length - 5, ".smbl") == 0;
}

// A copy of the file, for the caller to free, or null.
uint8_t* CopyLevelFile(FilePackage* package, uint32_t offset, uint32_t size)
{
    uint8_t* copy = (uint8_t*)malloc(size);
    if (!copy)
        return nullptr;
    g_levelFileLock.Enter();   // also while it is read: whoever needs it waits for it
    LevelFile* file = nullptr;
    for (LevelFile& f : g_levelFiles)
        if (f.data && f.offset == offset && f.size == size)
            file = &f;
    if (!file) {
        file = &g_levelFiles[g_nextLevelFile];
        g_nextLevelFile = (g_nextLevelFile + 1) % 6;
        free(file->data);
        file->data = (uint8_t*)malloc(size);
        file->offset = offset;
        file->size = size;
        if (file->data)
            package->ReadAt(offset, file->data, size);
    }
    if (file->data) {
        memcpy(copy, file->data, size);
    } else {
        free(copy);
        copy = nullptr;
    }
    g_levelFileLock.Leave();
    return copy;
}

} // namespace

void File::ReadLevelAhead(const char* path)
{
    if (OverridePackages_Find(path))
        return;
    const std::string name = path;
    Platform::Thread thread = Platform::Thread_ForLoading([name] {
        uint32_t size = 0, offset = 0;
        if (g_gameData && g_gameData->Find(name.c_str(), &size, &offset) && size != 0 && offset != 0)
            free(CopyLevelFile(g_gameData, offset, size));
    });
    thread.detach();
}
#endif

// 0x00453e90
File::File(const FileDesc& desc)
{
    m_handle = nullptr;
    m_package = nullptr;
    Log_Printf(g_engineLog, "Loading file: %s", desc.path);
    m_flags = desc.flags;
    m_pos = 0;
    m_size = 0;
    m_data = nullptr;
    m_packageOffset = 0;

    if (desc.memory) {
        m_data = (uint8_t*)desc.memory;
        m_flags |= FILE_MEMORY;
        m_size = desc.memorySize;
        return;
    }

    // Custom archives come before the game's own (not in the original).
    // Like loose files below, small files are read whole; sounds are not,
    // since the game can keep many of them open.
    if (desc.mode[0] == 'r' && desc.noPackage == 0) {
        if (const OverrideFile* entry = OverridePackages_Find(desc.path)) {
            Log_Printf(g_engineLog, "Using custom file: %s", desc.path);
            m_size = entry->size;
            if (m_size < 0x500000 && !IsAudioPath(desc.path)) {
                m_data = (uint8_t*)malloc(m_size);
                if (Platform::File_ReadAt(entry->archive, entry->offset, m_data, m_size) != m_size) {
                    char msg[0x400];
                    snprintf(msg, sizeof(msg), "Could not read custom file: %s", desc.path);
                    FatalError(msg);
                }
                m_flags |= FILE_PRELOADED;
            } else {
                m_override = entry;
                m_flags |= FILE_IN_OVERRIDE;
            }
            return;
        }
    }

    if (desc.mode[0] == 'r') {
        FilePackage* package = IsAudioPath(desc.path) ? g_gameAudio : g_gameData;
        m_package = package;
        uint32_t size = 0, offset = 0;
        if (package && desc.noPackage == 0 && package->Find(desc.path, &size, &offset) && size != 0 && offset != 0) {
            m_flags |= FILE_IN_PACKAGE;
            m_size = size;
            m_packageOffset = offset;
            m_pos = 0;
#if defined(SMB_ARCHIVES_ON_DISK)
            if (IsLevelPath(desc.path) && (m_data = CopyLevelFile(package, offset, size)) != nullptr) {
                m_flags = (m_flags & ~(uint32_t)FILE_IN_PACKAGE) | FILE_PRELOADED;
                return;
            }
#endif
        }
    }
    if (m_flags & FILE_IN_PACKAGE)
        return;

    // Note the original's quirk: "a" (append) opens read-only.
    const Platform::FileOpenMode mode = (desc.mode[0] == 'r' || desc.mode[0] == 'a') ? Platform::FILE_OPEN_READ
                                      : desc.mode[0] == 'w' ? Platform::FILE_OPEN_CREATE : Platform::FILE_OPEN_READWRITE;
    for (;;) {
        int err = 0;
        bool busy = false;
        g_fileOpenLock.Enter();
        m_handle = Platform::Stream_Open(desc.path, mode, &err, &busy);
        g_fileOpenLock.Leave();
        if (m_handle)
            break;
        if (!busy) {
            char msg[0x400];
            snprintf(msg, sizeof(msg), "Could not open file: %s \n Returned Error: %i", desc.path, err);
            FatalError(msg);
        }
    }

    m_size = Platform::Stream_Size(m_handle);
    if ((m_size < 0x500000 && mode == Platform::FILE_OPEN_READ) || (m_flags & FILE_PRELOAD)) {
        m_data = (uint8_t*)malloc(m_size);
        Platform::Stream_Read(m_handle, m_data, m_size);
        m_flags |= FILE_PRELOADED;
        Platform::Stream_Close(m_handle);
        m_handle = nullptr;
    }
}

// 0x0044c610
File::~File()
{
#if defined(SMB_ARCHIVES_ON_DISK)
    free(m_buffer);
#endif
    if (!(m_flags & FILE_PRELOADED) && !(m_flags & FILE_MEMORY)) {
        if (!(m_flags & (FILE_IN_PACKAGE | FILE_IN_OVERRIDE)))
            Platform::Stream_Close(m_handle);
    } else if (m_flags & FILE_PRELOADED) {
        free(m_data);
    }
}

// 0x00454170
uint32_t File::Read(void* dst, uint32_t size)
{
#if defined(SMB_ARCHIVES_ON_DISK)
    if (m_flags & (FILE_IN_OVERRIDE | FILE_IN_PACKAGE))
        return ReadArchive(dst, size);
#endif
    if (m_flags & FILE_IN_OVERRIDE) {
        uint32_t left = m_pos < m_size ? m_size - m_pos : 0;
        uint32_t n = Platform::File_ReadAt(m_override->archive, (uint64_t)m_override->offset + m_pos, dst,
                                           size < left ? size : left);
        m_pos += n;
        return n;
    }
    const uint8_t* src;
    if (m_flags & (FILE_MEMORY | FILE_PRELOADED)) {
        src = m_data;
    } else if (m_flags & FILE_IN_PACKAGE) {
        uint32_t left = m_size - m_pos;
        if (size < left)
            left = size;
        m_package->ReadAt(m_packageOffset + m_pos, dst, left);
        m_pos += left;
        return left;
    } else {
        return m_handle ? Platform::Stream_Read(m_handle, dst, size) : 0;
    }
    uint32_t n = m_size - m_pos;
    if (size < n)
        n = size;
    memcpy(dst, src + m_pos, n);
    m_pos += n;
    return n;
}

#if defined(SMB_ARCHIVES_ON_DISK)
uint32_t File::ReadArchiveAt(uint32_t position, void* dst, uint32_t size)
{
    if (m_flags & FILE_IN_OVERRIDE)
        return Platform::File_ReadAt(m_override->archive, (uint64_t)m_override->offset + position, dst, size);
    m_package->ReadAt(m_packageOffset + position, dst, size);
    return size;
}

uint32_t File::ReadArchive(void* dst, uint32_t size)
{
    // Small for sounds: the game keeps many of them open.
    const uint32_t most = m_package && m_package == g_gameData ? 64 * 1024 : 4 * 1024;
    const uint32_t left = m_pos < m_size ? m_size - m_pos : 0;
    if (size > left)
        size = left;
    uint32_t done = 0;
    while (done < size) {
        if (m_buffer && m_pos >= m_bufferAt && m_pos - m_bufferAt < m_buffered) {
            const uint32_t from = m_pos - m_bufferAt;
            const uint32_t n = size - done < m_buffered - from ? size - done : m_buffered - from;
            memcpy((uint8_t*)dst + done, m_buffer + from, n);
            done += n;
            m_pos += n;
            continue;
        }
        if (size - done >= most || (!m_buffer && !(m_buffer = (uint8_t*)malloc(most)))) {
            const uint32_t n = ReadArchiveAt(m_pos, (uint8_t*)dst + done, size - done);
            m_pos += n;
            return done + n;
        }
        const uint32_t rest = m_size - m_pos;
        m_bufferAt = m_pos;
        m_buffered = ReadArchiveAt(m_pos, m_buffer, rest < most ? rest : most);
        if (!m_buffered)
            break;
    }
    return done;
}
#endif

// 0x00454460
void File::Write(const void* src, uint32_t size)
{
    if (src && m_handle)
        Platform::Stream_Write(m_handle, src, size);
}

#if defined(SMB_CONSOLE)
void File::WriteLater(const char* text, uint32_t size)
{
    if (m_handle)
        Platform::Stream_WriteLater(m_handle, text, size);
}
#endif

// 0x00454140
void File::Seek(uint32_t pos)
{
    if ((m_flags & (FILE_MEMORY | FILE_PRELOADED | FILE_IN_PACKAGE | FILE_IN_OVERRIDE)) == 0) {
        Platform::Stream_Seek(m_handle, pos);
        return;
    }
    m_pos = pos;
}

// 0x00454120
uint32_t File::Tell() const
{
    if ((m_flags & (FILE_MEMORY | FILE_PRELOADED | FILE_IN_PACKAGE | FILE_IN_OVERRIDE)) == 0)
        return Platform::Stream_Tell(m_handle);
    return m_pos;
}

// 0x004544e0
bool File::Exists(const char* path, int /*noPackage*/)
{
    if (OverridePackages_Find(path))   // custom archives (not in the original)
        return true;
    FilePackage* package = IsAudioPath(path) ? g_gameAudio : g_gameData;
    if (package) {
        uint32_t size = 0, offset = 0;
        package->Find(path, &size, &offset);
        if (size != 0 || offset != 0)
            return true;
    }
    return Platform::File_CanRead(path);
}
