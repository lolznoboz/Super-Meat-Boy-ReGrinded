// Windows backend of PlatformFile.h.
#include "platform/PlatformFile.h"

#include <windows.h>
#include <string.h>
#include <algorithm>

namespace Platform {

struct ReadFile
{
    HANDLE   handle;
    uint64_t size;
};

bool File_Exists(const char* path)
{
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

ReadFile* File_OpenRead(const char* path)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return nullptr;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size)) {
        CloseHandle(h);
        return nullptr;
    }
    return new ReadFile{ h, (uint64_t)size.QuadPart };
}

void File_Close(ReadFile* file)
{
    if (!file)
        return;
    CloseHandle(file->handle);
    delete file;
}

uint64_t File_Size(const ReadFile* file)
{
    return file->size;
}

uint32_t File_ReadAt(ReadFile* file, uint64_t offset, void* dst, uint32_t size)
{
    // The offset goes with the call, not through the file pointer.
    OVERLAPPED at = {};
    at.Offset = (DWORD)offset;
    at.OffsetHigh = (DWORD)(offset >> 32);
    DWORD read = 0;
    if (!::ReadFile(file->handle, dst, size, &read, &at))
        return 0;
    return read;
}

std::vector<std::string> File_List(const char* folder, const char* extension)
{
    std::vector<std::string> names;
    WIN32_FIND_DATAA found;
    HANDLE find = FindFirstFileA((std::string(folder) + "/*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return names;
    size_t extLen = strlen(extension);
    do {
        size_t len = strlen(found.cFileName);
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && len > extLen &&
            _stricmp(found.cFileName + len - extLen, extension) == 0)
            names.push_back(found.cFileName);
    } while (FindNextFileA(find, &found));
    FindClose(find);
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return _stricmp(a.c_str(), b.c_str()) < 0;
    });
    return names;
}

// ---- Streams: a stream is the file's handle ----

static HANDLE Native(FileStream* stream)
{
    return reinterpret_cast<HANDLE>(stream);
}

FileStream* Stream_Open(const char* path, FileOpenMode mode, int* error, bool* busy)
{
    DWORD access = mode == FILE_OPEN_READ ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE);
    DWORD disposition = mode == FILE_OPEN_CREATE ? CREATE_ALWAYS : OPEN_EXISTING;
    HANDLE h = CreateFileA(path, access, FILE_SHARE_READ, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD err = GetLastError();
    if (h != INVALID_HANDLE_VALUE && h != nullptr)
        return reinterpret_cast<FileStream*>(h);
    if (error)
        *error = (int)err;
    if (busy)
        *busy = err == ERROR_TOO_MANY_OPEN_FILES || err == ERROR_SHARING_VIOLATION;
    return nullptr;
}

void Stream_Close(FileStream* stream)
{
    if (stream)
        CloseHandle(Native(stream));
}

uint32_t Stream_Size(FileStream* stream)
{
    return GetFileSize(Native(stream), nullptr);
}

uint32_t Stream_Read(FileStream* stream, void* dst, uint32_t size)
{
    DWORD read = 0;
    ::ReadFile(Native(stream), dst, size, &read, nullptr);
    return read;
}

uint32_t Stream_Write(FileStream* stream, const void* src, uint32_t size)
{
    DWORD written = 0;
    ::WriteFile(Native(stream), src, size, &written, nullptr);
    return written;
}

void Stream_Seek(FileStream* stream, uint32_t position)
{
    SetFilePointer(Native(stream), (LONG)position, nullptr, FILE_BEGIN);
}

uint32_t Stream_Tell(FileStream* stream)
{
    return SetFilePointer(Native(stream), 0, nullptr, FILE_CURRENT);
}

bool File_CanRead(const char* path)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != nullptr && h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    return h != INVALID_HANDLE_VALUE;
}

bool File_Delete(const char* path)
{
    return DeleteFileA(path) != 0;
}

bool File_Replace(const char* from, const char* to)
{
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
}

bool File_Time(const char* path, FileTime* out)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    SYSTEMTIME time;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data) ||
        !FileTimeToSystemTime(&data.ftLastWriteTime, &time))
        return false;
    out->year = time.wYear;
    out->month = time.wMonth;
    out->day = time.wDay;
    out->hour = time.wHour;
    out->minute = time.wMinute;
    out->second = time.wSecond;
    return true;
}

void File_MakeFolder(const char* folder)
{
    CreateDirectoryA(folder, nullptr);
}

bool File_CanWrite(const char* path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(file);
    return true;
}

} // namespace Platform
