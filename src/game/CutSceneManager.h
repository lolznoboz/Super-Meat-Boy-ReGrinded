// GSMBCutSceneManager (SuperMeatBoy\Src\SMBCutSceneManager.cpp): a render
// layer that plays cutscenes and shows the loading screen. 0x3d4 bytes.
#pragma once

#include "engine/RenderLayer.h"

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class FlashTextField;

class GSMBCutSceneManager : public RenderLayer
{
public:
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

private:
    // 0x00464580: the "loading1" clip, on a 853 x 480 ortho camera, while
    // m_loadingTime > 0 or for the first second after.
    void DrawLoading();

public:

    float                 m_unk384 = 1.0f;          // +0x384
    float                 m_unk388 = 1.0f;          // +0x388
    int                   m_unk3a8 = 1;             // +0x3a8
    int                   m_unk3ac = 1;             // +0x3ac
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
