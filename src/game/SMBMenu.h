// GSMBMenu (SuperMeatBoy\Src\SMBMenu.cpp): the front-end menus, a render
// layer of 0x1040 bytes. Rebuilt so far: the title screen ("press start",
// the main menu), the world map (chapter select) and a chapter's level
// select (SMBMenuLevelSelect.cpp).
#pragma once

#include "SMBLeaderBoard.h"
#include "SMBPopupMenu.h"
#include "SMBRaceMenu.h"
#include "SMBSettingsMenu.h"
#include "SMBUpsell.h"
#include "SMBReplayManager.h"
#include "SMBInternetChapterSel.h"
#include "engine/Audio.h"
#include "engine/RenderLayer.h"
#include <stdint.h>
#include <string>
#include <vector>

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
    MENU_LEVELS = 1,            // a chapter's level select
    MENU_LEVELS_FALL = 2,       // the same, Meat Boy falling onto the pad ("fallstart")
    MENU_WORLDMAP = 3,          // the chapter select ("idle")
    MENU_CHAPTER_INTRO = 6,     // the chapter's intro cutscene
    MENU_CHARACTERS = 4,        // the character select
    MENU_CHARACTER_PICKED = 5,  // a character picked ("characterselect" playing)
    MENU_LEVELS_START = 7,      // a level picked, Meat Boy jumping ("levelselect")
    MENU_LEVELSELECT = 8,       // a chapter picked ("levelselect" playing)
    MENU_CHARACTERS_IN = 10,    // the curtain closing on the level select
    MENU_TITLE_START = 0xb,     // "press start"
    MENU_TITLE_STARTOUT = 0xc,  // start pressed, "startout" playing
    MENU_TITLE_OUT = 0xd,       // leaving the title ("titleout")
    MENU_MAIN = 0xf,            // the main menu ("mainmenu1" and the version)
    MENU_TITLE_BACK = 0x10,     // back to "press start" ("titleback")
    MENU_PAUSE = 0x11,          // the pause menu ("idle1" and an overlay)
    MENU_PAUSE_IN = 0x12,       // "pausein"
    MENU_PAUSE_OUT = 0x13,      // "pauseout", then the menu goes
    MENU_LEVELS_BOSS_OPENS = 0x16,   // the level select, "bossbreak" playing on the boss pad
    MENU_LEVELS_BOSS_BEATEN = 0x17,  // the level select, "bossbeat" playing on it
};

// One character on the character select (0x2c bytes at +0x834, count
// +0x824; built by 0x004c4a30). The *Text fields are locdb rows.
struct CharacterMenuEntry
{
    int character = 0;      // +0x00 the character (0..29)
    int onClip = -1;        // +0x04 "<n>-on"
    int offClip = -1;       // +0x08 "<n>-off"
    int lockedClip = -1;    // +0x0c "<n>-locked"
    int blockedClip = -1;   // +0x10 "<n>-blocked"
    int unlocked = 0;       // +0x14
    int unk18 = 1;          // +0x18
    int proText = 0;        // +0x1c
    int conText = 0;        // +0x20
    int nameText = 0;       // +0x24
    int gameText = -1;      // +0x28 the game the character is from; -1 none

    // The picture shown for it in the row.
    int Face() const { return unlocked == 1 ? offClip : lockedClip; }
};

// One menu item (0x14 bytes, built by 0x004ca6f0): an element of the
// menu's clip ("mainmenu1", or "idle1" for the pause menu); selecting it
// swaps the element to the highlighted clip.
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
    MAINMENU_UNLOCK = 5,   // the demo's "unlock full game", otherwise "Race Mode"
    MAINMENU_EXIT = 6,
    MAINMENU_COUNT = 7,
};

