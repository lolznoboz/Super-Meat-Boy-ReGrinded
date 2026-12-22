// RaptureBoss (SuperMeatBoy\Src\RaptureBoss.cpp): Larries' Lament, the three
// maggots of chapter 5's boss level. They come up where Meat Boy stands,
// jump after him and are killed by luring them into the saws at the sides.
#pragma once

#include "SMBBoss.h"
#include "engine/SceneObject2D.h"

namespace SMB_1 {

class FlashLibraryInstance;

class RaptureBoss : public SMBBoss   // 0xa7c bytes, vtable 0x00687644
{
public:
    RaptureBoss();              // 0x004efb20
    ~RaptureBoss() override;    // 0x004efdf0

    void Render() override;                                 // 0x004f03f0
    void Update() override;                                 // 0x004f0cc0
    void Die() override;                                    // 0x004f03a0
    bool HitTest(const Bounds2D& box) override;             // 0x004f0160
    void Reset() override;                                  // 0x004f09c0
    void CameraTarget(float out[2]) const override;         // 0x004effb0
    void Position(float out[2]) const override;             // 0x004f0000

private:
    // The markers of boss5.smbl.
    enum
    {
        MARKER_GROUND = 0,    // a maggot shows above this height
        MARKER_BURST = 1,     // the height of the dirt's clips
        MARKER_LEFT = 3,      // the maggots stay between these two
        MARKER_RIGHT = 4,
        MARKER_BULLETS = 5,   // the height the bullets start at
    };
    enum MaggotState
    {
        UNDERGROUND_NEW = 0,  // to pick where it comes up
        BURST = 1,            // the dirt stirs before it jumps
        UNDERGROUND = 3,      // waits under Meat Boy
        SPIKES = 4,           // only its mouth comes up
        DYING = 5,            // goes up in pieces, head first
        GONE = 6,             // never set
        CROSS = 7,            // slides along the ground
        CROSS_START = 8,
        CROSS_END = 9,        // falls back in
        JUMP_START = 10,
        JUMP = 11,
        ENTER = 12,           // its head is in the ground
    };
    enum
    {
        NUM_MAGGOTS = 3,
        NUM_PARTS = 7,
        TRAIL_LENGTH = 21,
        MAX_EFFECTS = 20,
        MAX_BULLETS = 30,
    };

    // 0x190 bytes, constructor 0x004efa70. The body follows the head's path.
    struct Maggot : public SceneObject2D
    {
        int   state = UNDERGROUND_NEW;       // +0xd8
        float trail[TRAIL_LENGTH][2] = {};   // +0xdc where the head was
        // +0x184 (one word)
        int   trailIndex = 0;                // bits 0-11: the next one written
        int   trailCount = 0;                // bits 12-23
        int   deadParts = 0;                 // bits 24-30
        bool  slow = true;                   // bit 31: waits longer
        float timer = 0.0f;                  // +0x188 seconds
        float clipTime = 0.0f;               // +0x18c in the burst's or the spikes' clip
    };
    struct Effect   // 0x10 bytes, a clip played once
    {
        FlashLibraryInstance* clip = nullptr;
        float position[2] = {};
        float time = 0.0f;
    };
    struct Bullet   // 0x1c bytes
    {
        int   active = 0;
        float position[2] = {};
        float velocity[2] = {};
        float angle = 0.0f;
        float time = 0.0f;
    };

    void ResetMaggot(Maggot& maggot);   // 0x004f0a10
    void ResetMaggots();                // 0x004f0aa0
    void UpdateMaggot(Maggot& maggot);  // 0x004f0d70
    void UpdateBullets();               // 0x004f1350
    void RenderMaggot(Maggot& maggot);  // 0x004f0470
    void RenderEffects();               // 0x004f08d0
    void RenderBullets();               // 0x004f0920
    bool MaggotHits(const Bounds2D& box);           // 0x004f0230
    bool BulletHits(const Bounds2D& box) const;     // 0x004f0190
    void AddEffect(FlashLibraryInstance* clip, float x, float y);   // 0x004eff50
    void FireBullets(float x, float y);             // 0x004f0be0
    // The trail's entry for body part `part`, or NULL when the head has
    // not come that far.
    const float* PartPosition(const Maggot& maggot, int part) const;
    float ClampX(float x) const;

    FlashLibraryInstance* m_body[NUM_PARTS] = {};   // +0x10c "maggotbody0" .. (the head)
    FlashLibraryInstance* m_burst = nullptr;        // +0x128
    FlashLibraryInstance* m_burstOut = nullptr;     // +0x12c "burst12"
    FlashLibraryInstance* m_spikes = nullptr;       // +0x130 "attack1"
    FlashLibraryInstance* m_enterGround = nullptr;  // +0x134
    FlashLibraryInstance* m_death = nullptr;        // +0x138
    FlashLibraryInstance* m_bullet = nullptr;       // +0x13c "maggotbullet"
    int    m_killed = 0;                 // +0x140 bits 0-29
    bool   m_outroStarted = false;       // bit 30
    bool   m_dying = false;              // bit 31
    Maggot m_maggots[NUM_MAGGOTS];       // +0x144
    Effect m_effects[MAX_EFFECTS];       // +0x5f4
    Bullet m_bullets[MAX_BULLETS];       // +0x734
};

} // namespace SMB_1
