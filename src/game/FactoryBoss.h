// FactoryBoss (SuperMeatBoy\Src\FactoryBoss.cpp): the race against Brownie
// up chapter 3's boss level, with the salt rising after both. Brownie is a
// second player's character playing a recorded run, /Bosses/brownie.rpl.
#pragma once

#include "SMBBoss.h"

namespace SMB_1 {

class FlashLibraryInstance;
class MeatBoyCharactor;
class ReplayRecorder;

class FactoryBoss : public SMBBoss   // 0x128 bytes, vtable 0x0068729c
{
public:
    FactoryBoss();              // 0x004ec680
    ~FactoryBoss() override;    // 0x004ec850

    void Render() override;                                 // 0x004ec9f0
    void Update() override;                                 // 0x004ecb30
    bool HitTest(const Bounds2D& box) override;             // 0x004ec9a0
    void Reset() override;                                  // 0x004eca80
    void CameraTarget(float out[2]) const override;         // 0x004ec920
    void Position(float out[2]) const override;             // 0x004ec970
    // Die (0x004ec9e0) does nothing.

private:
    // The markers of boss3.smbl.
    enum
    {
        MARKER_SALT = 0,   // its object rides a path up the level: the top of the salt
        MARKER_END = 9,    // Meat Boy in its box has won
    };

    FlashLibraryInstance* m_salt = nullptr;   // +0x10c "saltboss", drawn on either side of the middle
    float m_time = 0.0f;                      // +0x110 seconds since the level started
    float m_saltHalfSize[2] = {};             // +0x114
    bool  m_outroStarted = false;             // +0x11c bit 31
    MeatBoyCharactor* m_brownie = nullptr;    // +0x120
    ReplayRecorder*   m_run = nullptr;        // +0x124
};

} // namespace SMB_1