// The pause menu's items (+0x5c4 indexes them).
enum PauseMenuChoice
{
    PAUSE_RESUME = 0,
    PAUSE_CHARACTER = 1,      // "switch character"
    PAUSE_MAP = 2,            // "exit to map"
    PAUSE_UNLOCK = 3,         // the demo's "unlock full game"; skipped otherwise
    PAUSE_LEADERBOARDS = 4,
    PAUSE_HELP = 5,           // "help & options"
    PAUSE_EXIT = 6,           // "exit game": back to the title
    PAUSE_COUNT = 7,
};

// "Help & options" (+0x5c8 indexes them): the same items as the first
// five of the main or pause menu, with these texts.
enum HelpMenuChoice
{
    HELP_HOW_TO_PLAY = 0,
    HELP_CONTROLS = 1,
    HELP_SETTINGS = 2,
    HELP_CREDITS = 3,
    HELP_BACK = 4,
    HELP_COUNT = 5,
};

// A pad on a chapter's level select (0x30 bytes, array at +0x898).
struct LevelMenuItem
{
    int16_t       level = -1;     // +0x00 level index; a warp zone's index; 99 boss; 0x62 glitch
    uint32_t      flags = 0;      // +0x04 LEVELITEM_*
    FlashElement* pad[2] = {};    // +0x08 light, +0x0c dark world pad
    LevelMenuItem* next[2][4] = {};   // +0x10 per world: up, down, left, right
};

enum LevelItemFlags : uint32_t
{
    LEVELITEM_WARP = 0x01,         // a warp zone's pad
    LEVELITEM_WARP_FOUND = 0x02,   // ... found, so it is shown and can be picked
    LEVELITEM_BOSS = 0x04,
    LEVELITEM_BOSS_OPEN = 0x08,
    LEVELITEM_GLITCH = 0x10,
    LEVELITEM_GLITCH_OPEN = 0x20,
};

enum LevelItemDir { LEVELDIR_UP = 0, LEVELDIR_DOWN = 1, LEVELDIR_LEFT = 2, LEVELDIR_RIGHT = 3 };

// A warp zone's pad and the line drawn to it (0x0c bytes, array at
// +0x840).
struct LevelMenuWarp
{
    FlashElement* pad = nullptr;
    FlashElement* line = nullptr;
    int           item = 0;   // the item's index + 1
};

// SMB_1::Tweening::Basic<FPUVector> (vtable 0x00684b38, 0x48 bytes): moves
// *target from `from` to `to` in `duration` seconds.
struct VectorTween
{
    float* target = nullptr;          // +0x04
    float  from[4] = {};              // +0x08
    float  to[4] = {};                // +0x18
    float  rate = 1.0f;               // +0x28 t' = t ^ (1 / rate)
    float  time = 0.0f;               // +0x2c
    float  duration = 0.0f;           // +0x30
    float  delay = 0.0f;              // +0x34
    int    delaying = 0;              // +0x38
    int    reverse = 0;               // +0x3c
    int    paused = 0;                // +0x40
    int    running = 1;               // +0x44

    // 0x004be2d0
    void Init(float* target, const float* from, const float* to, int rate, float duration, float delay);
    // 0x004cdc60 (slot 1)
    void Update(float dt);
    // 0x004c8340 (slot 2): from the start; `snap` 1 puts the target at
    // `from` now.
    void Start(int snap);
    // 0x004c0990 (slot 0)
    void Interpolate(float time);
    // 0x004c2620 (slot 5)
    bool IsRunning() const { return running != 0; }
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
    // Not in the original: starts to load what LoadWorldMap will ask for
    // (FlashLibrary_LoadAhead). 0: the chapter the map is at.
    void LoadWorldMapAhead(int chapter = 0, int world = -1);
    void UnlockFullGame();
    // 0x004cb0d0: the chapter's "percent" and "bandaids" texts.
    void RefreshWorldMapText();
    // 0x004c88d0 / 0x004c6b30: the world map's keys.
    void BindWorldMapKeys();
    void UnbindWorldMapKeys();
    // 0x004c19a0: the unlocked chapter after (`direction` 1) or before (0)
    // the current one, wrapping and skipping chapter 8.
    int  NextChapter(int direction) const;
    // Not in the original: chapter 9 is two stops, Super Meat World and Teh
    // Internets (TehInternets.h). The stop after or before the current one.
    void NextMapStop(int direction, int* chapter, int* world) const;
    // 0x004cbb30 (never called in the original; 0x821a65f8): select on Teh
    // Internets: the list of its chapters.
    void OpenInternetChapters();
    // 0x004cd0c0: left / right on the world map: slides to the next
    // unlocked chapter.
    void ChangeChapter(int direction);
    // 0x004cd880: back out of the world map to the title.
    void LeaveWorldMap();

