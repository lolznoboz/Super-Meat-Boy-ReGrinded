// Platform files: streams with a position (the engine's File, in
// engine/Win32/File.cpp), read-only files that several threads read at once
// (the custom archives, engine/OverridePackages) and folders.
//
// Paths are the game's: relative to its folder, with '/' or '\\', in any
// case. A backend for a system whose files are case-sensitive finds them
// whatever their case, and one whose game folder is read-only keeps
// UserData/ elsewhere.
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace Platform {

struct ReadFile;   // an open file

// True if there is a file (not a folder) at `path`, readable or not.
bool      File_Exists(const char* path);
// Opens a file for reading; nullptr if that fails. Other programs may
// still read it.
ReadFile* File_OpenRead(const char* path);
void      File_Close(ReadFile* file);
uint64_t  File_Size(const ReadFile* file);
// Reads `size` bytes at `offset`; returns the number read. Keeps no file
// position, so several threads can read the same file at once.
uint32_t  File_ReadAt(ReadFile* file, uint64_t offset, void* dst, uint32_t size);

// The names (without the folder) of the files in `folder` that end in
// `extension` (".dat", in any case), in alphabetical order, ignoring case.
// Empty if there is no such folder.
std::vector<std::string> File_List(const char* folder, const char* extension);

// ---- Streams ----

struct FileStream;   // an open file with a position

enum FileOpenMode
{
    FILE_OPEN_READ = 0,     // the file must exist
    FILE_OPEN_CREATE,       // read and write; made anew, emptied if it exists
    FILE_OPEN_READWRITE,    // read and write; the file must exist
};

// Null if that fails, with the system's error code in *error and in *busy
// whether trying again may help (someone else has the file open).
FileStream* Stream_Open(const char* path, FileOpenMode mode, int* error, bool* busy);
void        Stream_Close(FileStream* stream);
uint32_t    Stream_Size(FileStream* stream);
// Both return the number of bytes read or written.
uint32_t    Stream_Read(FileStream* stream, void* dst, uint32_t size);
uint32_t    Stream_Write(FileStream* stream, const void* src, uint32_t size);
#if defined(SMB_CONSOLE)
// For the log: kept in memory until the thread that settles the files writes
// it. A console's disk can take longer than a frame.
void        Stream_WriteLater(FileStream* stream, const char* text, uint32_t size);
void        Files_WriteLines();   // writes what was kept
void        Files_Settle();       // and has the system put it on the disk
void        Files_CrashLines();   // the same after a crash, without any lock
// Writes a whole file beside the old one and puts it in its place when it is on
// the disk. The same thread does it, so the game doesn't wait.
void        File_ReplaceLater(const char* path, const void* data, uint32_t size);
#endif
void        Stream_Seek(FileStream* stream, uint32_t position);
uint32_t    Stream_Tell(FileStream* stream);

// ---- Files and folders ----

// True if the file at `path` can be opened for reading.
bool File_CanRead(const char* path);
bool File_Delete(const char* path);
// Puts `from` in the place of `to`, whether or not there is one.
bool File_Replace(const char* from, const char* to);

// When a file was last written (UTC).
struct FileTime
{
    int year = 0, month = 0, day = 0;
    int hour = 0, minute = 0, second = 0;
};
bool File_Time(const char* path, FileTime* time);

// Makes `folder` if there is none.
void File_MakeFolder(const char* folder);
// Whether a file can be written at `path`; makes an empty one if there is
// none, and leaves one that exists as it is.
bool File_CanWrite(const char* path);

} // namespace Platform
