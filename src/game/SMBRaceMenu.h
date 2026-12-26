// "Race Mode" in the title menu: which levels two players race down. From
// the Switch version (0x710006a7d8 .. 0x710006cd3c); the popup it draws,
// "raceidle", is in the PC's titlepopup.am too.
#pragma once

#include "SMBSelectionMenu.h"

namespace SMB_1 {

class FlashTextField;

class SMBRaceMenu : public SMBSelectionMenu
{
public:
    SMBRaceMenu();

    void Init() override;             // 0x710006a7d8
    void Open() override;             // 0x710006a4..: always on the first page
    void Close() override;
    void Render() override;           // 0x710006c83c
    void SelectNext() override;       // 0x710006cc30
    void SelectPrevious() override;   // 0x710006ccb8

    enum Page   // DAT_71002abf10
    {
        PAGE_MODE = 1,       // normal, random, how to play
        PAGE_NORMAL = 2,     // a chapter, or all of them
        PAGE_RANDOM = 3,     // the chapters some levels are taken from
        PAGE_RANDOM_2 = 4,   // how many levels
        PAGE_HOW_TO = 5,
    };

    // The keys, for the row selected: A, B, Y and left / right.
    void Accept();
    void Back();
    void Remove();
    void Change(int step);

private:
    void SetPage(int page);     // 0x710006bdc8
    void ListPicked();          // 0x7100069f84
    int  MaxCount() const;      // the random race's longest, for m_worlds
    void ShowButton(const char* clip, bool shown);
    void MoveLabel(FlashTextField* field, float x, float y);
    void SelectRow(int row);
    void StartRace();           // 0x710006a648

    FlashTextField* m_label[4] = {};    // +0x88, +0x90, +0xa8, +0xb8
    FlashTextField* m_value[4] = {};    // +0x98, +0xa0, +0xb0, +0xc0
    FlashLibraryInstance* m_labelElement[4] = {};   // +0xf0 .. +0x108
    FlashTextField* m_titleField = nullptr;         // +0xc8
    FlashTextField* m_remove = nullptr;             // +0xd0 "del"
    FlashTextField* m_ok = nullptr;                 // +0xe0

    int     m_page = PAGE_MODE;
    int     m_modeRow = 0;            // DAT_7100294758 the first page's row
    int     m_chapter = 1;            // DAT_7100294760 1..7 or RACE_ALL_CHAPTERS
    int     m_randomChapter = 1;      // DAT_710029475c
    int     m_worlds = 0;             // DAT_71002abf04 a RaceWorlds
    int     m_picked[8] = {};         // DAT_71002ae4d8
    int     m_count = 20;             // DAT_7100295a90
    int     m_sideCount = 0;          // DAT_71002abaf8 the picked chapters' levels on one side
    wchar_t m_pickedText[256] = {};   // DAT_71002abb00 "Chapters added: CH1, CH3"
};

} // namespace SMB_1
