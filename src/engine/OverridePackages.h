// Custom archives (not in the original): every .dat in the mods folder next
// to the game. A file in one of them is used in the place of the file of
// the same path in gamedata.dat / gameaudio.dat, and may also be a new
// file. The game's own archives are never written.
//
// - Same format as gamedata.dat (see FilePackage.h). Sounds and other files
//   can share one archive.
// - Archives are taken in alphabetical order; a later one wins over an
//   earlier one.
// - Only the file table is kept in memory: the originals already fill about
//   490 MB of a 32-bit process.
// - An archive that can't be read is logged and left out.
// - Paths under UserData/ are left out, so an archive can't stand in for
//   the save, the settings or the replays.
//
// Without a mods folder, or with an empty one, nothing is logged and every
// file is found exactly as before.
#pragma once

#include <stdint.h>
#include <string>
#include <unordered_map>

namespace Platform { struct ReadFile; }

struct OverrideFile
{
    Platform::ReadFile* archive;
    uint32_t            offset;
    uint32_t            size;
};

// Opens the archives in `folder`. Called once, right after the game's own
// archives are opened and before any other thread loads files.
void OverridePackages_Load(const char* folder);

// The files of an open archive by OverridePackages_PathKey, added to `files`.
// Returns nullptr, or what is wrong with the archive.
const char* OverridePackages_ReadTable(Platform::ReadFile* file, std::unordered_map<std::string, OverrideFile>& files);
// Lower case, single '/' between the parts, no leading "/" or "./".
std::string OverridePackages_PathKey(const char* path);

// The file that replaces `path` (any case, '/' or '\'), or nullptr.
const OverrideFile* OverridePackages_Find(const char* path);
