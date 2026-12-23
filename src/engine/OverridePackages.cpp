// Custom archives. See OverridePackages.h.
#include "OverridePackages.h"
#include "Log.h"
#include "platform/PlatformFile.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::unordered_map<std::string, OverrideFile> s_files;   // by PathKey

// Lower case, single '/' between the parts, no leading "/" or "./".
std::string PathKey(const char* path)
{
    std::string key;
    for (const char* p = path; *p; ++p) {
        char c = *p == '\\' ? '/' : *p;
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c == '/' && (key.empty() || key.back() == '/'))
            continue;
        if (c == '/' && key == ".") {
            key.clear();
            continue;
        }
        key += c;
    }
    return key;
}

uint32_t U32LE(const uint8_t* b)
{
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

// Reads `size` bytes at `pos` and moves `pos` past them; false if the
// archive is too short.
bool ReadBlock(Platform::ReadFile* file, uint64_t& pos, uint64_t size, std::vector<uint8_t>& out)
{
    if (size > Platform::File_Size(file) || pos > Platform::File_Size(file) - size)
        return false;
    out.resize((size_t)size);
    if (size && Platform::File_ReadAt(file, pos, out.data(), (uint32_t)size) != size)
        return false;
    pos += size;
    return true;
}

// Adds the archive's files to `files`. Returns nullptr, or what is wrong
// with the archive.
const char* ReadTable(Platform::ReadFile* file, std::unordered_map<std::string, OverrideFile>& files)
{
    uint64_t pos = 0;
    std::vector<uint8_t> block;

    // The folder table and names only speed up the original's search.
    if (!ReadBlock(file, pos, 4, block))
        return "too short";
    uint64_t dirCount = U32LE(block.data());
    if (!ReadBlock(file, pos, dirCount * 8, block) || !ReadBlock(file, pos, 4, block))
        return "bad folder table";
    uint64_t fileCount = U32LE(block.data());
    std::vector<uint8_t> table;
    if (!ReadBlock(file, pos, fileCount * 12, table) || !ReadBlock(file, pos, 8, block))
        return "bad file table";
    uint64_t dirNamesSize = U32LE(block.data());
    uint64_t fileNamesSize = U32LE(block.data() + 4);
    std::vector<uint8_t> names;
    if (!ReadBlock(file, pos, dirNamesSize, names) || !ReadBlock(file, pos, fileNamesSize, names))
        return "bad name table";

    size_t name = 0;
    for (size_t i = 0; i < (size_t)fileCount; ++i) {
        size_t end = name;
        while (end < names.size() && names[end])
            ++end;
        if (end >= names.size())
            return "missing file names";
        OverrideFile entry;
        entry.archive = file;
        entry.offset = U32LE(&table[i * 12]);
        entry.size = U32LE(&table[i * 12 + 4]);
        if ((uint64_t)entry.offset + entry.size > Platform::File_Size(file))
            return "a file reaches past the end of the archive";
        std::string key = PathKey((const char*)&names[name]);
        name = end + 1;
        // Empty files count as missing in the game's own archives too.
        if (entry.size != 0 && key.compare(0, 9, "userdata/") != 0)
            files.emplace(key, entry);   // the first of two equal names, as FilePackage::Find
    }
    return nullptr;
}

} // namespace

void OverridePackages_Load(const char* folder)
{
    for (const std::string& name : Platform::File_List(folder, ".dat")) {
        std::string path = std::string(folder) + "/" + name;
        Platform::ReadFile* file = Platform::File_OpenRead(path.c_str());
        if (!file) {
            Log_Printf(g_engineLog, "Custom archive %s skipped: could not open it", path.c_str());
            continue;
        }
        std::unordered_map<std::string, OverrideFile> files;
        if (const char* error = ReadTable(file, files)) {
            Log_Printf(g_engineLog, "Custom archive %s skipped: %s", path.c_str(), error);
            Platform::File_Close(file);
            continue;
        }
        for (const auto& entry : files)
            s_files[entry.first] = entry.second;
        Log_Printf(g_engineLog, "Custom archive %s: %i files", path.c_str(), (int)files.size());
        // The archive stays open while the game runs.
    }
}

const OverrideFile* OverridePackages_Find(const char* path)
{
    if (s_files.empty())
        return nullptr;
    auto it = s_files.find(PathKey(path));
    return it == s_files.end() ? nullptr : &it->second;
}
