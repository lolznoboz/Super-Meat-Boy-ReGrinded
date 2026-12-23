// Src\Win32\File.cpp: file streams.
#include "File.h"
#include "../FilePackage.h"
#include "../Log.h"
#include "../OverridePackages.h"
#include "platform/PlatformFile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

CRITICAL_SECTION g_fileOpenLock;   // DAT_00711e34

namespace {
struct FileOpenLockInit
{
    FileOpenLockInit() { InitializeCriticalSection(&g_fileOpenLock); }
} s_fileOpenLockInit;
}

// 0x00453e30
bool File::IsAudioPath(const char* path)
{
    size_t len = strlen(path);
    const char* ext = path + (len >= 4 ? len - 4 : 0);
    return strcmp(ext, ".wav") == 0;
}

// 0x00453e90
File::File(const FileDesc& desc)
{
    m_handle = INVALID_HANDLE_VALUE;
    m_package = nullptr;
    Log_Printf(g_engineLog, "Loading file: %s", desc.path);
    m_flags = desc.flags;
    m_pos = 0;
    m_size = 0;
    m_data = nullptr;
    m_packageOffset = 0;
    m_writeTime.dwLowDateTime = m_writeTime.dwHighDateTime = 0;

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
        }
    }
    if (m_flags & FILE_IN_PACKAGE)
        return;

    // Note the original's quirk: "a" (append) opens read-only.
    DWORD access = (desc.mode[0] == 'r' || desc.mode[0] == 'a') ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE);
    DWORD disposition = desc.mode[0] == 'w' ? CREATE_ALWAYS : OPEN_EXISTING;
    for (;;) {
        EnterCriticalSection(&g_fileOpenLock);
        m_handle = CreateFileA(desc.path, access, FILE_SHARE_READ, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD err = GetLastError();
        LeaveCriticalSection(&g_fileOpenLock);
        if (m_handle != INVALID_HANDLE_VALUE && m_handle != nullptr)
            break;
        if (err != ERROR_TOO_MANY_OPEN_FILES && err != ERROR_SHARING_VIOLATION) {
            char msg[0x400];
            sprintf(msg, "Could not open file: %s \n Returned Error: %i", desc.path, (int)err);
            FatalError(msg);
        }
    }

    m_size = GetFileSize(m_handle, nullptr);
    FILETIME created, accessed;
    GetFileTime(m_handle, &created, &accessed, &m_writeTime);   // TODO: check which FILETIME lands at +0x18
    if ((m_size < 0x500000 && access == GENERIC_READ) || (m_flags & FILE_PRELOAD)) {
        m_data = (uint8_t*)malloc(m_size);
        DWORD read = 0;
        ReadFile(m_handle, m_data, m_size, &read, nullptr);
        m_flags |= FILE_PRELOADED;
        CloseHandle(m_handle);
        m_handle = nullptr;
    }
}

// 0x0044c610
File::~File()
{
    if (!(m_flags & FILE_PRELOADED) && !(m_flags & FILE_MEMORY)) {
        if (!(m_flags & (FILE_IN_PACKAGE | FILE_IN_OVERRIDE)) && m_handle != INVALID_HANDLE_VALUE && m_handle != nullptr)
            CloseHandle(m_handle);
    } else if (m_flags & FILE_PRELOADED) {
        free(m_data);
    }
}

// 0x00454170
uint32_t File::Read(void* dst, uint32_t size)
{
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
        src = m_package->Archive()->Data() + m_packageOffset;
    } else {
        DWORD read = 0;
        ReadFile(m_handle, dst, size, &read, nullptr);
        return read;
    }
    uint32_t n = m_size - m_pos;
    if (size < n)
        n = size;
    memcpy(dst, src + m_pos, n);
    m_pos += n;
    return n;
}

// 0x00454460
void File::Write(const void* src, uint32_t size)
{
    if (src) {
        DWORD written = 0;
        WriteFile(m_handle, src, size, &written, nullptr);
    }
}

// 0x00454140
void File::Seek(uint32_t pos)
{
    if ((m_flags & (FILE_MEMORY | FILE_PRELOADED | FILE_IN_PACKAGE | FILE_IN_OVERRIDE)) == 0) {
        SetFilePointer(m_handle, (LONG)pos, nullptr, FILE_BEGIN);
        return;
    }
    m_pos = pos;
}

// 0x00454120
uint32_t File::Tell() const
{
    if ((m_flags & (FILE_MEMORY | FILE_PRELOADED | FILE_IN_PACKAGE | FILE_IN_OVERRIDE)) == 0)
        return SetFilePointer(m_handle, 0, nullptr, FILE_CURRENT);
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
    HANDLE h = CreateFileA(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != nullptr && h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    return h != INVALID_HANDLE_VALUE;
}
