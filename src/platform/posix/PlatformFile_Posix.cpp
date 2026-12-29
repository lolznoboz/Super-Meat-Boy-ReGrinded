// Linux, PS4 and PS3 backend of PlatformFile.h.
//
// Where the files are:
//   GameFolder()   gamedata.dat, resources/ ...  (the working directory on
//                  Linux, the package's folder on the consoles)
//   WriteFolder()  UserData/ and anything else the game writes
// Both are "" or end in '/' (see PlatformPaths.h). A file is looked for in
// the write folder first.
#include "platform/PlatformFile.h"
#include "platform/posix/PlatformPaths.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#if defined(SMB_CONSOLE)
#include "platform/PlatformThread.h"
#include "platform/PlatformWindow.h"

#include <string>
#include <vector>
#endif

#ifndef O_BINARY
#define O_BINARY 0
#endif

namespace Platform {

namespace {

#if defined(SMB_PLATFORM_PS4)
// What the PS4's kernel fills in. The struct stat of OpenOrbis has a wider
// st_mode, which puts everything after it in the wrong place.
struct FileInfo
{
    uint32_t st_dev, st_ino;
    uint16_t st_mode, st_nlink;
    uint32_t st_uid, st_gid, st_rdev;
    int64_t  accessTime[2];
    int64_t  modifiedTime[2];
    int64_t  changedTime[2];
    int64_t  st_size;
    int64_t  st_blocks;
    uint32_t st_blksize, st_flags, st_gen;
    int32_t  st_lspare;
    int64_t  createdTime[2];
};
static_assert(sizeof(FileInfo) == 120, "FileInfo");

int GetInfo(const char* path, FileInfo* info) { return stat(path, (struct stat*)info); }
int GetInfo(int fd, FileInfo* info) { return fstat(fd, (struct stat*)info); }
time_t ModifiedTime(const FileInfo& info) { return (time_t)info.modifiedTime[0]; }
#else
typedef struct stat FileInfo;
int GetInfo(const char* path, FileInfo* info) { return stat(path, info); }
int GetInfo(int fd, FileInfo* info) { return fstat(fd, info); }
time_t ModifiedTime(const FileInfo& info) { return info.st_mtime; }
#endif

// '\\' to '/', and "a//b" and "./a" to "a/b" and "a".
std::string Clean(const char* path)
{
    std::string out;
    for (const char* p = path; *p; ++p) {
        char c = *p == '\\' ? '/' : *p;
        if (c == '/' && !out.empty() && out.back() == '/')
            continue;
        out += c;
    }
    while (out.compare(0, 2, "./") == 0)
        out.erase(0, 2);
    return out;
}

bool Exists(const std::string& path)
{
    FileInfo info;
    return GetInfo(path.c_str(), &info) == 0;
}

// The name in `folder` that is `name` in some other case; "" if none.
std::string FindName(const std::string& folder, const std::string& name)
{
    std::string found;
    DIR* dir = opendir(folder.empty() ? "." : folder.c_str());
    if (!dir)
        return found;
    while (struct dirent* entry = readdir(dir)) {
        if (strcasecmp(entry->d_name, name.c_str()) == 0) {
            found = entry->d_name;
            break;
        }
    }
    closedir(dir);
    return found;
}

// `path` below `root` as it is spelled there. What does not exist keeps
// the spelling asked for; *exists tells.
std::string Resolve(const std::string& root, const std::string& path, bool* exists)
{
    std::string full = root + path;
    *exists = Exists(full);
    if (*exists)
        return full;
    std::string at = path[0] == '/' ? "/" : root;
    size_t from = path[0] == '/' ? 1 : 0;
    while (from < path.size()) {
        size_t slash = path.find('/', from);
        std::string part = path.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
        if (!Exists(at + part)) {
            std::string other = FindName(at, part);
            if (other.empty())
                return at + path.substr(from);
            part = other;
        }
        at += part;
        if (slash == std::string::npos)
            break;
        at += '/';
        from = slash + 1;
    }
    *exists = true;
    return at;
}

std::string ReadPath(const char* path)
{
    std::string clean = Clean(path);
    bool exists = false;
    if (clean[0] == '/')
        return Resolve("", clean, &exists);
    std::string written = Resolve(WriteFolder(), clean, &exists);
    if (exists || strcmp(WriteFolder(), GameFolder()) == 0)
        return written;
    return Resolve(GameFolder(), clean, &exists);
}

std::string WritePath(const char* path)
{
    std::string clean = Clean(path);
    bool exists = false;
    return Resolve(clean[0] == '/' ? "" : WriteFolder(), clean, &exists);
}

void MakeFolders(const std::string& file)
{
    for (size_t slash = file.find('/', 1); slash != std::string::npos; slash = file.find('/', slash + 1))
        mkdir(file.substr(0, slash).c_str(), 0777);
}

uint32_t ReadAll(int fd, void* dst, uint32_t size)
{
    uint32_t done = 0;
    while (done < size) {
        ssize_t n = read(fd, (char*)dst + done, size - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        done += (uint32_t)n;
    }
    return done;
}

int Native(FileStream* stream)
{
    return (int)(intptr_t)stream - 1;   // a descriptor can be 0
}

} // namespace

// ---- Streams: a stream is the descriptor plus one ----

#if defined(SMB_CONSOLE)
// A console that is switched off loses what the system has not put on the
// disk yet, such as the end of the log.
static CriticalSection  g_writtenLock;
static std::vector<int> g_written;   // descriptors

// Lines of the log that are still to be written, in order.
struct LaterText
{
    int         fd;
    std::string text;
};
static CriticalSection        g_writingLock;   // taken before g_writtenLock
static std::vector<LaterText> g_later;         // under g_writtenLock
static std::vector<int>       g_laterFiles;    // the same: the files that had any

void Stream_WriteLater(FileStream* stream, const char* text, uint32_t size)
{
    ScopedLock lock(g_writtenLock);
    if (g_later.empty() || g_later.back().fd != Native(stream))
        g_later.push_back({ Native(stream), std::string() });
    g_later.back().text.append(text, size);
    if (std::find(g_laterFiles.begin(), g_laterFiles.end(), Native(stream)) == g_laterFiles.end())
        g_laterFiles.push_back(Native(stream));
}

// Whole files that are still to be written.
struct LaterFile
{
    std::string path, data;
};
static CriticalSection        g_replacingLock;   // while they are written
static CriticalSection        g_replaceLock;     // for the list, never for long
static std::vector<LaterFile> g_replace;

void File_ReplaceLater(const char* path, const void* data, uint32_t size)
{
    ScopedLock lock(g_replaceLock);
    for (LaterFile& file : g_replace) {
        if (file.path == path) {   // only the newest counts
            file.data.assign((const char*)data, size);
            return;
        }
    }
    g_replace.push_back({ path, std::string((const char*)data, size) });
}

static void ReplaceFiles()
{
    ScopedLock replacing(g_replacingLock);
    std::vector<LaterFile> files;
    {
        ScopedLock lock(g_replaceLock);
        files.swap(g_replace);
    }
    for (const LaterFile& f : files) {
        const std::string temp = f.path + ".tmp";
        FileStream* file = Stream_Open(temp.c_str(), FILE_OPEN_CREATE, nullptr, nullptr);
        if (!file)
            continue;
        const bool good = Stream_Write(file, f.data.data(), (uint32_t)f.data.size()) == f.data.size();
        Stream_Close(file);   // it is on the disk after this
        if (good)
            File_Replace(temp.c_str(), f.path.c_str());
        else
            File_Delete(temp.c_str());
    }
}

void Files_WriteLines()
{
    ScopedLock writing(g_writingLock);
    std::vector<LaterText> later;
    {
        ScopedLock lock(g_writtenLock);
        later.swap(g_later);
    }
    for (LaterText& t : later) {
        Stream_Write((FileStream*)(intptr_t)(t.fd + 1), t.text.data(), (uint32_t)t.text.size());
        for (size_t from = 0, end; from < t.text.size(); from = end + 1) {
            end = std::min(t.text.find('\n', from), t.text.size());
            Debug_Print((t.text.substr(from, end - from) + "\n").c_str());
        }
    }
}

void Files_CrashLines()
{
    for (const LaterText& t : g_later)
        if (write(t.fd, t.text.data(), t.text.size()) > 0)
            fsync(t.fd);
}

void Files_Settle()
{
    Files_WriteLines();
    ReplaceFiles();
    std::vector<int> written;
    {
        ScopedLock lock(g_writtenLock);
        written.swap(g_written);
    }
    // Not under the lock: the game may write meanwhile. (One that was closed
    // since is on the disk already.)
    for (int fd : written)
        fsync(fd);
}
#endif

FileStream* Stream_Open(const char* path, FileOpenMode mode, int* error, bool* busy)
{
    int fd;
    if (mode == FILE_OPEN_READ) {
        fd = open(ReadPath(path).c_str(), O_RDONLY | O_BINARY);
    } else {
        std::string full = WritePath(path);
        if (mode == FILE_OPEN_CREATE && WriteFolder()[0])
            MakeFolders(full);
        fd = open(full.c_str(), O_RDWR | O_BINARY | (mode == FILE_OPEN_CREATE ? O_CREAT | O_TRUNC : 0), 0666);
    }
    if (fd >= 0)
        return (FileStream*)(intptr_t)(fd + 1);
    if (error)
        *error = errno;
    if (busy)
        *busy = errno == EMFILE || errno == EINTR;
    return nullptr;
}

void Stream_Close(FileStream* stream)
{
    if (!stream)
        return;
#if defined(SMB_CONSOLE)
    bool lines = false;
    {
        ScopedLock lock(g_writtenLock);
        const auto file = std::find(g_laterFiles.begin(), g_laterFiles.end(), Native(stream));
        lines = file != g_laterFiles.end();
        if (lines)
            g_laterFiles.erase(file);
    }
    // This also waits for lines another thread is just writing.
    if (lines)
        Files_WriteLines();
    bool written = false;
    {
        ScopedLock lock(g_writtenLock);
        const auto at = std::find(g_written.begin(), g_written.end(), Native(stream));
        written = at != g_written.end();
        if (written)
            g_written.erase(at);
    }
    // Not under the lock: another thread may want to write a line meanwhile.
    if (written)
        fsync(Native(stream));
#endif
    close(Native(stream));
}

uint32_t Stream_Size(FileStream* stream)
{
    FileInfo info;
    return GetInfo(Native(stream), &info) == 0 ? (uint32_t)info.st_size : 0;
}

uint32_t Stream_Read(FileStream* stream, void* dst, uint32_t size) { return ReadAll(Native(stream), dst, size); }

uint32_t Stream_Write(FileStream* stream, const void* src, uint32_t size)
{
    uint32_t done = 0;
    while (done < size) {
        ssize_t n = write(Native(stream), (const char*)src + done, size - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        done += (uint32_t)n;
    }
#if defined(SMB_CONSOLE)
    ScopedLock lock(g_writtenLock);
    if (std::find(g_written.begin(), g_written.end(), Native(stream)) == g_written.end())
        g_written.push_back(Native(stream));
#endif
    return done;
}

void Stream_Seek(FileStream* stream, uint32_t position) { lseek(Native(stream), (off_t)position, SEEK_SET); }
uint32_t Stream_Tell(FileStream* stream) { return (uint32_t)lseek(Native(stream), 0, SEEK_CUR); }

// ---- Read-only files ----

struct ReadFile
{
    int      fd;
    uint64_t size;
#if defined(SMB_PLATFORM_PS3)
    CriticalSection lock;   // there is no pread
#endif
};

bool File_Exists(const char* path)
{
    FileInfo info;
    return GetInfo(ReadPath(path).c_str(), &info) == 0 && !S_ISDIR(info.st_mode);
}

ReadFile* File_OpenRead(const char* path)
{
    int fd = open(ReadPath(path).c_str(), O_RDONLY | O_BINARY);
    if (fd < 0)
        return nullptr;
    FileInfo info;
    if (GetInfo(fd, &info) != 0 || S_ISDIR(info.st_mode)) {
        close(fd);
        return nullptr;
    }
    ReadFile* file = new ReadFile;
    file->fd = fd;
    file->size = (uint64_t)info.st_size;
    return file;
}

void File_Close(ReadFile* file)
{
    if (!file)
        return;
    close(file->fd);
    delete file;
}

uint64_t File_Size(const ReadFile* file) { return file->size; }

uint32_t File_ReadAt(ReadFile* file, uint64_t offset, void* dst, uint32_t size)
{
#if defined(SMB_PLATFORM_PS3)
    ScopedLock lock(file->lock);
    if (lseek(file->fd, (off_t)offset, SEEK_SET) < 0)
        return 0;
    return ReadAll(file->fd, dst, size);
#else
    uint32_t done = 0;
    while (done < size) {
        ssize_t n = pread(file->fd, (char*)dst + done, size - done, (off_t)(offset + done));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        done += (uint32_t)n;
    }
    return done;
#endif
}

// ---- Files and folders ----

static void ListFolder(const std::string& folder, const char* extension, std::vector<std::string>* names)
{
    DIR* dir = opendir(folder.empty() ? "." : folder.c_str());
    if (!dir)
        return;
    size_t extLen = strlen(extension);
    while (struct dirent* entry = readdir(dir)) {
        size_t len = strlen(entry->d_name);
        if (len <= extLen || strcasecmp(entry->d_name + len - extLen, extension) != 0)
            continue;
        FileInfo info;
        if (GetInfo((folder + "/" + entry->d_name).c_str(), &info) != 0 || S_ISDIR(info.st_mode))
            continue;
        bool known = false;
        for (const std::string& name : *names)
            known = known || strcasecmp(name.c_str(), entry->d_name) == 0;
        if (!known)
            names->push_back(entry->d_name);
    }
    closedir(dir);
}

std::vector<std::string> File_List(const char* folder, const char* extension)
{
    std::vector<std::string> names;
    std::string clean = Clean(folder);
    bool exists = false;
    std::string first = Resolve(clean[0] == '/' ? "" : WriteFolder(), clean, &exists);
    ListFolder(first, extension, &names);
    if (clean[0] != '/' && strcmp(WriteFolder(), GameFolder()) != 0)
        ListFolder(Resolve(GameFolder(), clean, &exists), extension, &names);
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return strcasecmp(a.c_str(), b.c_str()) < 0;
    });
    return names;
}

bool File_CanRead(const char* path)
{
    ReadFile* file = File_OpenRead(path);
    File_Close(file);
    return file != nullptr;
}

bool File_Delete(const char* path) { return unlink(WritePath(path).c_str()) == 0; }

bool File_Replace(const char* from, const char* to)
{
    std::string source = WritePath(from), target = WritePath(to);
#if defined(SMB_PLATFORM_PS3)
    unlink(target.c_str());   // rename does not replace there
#endif
    return rename(source.c_str(), target.c_str()) == 0;
}

bool File_Time(const char* path, FileTime* out)
{
    FileInfo info;
    if (GetInfo(ReadPath(path).c_str(), &info) != 0)
        return false;
    struct tm utc;
    time_t when = ModifiedTime(info);
    if (!gmtime_r(&when, &utc))
        return false;
    out->year = utc.tm_year + 1900;
    out->month = utc.tm_mon + 1;
    out->day = utc.tm_mday;
    out->hour = utc.tm_hour;
    out->minute = utc.tm_min;
    out->second = utc.tm_sec;
    return true;
}

void File_MakeFolder(const char* folder)
{
    std::string full = WritePath(folder);
    if (WriteFolder()[0])
        MakeFolders(full);
    mkdir(full.c_str(), 0777);
}

bool File_CanWrite(const char* path)
{
    int fd = open(WritePath(path).c_str(), O_RDWR | O_CREAT, 0666);
    if (fd < 0)
        return false;
    close(fd);
    return true;
}

} // namespace Platform
