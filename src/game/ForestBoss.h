// ForestBoss (SuperMeatBoy\Src\ForestBoss.cpp): Lil' Slugger, the chain saw
// machine that walks after Meat Boy through the burning forest of chapter
// 1's boss level.
#pragma once

#include "SMBBoss.h"

namespace SMB_1 {

class FlashLibraryInstance;

class ForestBoss : public SMBBoss   // 0x164 bytes, vtable 0x006873e4
{
public:
    ForestBoss();              // 0x004ed6f0
    ~ForestBoss() override;    // 0x004ed970

    void Render() override;                                 // 0x004edb20
    void Update() override;                                 // 0x004ede30
    void Die() override;                                    // 0x004edaa0
    bool HitTest(const Bounds2D& box) override;             // 0x004eda80
    void Reset() override;                                  // 0x004edd00
    void CameraTarget(float out[2]) const override;         // 0x004eda10
    void Position(float out[2]) const override;             // 0x004eda50

private:
    // The markers of boss1.smbl.
    enum
    {
        MARKER_START = 0,
        MARKER_END = 1,        // where it falls apart
        MARKER_CRITTERS = 2,   // 2, 3 and 4: Meat Boy passing one sets off the critters after it
        MARKER_CAMERA = 5,     // the height the camera stays at
    };
    enum State { WALKING = 0, DYING = 3 };

    int m_stepClips[2] = { -1, -1 };     // +0x10c "step1", "step2"
    int m_flashClips[2] = { -1, -1 };    // +0x114 "step1flash", "step2flash"
    int m_bloodyClips[2] = { -1, -1 };   // +0x11c "stepbloody1", "stepbloody2"
    FlashLibraryInstance* m_death = nullptr;      // +0x124 "death"
    FlashLibraryInstance* m_steps[2] = {};        // +0x128 "step1", "step2"
    FlashLibraryInstance* m_current = nullptr;    // +0x130 the step being taken
    float m_start[2] = {};               // +0x138
    float m_end[2] = {};                 // +0x140
    float m_position[2] = {};            // +0x148
    float m_scale[2] = { 1.0f, 1.0f };   // +0x150
    // +0x15c, one word of bit fields in the original.
    bool m_outroStarted = false;         // bit 0
    bool m_playerPassedEnd = false;      // bit 1
    int  m_flashFrames = 0;              // bits 2 .. 16: frames left of the hit flash
    bool m_bloody = false;               // bits 17 ..
    int  m_state = WALKING;              // +0x160
};

} // namespace SMB_1
