// The chapter end screen: the chapter's totals, shown once its boss's outro
// has ended. Part of SuperMeatBoy\Src\SMBMenu.cpp in the original.
#include "SMBMenu.h"
#include "RaceMode.h"

#include "CutSceneManager.h"
#include "SMBChapterData.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"

namespace SMB_1 {

void GSMBMenu::UnloadChapterEnd()
{
    for (FlashLibraryInstance** clip : { &m_chapterEndIn, &m_chapterEndOut, &m_chapterEndIdle }) {
        delete *clip;
        *clip = nullptr;
    }
    delete m_chapterEndLibrary;   // 0x004ff110
    m_chapterEndLibrary = nullptr;
}

// 0x004c26e0
void GSMBMenu::LoadChapterEnd()
{
    UnloadChapterEnd();
    FlashLibrary* lib = new FlashLibrary(PlatformPath("/Menus/chapterend.am").c_str());   // 0x004fd200
    m_chapterEndLibrary = lib;
    m_chapterEndIdle = lib->FindMovieClip("idle");   // 0x00501800
    m_chapterEndOut = lib->FindMovieClip("out");
    m_chapterEndIn = lib->FindMovieClip("in");

    auto title = [lib](const char* name, int row) {
        if (FlashTextField* text = lib->FindTextField(name))   // 0x00501a60
            text->SetText(L"%ls", LocalizedText_Get(row));     // 0x00503c90, 0x00452fd0
    };
    auto count = [lib](const char* name, int have, int all) {
        if (FlashTextField* text = lib->FindTextField(name))
            text->SetText(L"%i/%i", have, all);
    };
    if (Race_Active()) {
        // The race's time and its winner.
        auto put = [lib](const char* name, const wchar_t* text) {
            if (FlashTextField* field = lib->FindTextField(name))
                field->SetText(L"%ls", text);
        };
        if (FlashTextField* text = lib->FindTextField("light"))
            text->SetText(L"%ls:", LocalizedText_Get(0x0f));   // "Time"
        if (FlashTextField* text = lib->FindTextField("lightnumber"))
            text->SetText(L"%02d:%02d", (int)g_race.clock / 60, (int)g_race.clock % 60);
        for (const char* name : { "dark", "darknumber", "bandages", "bandagenumber", "warps", "warpnumber" })
            put(name, L"");
        if (FlashTextField* text = lib->FindTextField("chapter"))
            text->SetText(LocalizedText_Get(0x13e), g_race.twoPlayers ? g_raceLink.winner : 1);   // "Player %d wins!"
        title("ok", 0x2d);
        return;
    }
    const int chapter = m_worldChapter;
    const ChapterRecord& record = g_chapterData->Chapter(chapter);   // 0x00478fc0
    title("light", 0x2a);
    count("lightnumber", record.lightBeaten, g_chapterData->MaxLevels(chapter));
    title("dark", 0x2b);
    count("darknumber", record.darkBeaten, g_chapterData->MaxLevels(chapter));
    title("bandages", 0x17);
    count("bandagenumber", record.bandages, g_chapterData->MaxBandages(chapter));
    title("warps", 0x4b);
    count("warpnumber", record.warps, SMBChapterData::MaxWarps(chapter));
    title("chapter", 0x2c);
    title("ok", 0x2d);
}

// Not in the original, whose "buttona" here only has the Xbox picture.
void GSMBMenu::SetChapterEndIcons()
{
    SetButtonIcons(m_chapterEndLibrary, m_chapterEndIdle);
    SetButtonIcons(m_chapterEndLibrary, m_chapterEndOut);
}

// 0x004c8af0: any key or the pad's A button.
static int ChapterEndKeyPressed(void*)
{
    g_menu->SetChapterEndIcons();
    if (g_keyboard && g_keyboard->m_anyDown == 1)
        return 1;
    return PlayerPad()->m_anyPressed == 1 ? 1 : 0;
}

static void OnChapterEndGone(void*, int, int)   // 0x004c9380
{
    g_menuInputLock = 0;
}

static void OnChapterEndKey(void*, int, int forced)   // 0x004c8a30
{
    if (forced == 0) {
        g_menu->HideChapterEnd();
    } else {
        g_titleMusicInstance.Stop();   // 0x004fca30
        g_game->ChangeState(GAMESTATE_CHAPTERMAP);
    }
}

// 0x004c8b50: the same after a race: back to the title.
static void OnRaceEndKey(void*, int, int forced)
{
    if (forced == 0) {
        g_menu->HideChapterEnd();
        g_cutSceneManager->Release();   // 0x004c1ae0
        g_menuInputLock = 0;
        g_menu->LeaveForTitle();        // 0x004cd5a0
    } else {
        g_titleMusicInstance.Stop();
        g_game->ChangeState(GAMESTATE_MAINMENU);
        Race_Stop();
    }
}

// 0x004c8a60: it is up: until a key.
static void OnChapterEndShown(void* idle, int, int forced)
{
    if (forced != 0) {
        g_titleMusicInstance.Stop();
        return;
    }
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = static_cast<FlashLibraryInstance*>(idle);
    desc.onFinished = Race_Active() ? OnRaceEndKey : OnChapterEndKey;
    desc.skipPressed = ChapterEndKeyPressed;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
}

// 0x004cb480
void GSMBMenu::ShowChapterEnd()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_chapterEndIn;
    desc.onFinished = OnChapterEndShown;
    desc.arg = m_chapterEndIdle;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    g_menuInputLock = 1;
    g_aspectMode = 0;   // DAT_0070acb4
    if (g_titleMusic)
        g_titleMusic->Play(1, g_musicVolume, 0, &g_titleMusicInstance);   // 0x004fbd00
}

// 0x004c1be0
void GSMBMenu::HideChapterEnd()
{
    g_titleMusicInstance.Stop();   // 0x004fca30
    if (g_menuStartsLevel == 0)
        g_game->ChangeState(GAMESTATE_CHAPTERMAP);   // 0x0046a5d0(9)
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_chapterEndOut;
    SetChapterEndIcons();
    desc.onFinished = OnChapterEndGone;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    g_game->m_levelStarting = 0;   // 0x00466960(0)
}

} // namespace SMB_1
