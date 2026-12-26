// Custom archives (not in the original): new_gamedata.dat next to the game,
// which holds this version's own art, then every .dat in the mods folder. A file in one of them is used in the place of the file of
// the same path in gamedata.dat / gameaudio.dat, and may also be a new
// file. The game's own archives are never written.
//
// - Same format as gamedata.dat (see FilePackage.h). Sounds and other files
//   can share one archive.
// - Archives are taken in alphabetical order; a later one wins over an
//   earlier one. All of them win over new_gamedata.dat.
// - Only the file table is kept in memory: the originals already fill about
//   490 MB of a 32-bit process.
// - An archive that can't be read is logged and left out.
// - Paths under UserData/ are left out, so an archive can't stand in for
//   the save, the settings or the replays.
//
// The game warns at the start if new_gamedata.dat is missing, then runs with
// the original files (Engine::Engine).
#pragma once

#include <stdint.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace Platform { struct ReadFile; }

struct OverrideFile
{
    Platform::ReadFile* archive;
    uint32_t            offset;
    uint32_t            size;
};

// Opens one archive; its files win over those of archives opened earlier.
// Like OverridePackages_Load, called right after the game's own archives are
// opened and before any other thread loads files.
void OverridePackages_LoadFile(const char* path);
// Opens the archives in `folder`.
void OverridePackages_Load(const char* folder);

// The files of the archive `source` (a whole open file, or an archive kept
// inside another) by OverridePackages_PathKey, added to `files`. Returns
// nullptr, or what is wrong with the archive.
const char* OverridePackages_ReadTable(const OverrideFile& source, std::unordered_map<std::string, OverrideFile>& files);
// Lower case, single '/' between the parts, no leading "/" or "./".
std::string OverridePackages_PathKey(const char* path);

// The file that replaces `path` (any case, '/' or '\'), or nullptr.
const OverrideFile* OverridePackages_Find(const char* path);
// The names, in lower case and without the folder, of the archives' files in
// `folder` that end in `extension` (lower case), in alphabetical order.
std::vector<std::string> OverridePackages_List(const char* folder, const char* extension);
