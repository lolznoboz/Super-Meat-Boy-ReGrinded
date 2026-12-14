// smbcheck: runs every loader over every file in the PC game's archives
// (gamedata.dat, gameaudio.dat) plus resources/ and locdb.txt, and reports
// what parses. Run it after changing a loader.
//
//   smbcheck "<Super Meat Boy folder>" [-v]
//
// The folder is the one that holds SuperMeatBoy.exe and gamedata.dat.
#include "../src/core/Vfs.h"
#include "../src/core/DatArchive.h"
#include "../src/core/TextConfig.h"
#include "../src/formats/Level.h"
#include "../src/formats/TexturePackage.h"
#include "../src/formats/CharProps.h"
#include "../src/formats/AnimPackage.h"
#include "../src/formats/BMFont.h"
#include "../src/formats/LocDb.h"
#include "../src/formats/XmaWav.h"
#include "../src/formats/GameData.h"

#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

#include <windows.h>

using namespace smb;

static void walk(const std::string& dir, std::vector<std::string>& out)
{
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::string n = fd.cFileName;
        if (n == "." || n == "..") continue;
        std::string p = dir + "\\" + n;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) walk(p, out);
        else out.push_back(p);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

struct Stat { int ok, fail; std::vector<std::string> failures; Stat() : ok(0), fail(0) {} };

// A file to check: a loose path (archive NULL) or an archive entry.
struct Item { std::string label; const DatArchive* archive; std::string name; };

