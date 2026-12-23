// Makes, lists and unpacks .dat archives (the gamedata.dat format), for the
// custom archives in the game's mods folder.
//
//   datpack <folder> [out.dat]              packs a folder (default <folder>.dat)
//   datpack list <archive.dat> [text]       lists the files whose path holds text
//   datpack extract <archive.dat> <text> <folder>   unpacks those files
//   datpack extractall <archive.dat> [folder]       unpacks every file
//   datpack <archive.dat>                   the same, so a .dat can be dropped on the exe
//
// Without a folder, extractall makes a new one next to the archive, named
// after it (gamedata, or gamedata_2 if that exists), so edited files are
// never overwritten.
//
// Paths in the archive are relative to the packed folder, so it holds what
// gamedata.dat holds: MyMod/pc/Animations/meatboyanim.am.
#include "core/DatArchive.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static std::string Lower(std::string s)
{
    for (char& c : s)
        c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    return s;
}

static void PutU32(std::vector<unsigned char>& out, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out.push_back((unsigned char)(v >> (8 * i)));
}

struct Item
{
    fs::path    source;
    std::string name, dir;
    uint32_t    size;
};

static int Pack(const fs::path& folder, const fs::path& outPath)
{
    std::vector<Item> items;
    for (const fs::directory_entry& e : fs::recursive_directory_iterator(folder)) {
        if (!e.is_regular_file())
            continue;
        Item item;
        item.source = e.path();
        item.name = fs::relative(e.path(), folder).generic_string();
        size_t slash = item.name.rfind('/');
        if (slash == std::string::npos) {
            printf("skipped %s: files must be in a folder, as in gamedata.dat\n", item.name.c_str());
            continue;
        }
        if (e.file_size() == 0 || e.file_size() > 0x7fffffff) {
            printf("skipped %s: empty or too big\n", item.name.c_str());
            continue;
        }
        item.dir = item.name.substr(0, slash);
        item.size = (uint32_t)e.file_size();
        items.push_back(item);
    }
    if (items.empty()) {
        printf("no files to pack in %s\n", folder.string().c_str());
        return 1;
    }
    // Files of one folder together, as the game's archives have them.
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        std::string da = Lower(a.dir), db = Lower(b.dir);
        return da != db ? da < db : Lower(a.name) < Lower(b.name);
    });

    std::vector<unsigned char> dirTable, fileTable;
    std::string dirNames, fileNames;
    uint32_t dirCount = 0;
    std::vector<uint32_t> dirOf;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i == 0 || Lower(items[i].dir) != Lower(items[i - 1].dir)) {
            PutU32(dirTable, dirCount++);
            PutU32(dirTable, (uint32_t)i);
            dirNames += items[i].dir;
            dirNames += '\0';
        }
        dirOf.push_back(dirCount - 1);
        fileNames += items[i].name;
        fileNames += '\0';
    }
    uint64_t offset = 4 + dirTable.size() + 4 + items.size() * 12 + 8 + dirNames.size() + fileNames.size();
    for (size_t i = 0; i < items.size(); ++i) {
        PutU32(fileTable, (uint32_t)offset);
        PutU32(fileTable, items[i].size);
        PutU32(fileTable, dirOf[i]);
        offset += items[i].size;
    }
    if (offset > 0x7fffffff) {
        printf("too much for one archive (2 GB at most)\n");
        return 1;
    }
    std::vector<unsigned char> head;
    PutU32(head, dirCount);
    head.insert(head.end(), dirTable.begin(), dirTable.end());
    PutU32(head, (uint32_t)items.size());
    head.insert(head.end(), fileTable.begin(), fileTable.end());
    PutU32(head, (uint32_t)dirNames.size());
    PutU32(head, (uint32_t)fileNames.size());
    head.insert(head.end(), dirNames.begin(), dirNames.end());
    head.insert(head.end(), fileNames.begin(), fileNames.end());

    // Written next to the target first, so a failure leaves an old archive alone.
    fs::path temp = outPath;
    temp += ".saving";
    FILE* out = _wfopen(temp.c_str(), L"wb");
    if (!out) {
        printf("can't write %s\n", temp.string().c_str());
        return 1;
    }
    bool ok = fwrite(head.data(), 1, head.size(), out) == head.size();
    std::vector<unsigned char> data;
    for (const Item& item : items) {
        data.resize(item.size);
        FILE* in = _wfopen(item.source.c_str(), L"rb");
        if (!in || fread(data.data(), 1, item.size, in) != item.size) {
            printf("can't read %s\n", item.source.string().c_str());
            ok = false;
        }
        if (in)
            fclose(in);
        if (!ok || fwrite(data.data(), 1, item.size, out) != item.size) {
            ok = false;
            break;
        }
    }
    ok = fclose(out) == 0 && ok;
    if (!ok || !MoveFileExW(temp.c_str(), outPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        printf("could not write %s (is the game running with it?)\n", outPath.string().c_str());
        std::error_code ignored;
        fs::remove(temp, ignored);
        return 1;
    }
    for (const Item& item : items)
        printf("  %s\n", item.name.c_str());
    printf("%u files in %s\n", (unsigned)items.size(), outPath.string().c_str());
    return 0;
}

