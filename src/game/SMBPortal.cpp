// SuperMeatBoy\Src\SMBPortal.cpp
#include "SMBPortal.h"
#include "Achievements.h"
#include "SMBPortalBrowser.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/Log.h"

#include <algorithm>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

SMBPortal*     g_portal = nullptr;          // DAT_0070a400
FlashLibrary*  g_portalLibrary = nullptr;   // DAT_0070a3f0
PortalChapter* g_portalChapter = nullptr;   // DAT_0070a3fc

// 0x0049c8f0
SMBPortal::SMBPortal()
{
    std::string path = PlatformPath("/Menus/portal.am");
    g_portalLibrary = new FlashLibrary(path.c_str());
    // The captions are in English in the binary, not localized.
    static const char* const kText[][2] = {
        { "featured", "Featured" },
        { "featuredtitle", "Featured Chapters" },
        { "featuredtitle2", "Featured Levels" },
        { "chapter", "Tile Set" },
        { "chapterportal", "Chapters" },
        { "char", "Char" },
        { "difficulty", "Difficulty" },
        { "funfactor", "Fun Factor" },
        { "levelportal", "Levels" },
        { "name", "name" },
        { "search", "Search" },
        { "unknowntxt", "The Unknown" },
        { "num", "#" },
        { "go", "Go" },
        { "utext1", "Select your difficulty" },
        { "entertheunknown", "Enter The Unknown" },
        { "utext2", "is a randomly generated chapter created by high ranking user made levels" },
    };
    for (const auto& t : kText)
        g_portalLibrary->SetText(t[0], "%s", t[1]);   // 0x00503cd0
    for (int& id : m_levelIds)
        id = -1;
    for (int i = 1; i < __argc; ++i)
        if (strcmp(__argv[i], "-smwstats") == 0)
            g_portalSendStats = 1;
    m_browser = new SMBLevelPortalInterface;   // 0x0049cb90
    m_browser->Init();                         // vtable slot 2
    g_portal = this;
}

void SMBPortal::SetChapter(PortalChapter* chapter)
{
    delete g_portalChapter;
    g_portalChapter = chapter;
}

void SMBPortal::Open()
{
    SetChapter(nullptr);
    m_browser->Open();
}

void SMBPortal::Close()
{
    m_browser->Close();
}

bool SMBPortal::IsOpen() const
{
    return m_browser->IsShown();
}

void SMBPortal::UpdateBrowser()
{
    m_browser->Update();
}

void SMBPortal::RenderBrowser()
{
    m_browser->Render();
}

// ---------------------------------------------------------------------------
// The downloads

// The character of a level; the original takes any number.
static int LevelCharacter(const XmlElement& level)
{
    int character = level.IntValue("char_id");
    return character >= 0 && character <= 28 ? character : 0;
}

static std::string DecodedName(const XmlElement& element, const char* field)
{
    std::string name = Base64_Decode(element.Value(field));
    for (char& c : name)
        if ((unsigned char)c < ' ')
            c = ' ';
    return name;
}

// 0x0049eb30: NULL without a level that can be loaded.
static std::unique_ptr<PortalLevel> ReadLevel(const XmlElement& element)
{
    const XmlElement* data = element.Child("level_data");
    if (!data)
        return nullptr;
    std::unique_ptr<PortalLevel> level(new PortalLevel);
    level->data = Base64_Decode(data->text);
    if (!Portal_CheckLevel(level->data)) {   // 0x0050ed00
        Log_Printf(g_engineLog, "Super Meat World: level %i is not valid", element.IntValue("level_id"));
        return nullptr;
    }
    level->character = LevelCharacter(element);
    level->id = element.IntValue("level_id");
    level->difficulty = element.FloatValue("difficulty");
    level->level.par = element.FloatValue("par");
    strncpy_s(level->level.name, DecodedName(element, "levelname").c_str(), _TRUNCATE);
    return level;
}