    // Chapter level select (SMBMenuLevelSelect.cpp).

    // 0x004c11c0: select on the world map: loads the chapter (state 8).
    void PickChapter();
    // 0x004cd800: "levelselect" has ended: covers the screen, then plays
    // the chapter's intro (0x004cce80).
    void EnterChapter();
    void StartChapterIntro();
    // 0x004c2be0: loads the chapter's level menu library, finds its clips
    // and texts and builds the pads.
    void LoadLevelMenu(int chapter);
    // 0x004cd900
    void UnloadLevelMenu();
    // 0x004cb520 (from 0x004695b0): the level select (state 1 or 2).
    void ShowLevelMenu(int keepState);
    // 0x004c1c80 (from 0x00466cf0)
    void HideLevelMenu();
    // 0x004c8630 / 0x004c69b0: the level select's keys.
    void BindLevelMenuKeys();
    void UnbindMenuKeys();
    // 0x004cace0: picks pad `level` (99 the boss); with `quiet` 0 Meat Boy
    // hops there and the texts follow.
    void SelectLevel(int level, int quiet);
    // 0x004c62a0 / 0x004c5e10 / 0x004c5f50 / 0x004c6160
    void MoveLevel(int dir);
    // 0x004ca180: the selected level's name, times, grade and bandage.
    void RefreshLevelInfo();
    // 0x004c9c40: the boss pad's frame and the boss counters.
    void RefreshBossPad();
    // 0x004c0690: "Boss Unlocked" or such, for the next time the level
    // menu is up.
    void QueueMessage(const wchar_t* text);
    void UpdateMessages();   // part of 0x004cdd00
    // 0x004c2650 / 0x004ccdd0: light <-> dark world.
    void SwitchWorld();
    void SwitchWorldCovered();
    // 0x004c8d80 / 0x004cd380: back to the world map.
    void LeaveLevelMenu();
    // 0x004c1270: select on a pad: Meat Boy jumps, then (state 7) the
    // level starts.
    void StartLevel();
    // 0x004cdd00, state 7
    void UpdateLevelStart();
    // 0x004ccfc0: plays "gametransin", which loads the level when the
    // screen is covered (0x004cd400).
    void CoverForLevel();
    // Super Meat World: 0x004cd180: the chapter picked in the browser is
    // downloaded behind the transition (0x004cd740); 0x004a0a00: the single
    // level picked starts with `character`.
    void OpenPortalChapter();
    void PortalChapterCovered();
    void StartPortalLevel(int character);
    // 0x004c17e0: "1-1 Hello World", "1-1x oh, hello".
    const char* LevelTitle() const;
    void RenderLevelMenu();
    // Part of 0x004c6c30: the boss pad opening or the boss beaten.
    void RenderBossPad();
    // 0x004c63f0: from the boss's pad: its intro, then its level.
    void StartBoss();

    // The chapter end screen, shown after a boss (SMBMenuChapterEnd.cpp).
    // 0x004c26e0: loads chapterend.am and fills in the chapter's totals.
    void LoadChapterEnd();
    void UnloadChapterEnd();   // the start of 0x004c26e0, and in 0x004cd900
    // 0x004cb480: it slides in, waits for a key (0x004c8a60) and
    // slides out over the level select (0x004c1be0).
    void ShowChapterEnd();
    void HideChapterEnd();
    void SetChapterEndIcons();   // the pad in use on its button