int main(int argc, char** argv)
{
    if (argc < 2) {
        printf("usage: smbcheck <Super Meat Boy folder> [-v]\n");
        return 2;
    }
    std::string root = argv[1];
    bool verbose = false;
    for (int a = 2; a < argc; ++a)
        if (strcmp(argv[a], "-v") == 0) verbose = true;

    std::vector<Item> items;
    DatArchive gamedata, gameaudio;
    const char* datNames[2] = { "gamedata.dat", "gameaudio.dat" };
    DatArchive* dats[2] = { &gamedata, &gameaudio };
    for (int d = 0; d < 2; ++d) {
        std::string err;
        if (!dats[d]->open(pathJoin(root, datNames[d]), &err)) {
            printf("%s: %s\n", datNames[d], err.c_str());
            return 1;
        }
        printf("%s: %u files in %u folders\n", datNames[d],
               (unsigned)dats[d]->entries().size(), (unsigned)dats[d]->dirs().size());
        for (size_t i = 0; i < dats[d]->entries().size(); ++i) {
            Item it = { std::string(datNames[d]) + ":" + dats[d]->entries()[i].name, dats[d],
                        dats[d]->entries()[i].name };
            items.push_back(it);
        }
    }
    {
        std::vector<std::string> files;
        walk(pathJoin(root, "resources"), files);
        files.push_back(pathJoin(root, "locdb.txt"));
        for (size_t i = 0; i < files.size(); ++i) { Item it = { files[i], NULL, files[i] }; items.push_back(it); }
    }

    std::map<std::string, Stat> stats;
    std::map<std::string, int> otherExts;
    std::map<u32, int> wavFormats;
    int levelsDecodedTrailer = 0, levelsTotal = 0;
    u32 amDecoded = 0, amLegacy = 0, amMissing = 0, amAnims = 0, amKeys = 0;
    std::vector<std::string> legacyNames;

    for (size_t i = 0; i < items.size(); ++i) {
        const std::string& f = items[i].label;
        std::string ext = pathExt(f);
        std::vector<u8> buf;
        if (items[i].archive) {
            if (!items[i].archive->read(items[i].name, buf)) { printf("archive read failed: %s\n", f.c_str()); continue; }
        } else if (!Vfs::readFile(f, buf)) {
            continue;
        }
        std::string err;
        bool handled = true, ok = false;

        if (ext == ".smbl") {
            Level lv;
            ok = loadLevel(buf, lv, &err);
            if (ok) {
                ++levelsTotal;
                if (lv.smbDecoded) ++levelsDecodedTrailer;
                if (verbose)
                    printf("%s: v%u %ux%u objs=%u lights=%u start=(%.1f,%.1f) smb=%uB\n", f.c_str(),
                           lv.version, lv.width, lv.height, (unsigned)lv.objects.size(),
                           (unsigned)lv.lights.size(), lv.startPos[0], lv.startPos[1],
                           (unsigned)lv.smbData.size());
            }
        } else if (ext == ".tp") {
            TexturePackage tp;
            ok = loadTexturePackage(buf, tp, &err);
            if (ok) for (size_t t = 0; t < tp.entries.size(); ++t)
                if (tp.entries[t].width == 0) { ok = false; err = "entry is not a PNG"; }
        } else if (ext == ".itx") {
            std::vector<AtlasRect> rects;
            ok = loadTextureAtlas(buf, rects, &err);
        } else if (ext == ".props") {
            CharProps p;
            ok = loadCharProps(buf, p, &err);
        } else if (ext == ".am") {
            AnimPackage a;
            ok = loadAnimPackage(buf, a, &err);
            if (ok) {
                if (!a.bodyDecoded) { ++amLegacy; legacyNames.push_back(f); }
                else {
                    ++amDecoded;
                    amMissing += a.missingElements;
                    for (size_t k = 0; k < a.anims.size(); ++k) {
                        ++amAnims;
                        for (size_t l = 0; l < a.anims[k].layers.size(); ++l)
                            amKeys += (u32)a.anims[k].layers[l].keys.size();
                    }
                }
            }
        } else if (ext == ".fnt") {
            BMFont fnt;
            ok = loadBMFont(buf, fnt, &err);
        } else if (ext == ".chapter") {
            Chapter ch;
            ok = loadChapter(buf, pathStem(f), ch, &err);
            if (ok && verbose) printf("%s: \"%s\" %u levels\n", f.c_str(), ch.name().c_str(), (unsigned)ch.levels.size());
        } else if (ext == ".lp") {
            Palette p;
            ok = loadPalette(buf, pathStem(f), p, &err);
        } else if (ext == ".cfg") {
            std::vector<CharMenuEntry> c;
            ok = loadCharMenu(buf, c, &err);
        } else if (ext == ".wav") {
            WavInfo w;
            ok = readWavInfo(buf, w, &err);
            if (ok) ++wavFormats[((u32)w.formatTag << 16) | w.channels];
        } else if (ext == ".txt" && pathStem(f) == "locdb") {
            LocDb loc;
            ok = loc.load(buf, &err);
            if (ok) printf("locdb: %u strings, %u languages\n", (unsigned)loc.size(), (unsigned)loc.languages().size());
        } else {
            handled = false;
            ++otherExts[ext];
        }
        if (!handled) continue;
        Stat& s = stats[ext];
        if (ok) ++s.ok;
        else { ++s.fail; s.failures.push_back(f + ": " + err); }
    }

    printf("\n%-10s %6s %6s\n", "type", "ok", "fail");
    int totalFail = 0;
    for (std::map<std::string, Stat>::iterator it = stats.begin(); it != stats.end(); ++it) {
        printf("%-10s %6d %6d\n", it->first.c_str(), it->second.ok, it->second.fail);
        totalFail += it->second.fail;
    }
    printf("\nnot checked:");
    for (std::map<std::string, int>::iterator it = otherExts.begin(); it != otherExts.end(); ++it)
        printf(" %s x%d", it->first.c_str(), it->second);
    printf("\nlevels with decoded SMB trailer: %d / %d\n", levelsDecodedTrailer, levelsTotal);
    printf("animation packages fully decoded: %u (%u anims, %u keys, %u missing elements);"
           " legacy header-only: %u\n", amDecoded, amAnims, amKeys, amMissing, amLegacy);
    printf("wav formats:");
    for (std::map<u32, int>::iterator it = wavFormats.begin(); it != wavFormats.end(); ++it)
        printf(" tag 0x%04x/%uch x%d", it->first >> 16, it->first & 0xFFFF, it->second);
    printf("\n");
    if (verbose)
        for (size_t i = 0; i < legacyNames.size(); ++i) printf("  legacy: %s\n", legacyNames[i].c_str());
    if (totalFail) {
        printf("\nfailures:\n");
        for (std::map<std::string, Stat>::iterator it = stats.begin(); it != stats.end(); ++it)
            for (size_t k = 0; k < it->second.failures.size(); ++k)
                printf("  %s\n", it->second.failures[k].c_str());
    }
    return totalFail ? 1 : 0;
}
