// SuperMeatBoy\Src\SMBInstructions.cpp
#include "SMBInstructions.h"
#include "CutSceneManager.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"
#include "engine/Win32/File.h"

#include <stdio.h>

namespace SMB_1 {

SMBInstructions* g_instructions = nullptr;   // DAT_0070b02c

// Not in the original: the packages in Inst for the other pads, by PadKind.
// Pads without one get "instxbox".
static const char* const kPadPackages[Platform::PAD_KIND_COUNT] = {
    nullptr, "instxboxone", "instps3", "instps4", "instps5",
};

static FlashLibrary* LoadPadPackage(const char* name)
{
    if (!name)
        return nullptr;
    const std::string base = PlatformPath("/Inst/") + name;
    for (const char* end : { ".am", ".tp", "_coords.itx" })
        if (!File::Exists((base + end).c_str(), 0))
            return nullptr;
    return new FlashLibrary((base + ".am").c_str());
}

// 0x004d4530
SMBInstructions::SMBInstructions()
{
    m_libraries[0] = new FlashLibrary(PlatformPath("/Inst/inst.am").c_str());
    m_libraries[1] = new FlashLibrary(PlatformPath("/Inst/instxbox.am").c_str());
    for (int kind = 0; kind < Platform::PAD_KIND_COUNT; ++kind)
        m_padLibraries[kind] = LoadPadPackage(kPadPackages[kind]);
    m_cutScenes = new GSMBCutSceneManager(0);
    g_instructions = this;
}

// 0x004d4680
SMBInstructions::~SMBInstructions()
{
    DeletePage();
    delete m_libraries[0];
    delete m_libraries[1];
    for (FlashLibrary* library : m_padLibraries)
        delete library;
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
    // The pad's pictures when the player holds a pad.
    const int pad = Input_PromptPad();
    FlashLibrary* library = m_libraries[pad >= 0 ? 1 : 0];
    if (pad >= 0 && m_padLibraries[pad])
        library = m_padLibraries[pad];
    auto find = [&](const char* format) {
        char name[32];
        snprintf(name, sizeof(name), format, page);
        return library->FindMovieClip(name);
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
    for (int key : kInstructionsKeys)
        if (g_keyboard && g_keyboard->m_keys[key].state == KEYSTATE_PRESSED)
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