    // The character select (SMBMenu.cpp; SMBMenuCharacters.cpp here).
    // 0x004c4a30: loads chartrans.am and charactermenu.am the first time,
    // then lists the characters to show.
    void LoadCharacterMenu();
    // 0x004cb8b0: binds its keys; `keepState` 0 opens the curtain.
    void ShowCharacterMenu(int keepState);
    // The curtain closes on the level select, then 0x004cb8b0.
    void OpenCharacterMenu();
    // 0x004c60a0 / 0x004c6100: the row turns towards the next (left key)
    // or the previous (right key) character.
    void NextCharacter();
    void PreviousCharacter();
    // 0x004c6430
    void PickCharacter();
    // 0x004c9b10: the picked character's clip has played: start the level.
    void StartWithCharacter();
    // 0x004c9df0: the name, game, pros and cons of the selected character.
    void RefreshCharacterText();
    // The state 4 / 5 part of 0x004c6c30.
    void RenderCharacterMenu();
    void UpdateCodeSound();
    CharacterMenuEntry& CharacterAt(int index) { return m_characters[index]; }   // 0x004c01c0
    int WrapCharacter(int index) const;

private:
    LevelMenuItem* ItemForLevel(int level);
    void BuildMenuItem(int index, FlashLibrary* library, class FlashMovieClip* clip,
                       MainMenuItem* items, const char* const (*names)[3]);

public:
    // ---- The pause menu (SMBMenuPause.cpp) ----
    // 0x004cbdd0: the pause menu over the level (`keepState` 1: back from
    // "help & options": only the keys).
    void OpenPause(int keepState);
    // 0x004c1e20
    void ClosePause();
    // 0x004ca8a0: the items' texts; without the demo's "unlock" the items
    // under it move up into its place.
    void RefreshPauseText();
    // 0x004c0ac0 / 0x004c20e0 / 0x004c0d20: the pause menu's keys.
    void PauseSelect();
    void PauseDown();
    void PauseUp();
    // 0x004caba0, 0x004c9790 / 0x004c0e20, 0x004c9600: the pause menu while
    // a saved replay plays.
    void RefreshReplayPauseText();
    void MoveReplayPause(int step);
    void SelectReplayPause();
    // The "help & options" part of 0x004c0ac0.
    void ShowPauseHelp();
    // 0x004ca780: the pause items become "help & options".
    void RefreshPauseHelpText();
    // 0x004c2090 / 0x004c0cd0
    void PauseHelpDown();
    void PauseHelpUp();
    // 0x004c1d80: from "help & options" back to the pause menu.
    void BackToPause();
    // 0x004cc650: "help & options" on the title.
    void ShowTitleHelp();
    // 0x004cae30: the main menu items become "help & options".
    void RefreshTitleHelpText();
    // 0x004c97f0 (inline) / 0x004c0c80
    void TitleHelpDown();
    void TitleHelpUp();
    // 0x004c1ed0: from "help & options" back to the main menu.
    void BackToMainMenu();
    // 0x004c0a50: an item of "help & options".
    void HelpSelect();
    // 0x004c0930: its "back".
    void HelpBack();
    // 0x004cbbb0: the leaderboards, or (without Steam) the notice that
    // they cannot be reached.
    void ShowLeaderboards();
    // 0x004cc630: the statistics popup.
    void ShowStatistics();
    // 0x004cc1e0: the replays popup (`mode` as SMBReplayManager::SetMode).
    void ShowReplays(int mode);
    // 0x004c53c0: a replay was loaded: the menu goes and its level plays.
    void StartReplay();
    // 0x004cc240: the settings popup.
    void ShowSettings();
    // 0x004c67c0: after the soundtrack changed, the title and world map
    // loops are made again (and the title's plays).
    void ReloadTitleMusic();
    // The popup over the menu (+0x1000): set by the help & options items
    // and the main menu, and let go of once it has closed.
    void OpenPopup(SMBPopupMenu* popup);
    // Not in the original: it goes at once.
    void DropPopup();
    // The race picked in the race menu.
    void StartTwoPlayerRace(int chapter, int worlds, uint32_t flags, const int* picked, int randomCount);
    // "Return to the title?" (part of 0x004c0ac0).
    void AskReturnToTitle();
    // 0x004cbaa0: "do you wish to leave the game?"
    void ConfirmExit();
    // 0x004cd5a0: covers the screen, then back to the title.
    void LeaveForTitle();
    // 0x004cd230: the main menu, coming back to "press start".
    void ShowTitleBack();

public:

