// Not in the original PC game (see TehInternets.h).
#include "TehInternets.h"
#include "MeatBoyCharactor.h"
#include "PortalRequests.h"
#include "SMBChapterData.h"
#include "engine/Log.h"
#include "engine/OverridePackages.h"
#include "engine/PropertiesFile.h"
#include "platform/PlatformFile.h"

#include <algorithm>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

int g_onlineWorld = WORLD_SUPERMEATWORLD;
int g_onlineWorldSet = ONLINEWORLDS_BOTH;

static std::vector<InternetChapter> s_chapters;
static std::string                  s_text;
static int                          s_picked = -1;

// The second is what unpacking the folder into itself leaves.
static const char* const kFolders[] = { "Levels/TehInternets", "Levels/TehInternets/TehInternets" };

// The whole file; false if it can't be read or is larger than the 360 took.
static bool ReadText(const std::string& path, std::string* text)
{
    Platform::ReadFile* file = Platform::File_OpenRead(path.c_str());
    if (!file)
        return false;
    uint64_t size = Platform::File_Size(file);
    bool read = size <= 0x19000;   // 0x821b9278
    if (read) {
        text->resize((size_t)size);
        read = size == 0 || Platform::File_ReadAt(file, 0, &(*text)[0], (uint32_t)size) == size;
    }
    Platform::File_Close(file);
    return read;
}

static int FirstId(const InternetChapter& chapter)
{
    int first = INT_MAX;
    for (int id : chapter.ids)
        if (id >= 0)
            first = std::min(first, id);
    return first;
}

void TehInternets_Scan()
{
    std::string picked = s_picked >= 0 ? s_chapters[s_picked].path : std::string();
    s_chapters.clear();
    for (const char* folder : kFolders) {
        for (const std::string& name : Platform::File_List(folder, ".chapter")) {
            InternetChapter chapter;
            chapter.path = std::string(folder) + "/" + name;
            for (char c : name.substr(0, name.find('.')))
                chapter.title += c == '_' ? ' ' : c;
            bool known = std::any_of(s_chapters.begin(), s_chapters.end(),
                                     [&](const InternetChapter& c) { return c.title == chapter.title; });
            std::string text;
            if (known || !ReadText(chapter.path, &text))
                continue;
            PropertiesFile file;
            file.Load(text.c_str(), 1);
            const PropertiesBlock* block = nullptr;
            for (int at = file.FindBlock(&block, "normlevel"); block; at = file.FindBlock(&block, "normlevel", at)) {
                const PropertiesValue* id = PropertiesFile::FindValue(block, "id");
                chapter.ids.push_back(id ? atoi(id->value) : -1);
            }
            if (!chapter.ids.empty())
                s_chapters.push_back(chapter);
        }
    }
    std::stable_sort(s_chapters.begin(), s_chapters.end(), [](const InternetChapter& a, const InternetChapter& b) {
        return FirstId(a) < FirstId(b);
    });
    s_picked = -1;
    for (size_t i = 0; i < s_chapters.size(); ++i)
        if (s_chapters[i].path == picked)
            s_picked = (int)i;
}

const std::vector<InternetChapter>& TehInternets_Chapters()
{
    return s_chapters;
}

bool OnlineWorldOffered(int world)
{
    if (world == WORLD_SUPERMEATWORLD)
        return g_onlineWorldSet != ONLINEWORLDS_TEHINTERNETS;
    if (g_chapterData->TotalBandages() < TEHINTERNETS_BANDAGES)
        return false;
    return g_onlineWorldSet == ONLINEWORLDS_TEHINTERNETS ||
           (g_onlineWorldSet == ONLINEWORLDS_BOTH && !s_chapters.empty());
}

int TehInternets_Beaten(int index)
{
    int beaten = 0;
    for (size_t i = 0; i < s_chapters.size(); ++i) {
        if (index != -1 && index != (int)i)
            continue;
        for (int id : s_chapters[i].ids)
            if (id >= INTERNET_FIRST_ID && id <= INTERNET_LAST_ID &&
                (g_chapterData->m_levels[id].flags & LEVEL_BEATEN))
                ++beaten;
    }
    return beaten;
}

int TehInternets_Count(int index)
{
    int count = 0;
    for (size_t i = 0; i < s_chapters.size(); ++i)
        if (index == -1 || index == (int)i)
            count += (int)s_chapters[i].ids.size();
    return count;
}

float TehInternets_Percent(int index)
{
    int count = TehInternets_Count(index);
    return count ? (float)TehInternets_Beaten(index) / (float)count * 100.0f : 0.0f;
}

bool TehInternets_Pick(int index)
{
    if (index < 0 || index >= (int)s_chapters.size() || !ReadText(s_chapters[index].path, &s_text)) {
        s_picked = -1;
        s_text.clear();
        return false;
    }
    s_picked = index;
    // A save may hold 0 for levels never played.
    for (int id : s_chapters[index].ids) {
        if (id < INTERNET_FIRST_ID || id > INTERNET_LAST_ID)
            continue;
        LevelRecord& record = g_chapterData->m_levels[id];
        if (record.time <= 0.0f) {
            record.time = 1e8f;
            record.flags = 0;
        }
    }
    return true;
}

int TehInternets_Picked()
{
    return s_picked;
}

const std::string& TehInternets_Text()
{
    return s_text;
}

static bool ReadFrom(const InternetChapter& chapter, const char* file, std::string* data)
{
    std::string path = chapter.path + ".dat";
    Platform::ReadFile* archive = Platform::File_OpenRead(path.c_str());
    if (!archive)
        return false;
    std::unordered_map<std::string, OverrideFile> files;
    if (const char* error = OverridePackages_ReadTable(archive, files)) {
        Log_Printf(g_engineLog, "Teh Internets: %s: %s", path.c_str(), error);
        Platform::File_Close(archive);
        return false;
    }
    // The names in it have no folder.
    std::string name = OverridePackages_PathKey((std::string(file) + ".smbl").c_str());
    auto it = files.find(name);
    bool read = false;
    if (it != files.end()) {
        data->resize(it->second.size);
        read = Platform::File_ReadAt(archive, it->second.offset, &(*data)[0], it->second.size) == it->second.size;
    }
    Platform::File_Close(archive);
    if (read && !Portal_CheckLevel(*data)) {
        Log_Printf(g_engineLog, "Teh Internets: %s: level %s is not valid", path.c_str(), file);
        read = false;
    }
    return read;
}

bool TehInternets_ReadLevel(const char* file, std::string* data)
{
    if (s_picked >= 0 && ReadFrom(s_chapters[s_picked], file, data))
        return true;
    for (size_t i = 0; i < s_chapters.size(); ++i)
        if ((int)i != s_picked && ReadFrom(s_chapters[i], file, data))
            return true;
    return false;
}

int TehInternets_Character(int consoleType)
{
    switch (consoleType) {
    case 0x0c: return CHAR_SPELUNKY;
    case 0x0e: return CHAR_PINKKNIGHT;
    case 0x13: return CHAR_THENINJA;
    case 0x15: return CHAR_ALIENHOMINID;
    case 0x17: return CHAR_GISH;
    default: break;
    }
    // Meat Boy, his old selves, Dr. Fetus, Brownie, Bandage Girl and Meat
    // Ninja have the same numbers; no chapter asks for another.
    return consoleType >= -1 && consoleType <= CHAR_MEATNINJA ? consoleType : CHAR_MEATBOY;
}

} // namespace SMB_1
