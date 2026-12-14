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
        MODE_LEVEL_DONE = 7,
        MODE_LEVEL_DONE2 = 9,
        MODE_TIMER = 0xb,
        MODE_REPLAY = 0xd,
    };

    // 0x0045f8c0: loads the intro and HUD libraries and, outside dev mode,
    // starts the save notice cutscene.
    GMeatHUD();

    // 0x00461010 (vtable slot 1)
    void Render() override;

    // 0x00461bd0: intro mode, and adds the layer.
    void ShowIntro();

    int             m_unk384 = 0;          // +0x384
    int             m_unk388 = 1;          // +0x388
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
