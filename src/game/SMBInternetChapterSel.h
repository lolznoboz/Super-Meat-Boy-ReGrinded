// SMB_1::SMBInternetChapterSel (SuperMeatBoy\Src\SMBInternetChapterSel.cpp,
// constructor before 0x004bc2e0, 0xe0 bytes at GSMBMenu +0xd94): the list of
// Teh Internets' chapters, "iloading.am", over the world map. The code is
// all in the PC game, but nothing opens it there (0x004cbb30) and its
// download does nothing (0x004c53a0); on the 360 it is 0x821a0360 on.
//
// Here the chapters come from a folder (TehInternets.h), so the list is
// there at once, without the wheel, the date each was put on the server
// or the messages about the connection. The date's column shows
// how many of the chapter's levels are beaten instead.
#pragma once

#include "SMBSelectionMenu.h"

namespace SMB_1 {

class FlashTextField;

class SMBInternetChapterSel : public SMBSelectionMenu
{
public:
    void Init() override;             // 0x004bc800
    void Open() override;             // 0x004bc410 and 0x004bca60
    void Close() override;            // 0x004bc530
    void SelectNext() override;       // 0x004bc790
    void SelectPrevious() override;   // 0x004bc690
    // 0x004bcb30, 0x821b9278: the chapter picked is loaded and entered.
    void Accept();

private:
    enum { ROWS = 5 };
    // 0x004bcb90: the rows from chapter m_chapter on.
    void FillRows();

    FlashTextField* m_names[ROWS] = {};    // +0x74 "name1" .. "name5"
    FlashTextField* m_counts[ROWS] = {};   // +0x9c "time1" .. "time5"
    int             m_chapter = 0;         // +0xd8 the chapter picked
};

} // namespace SMB_1