static int ListOrExtract(const char* archive, const char* text, const char* folder)
{
    smb::DatArchive dat;
    std::string error;
    if (!dat.open(archive, &error)) {
        printf("%s\n", error.c_str());
        return 1;
    }
    std::string want = Lower(text);
    unsigned count = 0;
    for (const smb::DatArchive::Entry& e : dat.entries()) {
        std::string name = Lower(e.name);
        if (name.find(want) == std::string::npos)
            continue;
        printf("%10u  %s\n", e.size, e.name.c_str());
        ++count;
        if (!folder)
            continue;
        fs::path rel = fs::path(e.name).lexically_normal();
        if (rel.empty() || rel.has_root_path() || *rel.begin() == "..") {
            printf("  not unpacked: the path leaves the folder\n");
            continue;
        }
        std::vector<u8> data;
        fs::path to = fs::path(folder) / rel;
        std::error_code ec;
        fs::create_directories(to.parent_path(), ec);
        FILE* out = dat.read(e.name, data) ? _wfopen(to.c_str(), L"wb") : nullptr;
        bool ok = out && fwrite(data.data(), 1, data.size(), out) == data.size();
        if (out)
            ok = fclose(out) == 0 && ok;
        if (!ok) {
            printf("can't write %s\n", to.string().c_str());
            return 1;
        }
    }
    printf("%u files\n", count);
    return count ? 0 : 1;
}

static int ExtractAll(const char* archive, const char* folder)
{
    fs::path to;
    if (folder) {
        to = folder;
    } else {
        fs::path base = fs::absolute(archive).lexically_normal();
        base.replace_extension();
        to = base;
        for (int i = 2; fs::exists(to); ++i) {
            to = base;
            to += "_" + std::to_string(i);
        }
    }
    int result = ListOrExtract(archive, "", to.string().c_str());
    if (result == 0)
        printf("unpacked to %s\n", to.string().c_str());
    return result;
}

static int Run(int argc, char** argv)
{
    try {
        if (argc >= 3 && argc <= 4 && !strcmp(argv[1], "list"))
            return ListOrExtract(argv[2], argc > 3 ? argv[3] : "", nullptr);
        if (argc == 5 && !strcmp(argv[1], "extract"))
            return ListOrExtract(argv[2], argv[3], argv[4]);
        if ((argc == 3 || argc == 4) && !strcmp(argv[1], "extractall"))
            return ExtractAll(argv[2], argc == 4 ? argv[3] : nullptr);
        std::error_code ec;
        if (argc == 2 && fs::is_regular_file(argv[1], ec))
            return ExtractAll(argv[1], nullptr);
        if ((argc == 2 || argc == 3) && fs::is_directory(argv[1], ec)) {
            fs::path folder = fs::absolute(argv[1]).lexically_normal();
            if (!folder.has_filename())
                folder = folder.parent_path();   // "MyMod\"
            fs::path out = folder;
            out += ".dat";
            return Pack(folder, argc == 3 ? fs::path(argv[2]) : out);
        }
    } catch (const std::exception& e) {
        printf("%s\n", e.what());
        return 1;
    }
    printf("datpack <folder> [out.dat]\n"
           "datpack list <archive.dat> [text]\n"
           "datpack extract <archive.dat> <text> <folder>\n"
           "datpack extractall <archive.dat> [folder]\n");
    return 1;
}

int main(int argc, char** argv)
{
    int result = Run(argc, argv);
    // Started by a drop or a double click, the window would close at once.
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) == 1) {
        printf("\nPress Enter to close.");
        getchar();
    }
    return result;
}
