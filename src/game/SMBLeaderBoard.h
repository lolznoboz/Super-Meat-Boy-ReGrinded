// SMB_1::SMBLeaderBoardMenu (SuperMeatBoy\Src\SMBLeaderBoard.cpp): the
// leaderboards popup, and what is sent to them. Steam kept them
// (0x004583a0, 0x00458570); here Platform::Leaderboard_* does, and the only
// scores are this computer's.
#pragma once

#include "SMBSelectionMenu.h"
#include "platform/PlatformServices.h"

#include <vector>

namespace SMB_1 {

class FlashTextField;

// 0x00465260: the board of level `index` of `chapter` on world `side`, -1
// without one. The original's numbers; 0 is the whole game's.
int LeaderBoard_LevelId(int chapter, int side, int index);

// 0x0046b200: the level just finished, in `time` seconds. (The original
// sent only times at least as good as the saved one; here every run is
// kept, and those are marked.) Before RecordLevel, which keeps the time.
void LeaderBoard_SubmitLevel(float time, int character);

// 0x0047b9d0: the whole game's: every level beaten and their best times.
void LeaderBoard_SubmitTotal();

// vtable 0x00684898 (0x210 bytes).
class SMBLeaderBoardMenu : public SMBSelectionMenu
{
public:
    SMBLeaderBoardMenu() { m_rowCount = 10; }

    void Init() override;     // 0x004bd5c0
    void Open() override;     // 0x004bd050
    void Close() override;    // 0x004bd2a0
    void Render() override;   // 0x004bdfb0

    void SelectNext() override;       // 0x004bd4e0
    void SelectPrevious() override;   // 0x004bd3f0
    // 0x004be060 / 0x004be030: ten rows up and down (the pad's triggers).
    void PageUp();
    void PageDown();

private:
    void Fetch();      // 0x004bdd40
    void ShowRows();   // 0x004bd970

    FlashTextField*       m_names[10] = {};    // +0xc0 "name1" ..
    FlashTextField*       m_times[10] = {};    // +0xe8 "time1" ..
    FlashTextField*       m_ranks[10] = {};    // +0x110 "rank1" ..
    FlashTextField*       m_extras[10] = {};   // +0x138 "extra1" ..
    FlashTextField*       m_scope = nullptr;       // +0x160 "friends": beside W's picture
    FlashTextField*       m_nextScope = nullptr;   // +0x164 "besttimes"
    FlashTextField*       m_levelName = nullptr;   // +0x168 "levelname"
    FlashTextField*       m_timeTitle = nullptr;   // +0x16c "time"
    FlashTextField*       m_extraTitle = nullptr;  // +0x170 "char"
    FlashTextField*       m_count = nullptr;       // +0x174 "money": the entries
    FlashLibraryInstance* m_icons[10] = {};    // +0x178 "icon1" ..
    FlashLibraryInstance* m_page = nullptr;    // +0x1a0 "page"
    int                   m_overall = 0;       // +0x1f4 1: the whole game's board
    int                   m_top = 0;           // +0x1fc the first row's entry
    int                   m_shown = 0;         // +0x208 the rows in use
    std::vector<Platform::LeaderboardRow> m_entries;   // +0x1ac .. +0x1cc, one a scope
};

} // namespace SMB_1
