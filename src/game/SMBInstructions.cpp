// SuperMeatBoy\Src\SMBInstructions.cpp
#include "SMBInstructions.h"
#include "CutSceneManager.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"

#include <stdio.h>

namespace SMB_1 {

SMBInstructions* g_instructions = nullptr;   // DAT_0070b02c

// The tab on the page shows a B even with the keyboard's pictures, but the
// original looks at D (as the pad's B).
static const int kKeyDismiss = 0x1b;

// 0x004d4530
SMBInstructions::SMBInstructions()
{
    // The pad's pictures when the player holds a pad (0x00505010).
    std::string path = PlatformPath(PlayerPad()->m_connected == 1 ? "/Inst/instxbox.am" : "/Inst/inst.am");
    m_library = new FlashLibrary(path.c_str());
    m_cutScenes = new GSMBCutSceneManager(0);
    g_instructions = this;
}

// 0x004d4680
SMBInstructions::~SMBInstructions()
{
    DeletePage();
    delete m_library;
    delete m_cutScenes;
}

// 0x004d46b0
void SMBInstructions::DeletePage()
{
    for (FlashLibraryInstance** clip : { &m_page2, &m_page1, &m_in, &m_out, &m_trans }) {
        delete *clip;
        *clip = nullptr;
    }
}

// 0x004d4a20
void SMBInstructions::LoadPage(int page)
{
    DeletePage();
    auto find = [&](const char* format) {
        char name[32];
        snprintf(name, sizeof(name), format, page);
        return m_library->FindMovieClip(name);
    };
    m_page1 = find("page%i-1");
    m_page2 = find("page%i-2");
    m_in = find("page%iin");
    m_out = find("page%iout");
    m_trans = find("page%itrans");
}

// 0x004d49f0
static int DismissPressed(void*)
{
    if (g_keyboard && g_keyboard->m_keys[kKeyDismiss].state == KEYSTATE_PRESSED)
        return 1;
    return PlayerPad()->m_buttons[PADBUTTON_B].state == KEYSTATE_PRESSED ? 1 : 0;
}

// Plays a clip over the level.
static void PlayPart(FlashLibraryInstance* clip, void (*then)(void*, int, int), bool canDismiss)
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = clip;
    desc.onFinished = then;
    desc.skipPressed = canDismiss ? DismissPressed : nullptr;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_instructions->m_cutScenes->Play(desc);
}

// 0x004d4930 (it only clears DAT_0070b028, which nothing reads).
static void OnOut(void*, int, int)
{
}

// 0x004d47f0: the page slides out.
static void SlideOut(void*, int, int)
{
    PlayPart(g_instructions->m_out, OnOut, false);
}

// 0x004d4940: the second part, again and again until it is dismissed.
static void ShowPart2(void*, int dismissed, int)
{
    if (dismissed == 1)
        SlideOut(nullptr, 0, 0);
    else
        PlayPart(g_instructions->m_page2, ShowPart2, true);
}

// 0x004d4750: the first part is over.
static void AfterPart1(void*, int, int)
{
    if (!g_instructions->m_page2)
        SlideOut(nullptr, 0, 0);
    else
        PlayPart(g_instructions->m_trans, ShowPart2, false);
}

// 0x004d4880
static void ShowPart1(void*, int dismissed, int)
{
    if (dismissed == 1)
        AfterPart1(nullptr, 0, 0);
    else
        PlayPart(g_instructions->m_page1, AfterPart1, true);
}

// 0x004d4af0
void SMBInstructions::Show()
{
    PlayPart(m_in, ShowPart1, false);
}

// 0x004d4720
void SMBInstructions::Hide()
{
    m_cutScenes->Release();   // 0x00463c40
}

// 0x004d4740
void SMBInstructions::Render()
{
    m_cutScenes->Render();
}

// 0x004d4b70
void SMBInstructions::Update()
{
    m_cutScenes->Update();   // 0x00464780
}

} // namespace SMB_1
