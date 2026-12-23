// SMB_1::SMBLeaderBoardMenu (SuperMeatBoy\Src\SMBLeaderBoard.cpp)
#include "SMBLeaderBoard.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"

#include <stdio.h>

namespace SMB_1 {

// ---------------------------------------------------------------------------
// The boards

// 0x00465260
int LeaderBoard_LevelId(int chapter, int side, int index)
{
    static const int kFirst[8] = { 0, 100, 150, 200, 250, 300, 350, 400 };
    if (chapter < 1 || chapter > 7 || (side != 0 && side != 1) || index < 0)
        return -1;
    int levels = chapter == 6 ? 5 : 20;
    if (index >= levels)
        return -1;   // the original would name another level's board
    return kFirst[chapter] + side * levels + index;
}

static void SubmitTime(int board, float time, int character, bool best, bool fromSave)
{
    Platform::LeaderboardScore score;
    score.board = board;
    score.score = (int)(time * 1000.0f);
    score.details[0] = character;
    score.details[1] = score.score;
    score.numDetails = 2;
    score.personalBest = best;
    score.dated = !fromSave;
    Platform::Leaderboard_Submit(score);
}

// 0x0046b200
void LeaderBoard_SubmitLevel(float time, int character)
{
    if (character == 7 || character == 14 || g_isDemo != 0 || g_menuStartsLevel != 0 || !(time > 1.0f))
        return;
    int board = LeaderBoard_LevelId(g_chapterData->m_currentChapter, g_chapterData->m_side,
                                    g_chapterData->CurrentLevel());
    if (board < 0)
        return;
    const LevelRecord* record = g_chapterData->Record(-1, 0xb);
    SubmitTime(board, time, character, time <= record->time, false);
}

// 0x0047b9d0, 0x004782a0
void LeaderBoard_SubmitTotal()
{
    if (g_isDemo != 0 || g_menuStartsLevel != 0)
        return;
    uint32_t points = 0, total = 0;
    int count = 0;
    for (int i = 0; i < kNumLevelRecords; ++i) {
        if (i == 350)
            i = 590;
        const LevelRecord& record = g_chapterData->m_levels[i];
        if ((record.flags & LEVEL_BEATEN) == 0)
            continue;
        uint32_t ms = (uint32_t)(int)(record.time * 1000.0f);
        uint32_t left = 1000000u - ms;   // wraps past 1000 s, as in the original
        points += left < 1000000u ? left : 1000000u;
        total += ms;
        ++count;
    }
    if (count == 0)
        return;
    std::vector<Platform::LeaderboardRow> rows = Platform::Leaderboard_Rows(0);
    if (!rows.empty() && rows[0].score == (int)points && rows[0].details[0] == (int)total &&
        rows[0].details[1] == count)
        return;
    Platform::LeaderboardScore score;
    score.board = 0;
    score.score = (int)points;
    score.details[0] = (int)total;
    score.details[1] = count;
    score.numDetails = 2;
    score.descending = true;
    score.replace = true;
    score.personalBest = true;
    Platform::Leaderboard_Submit(score);
}

// ---------------------------------------------------------------------------
// The popup

static void PutText(FlashTextField* field, const wchar_t* text)
{
    if (field)
        field->SetText(text);   // 0x00503c90
}

// 0x004bd5c0
void SMBLeaderBoardMenu::Init()
{
    std::string path = PlatformPath("/Menus/leaderboard.am");
    m_library = new FlashLibrary(path.c_str());
    m_library->m_ignorePause = 1;
    m_idle = m_library->FindMovieClip("leaderboard");
    m_loop = m_library->FindMovieClip("leaderboardload");
    m_in = m_library->FindMovieClip("leaderboardin");
    m_out = m_library->FindMovieClip("leaderboardout");
    m_page = m_library->FindMovieClip("page");
    BuildRows(10);   // 0x004d2480
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);   // 0x005016b0
    char name[16];
    for (int i = 0; i < 10; ++i) {
        snprintf(name, sizeof(name), "name%i", i + 1);
        m_names[i] = m_library->FindTextField(name);
        snprintf(name, sizeof(name), "time%i", i + 1);
        m_times[i] = m_library->FindTextField(name);
        snprintf(name, sizeof(name), "extra%i", i + 1);
        m_extras[i] = m_library->FindTextField(name);
        snprintf(name, sizeof(name), "rank%i", i + 1);
        m_ranks[i] = m_library->FindTextField(name);
        snprintf(name, sizeof(name), "icon%i", i + 1);
        m_icons[i] = clip->FindElement(m_library->FindClipIndex(name), 0);
    }
    PutText(m_library->FindTextField("gamercard"), L"");   // row 8: Steam's page of the player
    PutText(m_library->FindTextField("back"), LocalizedText_Get(10));
    PutText(m_library->FindTextField("ranktext"), LocalizedText_Get(0xb));
    PutText(m_library->FindTextField("gamertag"), LocalizedText_Get(0xc));
    PutText(m_library->FindTextField("loading"), LocalizedText_Get(0x11));
    // W has nothing to change to.
    for (FlashLibraryInstance* shown : { m_idle, m_in, m_out }) {
        FlashMovieClip* part = (FlashMovieClip*)m_library->Entry(shown->m_entry);
        int buttonY = m_library->FindClipIndex("buttony");
        for (int i = 0; FlashElement* button = part->FindElement(buttonY, i); ++i)
            button->m_visible = 0;
    }
    m_scope = m_library->FindTextField("friends");
    m_nextScope = m_library->FindTextField("besttimes");
    m_timeTitle = m_library->FindTextField("time");
    m_extraTitle = m_library->FindTextField("char");
    m_count = m_library->FindTextField("money");
    m_levelName = m_library->FindTextField("levelname");
    for (int i = 0; i < 10; ++i) {
        PutText(m_names[i], L"");
        PutText(m_ranks[i], L"");
        PutText(m_times[i], L"");
        PutText(m_extras[i], L"");
        if (m_icons[i])
            m_icons[i]->SetFrame(0x31);   // no icon
    }
}

