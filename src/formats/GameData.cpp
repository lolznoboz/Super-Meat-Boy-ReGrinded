#include "GameData.h"
#include "../core/Vfs.h"

namespace smb {

bool loadChapter(const std::vector<u8>& data, const std::string& fileName, Chapter& out, std::string* error)
{
    out = Chapter();
    out.fileName = fileName;
    TextConfig cfg;
    if (!cfg.parse(data)) { if (error) *error = cfg.error(); return false; }
    bool haveHeader = false;
    for (size_t i = 0; i < cfg.blocks().size(); ++i) {
        const ConfigBlock& b = cfg.blocks()[i];
        std::string n = toLower(b.name);
        if (n == "chapter" && !haveHeader) {
            out.header = b;
            haveHeader = true;
        } else if (b.has("file")) {
            ChapterLevel L;
            L.kind = b.name;
            L.file = b.str("file");
            L.name = b.str("name");
            L.par = b.f("par", 0.0f);
            L.id = b.i("id", -1);
            out.levels.push_back(L);
        } else {
            out.otherBlocks.push_back(b);
        }
    }
    if (!haveHeader) { if (error) *error = "no chapter block"; return false; }
    return true;
}

const PaletteEntry* Palette::find(const char* section) const
{
    for (size_t i = 0; i < entries.size(); ++i)
        if (toLower(entries[i].section) == toLower(section)) return &entries[i];
    return NULL;
}

bool loadPalette(const std::vector<u8>& data, const std::string& fileName, Palette& out, std::string* error)
{
    out = Palette();
    out.fileName = fileName;
    TextConfig cfg;
    if (!cfg.parse(data)) { if (error) *error = cfg.error(); return false; }
    for (size_t i = 0; i < cfg.blocks().size(); ++i) {
        const ConfigBlock& b = cfg.blocks()[i];
        PaletteEntry e;
        e.section = b.name;
        e.texturePackage = b.str("texturepackage");
        e.packageIndex = b.i("packageindex", 0);
        e.textureIndex = b.str("textureindex");
        e.animationPackage = b.str("animationpackage");
        e.raw = b;
        out.entries.push_back(e);
    }
    return true;
}

bool loadCharMenu(const std::vector<u8>& data, std::vector<CharMenuEntry>& out, std::string* error)
{
    out.clear();
    TextConfig cfg;
    if (!cfg.parse(data)) { if (error) *error = cfg.error(); return false; }
    std::vector<const ConfigBlock*> chars = cfg.findAll("char");
    for (size_t i = 0; i < chars.size(); ++i) {
        CharMenuEntry c;
        c.name = chars[i]->str("name");
        c.pros = chars[i]->str("pros");
        c.cons = chars[i]->str("cons");
        c.idx = chars[i]->i("idx", -1);
        out.push_back(c);
    }
    return !out.empty();
}

} // namespace smb
