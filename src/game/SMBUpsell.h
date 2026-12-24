// SMB_1::SMBUpsell (vtable 0x0068550c, 0x80 bytes, SuperMeatBoy\Src\
// SMBPopupMenu.cpp): the demo's "buy the game" screen. It is drawn in the
// place of a message box. The PC game never turns its demo on; here the
// start option -demo does.
#pragma once

#include "SMBPopupMenu.h"

namespace SMB_1 {

class SMBUpsell : public SMBPopupMenu
{
public:
    void Init() override;     // 0x004d03b0 (its vtable +0x08)
    // 0x004cf710. `demoEnded` 1 (+0x7a, +0x7b): "demooutro.am" plays first
    // and "Continue" stands where "Exit Game" does.
    void Show(bool demoEnded);

    // 0x004d0850
    void Draw(int state);
    // 0x004d1160 / 0x004d1190: the A button.
    void Leave();
    // 0x004d1130: the X button.
    void Unlock();

private:
    FlashLibraryInstance* m_outro = nullptr;     // +0x68 the first clip of demooutro.am
    FlashLibraryInstance* m_overlay = nullptr;   // +0x70 the first clip of buyoverlay.am
    bool                  m_demoEnded = false;   // +0x7a
    bool                  m_playOutro = false;   // +0x7b
};

} // namespace SMB_1
