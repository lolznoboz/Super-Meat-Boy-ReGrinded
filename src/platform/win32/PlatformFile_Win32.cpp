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
