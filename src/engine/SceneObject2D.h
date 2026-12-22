// SceneObject2D (vtable 0x00680790): an object that moves through a tile
// level: position, velocity and a box, integrated each frame and pushed
// out of the level's tiles. The characters (and other movers) derive from
// it. Only the fields the movement uses are rebuilt; offsets are the
// original's.
#pragma once

#include <stdint.h>

namespace SMB_1 {

// The contacts one collision step found (0x3c bytes; the character keeps
// its own at +0x7e0).
struct TileContacts
{
    const uint32_t* floorTile = nullptr;     // +0x00 the first tile hit moving up or down
    const uint32_t* floorTile2 = nullptr;    // +0x04 the second
    const uint32_t* wallTile2 = nullptr;     // +0x08 the second tile hit moving sideways
    const uint32_t* wallTile = nullptr;      // +0x0c the first
    int   ySide = 0;                         // +0x10 1 (moving up: a ceiling) or 2 (moving down: a floor)
    int   xSide = 0;                         // +0x14 8 (moving right) or 4 (moving left)
    float floorPoint[2] = {};                // +0x18 the centre of the tile probed for floorTile
    float floorPoint2[2] = {};               // +0x20
    float wallPoint2[2] = {};                // +0x28
    float wallPoint[2] = {};                 // +0x30
    int   skipWallTiles = 1;                 // +0x38 1 (as 0x00480860 sets it): a tile hit sideways is not tested again up or down
};

class SceneObject2D
{
public:
    virtual ~SceneObject2D() {}

    // 0x005177b0: one step of `dt` seconds.
    void Integrate(float dt);

    const float* HalfSize() const;   // the owner's (+0x44) when it has one

    // +0x44: an object whose box this one uses (its +0x8c / +0x90); TODO
    // what it is. NULL for the characters.
    const float* m_ownerHalfSize = nullptr;
    float m_speed = 0.0f;               // +0x64 |m_moveVelocity| after the last step
    float m_drag = 0.0f;                // +0x78 velocity lost per second while moving
    float m_restitution = 0.0f;         // +0x7c bounce off tiles (0 stops dead)
    int   m_dirty = 0;                  // +0x80
    float m_position[2] = {};           // +0x84
    float m_prevPosition[2] = {};       // +0x8c
    float m_velocity[2] = {};           // +0x9c
    float m_moveVelocity[2] = {};       // +0xa4 velocity + impulse, what moved it
    float m_impulse[2] = {};            // +0xac this step only
    float m_halfSize[2] = { 10.0f, 10.0f };   // +0xb4
    float m_acceleration[2] = {};       // +0xd0 this step only
};

} // namespace SMB_1
