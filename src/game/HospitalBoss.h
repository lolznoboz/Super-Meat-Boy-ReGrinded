// HospitalBoss (SuperMeatBoy\Src\HospitalBoss.cpp): C.H.A.D., the monster
// in the blood that rises under Meat Boy through chapter 2's boss level.
#pragma once

#include "SMBBoss.h"

namespace SMB_1 {

class FlashLibraryInstance;

class HospitalBoss : public SMBBoss   // 0x174 bytes, vtable 0x0068753c
{
public:
    HospitalBoss();              // 0x004eee10
    ~HospitalBoss() override;    // 0x004ef010

    void Render() override;                                 // 0x004ef3c0
    void Update() override;                                 // 0x004ef610
    void Die() override;                                    // 0x004ef360
    bool HitTest(const Bounds2D& box) override;             // 0x004ef300
    void Reset() override;                                  // 0x004ef4e0
    void CameraTarget(float out[2]) const override;         // 0x004ef2a0
    void Position(float out[2]) const override;             // 0x004ef2d0

private:
    // The markers of boss2.smbl.
    enum
    {
        MARKER_LEVELS = 0,    // 0, 1 and 2: the heights the blood rises to
        MARKER_RISE_1 = 3,    // Meat Boy touching it raises the blood to level 1
        MARKER_RISE_2 = 4,    // ... and to level 2
        MARKER_LAST = 5,      // the last stretch
        MARKER_END = 6,       // where Bandage Girl waits; he is put on it
        MARKER_CHARGE = 8,    // the side the monster charges from
        MARKER_JUMP = 9,      // how far from the middle it jumps across
    };
    enum State
    {
        IDLE = 0,      // "bossidle1"
        DIVE = 1,      // "bossdive"
        JUMP = 2,      // "bossjump": straight up
        JUMP_SIDE = 3, // "bossjump2": over to a side
        APPEAR = 4,    // "bossappear"
        CHARGE = 5,    // "bosscharge": while the blood rises
        DYING = 7,     // "bossdeath"
    };

    // 0x004ef130 (inlined in Update and Reset for some states)
    void SetState(int state);

    FlashLibraryInstance* m_idle = nullptr;        // +0x10c
    FlashLibraryInstance* m_dive = nullptr;        // +0x110
    FlashLibraryInstance* m_jump = nullptr;        // +0x114
    FlashLibraryInstance* m_jumpSide = nullptr;    // +0x118
    FlashLibraryInstance* m_appear = nullptr;      // +0x11c
    FlashLibraryInstance* m_charge = nullptr;      // +0x120
    FlashLibraryInstance* m_death = nullptr;       // +0x128
    FlashLibraryInstance* m_current = nullptr;     // +0x12c
    FlashLibraryInstance* m_pool = nullptr;        // +0x130 "bloodpool"
    FlashLibraryInstance* m_poolRise = nullptr;    // +0x134 "bloodpool2", over it while it rises
    float m_rise = 1.0f;                 // +0x138 0 .. 1: between m_from and the level
    int   m_reached = 0;                 // +0x13c the last level the blood got to
    int   m_level = 0;                   // +0x140 the level it is at or rising to
    int   m_nextLevel = -1;              // +0x144 -1, or the one it rises to once the clip has ended
    float m_from[2] = {};                // +0x150
    int   m_stage = -1;                  // +0x158 the last of markers 3, 4 and 5 touched (1, 2, 3)
    int   m_outroStarted = 0;            // +0x164
    int   m_dying = 0;                   // +0x168 dies when its clip has ended
    int   m_poolRising = 0;              // +0x16c m_poolRise is drawn
    int   m_state = DIVE;                // +0x170
};

} // namespace SMB_1
