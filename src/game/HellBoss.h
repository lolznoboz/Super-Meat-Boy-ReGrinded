// HellBoss (SuperMeatBoy\Src\HellBoss.cpp): Little Horn, the demon of
// chapter 4's boss level. He goes through a fixed list of attacks and is
// hurt by the spikes at the end of his headlong one; the third time ends him.
#pragma once

#include "SMBBoss.h"

namespace SMB_1 {

class FlashLibraryInstance;

class HellBoss : public SMBBoss   // 0x2dc bytes, vtable 0x00687498
{
public:
    HellBoss();              // 0x004ee0c0
    ~HellBoss() override;    // 0x004ee340

    void Render() override;                                 // 0x004ee870
    void Update() override;                                 // 0x004eed10
    void Die() override;                                    // 0x004ee810
    bool HitTest(const Bounds2D& box) override;             // 0x004ee740
    void Reset() override;                                  // 0x004eea30
    void CameraTarget(float out[2]) const override;         // 0x004ee670
    void Position(float out[2]) const override;             // 0x004ee6c0

private:
    // The markers of boss4.smbl.
    enum
    {
        MARKER_BOSS = 0,         // where he is drawn
        MARKER_BOYS_LEFT = 1,    // the little Meat Boys fall from between these two
        MARKER_BOYS_RIGHT = 4,
    };
    enum State { ATTACKING = 0, WAITING = 1, DYING = 2 };
    enum
    {
        ATTACK_BOYS = 3,      // "attack4": dead Meat Boys come down
        ATTACK_LAST = 4,      // "attack5": he hurts himself
        NUM_ATTACKS = 5,
        NUM_STAGES = 3,       // how badly he is hurt
        MAX_PARTS = 5,
        NUM_ORDER = 11,
    };

    // An attack (0x48 bytes): the clips "<name><part>v<stage>", one after
    // another, with the ground shaking between them.
    struct Attack
    {
        int   numParts = 0;       // +0x00
        int   part = 0;           // +0x04
        float shake = 1.0f;       // +0x08 seconds
        FlashLibraryInstance* clips[NUM_STAGES][MAX_PARTS] = {};   // +0x0c

        void Load(const char* name, int parts, FlashLibrary* library);   // 0x004ee5d0
        void Free();        // 0x004ee450
        void Restart();     // 0x004eeb60
        // 0x004ee920: draws the part being played at `position`; false
        // when the attack is over.
        bool Render(int stage, const float position[2]);
    };

    void NextState();    // 0x004ee4b0
    void Hurt();         // 0x004ee700
    void DropBoys();     // 0x004eec50
    void RestartAttacks();   // 0x004eebc0

    FlashLibraryInstance* m_idle[NUM_STAGES] = {};   // +0x10c "idle1" ..
    FlashLibraryInstance* m_death = nullptr;         // +0x118 "attack52v3"
    int    m_outroStarted = 0;       // +0x11c
    int    m_dying = 0;              // +0x120
    int    m_state = WAITING;        // +0x124
    Attack m_attacks[NUM_ATTACKS];   // +0x128
    int    m_attack = 0;             // +0x290 the one played
    int    m_stage = 0;              // +0x294
    int    m_orderIndex = 0;         // +0x2d4 (the order itself is at +0x298)
    float  m_wait = 2.0f;            // +0x2d8 seconds until the next attack
};

} // namespace SMB_1