    int m_state = MENU_NONE;   // +0x8e0

    int                   m_worldChapter = 0;               // +0x388 the chapter shown on the world map
    int                   m_worldOnline = 0;                // OnlineWorld: which one chapter 9 is (not in the original)
    FlashLibrary*         m_worldLibrary = nullptr;         // +0x394 "worldmenu.am" etc.
    FlashLibraryInstance* m_worldMap = nullptr;             // +0x398 "worldmap"
    FlashElement*         m_worldPads[8] = {};              // +0x39c "worldpad1" .. "worldpad8"
    FlashLibraryInstance* m_worldIdle = nullptr;            // +0x408 "idle" (menumeatboy.am)
    FlashLibraryInstance* m_worldLevelSelect = nullptr;     // +0x40c "levelselect"

    int                   m_levelMenuChapter = 0;           // +0x384 the chapter the level menu was built for
    std::string           m_levelMenuOnline;                // and the Teh Internets chapter's name (not in the original)
    int                   m_side = 0;                       // +0x38c 0 light, 1 dark world
    int                   m_levelMenuNumber = 0;            // +0x390 chapter number in pad names ("1-1")
    VectorTween           m_boyTween;                       // +0x3bc Meat Boy hopping between pads
    FlashLibraryInstance* m_levelIdle = nullptr;            // +0x410 "idle"
    FlashLibraryInstance* m_levelSelectBoy = nullptr;       // +0x414 "levelselect"
    FlashLibraryInstance* m_levelFallStart = nullptr;       // +0x418 "fallstart"
    FlashLibrary*         m_levelLibrary = nullptr;         // +0x41c "levelmenu.am" etc.
    FlashLibraryInstance* m_levelMenu = nullptr;            // +0x420 "levelmenu"
    FlashLibraryInstance* m_levelMenuAlt = nullptr;         // +0x424 "levelmenualt"
    FlashLibraryInstance* m_levelPopup = nullptr;           // +0x428 "menupopup"
    FlashTextField*       m_leaderText = nullptr;           // +0x42c
    FlashTextField*       m_unlockText = nullptr;           // +0x430
    FlashTextField*       m_darkText = nullptr;             // +0x434
    FlashTextField*       m_levelName = nullptr;            // +0x438
    FlashTextField*       m_parTime = nullptr;              // +0x43c
    FlashTextField*       m_bestTime = nullptr;             // +0x440
    FlashTextField*       m_levelGrade = nullptr;           // +0x444
    FlashTextField*       m_bandageText = nullptr;          // +0x448
    FlashTextField*       m_chapterPercent = nullptr;       // +0x44c
    FlashTextField*       m_completeText = nullptr;         // +0x450
    int                   m_dwButtonClip = -1;              // +0x454 "dwbutton"
    int                   m_yButtonClip = -1;               // +0x45c "buttony"
    int                   m_clockClip = -1;                 // +0x460 "clockx"
    int                   m_flagClip = -1;                  // +0x464 "flagx"
    FlashElement*         m_dwButton[2] = {};               // +0x468 light, dark
    FlashElement*         m_yButton[2] = {};                // +0x470
    FlashElement*         m_clock[2] = {};                  // +0x478
    FlashElement*         m_flag[2] = {};                   // +0x480
    FlashLibraryInstance* m_levelB = nullptr;               // +0x488 "levelb"
    FlashLibraryInstance* m_levelA = nullptr;               // +0x48c "levela" (the A+ mark)
    FlashLibraryInstance* m_levelBandage = nullptr;         // +0x490 "levelbandaid"
    FlashLibraryInstance* m_levelLoad = nullptr;            // +0x494 "levelload"
    FlashLibraryInstance* m_levelDisabled = nullptr;        // +0x498 "leveldisabled"
    FlashElement*         m_hudBandage[2] = {};             // +0x49c "hudbandaid"
    FlashElement*         m_bossPad[2] = {};                // +0x564 / +0x570 "bosspad"
    FlashLibraryInstance* m_bossBreak = nullptr;            // +0x568
    FlashLibraryInstance* m_bossBeat = nullptr;             // +0x56c
    FlashElement*         m_glitchPad = nullptr;            // +0x574
    FlashElement*         m_glitchLine = nullptr;           // +0x578
    std::vector<LevelMenuWarp> m_levelWarps;                // +0x840
    std::vector<LevelMenuItem> m_levelItems;                // +0x898
    LevelMenuItem*        m_selectedItem = nullptr;         // +0x8cc
    LevelMenuItem*        m_bossItem = nullptr;             // +0x8d0
    LevelMenuItem*        m_returnItem = nullptr;           // +0x8d4
    LevelMenuItem*        m_glitchItem = nullptr;           // +0x8d8
    int                   m_selectedLevel = 0;              // +0x8dc 99: the boss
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
    FlashLibrary*         m_charLibrary = nullptr;          // +0x4d4 Menus/charactermenu.am
    FlashLibrary*         m_charTransLibrary = nullptr;     // +0x4d8 Menus/chartrans.am
    FlashLibraryInstance* m_curtainIn = nullptr;            // +0x4dc "curtiantransin"
    FlashLibraryInstance* m_curtainOut = nullptr;           // +0x4e0 "curtiantransout"
    FlashLibraryInstance* m_charSelect = nullptr;           // +0x4e4 "characterselect"
    FlashLibraryInstance* m_codeSound = nullptr;            // +0x4e8 "codesound"
    FlashLibraryInstance* m_selectIcon = nullptr;           // +0x4ec "selecticon"
    // The four character pictures in each row clip: placeholder1, 3, 2, 4
    // (2 is the middle). The turning rows have two sets.
    FlashElement*         m_rightSlots[2][4] = {};          // +0x4f0 / +0x500 in "rowright"
    FlashElement*         m_leftSlots[2][4] = {};           // +0x514 / +0x524 in "rowleft"
    FlashElement*         m_idleSlots[4] = {};              // +0x538 in "rowidle"
    FlashElement*         m_rowElement = nullptr;           // +0x54c the row in "characterselect"
    FlashTextField*       m_characterText = nullptr;        // +0x550 "charactertext"
    FlashTextField*       m_bandageNumber = nullptr;        // +0x554 "bandagenumber"
    int                   m_rowLeftClip = -1;               // +0x558 "rowleft"
    int                   m_rowRightClip = -1;              // +0x55c "rowright"
    int                   m_rowIdleClip = -1;               // +0x560 "rowidle"
    std::vector<CharacterMenuEntry> m_characters;           // +0x824 / +0x834
    int                   m_selectedCharacter = 0;          // +0x8e4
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
    int                   m_pauseSelection = 0;             // +0x5c4
    int                   m_helpSelection = 0;              // +0x5c8
    MainMenuItem          m_pauseItems[PAUSE_COUNT];        // +0x658 in "idle1"
    MainMenuItem          m_titleHelpItems[HELP_COUNT];     // +0x6e4 the main menu's first five
    MainMenuItem          m_pauseHelpItems[HELP_COUNT];     // +0x748 the pause menu's first five
    MainMenuItem          m_replayPauseItems[4];            // +0x7ac the pause menu's first four
    FlashElement*         m_mainMenuButtonB = nullptr;      // +0x7fc "buttonb" in mainmenu1
    int                   m_mainMenuButtonBClip = -1;       // +0x804 its clip
    FlashLibrary*         m_chapterEndLibrary = nullptr;    // +0xafc Menus/chapterend.am
    FlashLibraryInstance* m_chapterEndIdle = nullptr;       // +0xb00 "idle"
    FlashLibraryInstance* m_chapterEndIn = nullptr;         // +0xb04 "in"
    FlashLibraryInstance* m_chapterEndOut = nullptr;        // +0xb08 "out"
    SMBLeaderBoardMenu    m_leaderboards;                   // +0x8e8
    SMBCreditMenu         m_credits;                        // +0xb0c
    SMBHowToPlayMenu      m_howToPlay;                      // +0xb58
    SMBSettingsMenu       m_settings;                       // +0xba4
    SMBReplayManager      m_replays;                        // +0xca4
    SMBStatisticsMenu     m_statistics;                     // +0xd48
    SMBInternetChapterSel m_internetChapters;               // +0xd94
    SMBUpsell             m_upsell;                         // +0xe74
    SMBControlsMenu       m_controls;                       // +0xef4
    SMBCharSwitch         m_charSwitch;                     // +0xf48
    SMBRaceMenu           m_raceMenu;                       // the Switch's +0x16f8
    SMBPopupMenu*         m_popup = nullptr;                // +0x1000 the popup shown
    bool                  m_demoEnded = false;              // +0x103a (0x004c65f0): the demo's last level was beaten
    std::vector<std::wstring> m_messages;                   // +0x101c shown over the level menu, up to 31 characters each
    // Bits 31 and 30 of +0x1038: "codesound" may still play, and plays.
    int                   m_codeSoundReady = 0;
    int                   m_codeSoundPlaying = 0;
    uint16_t              m_unk1038 = 0;                    // +0x1038 1: a replay from the replays popup plays
    class AudioCue*       m_worldMusic = nullptr;           // +0x874 audio/smbworldloop.wav
    SoundInstance         m_worldMusicInstance;             // +0x878
};

