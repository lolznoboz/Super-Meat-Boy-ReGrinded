// SMBInstructions (SuperMeatBoy\Src\SMBInstructions.cpp): the "how to
// play" overlays shown in the first levels. 0x20 bytes.
#pragma once

#include "platform/PlatformInput.h"

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class GSMBCutSceneManager;

// The keys that dismiss the page and bring it back: D and B. The original
// only looks at D, though the page's tab shows a B (a deliberate change).
static const int kInstructionsKeys[2] = { 0x1b, 0x12 };

class SMBInstructions
{
public:
    // 0x004d4530
    SMBInstructions();
    // 0x004d4680
    ~SMBInstructions();

    // 0x004d4a20: takes the clips of `page` (the level, from 1).
    void LoadPage(int page);
    // 0x004d4af0: slides the page in; it stays, looping, until it is
    // dismissed (D, B or the pad's B).
    void Show();
    // 0x004d4720: takes it away at once.
    void Hide();
    // 0x004d4740
    void Render();
    // 0x004d4b70
    void Update();

    // +0x00 inst.am and instxbox.am. The original loads one, by whether a
    // pad is plugged in when the game starts.
    FlashLibrary*         m_libraries[2] = {};
    FlashLibraryInstance* m_page1 = nullptr;     // +0x04 "page%i-1"
    FlashLibraryInstance* m_page2 = nullptr;     // +0x08 "page%i-2", if the page has two parts
    FlashLibraryInstance* m_in = nullptr;        // +0x0c "page%iin"
    FlashLibraryInstance* m_out = nullptr;       // +0x10 "page%iout"
    FlashLibraryInstance* m_trans = nullptr;     // +0x14 "page%itrans", from the first part to the second
    int                   m_lastPage = 3;        // +0x18 the last level with a page
    GSMBCutSceneManager*  m_cutScenes = nullptr; // +0x1c its own player, without a loading screen

private:
    FlashLibrary* m_padLibraries[Platform::PAD_KIND_COUNT] = {};   // not in the original

    void DeletePage();   // 0x004d46b0
};

extern SMBInstructions* g_instructions;   // DAT_0070b02c

} // namespace SMB_1
