// SMB_1::SMBReplayManager (SuperMeatBoy\Src\SMBMenu.cpp): "replays" on the
// title: the replays kept as UserData/*.rpl, three rows at a time.
#pragma once

#include "SMBSelectionMenu.h"

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class FlashTextField;

// A replay file as the list shows it (0x24 bytes, array at +0x98).
struct ReplayListEntry
{
    char     name[16] = {};   // +0x00 the level's name, from the header
    int      icon = 0;        // +0x10 header byte +0x14: the character (frame - 1 of the row's icon)
    uint16_t month = 0;       // +0x14 the file's date
    uint16_t day = 0;         // +0x16
    uint16_t year = 0;        // +0x18
    uint16_t unk1a[3] = {};   // +0x1a hour, minute, second
    int      broken = 0;      // +0x20 1: the header's +0x15 byte was 0
};

// vtable 0x00685844, 0xa4 bytes.
class SMBReplayManager : public SMBSelectionMenu
{
public:
    SMBReplayManager();    // 0x004d1450
    ~SMBReplayManager() override;

    void Init() override;     // 0x004d1a70
    void Open() override;     // 0x004d1570
    void Close() override;    // 0x004d1760
    void Finish() override;   // 0x004d1840

    void SelectNext() override;       // 0x004d19f0
    void SelectPrevious() override;   // 0x004d1870

    // 0x004d2160: 0 from the title (space watches), 1 (space closes; the
    // game's +0x36c is set while it is up).
    void SetMode(int mode);

    // 0x004d1cc0: lists UserData/*.rpl and reads their headers.
    void ReadList();
    // 0x004d1f00: fills the three rows from m_top.
    void ShowRows();
    // 0x004d1e20: watches the replay picked.
    void Watch();
    // 0x004d19d0: the replay picked, NULL without any.
    const ReplayListEntry* Selected() const;
    // 0x004d1eb0: its attempts into the recorder.
    void LoadSelected();
    // 0x004d1920: deletes the replay picked.
    void DeleteSelected();

private:
    bool CanWatch() const;   // 0x004d1c00

    FlashTextField*        m_names[3] = {};   // +0x6c "name1".."name3"
    FlashTextField*        m_dates[3] = {};   // +0x78 "date1".."date3"
    FlashLibraryInstance*  m_icons[3] = {};   // +0x84 "icon1".."icon3"
    int                    m_top = 0;         // +0x90 the file at the selection (row 0 + scroll)
    std::vector<std::string>* m_files = nullptr;   // +0x94 the file names
    ReplayListEntry*       m_entries = nullptr;   // +0x98
    int                    m_watch = 0;       // +0x9c 1: the replay plays once the popup is gone
    int                    m_mode = 0;        // +0xa0
};

} // namespace SMB_1
