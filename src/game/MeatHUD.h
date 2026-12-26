// GMeatHUD (SuperMeatBoy\Src\MeatHUD.cpp): the in-game HUD layer, which
// also runs the startup sequence (the save notice and the two intro
// movies) and draws the title's "start" frame while they play. 0x3ec bytes.
#pragma once

#include "engine/RenderLayer.h"

#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class FlashTextField;
class FontEmitter;

// The unlock messages, in the order of the table at 0x006f6190.
enum UnlockMessage
{
    UNLOCK_4BIT = 0,
    UNLOCK_8BIT = 1,
    UNLOCK_4COLOR = 2,
    UNLOCK_HEADCRAB = 3,
    UNLOCK_MACHINARIUM = 4,
    UNLOCK_COMMANDERVIDEO = 5,
    UNLOCK_RUNMAN = 6,
    UNLOCK_NAIJA = 7,
    UNLOCK_MRMINECRAFT = 8,
    UNLOCK_VVVVVV = 9,
    UNLOCK_OGMO = 10,
    UNLOCK_JILL = 11,
    UNLOCK_THEKID = 12,
    UNLOCK_FLYWRENCH = 13,
    UNLOCK_MEATNINJA = 14,
    UNLOCK_BANDAGEGIRL = 15,        // never asked for
    UNLOCK_MEATWORLD = 16,
    UNLOCK_DARKWORLD = 17,          // never asked for
    UNLOCK_MEATNINJA_TAUNT = 18,    // Meat Ninja's rare taunt, no library of its own
    // The console characters (not in the PC game; their libraries are in
    // the PC data).
    UNLOCK_GISH = 19,
    UNLOCK_TIM = 20,
    UNLOCK_SPELUNKY = 21,
    UNLOCK_PINKKNIGHT = 22,
    UNLOCK_THENINJA = 23,
    UNLOCK_TEHINTERNETS = 24,       // the 360's 16
};

class GMeatHUD : public RenderLayer
{
public:
    // HUD modes (+0x38c).
    enum Mode
    {
        MODE_GAME = 1,
        MODE_INTRO = 5,        // set by ShowIntroPlayer
        MODE_INTRO_DRAWN = 6,  // after the first frame: draws the menu's "start" frame
        MODE_LEVEL_DONE = 7,     // "level complete", the bandage and the grade
        MODE_LEVEL_DONE2 = 9,
        MODE_TRANSITION = 0xc,   // on to the next level: nothing drawn
        MODE_TIMER = 0xb,        // playing: the level's name and the timer
        MODE_REPLAY = 0xd,       // the replay: the time, the par time and the keys
    };

    // 0x0045f8c0: loads the intro and HUD libraries and, outside dev mode,
    // starts the save notice cutscene.
    GMeatHUD();

    // 0x00461010 (vtable slot 1)
    void Render() override;

    // 0x00461bd0: intro mode, and adds the layer.
    void ShowIntro();

    // 0x00461cd0 (from the game's update): the level timer runs unless
    // stopped, and the waiting unlock messages play one by one.
    void Update();
    // 0x00461560
    void ResetTime() { m_time = 0.0f; }
    // 0x004609f0: 1 stops the level timer, 0 runs it.
    void StopTimer(int stopped) { m_timerStopped = stopped; }
    // 0x00461bb0: the level's name ("1-1: Hello World") over the timer.
    void ShowLevelName();
    // 0x00461b40: "level complete" (mode 7).
    void ShowLevelComplete();
    // 0x00461c20: the replay's HUD (mode 0xd).
    void ShowReplayHud();
    // 0x00460c00
    void ShowTransition() { m_mode = MODE_TRANSITION; }
    // 0x004614a0: runs `then` (0x00468e50 ...) once the unlock popups have
    // shown; its second argument is 1 when there were none.
    void AfterUnlocks(void (*then)(void*, int, int));
    // 0x00460900: "You Unlocked ..." waits for the next AfterUnlocks.
    void QueueUnlock(UnlockMessage message) { m_unlocks.push_back(message); }

    std::vector<int>      m_unlocks;                   // +0x3ac the messages waiting (UnlockMessage)
    FlashLibrary*         m_unlockLibrary = nullptr;   // +0x3c8 the message shown: its library
    FlashLibraryInstance* m_unlockClip = nullptr;      // +0x3cc and its clip
    void (*m_afterUnlocks)(void*, int, int) = nullptr; // +0x3d0
    int                   m_showUnlocks = 0;           // +0x3d4
    float           m_time = 0.0f;         // +0x384 the level timer, in seconds
    int             m_timerStopped = 1;    // +0x388
    int             m_mode = MODE_INTRO;   // +0x38c
    FlashTextField* m_timeText = nullptr;      // +0x3d8 "par"
    FlashTextField* m_bestText = nullptr;      // +0x3dc "time"
    FlashTextField* m_levelDoneText = nullptr; // +0x3e0 "levelcompletetext"
    FlashTextField* m_bandageText = nullptr;   // +0x3e4 "bandageget"
    FontEmitter*    m_emitter = nullptr;       // +0x3e8

private:
    void UpdateUnlocks();   // the first part of 0x00461cd0
};

// 0x00460ce0: frees the intro libraries once the intro has played.
void FreeIntroLibraries();

extern GMeatHUD* g_hud;   // DAT_007098d8
extern int g_beforeIntro;   // DAT_006f635c

// Part of 0x004c1560: the chapter and number in a level's file name.
void ParseLevelFile(const char* file, int* chapter, int* number);

} // namespace SMB_1
