// gamedata.dat archive reader (same format on PC and Xbox 360).
// Layout taken from the SMB unpacker (smb_unpck, Alin Baciu) and checked
// against the 360 gamedata.dat (1555 files, all identical to the loose
// files):
//
//   u32 dirCount
//   dirCount  x { s32 index; s32 firstFile; }
//   u32 fileCount
//   fileCount x { u32 offset; u32 size; u32 dir; }   absolute offsets
//   u32 dirNamesSize, fileNamesSize
//   char dirNames[dirNamesSize]     NUL-separated ("audio", "xbox/Menus", ...)
//   char fileNames[fileNamesSize]   NUL-separated full paths ("Levels/1-1.smbl")
//   file data
//
// Lookups are case-insensitive (the 360 file system is) and accept '\'.
// Only the table is held in memory; file data is read on demand.
#pragma once

#include "Vfs.h"
#include <stdio.h>
#include <map>

namespace smb {

class DatArchive : public IArchive
{
public:
    DatArchive();
    ~DatArchive();

    bool open(const std::string& path, std::string* error = NULL);
    void close();

    bool exists(const std::string& path) const;
    bool read(const std::string& path, std::vector<u8>& out) const;
    void list(const std::string& dir, const std::string& ext, std::vector<std::string>& names) const;

    struct Entry
    {
        std::string name;   // as stored
        u32 offset, size, dir;
    };
    const std::vector<Entry>& entries() const { return m_entries; }
    const std::vector<std::string>& dirs() const { return m_dirs; }

private:
    static std::string key(const std::string& path);
    const Entry* find(const std::string& path) const;

    FILE* m_file;
    std::vector<Entry> m_entries;
    std::vector<std::string> m_dirs;
    std::map<std::string, size_t> m_index;   // key(path) -> entry
};

} // namespace smb
