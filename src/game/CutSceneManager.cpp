// SuperMeatBoy\Src\SMBCutSceneManager.cpp
#include "CutSceneManager.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"

#include <stdio.h>

namespace SMB_1 {

GSMBCutSceneManager* g_cutSceneManager = nullptr;   // DAT_0070999c

// 0x00503c90: formats a localized string into the shared buffer
// (DAT_00711384) and puts it in the text field.
static void SetTextFieldString(FlashTextField* field, const wchar_t* text)
{
    static wchar_t buffer[0x400];
    if (!text) {
        field->m_emitter->SetText(L"");   // the original passes NULL here
        return;
    }
    _snwprintf(buffer, 0x400, L"%s", text);   // the original uses `text` as the format
    buffer[0x3ff] = L'\0';
    field->m_emitter->SetText(buffer);
}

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
            SetTextFieldString(m_loadingText, LocalizedText_Get(0xca));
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

// 0x00464070
void GSMBCutSceneManager::Render()
{
    g_graphics->ClearTexGens();
    g_graphics->ClearPixelStages();
    Set2DRenderStates();
    if (m_cutScenePlaying == 1) {
        // TODO: the cutscene (+0x390 instance, +0x3c0 overlay) on a camera
        // sized by +0x384 / +0x388, clearing the letterbox first.
    }
    // The original brackets this with 0x004fb230 / 0x004fb240 on
    // DAT_0070bf94 and points the sound position (DAT_0070c040) at
    // DAT_006f6360.
    DrawLoading();
    // DAT_006f6358 = +0x3a4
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