static void OnPageDownKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBLeaderBoardMenu*>(arg)->PageDown();
}

static void OnPageUpKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBLeaderBoardMenu*>(arg)->PageUp();
}

// 0x004bd050. The original also binds space, enter and A (the player's
// Steam page) and W and Y (friends, everyone, around the player): there is
// only this computer to show.
void SMBLeaderBoardMenu::Open()
{
    SMBSelectionMenu::Open();   // 0x004d2220
    PutText(m_scope, L"Best On This PC");
    PutText(m_nextScope, L"");
    m_top = 0;
    m_selection = 0;
    Pads_SetButtonCallback(PADBUTTON_LT, OnPageUpKey, this);
    Pads_SetButtonCallback(PADBUTTON_RT, OnPageDownKey, this);
    Fetch();
}

// 0x004bd2a0
void SMBLeaderBoardMenu::Close()
{
    Pads_SetButtonCallback(PADBUTTON_LT, nullptr, nullptr);
    Pads_SetButtonCallback(PADBUTTON_RT, nullptr, nullptr);
    SMBSelectionMenu::Close();   // 0x004d22c0
}

// 0x004bdfb0
void SMBLeaderBoardMenu::Render()
{
    if (m_page)
        SetButtonIcons(m_page->m_library, m_page);   // 0x004ccd40
    SMBPopupMenu::Render();
}

