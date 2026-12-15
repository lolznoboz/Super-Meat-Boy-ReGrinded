// GMeatHUD (SuperMeatBoy\Src\MeatHUD.cpp): the in-game HUD layer, which
// also runs the startup sequence (the save notice and the two intro
// movies) and draws the title's "start" frame while they play. 0x3ec bytes.
#pragma once

#include "engine/RenderLayer.h"

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class FlashTextField;
class FontEmitter;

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
    // stopped. TODO: the unlock popups (+0x3ac ...).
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
    // shown. TODO: the popups (+0x3ac, +0x3d0, +0x3d4).
    void AfterUnlocks(void (*then)(void*, int, int));

    float           m_time = 0.0f;         // +0x384 the level timer, in seconds
    int             m_timerStopped = 1;    // +0x388
    int             m_mode = MODE_INTRO;   // +0x38c
    FlashTextField* m_timeText = nullptr;      // +0x3d8 "par"
    FlashTextField* m_bestText = nullptr;      // +0x3dc "time"
    FlashTextField* m_levelDoneText = nullptr; // +0x3e0 "levelcompletetext"
    FlashTextField* m_bandageText = nullptr;   // +0x3e4 "bandageget"
    FontEmitter*    m_emitter = nullptr;       // +0x3e8
};

// 0x00460ce0: frees the intro libraries once the intro has played.
void FreeIntroLibraries();

extern GMeatHUD* g_hud;   // DAT_007098d8
extern int g_beforeIntro;   // DAT_006f635c

} // namespace SMB_1
