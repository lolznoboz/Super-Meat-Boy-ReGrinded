// Game-side data built from the text configs:
//   Levels/*.chapter         -> Chapter (world: music, transitions, level list)
//   pc/LevelPalettes/*.lp    -> Palette (tile/background/animation packages)
//   CharProps/charmenu.cfg   -> character select entries
#pragma once

#include "../core/TextConfig.h"
#include <string>
#include <vector>

namespace smb {

class Vfs;

struct ChapterLevel
{
    std::string kind;    // block name: "normlevel", "warplevel", "bosslevel", ...
    std::string file;    // level file stem, e.g. "1-1" -> Levels/1-1.smbl
    std::string name;    // display name (or locdb key)
    float par;           // A+ par time in seconds
    int id;
};

struct Chapter
{
    std::string fileName;          // "Forest.chapter"
    ConfigBlock header;            // all "chapter" keys (music, intro, ...)
    std::vector<ChapterLevel> levels;
    std::vector<ConfigBlock> otherBlocks;  // blocks we don't model yet

    std::string name() const { return header.str("name"); }
};

struct PaletteEntry
{
    std::string section;           // "tiles", "background", "obstacles", ...
    std::string texturePackage;    // .tp
    int packageIndex;
    std::string textureIndex;      // .itx
    std::string animationPackage;  // .am
    ConfigBlock raw;
};

struct Palette
{
    std::string fileName;
    std::vector<PaletteEntry> entries;
    const PaletteEntry* find(const char* section) const;
};

struct CharMenuEntry
{
    std::string name, pros, cons;
    int idx;
};

bool loadChapter(const std::vector<u8>& data, const std::string& fileName, Chapter& out, std::string* error = NULL);
bool loadPalette(const std::vector<u8>& data, const std::string& fileName, Palette& out, std::string* error = NULL);
bool loadCharMenu(const std::vector<u8>& data, std::vector<CharMenuEntry>& out, std::string* error = NULL);

} // namespace smb
