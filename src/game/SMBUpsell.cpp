#include "SMBUpsell.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"
#include "engine/PopupMessage.h"
#include "engine/Engine.h"

#include <string>

namespace SMB_1 {

static SMBUpsell* g_upsell = nullptr;   // DAT_0070af94

static FlashLibrary* LoadLibrary(const char* path)
{
    std::string full = PlatformPath(path);   // 0x00453d80
    FlashLibrary* library = new FlashLibrary(full.c_str());
    library->m_ignorePause = 1;
    return library;
}

// 0x004d03b0. The original also loads "popupin", "popupout" and
// "popupidle" for a second form of the screen (+0x78 1: an achievement or
// avatar award the demo cannot give), which nothing on the PC opens.
void SMBUpsell::Init()
{
    m_library = LoadLibrary("/Menus/buyscreen.am");
    m_idle = m_library->FindMovieClip("idle");
    m_in = m_library->FindMovieClip("in");
    m_out = m_library->FindMovieClip("out");
    m_outro = LoadLibrary("/Intro/demooutro.am")->CreateInstance(0);      // 0x00501760
    m_overlay = LoadLibrary("/Menus/buyoverlay.am")->CreateInstance(0);
    g_upsell = this;
}

static void OnRender(void*, int state)
{
    g_upsell->Draw(state);   // 0x004d10a0
}

static void OnUpdate(void*)   // 0x004d10c0
{
}

static void OnLeaveKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_upsell->Leave();
}

static void OnUnlockKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_upsell->Unlock();
}

// 0x004d1030: the screen is up, its keys on top of the message box's.
static void OnShown(void*)
{
    for (Joystick& pad : g_pads) {
        pad.SetButtonCallback(PADBUTTON_X, OnUnlockKey, nullptr);
        pad.SetButtonCallback(PADBUTTON_A, OnLeaveKey, nullptr);
    }
    if (g_keyboard) {   // not in the original, whose demo is the 360's
        g_keyboard->SetCallback(0x76, OnLeaveKey, nullptr);   // space
        g_keyboard->SetCallback(0x6c, OnLeaveKey, nullptr);   // enter
        g_keyboard->SetCallback(0x8c, OnUnlockKey, nullptr);  // x
    }
}

static void PutRow(FlashLibrary* library, const char* name, int row)
{
    if (FlashTextField* field = library->FindTextField(name))   // 0x00501a60
        field->SetText(LocalizedText_Get(row));                 // 0x00503c90
}

// 0x004cf710
void SMBUpsell::Show(bool demoEnded)
{
    m_demoEnded = demoEnded;
    m_playOutro = demoEnded;
    m_idle->Restart();
    m_in->Restart();
    m_out->Restart();
    m_overlay->Restart();
    m_outro->Restart();

    PopupMessage_SetHooks(OnRender, OnUpdate);
    PopupMessageDesc desc;
    desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A;   // 0xe
    desc.title = L"BUy now";         // neither is ever drawn
    desc.text = L"buy the game";
    desc.okText = LocalizedText_Get(4);
    desc.onAccept = PopupMessage_Close;
    desc.onCancel = PopupMessage_Close;
    desc.onShown = OnShown;
    PopupMessage_Show(desc);   // 0x00454a20

    static const struct { const char* name; int row; } kTexts[] = {
        { "trial", 0x68 },    // "UNLOCK NOW!!!"
        { "text1", 0x62 }, { "text2", 0x63 }, { "text3", 0x64 },
        { "text4", 0x65 }, { "text5", 0x66 }, { "text6", 0x67 },
        { "unlock", 0xac },   // "Unlock Game"
        { "back", 10 },
    };
    for (const auto& text : kTexts)
        PutRow(m_library, text.name, text.row);
    PutRow(m_library, "quit", demoEnded ? 0x2d : 0x5c);   // "Continue" or "Exit Game"
}

// 0x004d0850: "in", "idle" and "out" by the message box's state, under the
// overlay; or the demo's outro, until it ends.
void SMBUpsell::Draw(int state)
{
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);   // 0x004f2dc0
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->SetRenderState(RS_ALPHAFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
    Matrix44 projection;
    projection.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);   // 0x00452780
    g_graphics->SetMatrix(3, &projection);
    g_graphics->SetMatrixMode(0);
    g_graphics->EditMatrix(2).SetIdentity();
    g_graphics->EditMatrix(0).SetIdentity();

    if (m_playOutro) {
        m_outro->Render();
        if (!m_outro->IsPlaying())
            m_playOutro = false;
        return;
    }
    SetButtonIcons(m_library, m_idle);
    if (state == POPUP_OPEN) {
        m_idle->Render();
    } else if (state == POPUP_OPENING) {
        m_in->Render();
        if (!m_in->IsPlaying())
            PopupMessage_SetState(POPUP_OPEN);
    } else if (state == POPUP_CLOSING) {
        m_out->Render();
        if (!m_out->IsPlaying())
            PopupMessage_SetState(POPUP_CLOSED);
    }
    m_overlay->Render();
}

void SMBUpsell::Leave()
{
    if (!m_demoEnded)
        g_game->RequestQuit();      // the game's +0x10 vtable +0x14
    else if (m_playOutro)
        m_playOutro = false;
    else
        PopupMessage_Cancel();      // 0x00454e00
}

// 0x004d1130: 0x004539f0 clears the demo flag, then 0x004669c0 has the game
// start over from the title.
void SMBUpsell::Unlock()
{
    if (m_playOutro)
        return;
    // The original (0x00454c60) does not give the keys back, as it starts
    // over from "press start".
    PopupMessage_SetState(POPUP_CLOSED);
    PopupMessage_Finish(1);
    g_menu->UnlockFullGame();
}

} // namespace SMB_1
