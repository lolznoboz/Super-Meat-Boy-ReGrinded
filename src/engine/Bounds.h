// The 2D collision shapes (Src\Bounds.cpp). The original keeps a 0x94-byte
// shape: a type nibble at +0x00 (0 oriented box, 1 circle, 5 a list of
// shapes), its local and world matrices (+0x04, +0x44) and the box's half
// size (+0x8c); a circle keeps its radius at +0x04 and centre at +0x08.
// Only the parts the game uses are rebuilt: the box and the circle.
#pragma once

#include "Matrix.h"

namespace SMB_1 {

enum BoundsType
{
    BOUNDS_BOX = 0,
    BOUNDS_CIRCLE = 1,
};

struct Bounds2D
{
    int   type = BOUNDS_BOX;
    float centre[2] = {};
    // The 2x2 part of the world matrix (+0x44, +0x48, +0x54, +0x58):
    // m[0] m[1] / m[2] m[3]. The distance test measures along its rows and
    // the nearest-point test along its columns, as the original does; the
    // two agree for a box that is not turned.
    float m[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
    float half[2] = {};                // box half size along its axes
    float radius = 0.0f;               // circle

    // 0x00517c80 / 0x00518370: a box of half size `half` turned by
    // `angle` radians about `centre`.
    void SetBox(const float centre[2], float angle, const float half[2]);
    // A circle (the type nibble 1 that 0x00502520 builds on the stack).
    void SetCircle(const float centre[2], float radius);
};

// 0x005190c0: the point of `box` nearest to `p`.
void ClosestPointOnBox(const Bounds2D& box, const float p[2], float out[2]);
// 0x005191d0: the squared distance from `p` to `box`, measured along the
// box's axes.
float SquaredDistanceToBox(const Bounds2D& box, const float p[2]);
// 0x0051a270: whether `p` is inside `box`.
bool BoxContains(const Bounds2D& box, const float p[2]);
// 0x005197d0: whether two shapes touch (box/box 0x0051a320, box/circle
// 0x0051a2c0, circle/circle 0x0051a180).
bool BoundsIntersect(const Bounds2D& a, const Bounds2D& b);

} // namespace SMB_1
