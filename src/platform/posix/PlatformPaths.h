// Where a system without a "folder of the exe" keeps the game's files (see
// PlatformFile_Posix.cpp). Each platform's own source has these.
#pragma once

namespace Platform {

// Where the game's data is, and where it can write: "" for the working
// directory, else ending in '/'.
const char* GameFolder();
const char* WriteFolder();

} // namespace Platform