// 0x0049e8f0
PortalChapter* SMBPortal::DownloadChapter(int chapterId)
{
    PortalRequest::Ref info = Portal_AskChapter(chapterId);
    PortalRequest::Ref levels = Portal_AskChapterLevels(chapterId);
    info->Wait();
    levels->Wait();
    if (!info->Succeeded() || !levels->Succeeded())
        return nullptr;
    PortalChapter* chapter = new PortalChapter;
    chapter->name = DecodedName(info->Reply(), "chaptername");
    chapter->music = info->Reply().IntValue("chaptermusic");
    int count = 0;
    for (const XmlElement& element : levels->Reply().children)
        if (count < PortalChapter::MAX_LEVELS && element.name == "level")
            chapter->levels[count++] = ReadLevel(element);
    return chapter;
}

// 0x0049e400
PortalChapter* SMBPortal::DownloadUnknown()
{
    PortalRequest::Ref levels = Portal_AskUnknownChapter(m_difficulty);
    levels->Wait();
    if (!levels->Succeeded())
        return nullptr;
    PortalChapter* chapter = new PortalChapter;
    chapter->name = "Enter the Unknown";
    chapter->music = -1;
    int count = 0;
    for (const XmlElement& element : levels->Reply().children)
        if (count < PortalChapter::MAX_LEVELS && element.name == "level")
            chapter->levels[count++] = ReadLevel(element);
    // 0x004a0160: the easiest first, missing ones last. (The original
    // leaves the list of ids unsorted, and so rates the wrong levels.)
    std::stable_sort(std::begin(chapter->levels), std::end(chapter->levels),
                     [](const std::unique_ptr<PortalLevel>& a, const std::unique_ptr<PortalLevel>& b) {
                         if (!a || !b)
                             return a != nullptr && b == nullptr;
                         return a->difficulty < b->difficulty;
                     });
    return chapter;
}

// 0x004a0040
bool SMBPortal::FetchChapter()
{
    PortalChapter* chapter =
        m_mode == PORTAL_UNKNOWN ? DownloadUnknown() : DownloadChapter(m_browser->SelectedId());
    if (!chapter)
        return false;
    SetChapter(chapter);
    for (int i = 0; i < PortalChapter::MAX_LEVELS; ++i)
        m_levelIds[i] = chapter->levels[i] ? chapter->levels[i]->id : -1;
    g_chapter->SetPortalMusic(chapter->music);   // 0x004747c0
    m_browser->Close();
    return true;
}

// 0x004a00a0
bool SMBPortal::FetchLevel(std::string* data)
{
    for (int& id : m_levelIds)
        id = -1;
    int levelId = m_browser->SelectedId();
    PortalRequest::Ref request = Portal_AskLevel(levelId);
    request->Wait();
    if (!request->Succeeded())
        return false;
    std::unique_ptr<PortalLevel> level = ReadLevel(request->Reply());
    if (!level)
        return false;
    m_levelIds[0] = levelId;
    m_levelName = level->level.name;
    data->swap(level->data);
    return true;
}

// ---------------------------------------------------------------------------
// The level played

void SMBPortal::ChangeRating(int step)
{
    m_rating = std::min(5.0f, std::max(0.0f, m_rating + (float)step));
    m_rated = true;
}

void SMBPortal::ResetRating()
{
    m_rating = 0.0f;
    m_rated = false;
    m_deaths = 0;
}

// 0x004a1140
void SMBPortal::FinishLevel(int index)
{
    if (index < 0 || index >= PortalChapter::MAX_LEVELS || m_levelIds[index] == -1)
        return;
    int id = m_levelIds[index];
    int deaths = m_deaths < 11 ? 1 : m_deaths < 16 ? 2 : m_deaths < 21 ? 3 : m_deaths < 26 ? 4 : 5;
    Portal_SendLevelStats(id, m_rated ? 1 : 0, (int)m_rating, deaths);
    ResetRating();
    // The five levels of "the kids xmas".
    static bool s_gifts[5];   // DAT_0070a3dc
    if (id >= 5565 && id <= 5569) {
        Achievements_Unlock(ACH_KID_GIFT_1);
        s_gifts[id - 5565] = true;
        if (std::all_of(std::begin(s_gifts), std::end(s_gifts), [](bool done) { return done; }))
            Achievements_Unlock(ACH_KID_GIFT_2);
    }
}

} // namespace SMB_1
