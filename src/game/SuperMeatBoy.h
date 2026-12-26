// GSuperMeatBoy: the game object (SuperMeatBoy\Src\SuperMeatBoy.cpp).
// 0x3a0 bytes in the original, constructed at 0x00465480 from the command
// line. The GameInterface base sits at +0x10.
#pragma once

#include "BloodyTiles.h"
#include "SMBChapter.h"
#include "engine/GameInterface.h"
#include "engine/Keyboard.h"
#include "engine/Win32/File.h"

namespace SMB_1 {

class Lighting2D;
class MeatBoyCharactor;
class RenderLayer;
class TileLevel;

// Game states (+0x18 in the game object).
enum GameState
{
    GAMESTATE_GAME = 0,       // playing a level
    GAMESTATE_EDITOR = 1,
    GAMESTATE_DEVICELOST = 2, // waiting for the graphics device (0x00468160)
    GAMESTATE_INTRO = 3,      // the intro player (save notice, intro movies)
    GAMESTATE_MAINMENU = 0xc,
    GAMESTATE_TITLE = 0xd,    // "press start"
    GAMESTATE_CHAPTERMAP = 9, // a chapter's level select
    GAMESTATE_WORLDMAP = 10,  // the chapter select
    GAMESTATE_PAUSED = 0xf,   // the pause menu over a level
};

class GSuperMeatBoy : public GameInterface
{
public:
    // 0x00465480
    explicit GSuperMeatBoy(const char* commandLine);

    // 0x00467060 (vtable slot 3): loads buttonmap.cfg, the characters, the
    // menus and the HUD, then starts the intro player.
    void Init() override;
    // 0x00468160 (slot 4): while the graphics device is lost the game
    // waits in state 2 with every sound muted.
    void OnDeviceLost(int lost, int quiet) override;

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
    // 0x00469a30: logs "Showing Game"; loads the next level of the
    // chapter (0x00474c90) unless one is loaded.
    void ShowGame();
    // 0x00474c90 (SMBChapter.cpp, through the chapter at +0x50): loads the
    // level g_levelIndex of the current chapter, then moves g_levelIndex on
    // to the next one; false if there is none.
    bool LoadNextLevel();
    bool LoadNextPortalLevel();
    // 0x00476440 (the chapter at +0x50): makes the palette of the side's
    // first level, or of the one after the level being loaded, ahead of
    // time (PalettePreload.h).
    void PreloadPalette(int first, int async);
    // Parts of 0x00474c90 and 0x0046a770.
    bool LoadNextRaceLevel();
    void CoverForNextLevel();
    // 0x004aab80: logs "Loading SMB Level: %s"; Levels/<name>.smbl with
    // its palette.
    void LoadSMBLevel(const char* name);
    // The same for a downloaded level (its .smbl file in memory).
    void LoadPortalLevel(const std::string& data, const char* name);
    // 0x00469070: drops the current level and makes `level` current,
    // putting its layers around the game layer.
    void SetLevel(TileLevel* level);
    // The light layer goes just after tile layer 1 (part of 0x00469070).
    void InsertLightLayer();
    // 0x00468360: the boss layer over the lights, or under the level for
    // the bosses drawn there.
    void InsertBossLayer();
    // The HUD, and the screen fade over it: on top, but under a cutscene
    // that plays over the level (part of 0x00469070).
    void InsertTopLayers();
    // The animal layer after layer 1 (0x004f4100), under the lights.
    void InsertAnimalLayer();
    // 0x00467db0: replaces the player with the character m_character and,
    // unless `keepPosition` (1), puts it at the level start.
    void LoadPlayer(int keepPosition);
    // The level from its start, after the editor has changed it.
    void TryLevel();
    // The GAMESTATE_GAME part of 0x0046ab30: one step of the level.
    void UpdateLevel();
    // 0x004665c0: the character to play.
    void SetCharacter(int character);
    // 0x00466600: drops the level and the player (entering the menus).
    void UnloadLevel();
    // 0x00466250: Bandage Girl is reached (`warp` 1: a warp zone's end):
    // "level complete" on the HUD, the time recorded, and keys for the
    // replay, the next level or the chapter map.
    void LevelComplete(int warp);
    // 0x00466670: Dr. Fetus has taken Bandage Girl: on to the replay.
    void PickupDone();
    // 0x00469600: the replay of the level's attempts.
    void StartReplay(int force);
    // 0x0046a770: on to the next level behind the palette's transition, or
    // back to the chapter map after the last one.
    void NextLevel();
    // 0x004cd040 -> 0x004cd620 (through 0x00469ee0): covers the screen,
    // then shows the chapter map.
    void ReturnToChapterMap();

