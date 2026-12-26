// Platform files: read-only access to files that stay open, and folder
// listings. Used by the custom archives (engine/OverridePackages); the
// original's own file code is still in engine/Win32/File.cpp. Only a
// Windows backend exists (win32/PlatformFile_Win32.cpp).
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

// Makes `folder` if there is none.
void File_MakeFolder(const char* folder);
// Whether a file can be written at `path`; makes an empty one if there is
// none, and leaves one that exists as it is.
bool File_CanWrite(const char* path);

} // namespace Platform
