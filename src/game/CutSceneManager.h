// GSMBCutSceneManager (SuperMeatBoy\Src\SMBCutSceneManager.cpp): a render
// layer that plays cutscenes and shows the loading screen. 0x3d4 bytes.
#pragma once

#include "engine/RenderLayer.h"

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class FlashTextField;

// What PlayCutScene is given (0x2c bytes on the caller's stack).
struct CutSceneDesc
{
    float                 width = 640.0f;      // [0] (replaced by 853 x 480)
    float                 height = 480.0f;     // [1]
    int                   fullSize = 1;        // [2]
    FlashLibraryInstance* clip = nullptr;      // [3] NULL: just call onFinished
    void (*onFinished)(void* arg, int skipped, int forced) = nullptr;   // [4]
    void*                 arg = nullptr;       // [5]
    int  (*skipPressed)(void* arg) = nullptr;  // [6] polled each frame
    void*                 skipArg = nullptr;   // [7]
    int                   loadingText = 0;     // [8] 1: show "loading" text, draw from a thread while loading
    int                   showLayers = 1;      // [9] 1: keep the game layers drawn (0x00467ff0), 0: hide them (0x00467ed0)
    int                   clearScreen = 1;     // [10] clear to black first
};

class GSMBCutSceneManager : public RenderLayer
{
public:
    // 0x00463f40: logs "Starting Cut Scene" ... "Finished Starting Cut
    // Scene".
    void Play(const CutSceneDesc& desc);
    // 0x00463cb0 / 0x00464780 (from the game's update): ends the cutscene
    // when its clip finishes or skip is pressed, logging "CutScene
    // Finished" and calling onFinished. Returns 1 when it ended.
    int Update();
    // 0x00463c70: ends the cutscene now (onFinished(arg, 1, 1)).
    void Stop();
    // 0x00463c40: no cutscene playing, and the game's layers shown.
    void Release();
    // 0x00463d60: a cutscene is playing (or the engine is loading).
    bool IsActive() const { return m_cutScenePlaying == 1; }

    // 0x004637f0: with loadingScreen == 1, loads <pc>/Menus/loading.am and
    // its "loading" text and clips.
    explicit GSMBCutSceneManager(int loadingScreen);

    // 0x00464070 (vtable slot 1): draws the playing cutscene, if any, then
    // the loading screen.
    void Render() override;

    // 0x00464730: shows the loading screen until HideLoading.
    void ShowLoading() { m_loadingTime = 100000; m_loadingShown = 0; }
    // 0x00463c60: the loading screen stays up for one more second.
    void HideLoading() { m_loadingTime = 0; }

    // 0x00464400: the icon ("loading2") over a loading screen. It hides the
    // word next to the icon, for good: the game's first load (the save
    // notice) already does, so "Loading" / "Saving" is never seen after it.
    void DrawLoadingIcon();

private:
    // 0x00464580: the "loading1" clip, on a 853 x 480 ortho camera, while
    // m_loadingTime > 0 or for the first second after.
    void DrawLoading();
    static void DrawWhileLoading();

public:

    CutSceneDesc          m_desc;                   // +0x384 (width +0x384, height +0x388, clip +0x390, ...)
    int                   m_framesShown = 0;        // +0x3b4
    FlashLibrary*         m_loadingLibrary = nullptr;  // +0x3b8
    FlashTextField*       m_loadingText = nullptr;     // +0x3bc "loading_l_ftex"
    FlashLibraryInstance* m_loading2 = nullptr;        // +0x3c0
    FlashLibraryInstance* m_loading1 = nullptr;        // +0x3c4
    int                   m_cutScenePlaying = 0;       // +0x3b0
    int                   m_loadingTime = 0;           // +0x3cc ms left
    int                   m_loadingShown = 1200;       // +0x3d0 ms since shown
};

extern GSMBCutSceneManager* g_cutSceneManager;   // DAT_0070999c

} // namespace SMB_1