    // 0x0046a010: the pause menu over the level: the game's keys are put
    // aside, the clips hold and the music is quieter.
    void OpenPauseMenu();
    // 0x00466f20: back to the level.
    void ClosePauseMenu();
    // 0x0046a460 (as a key callback, called with no key): leaves the level
    // for the title.
    void QuitToTitle();

    // The end of a two-player race: the first player is through (part of
    // 0x00474c90), or the second one is.
    void WinRace();
    void LoseRace();

    // 0x00469e90 / 0x00466ed0
    void ShowIntroPlayer();
    void HideIntroPlayer();

    // Offsets are from the start of the object (the interface is at +0x10).
    int m_state = GAMESTATE_GAME;   // +0x18
    int m_prevState = 0;            // +0x1c
    TileLevel* m_level = nullptr;   // +0x24 (the camera is +0x20, see SMBGameCamera)
    MeatBoyCharactor* m_player = nullptr;   // +0x28
    BloodyTiles m_bloodyTiles;      // +0x2c
    RenderLayer* m_gameLayer = nullptr;   // +0x4c (the interface's +0x3c)
    SMBChapter m_chapter;           // +0x50 (its constructor creates the save data)
    int m_playMode = 0;             // +0x240 0 / 1 alone; 2 and up the online and race modes (10 the online chapter); TODO: never set
    int m_startingLevel = 0;        // +0x34c 1 while the menu starts a level (0x004c53e0)
    Lighting2D* m_lighting = nullptr;   // +0x360 the level's lights (0x0046c110)
    int m_character = 0;            // +0x364
    int m_characterChanged = 0;     // +0x368 1: the character must be loaded again
    int m_levelStarting = 0;        // +0x36c
    int m_devMode = 0;              // +0x370 "-devmode"
    char m_bossLevel = 0;           // +0x377 the level picked is the boss
};

// 0x0047bee0 (DAT_0070c18c): writes what ReadLevelTrailer reads, for the
// newest version (7).
void WriteLevelTrailer(File& file, TileLevel* level);

// 0x00467ff0 / 0x00467ed0 through the game object (what the cutscene
// player calls).
void SetGameLayersVisible(bool visible);
// The animal layer takes layer 0's colour (+0x36c) and shader value (+0x37c).
void SetAnimalLayerColour(const float* colour, float shaderParam);

extern GSuperMeatBoy* g_game;   // DAT_0070a1a0

extern int g_gameShown;         // DAT_0070a1c8 1 between ShowGame and HideGame

// 0x0046a0d0: "p" and escape in a level: opens or closes the pause menu.
void OnPauseKey(::KeyState* key, void*);
void BindPauseKeys();
// 0x00469ee0: back to the chapter map (backspace in a level; the level
// end's keys).
void OnLevelQuitKey(::KeyState* key, void*);

// DAT_0070a24c: a full-screen colour over everything (drawn by the last
// layer). Fading out, it holds the colour `hold` seconds, then clears in
// `length` seconds; fading in, it covers the screen in `length` seconds.
struct ScreenFade
{
    float hold = 0.0f;         // +0x00
    float length = 0.0f;       // +0x04
    float colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // +0x08 its alpha is how far the fade is
    int   clearing = 0;        // +0x18 1: from the colour to the game

    // 0x004693f0: the screen in `colour` for `hold` seconds, then clearing.
    void Start(float hold, float length, const float* colour);
    // 0x004693c0: covers the screen with `colour` in `length` seconds.
    void Cover(float length, const float* colour);
    // 0x00468a80: one step and the colour drawn; false when nothing is
    // drawn.
    bool Draw();
};
extern ScreenFade g_screenFade;
extern int g_levelIndex;        // DAT_0070a348 the chapter's level to load next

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
static const int kMusicVolumeDefault = 50;   // DAT_006f915c
static const int kSoundVolumeDefault = 70;   // DAT_006f9160
extern int g_musicVolume;   // DAT_006f9154
extern int g_soundVolume;   // DAT_006f9158
// 0x00468d50: the cover over a level has gone: the keys, and the controls
// help in 1-1 to 1-3.
void OnLevelUncovered(void*, int, int);
extern int g_levelUncovered;    // DAT_0070a1dc the level is in view (its cover has gone)
extern int g_oldSaveFound;      // DAT_0070c168 "oldost": a savegame.dat existed on first run

} // namespace SMB_1
