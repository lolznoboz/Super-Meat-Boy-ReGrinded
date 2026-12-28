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
#include <memory>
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

// A file of the folder: the loose one, or else the one in new_gamedata.dat or
// a mod's archive.
class ChapterFile
{
public:
    explicit ChapterFile(const std::string& path)
    {
        m_loose = Platform::File_OpenRead(path.c_str());
        if (m_loose)
            m_file = { m_loose, 0, (uint32_t)Platform::File_Size(m_loose) };
        else if (const OverrideFile* packed = OverridePackages_Find(path.c_str()))
            m_file = *packed;
    }
    ~ChapterFile()
    {
        if (m_loose)
            Platform::File_Close(m_loose);
    }
    ChapterFile(const ChapterFile&) = delete;
    ChapterFile& operator=(const ChapterFile&) = delete;

    bool IsOpen() const { return m_file.archive != nullptr; }
    const OverrideFile& Range() const { return m_file; }

private:
    Platform::ReadFile* m_loose = nullptr;
    OverrideFile        m_file = {};
};

static bool ReadRange(const OverrideFile& range, std::string* data)
{
    data->resize(range.size);
    return range.size == 0 || Platform::File_ReadAt(range.archive, range.offset, &(*data)[0], range.size) == range.size;
}

// The whole file; false if it can't be read or is larger than the 360 took.
static bool ReadText(const std::string& path, std::string* text)
{
    ChapterFile file(path);
    return file.IsOpen() && file.Range().size <= 0x19000 && ReadRange(file.Range(), text);   // 0x821b9278
}

static int FirstId(const InternetChapter& chapter)
{
    int first = INT_MAX;
    for (int id : chapter.ids)
        if (id >= 0)
            first = std::min(first, id);
    return first;
}

// Defined below.
struct LevelArchive;
static std::shared_ptr<LevelArchive> OpenLevels(const InternetChapter& chapter);

void TehInternets_Scan()
{
#if defined(SMB_CONSOLE)
    // Nobody puts files there while the game runs, and looking takes time.
    if (!s_chapters.empty())
        return;
#endif
    std::string picked = s_picked >= 0 ? s_chapters[s_picked].path : std::string();
    s_chapters.clear();
    for (const char* folder : kFolders) {
        // The loose files first: they win over packed ones of the same name.
        std::vector<std::string> names = Platform::File_List(folder, ".chapter");
        for (const std::string& name : OverridePackages_List(folder, ".chapter"))
            names.push_back(name);
        for (const std::string& name : names) {
            InternetChapter chapter;
            chapter.path = std::string(folder) + "/" + name;
            for (char c : name.substr(0, name.find('.')))
                chapter.title += c == '_' ? ' ' : c;
            bool known = std::any_of(s_chapters.begin(), s_chapters.end(),
                                     [&](const InternetChapter& c) { return _stricmp(c.title.c_str(), chapter.title.c_str()) == 0; });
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
#if defined(SMB_CONSOLE)
    OpenLevels(s_chapters[index]);
#endif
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

// A chapter's archive of levels and what is in it.
struct LevelArchive
{
    explicit LevelArchive(const std::string& path_) : path(path_), file(path_)
    {
        if (!file.IsOpen())
            return;
        const char* error = OverridePackages_ReadTable(file.Range(), files);
        if (error)
            Log_Printf(g_engineLog, "Teh Internets: %s: %s", path.c_str(), error);
        fine = !error;
    }

    std::string path;
    ChapterFile file;
    std::unordered_map<std::string, OverrideFile> files;
    bool        fine = false;
};

// On a console the last one stays open: looking all of it up again at the
// press of a button would hold up the animation that starts there.
static std::shared_ptr<LevelArchive> OpenLevels(const InternetChapter& chapter)
{
    const std::string path = chapter.path + ".dat";
#if defined(SMB_CONSOLE)
    static std::shared_ptr<LevelArchive> s_last;
    if (!s_last || s_last->path != path)
        s_last = std::make_shared<LevelArchive>(path);
    return s_last;
#else
    return std::make_shared<LevelArchive>(path);
#endif
}

static bool ReadFrom(const InternetChapter& chapter, const char* file, std::string* data)
{
    const std::shared_ptr<LevelArchive> archive = OpenLevels(chapter);
    if (!archive->fine)
        return false;
    const std::string& path = archive->path;
    const std::unordered_map<std::string, OverrideFile>& files = archive->files;
    // The names in it have no folder.
    auto it = files.find(OverridePackages_PathKey((std::string(file) + ".smbl").c_str()));
    bool read = it != files.end() && ReadRange(it->second, data);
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
