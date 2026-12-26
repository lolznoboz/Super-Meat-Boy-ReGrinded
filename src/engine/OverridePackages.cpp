// Custom archives. See OverridePackages.h.
#include "OverridePackages.h"
#include "Log.h"
#include "platform/PlatformFile.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::unordered_map<std::string, OverrideFile> s_files;   // by PathKey

} // namespace

std::string OverridePackages_PathKey(const char* path)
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

namespace {

uint32_t U32LE(const uint8_t* b)
{
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

// Reads `size` bytes at `pos` and moves `pos` past them; false if the
// archive is too short.
bool ReadBlock(const OverrideFile& source, uint64_t& pos, uint64_t size, std::vector<uint8_t>& out)
{
    if (size > source.size || pos > source.size - size)
        return false;
    out.resize((size_t)size);
    if (size && Platform::File_ReadAt(source.archive, source.offset + pos, out.data(), (uint32_t)size) != size)
        return false;
    pos += size;
    return true;
}

} // namespace

const char* OverridePackages_ReadTable(const OverrideFile& source, std::unordered_map<std::string, OverrideFile>& files)
{
    uint64_t pos = 0;
    std::vector<uint8_t> block;

    // The folder table and names only speed up the original's search.
    if (!ReadBlock(source, pos, 4, block))
        return "too short";
    uint64_t dirCount = U32LE(block.data());
    if (!ReadBlock(source, pos, dirCount * 8, block) || !ReadBlock(source, pos, 4, block))
        return "bad folder table";
    uint64_t fileCount = U32LE(block.data());
    std::vector<uint8_t> table;
    if (!ReadBlock(source, pos, fileCount * 12, table) || !ReadBlock(source, pos, 8, block))
        return "bad file table";
    uint64_t dirNamesSize = U32LE(block.data());
    uint64_t fileNamesSize = U32LE(block.data() + 4);
    std::vector<uint8_t> names;
    if (!ReadBlock(source, pos, dirNamesSize, names) || !ReadBlock(source, pos, fileNamesSize, names))
        return "bad name table";

    size_t name = 0;
    for (size_t i = 0; i < (size_t)fileCount; ++i) {
        size_t end = name;
        while (end < names.size() && names[end])
            ++end;
        if (end >= names.size())
            return "missing file names";
        OverrideFile entry;
        entry.archive = source.archive;
        entry.offset = U32LE(&table[i * 12]);
        entry.size = U32LE(&table[i * 12 + 4]);
        if ((uint64_t)entry.offset + entry.size > source.size)
            return "a file reaches past the end of the archive";
        entry.offset += source.offset;
        std::string key = OverridePackages_PathKey((const char*)&names[name]);
        name = end + 1;
        // Empty files count as missing in the game's own archives too.
        if (entry.size != 0 && key.compare(0, 9, "userdata/") != 0)
            files.emplace(key, entry);   // the first of two equal names, as FilePackage::Find
    }
    return nullptr;
}

void OverridePackages_LoadFile(const char* path)
{
    Platform::ReadFile* file = Platform::File_OpenRead(path);
    if (!file) {
        Log_Printf(g_engineLog, "Custom archive %s skipped: could not open it", path);
        return;
    }
    std::unordered_map<std::string, OverrideFile> files;
    // The format's offsets are 32 bits: nothing past 4 GB can be used.
    uint64_t size = Platform::File_Size(file);
    OverrideFile whole = { file, 0, size > 0xffffffffu ? 0xffffffffu : (uint32_t)size };
    if (const char* error = OverridePackages_ReadTable(whole, files)) {
        Log_Printf(g_engineLog, "Custom archive %s skipped: %s", path, error);
        Platform::File_Close(file);
        return;
    }
    for (const auto& entry : files)
        s_files[entry.first] = entry.second;
    Log_Printf(g_engineLog, "Custom archive %s: %i files", path, (int)files.size());
    // The archive stays open while the game runs.
}

void OverridePackages_Load(const char* folder)
{
    for (const std::string& name : Platform::File_List(folder, ".dat"))
        OverridePackages_LoadFile((std::string(folder) + "/" + name).c_str());
}

const OverrideFile* OverridePackages_Find(const char* path)
{
    if (s_files.empty())
        return nullptr;
    auto it = s_files.find(OverridePackages_PathKey(path));
    return it == s_files.end() ? nullptr : &it->second;
}

std::vector<std::string> OverridePackages_List(const char* folder, const char* extension)
{
    std::vector<std::string> names;
    const std::string start = OverridePackages_PathKey(folder) + "/";
    const std::string end = extension;
    for (const auto& file : s_files) {
        const std::string& path = file.first;
        if (path.compare(0, start.size(), start) != 0)
            continue;
        std::string name = path.substr(start.size());
        if (name.find('/') == std::string::npos && name.size() > end.size() &&
            name.compare(name.size() - end.size(), end.size(), end) == 0)
            names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}