extern GSMBMenu* g_menu;   // DAT_0070ac90

// The loading clip on black, for the loading thread to draw.
void DrawLevelLoading();

// The 853 x 480 menu camera and blending.
void SetMenuCamera();
// 0x004c8d80: back from the level select.
void OnLevelBack(::KeyState* key, void* arg);
// 0x004ccd40: the keyboard or pad pictures in the "buttony", "buttona",
// "buttonax", "buttonb" and "dwbutton" clips of `instance`.
void SetButtonIcons(FlashLibrary* library, FlashLibraryInstance* instance);
// Not in the original: the same for every clip of `library`.
void SetAllButtonIcons(FlashLibrary* library);
// Not in the original: turns clip `name`, placed in `instance`, to its frame
// for the pad in use. False if the clip has one picture for every device.
bool SetControlsPage(FlashLibrary* library, FlashLibraryInstance* instance, const char* name);
extern class AudioCue* g_titleMusic;
extern SoundInstance g_titleMusicInstance;   // DAT_0070adc0
extern UILabel* g_versionLabel;      // DAT_0070aca0 "version 1.2.5"
extern int g_isDemo;                 // DAT_007117a0 (0x004539c0 reads it)
extern int g_menuStartsLevel;        // DAT_0070aca8
extern int g_menuInputLock;          // DAT_0070ad00 1 while a menu transition plays
extern int g_levelInputLock;         // DAT_0070ad04 1 while the level menu waits for the HUD
extern int g_fromChapterIntro;       // DAT_0070ad14 the level menu opens after the chapter intro
extern int g_chapterIntroPlaying;    // DAT_0070ad18
extern int g_bossPadOpened;          // DAT_0070ad08 1: the boss pad breaks open the next time the level select shows
extern int g_bossPadBeaten;          // DAT_0070ad0c 1: the same for the boss just beaten; then on to the next chapter
extern int g_darkUnlockAll;          // DAT_0070ad10 dark levels open without the A+

} // namespace SMB_1