// 0x004bdd40. The rows are there at once, so the loading clip (flag
// 0x100000) is never needed.
void SMBLeaderBoardMenu::Fetch()
{
    // The whole game's from the title, the pause menu, and where no level
    // is picked.
    int board = -1;
    if (g_game->m_state != GAMESTATE_MAINMENU && g_game->m_state != GAMESTATE_PAUSED)
        board = LeaderBoard_LevelId(g_chapter->m_chapter, g_menu->m_side, g_menu->m_selectedLevel);
    m_overall = board < 0 ? 1 : 0;
    if (m_overall) {
        LeaderBoard_SubmitTotal();
        board = 0;
        PutText(m_extraTitle, LocalizedText_Get(0xc5));
        PutText(m_levelName, LocalizedText_Get(0xc6));
    } else {
        // A best time from before there was a board.
        const LevelRecord* record = g_chapterData->Record(g_menu->m_selectedLevel, g_menu->m_side);
        std::vector<Platform::LeaderboardRow> rows = Platform::Leaderboard_Rows(board);
        if ((record->flags & LEVEL_BEATEN) && record->time > 1.0f && record->time < 1e8f &&
            (rows.empty() || (int)(record->time * 1000.0f) < rows[0].score))
            SubmitTime(board, record->time, (int)record->unk08, true, true);
        PutText(m_extraTitle, LocalizedText_Get(0xe));
        if (m_levelName)
            m_levelName->SetTextA("%s", g_menu->LevelTitle());   // 0x004c17e0
    }
    PutText(m_timeTitle, LocalizedText_Get(0xf));
    m_entries = Platform::Leaderboard_Rows(board);
    ShowRows();
}

// 0x004bd970
void SMBLeaderBoardMenu::ShowRows()
{
    int count = (int)m_entries.size();
    m_shown = count - m_top < m_rowCount ? count - m_top : m_rowCount;
    if (m_shown < 0)
        m_shown = 0;
    for (int row = 0; row < m_rowCount; ++row) {
        int frame = 0x31;
        if (row < m_shown) {
            const Platform::LeaderboardRow& entry = m_entries[m_top + row];
            if (m_names[row])
                m_names[row]->SetTextA("%s", entry.name);
            if (m_ranks[row])
                m_ranks[row]->SetText(L"%i.", entry.rank);
            if (m_times[row])
                m_times[row]->SetText(L"%.02f", (float)entry.details[m_overall ? 0 : 1] / 1000.0);
            if (m_overall) {
                if (m_extras[row])
                    m_extras[row]->SetText(L"%i", entry.details[1]);
            } else {
                // The character's face, or "?" while it is locked.
                PutText(m_extras[row], L"");
                int character = entry.details[0];
                frame = 0x32;
                if (character >= 0 && character < 32 &&
                    (g_chapterData->IsFlagSet(character) || character == 6))
                    frame = character == 5 ? 1 : character + 1;
            }
        } else {
            PutText(m_names[row], L"");
            PutText(m_ranks[row], L"");
            PutText(m_times[row], L"");
            PutText(m_extras[row], L"");
        }
        if (m_icons[row])
            m_icons[row]->SetFrame(frame);
        if (row == m_selection && row < m_shown)
            Highlight(row);
        else
            Unhighlight(row);
    }
    if (m_count)
        m_count->SetText(L"%i", count);
}

// 0x004bd4e0
void SMBLeaderBoardMenu::SelectNext()
{
    if (m_top + m_selection + 1 >= (int)m_entries.size())
        return;
    if (++m_selection >= m_rowCount) {
        m_selection = 0;
        m_top += m_rowCount;
    }
    ShowRows();
}

// 0x004bd3f0
void SMBLeaderBoardMenu::SelectPrevious()
{
    if (m_top + m_selection == 0)
        return;
    if (--m_selection < 0) {
        m_selection = m_rowCount - 1;
        m_top -= m_rowCount;
    }
    ShowRows();
}

// 0x004be030 / 0x004be060
void SMBLeaderBoardMenu::PageDown()
{
    for (int i = 0; i < m_rowCount; ++i)
        SelectNext();
}

void SMBLeaderBoardMenu::PageUp()
{
    for (int i = 0; i < m_rowCount; ++i)
        SelectPrevious();
}

} // namespace SMB_1
