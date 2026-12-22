// SMBBoss (SuperMeatBoy\Src\SMBBoss.cpp): the base of the chapters' bosses
// and the functions the game calls on the current one. A boss is made when
// its level (or its intro) starts, by the chapter being played, and lives
// until the outro has ended or the level is unloaded.
//
// A boss level places up to ten markers, objects with the palette's
// "bosspos0" .. "bosspos9" clips: where the boss starts, what it triggers
// and where the fight ends. What each one means is the boss's own business.
#pragma once

#include "engine/Bounds.h"
#include "engine/RenderLayer.h"

namespace SMB_1 {

class FlashLibrary;
class TileLevelSetPiece;

// A "bosspos%i" object (0x18 bytes).
struct BossMarker
{
    float position[2] = {};            // +0x00 the middle of its clip
    float half[2] = {};                // +0x08
    int   active = 0;                  // +0x10 1 until the boss has used it
    TileLevelSetPiece* obj = nullptr;  // +0x14
};

class SMBBoss : public RenderLayerObject   // vtable 0x006876f0
{
public:
    enum { MAX_MARKERS = 10 };

    SMBBoss() {}            // 0x004f13c0
    ~SMBBoss() override;    // 0x004f1480

    // void Render() override: vtable slot 1.
    virtual void Update() {}   // slot 2, once a step
    virtual void Die() {}      // slot 3
    // slot 4: whether the boss kills what is in `box`.
    virtual bool HitTest(const Bounds2D& box) { (void)box; return false; }
    // 0x004f19f0 (slot 5): the level starts over.
    virtual void Reset();
    // slot 6: what the camera follows during the fight.
    virtual void CameraTarget(float out[2]) const = 0;
    // slot 7: where the boss is.
    virtual void Position(float out[2]) const = 0;
    // 0x004f15b0 (slot 8)
    virtual void AddMarker(const float position[2], const float half[2], int index, TileLevelSetPiece* obj);

    // Whether the boss is drawn under the whole level (types 3 and 4)
    // instead of over its lights.
    bool DrawnBehindLevel() const { return m_kind == 3 || m_kind == 4; }

protected:
    // 0x004f1ab0: whether `point` is in marker `index`'s box.
    bool MarkerContains(int index, const float point[2]) const;
    // 0x004f1b00: whether `box` touches it.
    bool MarkerTouches(int index, const Bounds2D& box) const;

    FlashLibrary* m_library = nullptr;        // +0x10 /Bosses/<name>.am
    BossMarker    m_markers[MAX_MARKERS];     // +0x14
    int           m_lastMarker = -1;          // +0x104 the highest index placed
    int           m_kind = 0;                 // +0x108
};

extern SMBBoss* g_boss;   // DAT_0070b3e4

// 0x004f1600: makes boss `index` (0 .. 5; -1 the current chapter's) unless
// there is one already.
void Boss_Create(int index);
// 0x004f19c0
void Boss_Delete();
// The calls below do nothing without a boss.
void Boss_Render();   // 0x004f19e0 (from the boss layer)
void Boss_Update();   // 0x004f1aa0
void Boss_Reset();    // 0x004f1a70
bool Boss_HitTest(const Bounds2D& box);   // 0x004f1a80
void Boss_AddMarker(const float position[2], const float half[2], int index, TileLevelSetPiece* obj);   // 0x004f1590

} // namespace SMB_1
