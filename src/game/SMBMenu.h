// GSMBMenu (SuperMeatBoy\Src\SMBMenu.cpp): the front-end menus, a render
// layer of 0x1040 bytes. Rebuilt so far: the title screen ("press start",
// the main menu) and the world map (chapter select).
#pragma once

#include "engine/RenderLayer.h"
#include <stdint.h>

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
    MENU_WORLDMAP = 3,          // the chapter select ("idle")
    MENU_LEVELSELECT = 8,       // a chapter picked (TODO)
    MENU_TITLE_START = 0xb,     // "press start"
    MENU_TITLE_STARTOUT = 0xc,  // start pressed, "startout" playing
    MENU_TITLE_OUT = 0xd,       // leaving the title ("titleout")
    MENU_MAIN = 0xf,            // the main menu ("mainmenu1" and the version)
    MENU_TITLE_BACK = 0x10,     // back to "press start" ("titleback")
};

// One main menu item (0x14 bytes, built by 0x004ca6f0). The item is an
// element of the "mainmenu1" clip; selecting it swaps the element to the
// highlighted clip.
struct MainMenuItem
{
    int            clip = -1;           // +0x00 "t_starttext" etc.
    int            clipSelected = -1;   // +0x04 "t_starttext2" etc.
    float          y = 0.0f;            // +0x08 the element's y in the file
    FlashElement*  element = nullptr;   // +0x0c
    FlashTextField* text = nullptr;     // +0x10 "starttext" etc.
};

// The main menu items, in the order they are listed (+0x5c0 indexes them).
enum MainMenuChoice
{
    MAINMENU_START = 0,
    MAINMENU_LEADERBOARDS = 1,
    MAINMENU_STATS = 2,
    MAINMENU_REPLAYS = 3,
    MAINMENU_HELP = 4,
    MAINMENU_UNLOCK = 5,   // the demo's "unlock full game"; skipped otherwise
    MAINMENU_EXIT = 6,
    MAINMENU_COUNT = 7,
};

class UILabel;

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

    // 0x004c0bc0: select on the main menu.
    void MainMenuSelect();
    // 0x004c2230 / 0x004c0e70: the next / previous item, wrapping.
    void MainMenuDown();
    void MainMenuUp();
    // 0x004caf60: the items' texts in the current language; moves "exit"
    // up into the unlock item's place outside the demo.
    void RefreshMainMenuText();

    // 0x004c1f20: leaves the main menu.
    void HideMainMenu();

    // 0x004cc9c0: "titleout" has ended: on to the world map (or to the
    // level the menu was asked to start, TODO).
    void StartGame();

    // 0x004cc940 (from 0x0046a570): the world map (state 3). `keepState` 1
    // only binds the keys again.
    void ShowWorldMap(int keepState);
    // 0x004c2010 (from 0x00466ff0)
    void HideWorldMap();
    // 0x004c5570: loads chapter `chapter`'s world map library and finds its
    // clips. With no chapter loaded yet it picks chapter 1 (8 in the demo).
    void LoadWorldMap(int chapter);
    // 0x004cdba0
    void UnloadWorldMap();
    // 0x004cb0d0: the chapter's "percent" and "bandaids" texts.
    void RefreshWorldMapText();
    // 0x004c88d0 / 0x004c6b30: the world map's keys.
    void BindWorldMapKeys();
    void UnbindWorldMapKeys();
    // 0x004c19a0: the unlocked chapter after (`direction` 1) or before (0)
    // the current one, wrapping and skipping chapter 8.
    int  NextChapter(int direction) const;
    // 0x004cd0c0: left / right on the world map: slides to the next
    // unlocked chapter.
    void ChangeChapter(int direction);
    // 0x004cd880: back out of the world map to the title.
    void LeaveWorldMap();

private:
    void BuildMainMenuItem(int index, FlashLibrary* library, class FlashMovieClip* clip,
                           MainMenuItem* items);

public:

    int m_state = MENU_NONE;   // +0x8e0

    int                   m_worldChapter = 0;               // +0x388 the chapter shown on the world map
    FlashLibrary*         m_worldLibrary = nullptr;         // +0x394 "worldmenu.am" etc.
    FlashLibraryInstance* m_worldMap = nullptr;             // +0x398 "worldmap"
    FlashElement*         m_worldPads[8] = {};              // +0x39c "worldpad1" .. "worldpad8"
    FlashLibraryInstance* m_worldIdle = nullptr;            // +0x408 "idle" (menumeatboy.am)
    FlashLibraryInstance* m_worldLevelSelect = nullptr;     // +0x40c "levelselect"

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
    MainMenuItem          m_mainItems[MAINMENU_COUNT];      // +0x5cc
    MainMenuItem          m_pauseCopyItems[5];              // +0x6e4 the first five, copied (TODO: what uses them)
    FlashElement*         m_mainMenuButtonB = nullptr;      // +0x7fc "buttonb" in mainmenu1
    uint16_t              m_unk1038 = 0;                    // +0x1038
    class AudioCue*       m_worldMusic = nullptr;           // +0x874 audio/smbworldloop.wav
};

extern GSMBMenu* g_menu;   // DAT_0070ac90
extern class AudioCue* g_titleMusic;
extern UILabel* g_versionLabel;      // DAT_0070aca0 "version 1.2.5"
extern int g_isDemo;                 // DAT_007117a0 (0x004539c0 reads it)
extern int g_menuStartsLevel;        // DAT_0070aca8
extern int g_menuInputLock;          // DAT_0070ad00 1 while a menu transition plays

} // namespace SMB_1
