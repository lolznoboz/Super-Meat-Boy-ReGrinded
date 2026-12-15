// GSuperMeatBoy: the game object (SuperMeatBoy\Src\SuperMeatBoy.cpp).
// 0x3a0 bytes in the original, constructed at 0x00465480 from the command
// line. The GameInterface base sits at +0x10.
#pragma once

#include "SMBChapter.h"
#include "engine/GameInterface.h"

namespace SMB_1 {

class RenderLayer;

// Game states (+0x18 in the game object).
enum GameState
{
    GAMESTATE_GAME = 0,       // playing a level
    GAMESTATE_EDITOR = 1,
    GAMESTATE_INTRO = 3,      // the intro player (save notice, intro movies)
    GAMESTATE_MAINMENU = 0xc,
    GAMESTATE_TITLE = 0xd,    // "press start"
    GAMESTATE_CHAPTERMAP = 9, // a chapter's level select
    GAMESTATE_WORLDMAP = 10,  // the chapter select
};

class GSuperMeatBoy : public GameInterface
{
public:
    // 0x00465480
    explicit GSuperMeatBoy(const char* commandLine);

    // 0x00467060 (vtable slot 3): loads buttonmap.cfg, the characters, the
    // menus and the HUD, then starts the intro player.
    void Init() override;

    // 0x0046ab30 (vtable slot 1). Only the intro and title states are
    // rebuilt.
    void Update() override;

    // 0x0046a5d0: hides the current state's screens and shows `state`'s.
    void ChangeState(int state);

    // 0x00467ff0 / 0x00467ed0: shows or hides the game's own layers (boss,
    // HUD, menu, animal and the level's) while a cutscene plays.
    void ShowGameLayers();
    void HideGameLayers();

    // 0x00466d40: logs "Hiding The game".
    void HideGame();
    // 0x00469e90 / 0x00466ed0
    void ShowIntroPlayer();
    void HideIntroPlayer();

    // Offsets are from the start of the object (the interface is at +0x10).
    int m_state = GAMESTATE_GAME;   // +0x18
    int m_prevState = 0;            // +0x1c
    RenderLayer* m_gameLayer = nullptr;   // +0x4c (the interface's +0x3c)
    SMBChapter m_chapter;           // +0x50 (its constructor creates the save data)
    int m_devMode = 0;              // +0x370 "-devmode"
};

// 0x00467ff0 / 0x00467ed0 through the game object (what the cutscene
// player calls).
void SetGameLayersVisible(bool visible);

extern GSuperMeatBoy* g_game;   // DAT_0070a1a0

// 0x00467a60: reads buttonmap.cfg into the control globals below. A file
// with a missing key resets everything to the defaults and shows an error.
void LoadButtonMap();

// Keyboard bindings (engine key codes, see engine/Keyboard.h).
extern int g_keyJump;      // DAT_006f83b0  default 118 "space"
extern int g_keySpecial;   // DAT_006f83b4  default 67  "shift"
extern int g_keyLeft;      // DAT_006f83b8  default 65  "left"
extern int g_keyRight;     // DAT_006f83bc  default 109 "right"
extern int g_keyUp;        // DAT_006f83c0  default 127 "up"
extern int g_keyDown;      // DAT_006f83c4  default 31  "down"
// Gamepad: button numbers (file value - 1, clamped to 0..11).
extern int g_padJump;      // DAT_0070b1c4  default 0
extern int g_padSpecial;   // DAT_006f83c8  default 2
extern int g_padUseAnalog; // DAT_006f83cc  default 1

// Settings kept in Reg0.dat as PROFILESETTING0 / PROFILESETTING1
// (defaults 50 and 70; probably the music and sound volumes).
static const int kProfileSetting0Default = 50;   // DAT_006f915c
static const int kProfileSetting1Default = 70;   // DAT_006f9160
extern int g_profileSetting0;   // DAT_006f9154
extern int g_profileSetting1;   // DAT_006f9158
extern int g_oldSaveFound;      // DAT_0070c168 "oldost": a savegame.dat existed on first run

} // namespace SMB_1
