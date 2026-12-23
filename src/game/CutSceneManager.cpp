// SuperMeatBoy\Src\SMBCutSceneManager.cpp
#include "engine/Audio.h"
#include "CutSceneManager.h"
#include "SuperMeatBoy.h"
#include "engine/Log.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/D3DGraphics.h"
#include "engine/Graphics.h"

#include <stdio.h>

namespace SMB_1 {

GSMBCutSceneManager* g_cutSceneManager = nullptr;   // DAT_0070999c

// 0x004637f0
GSMBCutSceneManager::GSMBCutSceneManager(int loadingScreen)
{
    if (loadingScreen == 1) {
        std::string path = PlatformPath("/Menus/loading.am");
        m_loadingLibrary = new FlashLibrary(path.c_str());
        m_loadingText = m_loadingLibrary->FindTextField("loading");
        m_loading2 = m_loadingLibrary->FindMovieClip("loading2");
        m_loading1 = m_loadingLibrary->FindMovieClip("loading1");
        if (m_loadingText)
            m_loadingText->SetText(LocalizedText_Get(0xca));
    }
    // TODO: creates a UILabel (0x00507330, DAT_00709994) sized from the
    // window height, then calls 0x00507860(0) and the label's slot 7.
}

// The render states the 2D screens start from: no depth writes, alpha
// blending (source alpha, inverse source alpha), no alpha test.
static void Set2DRenderStates()
{
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->SetRenderState(RS_ALPHAFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
}

// 0x00463f40
void GSMBCutSceneManager::Play(const CutSceneDesc& desc)
{
    Log_Printf(g_engineLog, "Starting Cut Scene");
    m_desc = desc;
    m_desc.width = 853.0f;
    m_desc.height = 480.0f;
    if (desc.clip == nullptr) {
        if (desc.onFinished) {
            m_cutScenePlaying = 0;
            desc.onFinished(desc.arg, 0, 0);
        }
    } else {
        m_cutScenePlaying = 1;
        desc.clip->Restart();
        if (desc.loadingText == 1) {
            if (m_loadingText)
                m_loadingText->SetText(LocalizedText_Get(0x11));
            // Keeps the cutscene moving while the game loads.
            g_engine->StartLoadingThread(&DrawWhileLoading);   // 0x004f85f0
        }
        SetGameLayersVisible(m_desc.showLayers == 1);
    }
    m_framesShown = 0;
    Log_Printf(g_engineLog, "Finished Starting Cut Scene");
}

// 0x00463cb0 (0x00464780 is the same, called from the game's update)
int GSMBCutSceneManager::Update()
{
    if (m_cutScenePlaying != 1)
        return 0;
    bool playing = m_desc.clip->IsPlaying();
    int skipped = 0;
    if (m_desc.skipPressed && m_desc.skipPressed(m_desc.skipArg) == 1 && m_framesShown > 1)
        skipped = 1;
    if (playing && !skipped)
        return 0;
    Log_Printf(g_engineLog, "CutScene Finished");
    m_cutScenePlaying = 0;
    SetGameLayersVisible(true);
    if (m_desc.onFinished)
        m_desc.onFinished(m_desc.arg, skipped, 0);
    return 1;
}

// 0x00463c70
void GSMBCutSceneManager::Stop()
{
    SetGameLayersVisible(true);
    m_cutScenePlaying = 0;
    if (m_desc.onFinished)
        m_desc.onFinished(m_desc.arg, 1, 1);
}

// 0x00463c40
void GSMBCutSceneManager::Release()
{
    m_cutScenePlaying = 0;
    SetGameLayersVisible(true);   // 0x00467ff0
}

// 0x00464070
void GSMBCutSceneManager::Render()
{
    g_graphics->ClearTexGens();
    g_graphics->ClearPixelStages();
    Set2DRenderStates();
    if (m_cutScenePlaying == 1) {
        if (m_desc.clearScreen == 1) {
            // Clears the whole window, letterbox included, so nothing
            // drawn before (the title under the intro) shows around the art.
            static const Color clearColor = { 0.0f, 0.0f, 0.0f, 0.0f };   // DAT_007099a4 (zeroed data)
            g_graphics->SetViewportMode(0);
            g_d3dGraphics->ResetViewport(0);          // thunk 0x00628530
            g_graphics->Clear(clearColor, 3);         // 0x004f2300
            g_graphics->SetViewportMode(1);
            g_d3dGraphics->ResetViewport(1);
        }
        // The camera fits the 853 x 480 art to the screen's aspect.
        float extra = g_aspectExtra;
        g_aspectExtra = 0.0f;
        float left, right, bottom, top;
        if (g_aspectMode == 2) {
            left = (m_desc.width * -0.5f) / (extra + 1.0f);
            right = (m_desc.width * 0.5f) / (extra + 1.0f);
            bottom = m_desc.height * -0.5f;
            top = m_desc.height * 0.5f;
        } else if (g_aspectMode == 1) {
            left = m_desc.width * -0.5f;
            right = m_desc.width * 0.5f;
            bottom = (m_desc.height * -0.5f) / (extra + 1.0f);
            top = (m_desc.height * 0.5f) / (extra + 1.0f);
        } else {
            left = m_desc.width * -0.5f;
            right = m_desc.width * 0.5f;
            bottom = m_desc.height * -0.5f;
            top = m_desc.height * 0.5f;
        }
        Camera& camera = GameCamera();
        camera.SetOrtho(top, bottom, left, right, -1.0f, 1.0f);
        camera.Apply(2);
        g_graphics->EditMatrix(0).SetIdentity();
        // The clip's sounds at a fixed volume (0x004fb230 / 0x004fb240;
        // the original points the sound position at DAT_006f6360, which a
        // fixed volume ignores).
        {
            AudioFixedVolumeScope fixedVolume;
            m_desc.clip->Render();
        }
        ++m_framesShown;
        g_aspectExtra = extra;
    }
    {
        AudioFixedVolumeScope fixedVolume;   // 0x004fb230 / 0x004fb240
        DrawLoading();
    }
    // DAT_006f6358 = +0x3a4
}

// 0x00464750: what the loading thread draws.
void GSMBCutSceneManager::DrawWhileLoading()
{
    g_cutSceneManager->Render();
    g_cutSceneManager->DrawLoadingIcon();
    g_cutSceneManager->DrawLoading();
}

// 0x00464400
void GSMBCutSceneManager::DrawLoadingIcon()
{
    if (!m_loadingLibrary || !m_loading2)
        return;
    Set2DRenderStates();
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);
    camera.Apply(2);
    g_graphics->EditMatrix(0).SetIdentity();
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 / 0x004fb240
    if (m_loadingText)
        m_loadingText->m_unk10 = 0;   // not drawn
    m_loading2->Render();
}

// 0x00464580
void GSMBCutSceneManager::DrawLoading()
{
    if (!m_loading1 || (m_loadingTime <= 0 && m_loadingShown >= 1000))
        return;
    Set2DRenderStates();
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);
    camera.Apply(2);
    g_graphics->EditMatrix(0).SetIdentity();
    m_loading1->Render();
    int step = g_engine->TimeStepMs();
    m_loadingTime -= step;
    m_loadingShown += step;
}

} // namespace SMB_1
