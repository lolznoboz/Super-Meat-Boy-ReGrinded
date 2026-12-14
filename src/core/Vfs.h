// Virtual file system.
//
// The game reads gamedata.dat and gameaudio.dat and looks up art under a
// platform folder ("pc/..."). This VFS keeps the same layout:
//   - loose-file roots, searched first (so a loose file overrides the
//     archive: handy for converted audio and modded data)
//   - archives (gamedata.dat via DatArchive), searched after
//   - a platform art folder: "pc", "pc_med" or "pc_low" on PC (the
//     graphics quality setting picks one)
#pragma once

#include "Types.h"
#include <string>
#include <vector>

namespace smb {

class IArchive
{
public:
    virtual ~IArchive() {}
    virtual bool exists(const std::string& path) const = 0;
    virtual bool read(const std::string& path, std::vector<u8>& out) const = 0;
    // Appends file names (not paths) directly inside `dir` with extension `ext`.
    virtual void list(const std::string& dir, const std::string& ext, std::vector<std::string>& names) const = 0;
};

class Vfs
{
public:
    Vfs();
    ~Vfs();

    // Add a loose-file root, e.g. "/dev_hdd0/game/SMBP00001/USRDIR/gamedata".
    void addRoot(const std::string& dir);
    // Takes ownership.
    void addArchive(IArchive* archive);

    // Art folders tried for platform-relative lookups (default: "pc").
    void setPlatformDirs(const std::vector<std::string>& dirs) { m_platformDirs = dirs; }
    const std::vector<std::string>& platformDirs() const { return m_platformDirs; }

    // Paths are relative, '/' separated, case as on disk.
    bool exists(const std::string& path) const;
    bool read(const std::string& path, std::vector<u8>& out) const;
    // Tries "<platformDir>/<path>" for each platform dir, then "<path>".
    bool readPlatform(const std::string& path, std::vector<u8>& out, std::string* resolved = NULL) const;
    std::string resolvePlatform(const std::string& path) const;

    // Lists file names (not paths) in a directory with the given extension
    // (".smbl"; empty = all), merged across loose roots and archives.
    std::vector<std::string> list(const std::string& dir, const std::string& ext) const;

    static bool readFile(const std::string& fullPath, std::vector<u8>& out);

private:
    std::vector<std::string> m_roots;
    std::vector<IArchive*>   m_archives;
    std::vector<std::string> m_platformDirs;
};

std::string pathJoin(const std::string& a, const std::string& b);
std::string pathExt(const std::string& p);       // ".smbl" (lower-case)
std::string pathStem(const std::string& p);      // "1-1" for "Levels/1-1.smbl"
std::string toLower(const std::string& s);

} // namespace smb
