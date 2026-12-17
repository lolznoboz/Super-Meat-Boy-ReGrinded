// SuperMeatBoy\Src\SMBSettingsMenu.cpp: "settings" in help & options:
// the audio page, the video page and (on the title) the game page.
#pragma once

#include "SMBSelectionMenu.h"

namespace SMB_1 {

class FlashTextField;

// SMB_1::SMBSettingsMenu (vtable 0x00685944, 0x100 bytes).
class SMBSettingsMenu : public SMBSelectionMenu
{
public:
    SMBSettingsMenu();   // 0x004d27b0

    void Init() override;    // 0x004d2f10
    void Open() override;    // 0x004d28e0
    void Close() override;   // 0x004d2af0
    void Render() override;  // 0x004d3720

    void SelectNext() override;       // 0x004d2de0
    void SelectPrevious() override;   // 0x004d2c20

    // 0x004d3140: the next (`forward` 1) or previous page; the first call
    // also lists the screen's modes.
    void SetPage(int forward);
    // 0x004d42e0: left, right, space and enter for the row selected.
    void BindRowKeys();

    int m_busy = 0;   // +0xf8 1: a save is being deleted, the popup stays

private:
    FlashTextField* m_music = nullptr;          // +0x6c "music": a row's label
    FlashTextField* m_sound = nullptr;          // +0x70 "sound"
    FlashTextField* m_musicNumber = nullptr;    // +0x74 "musicnumber": its value
    FlashTextField* m_soundNumber = nullptr;    // +0x78 "soundnumber"
    FlashTextField* m_resolution = nullptr;     // +0x84 "resolution"
    FlashTextField* m_resNumber = nullptr;      // +0x88 "resnumber"
    FlashTextField* m_fullscreen = nullptr;     // +0x8c "fullscreen"
    FlashTextField* m_fullscreenOn = nullptr;   // +0x90 "fullscreenon"
    // +0x94 .. +0xf0: the same fields listed again for each page.
    int             m_page = 0;                 // +0xfc 0 audio, 1 video, 2 game
};

extern SMBSettingsMenu* g_settingsMenu;   // DAT_0070afd4

} // namespace SMB_1
