// GSMBMenu (SuperMeatBoy\Src\SMBMenu.cpp): the front-end menus, a render
// layer of 0x1040 bytes. Only the title screen ("press start", then the
// main menu's first frame) is rebuilt so far.
#pragma once

#include "engine/RenderLayer.h"

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class FlashTextField;
struct FlashKey;
class FlashLibraryInstance;
typedef FlashLibraryInstance FlashElement;

// Menu states (+0x8e0); the title's are 0xb to 0x10.
enum MenuState
{
    MENU_NONE = 0,
    MENU_TITLE_START = 0xb,     // "press start"
    MENU_TITLE_STARTOUT = 0xc,  // start pressed, "startout" playing
    MENU_TITLE_OUT = 0xd,       // leaving the title ("titleout")
    MENU_MAIN = 0xf,            // the main menu ("mainmenu1" and the version)
    MENU_TITLE_BACK = 0x10,     // back to "press start" ("titleback")
};

class GSMBMenu : public RenderLayer
{
public:
    // 0x004be680: loads the menu libraries and the sub-menus'.
    GSMBMenu();

    // 0x004c6c30 (vtable slot 1). Only the title states are rebuilt.
    void Render() override;

    // 0x004cdd00 (from the game's update): moves the title on when its
    // clips end. The rest of the menu update is TODO.
    void Update();

    // 0x004c8110: the "start" clip at its first frame (drawn by the HUD
    // under the intro).
    void DrawStartFrame();

    // 0x004cc260: "press start" (state 0xb). `keepState` 1 only refreshes
    // the key bindings.
    void ShowTitle(int keepState);
    // 0x004c1e40: leaves "press start".
    void HideTitle();
    // 0x004cc780: the main menu (state 0xf).
    void ShowMainMenu(int keepState);
    // 0x004c1410: start was pressed on the title.
    void StartPressed();

    int m_state = MENU_NONE;   // +0x8e0

    FlashLibrary*         m_menuMeatBoyLibrary = nullptr;   // +0x404
    FlashLibrary*         m_transLibrary = nullptr;         // +0x4a4
    FlashLibraryInstance* m_menuTransIn = nullptr;          // +0x4a8
    FlashLibraryInstance* m_menuTransOut = nullptr;         // +0x4ac
    FlashLibraryInstance* m_gameTransIn = nullptr;          // +0x4b0
    FlashLibraryInstance* m_gameTransOut = nullptr;         // +0x4b4
    FlashLibraryInstance* m_worldTrans1 = nullptr;          // +0x4b8
    FlashLibraryInstance* m_worldTrans2 = nullptr;          // +0x4bc
    FlashLibraryInstance* m_worldLeft1 = nullptr;           // +0x4c0
    FlashLibraryInstance* m_worldLeft2 = nullptr;           // +0x4c4
    FlashLibraryInstance* m_worldRight1 = nullptr;          // +0x4c8
    FlashLibraryInstance* m_worldRight2 = nullptr;          // +0x4cc
    FlashLibraryInstance* m_gameTransLoad = nullptr;        // +0x4d0
    FlashLibrary*         m_pauseLibrary = nullptr;         // +0x57c
    FlashLibraryInstance* m_pauseIdle = nullptr;            // +0x580 "idle1"
    FlashLibraryInstance* m_pauseOverlay = nullptr;         // +0x584 "overlay1"
    int                   m_overlayClips[5] = {};           // +0x588 overlay1, 2, 3, 5, 6
    FlashLibraryInstance* m_pauseIn = nullptr;              // +0x59c
    FlashLibraryInstance* m_pauseOut = nullptr;             // +0x5a0
    FlashLibrary*         m_titleLibrary = nullptr;         // +0x5a4
    FlashLibraryInstance* m_mainMenu = nullptr;             // +0x5a8
    FlashLibraryInstance* m_mainMenu2 = nullptr;            // +0x5ac
    FlashLibraryInstance* m_titleBack = nullptr;            // +0x5b0
    FlashLibraryInstance* m_start = nullptr;                // +0x5b4
    FlashLibraryInstance* m_startOut = nullptr;             // +0x5b8
    FlashLibraryInstance* m_titleOut = nullptr;             // +0x5bc
    int                   m_mainSelection = 0;              // +0x5c0
    FlashElement*         m_mainMenuButtonB = nullptr;      // +0x7fc "buttonb" in mainmenu1
    class AudioCue*       m_worldMusic = nullptr;           // +0x874 audio/smbworldloop.wav
};

extern GSMBMenu* g_menu;   // DAT_0070ac90
extern class AudioCue* g_titleMusic;   // DAT_0070ac9c audio/smbtitleloop.wav

} // namespace SMB_1
