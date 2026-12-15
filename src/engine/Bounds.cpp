// Src\Bounds.cpp: the 2D collision shapes.
#include "Bounds.h"

namespace SMB_1 {

// 0x00517c80 (with 0x00518370): the world matrix is a rotation by `angle`
// (0x00452280) placed at `centre`.
void Bounds2D::SetBox(const float c[2], float angle, const float h[2])
{
    type = BOUNDS_BOX;
    half[0] = h[0];
    half[1] = h[1];
    Matrix44 world;
    world.SetScaleRotateTranslate(nullptr, &angle, c);
    m[0] = world.m[0];
    m[1] = world.m[1];
    m[2] = world.m[4];
    m[3] = world.m[5];
    centre[0] = world.m[3];
    centre[1] = world.m[7];
}

void Bounds2D::SetCircle(const float c[2], float r)
{
    type = BOUNDS_CIRCLE;
    centre[0] = c[0];
    centre[1] = c[1];
    radius = r;
}

// 0x005190c0
void ClosestPointOnBox(const Bounds2D& box, const float p[2], float out[2])
{
    float d[2] = { p[0] - box.centre[0], p[1] - box.centre[1] };
    out[0] = box.centre[0];
    out[1] = box.centre[1];
    for (int i = 0; i < 2; ++i) {
        float axis[2] = { box.m[i], box.m[2 + i] };   // a column
        float along = d[0] * axis[0] + d[1] * axis[1];
        if (along > box.half[i])
            along = box.half[i];
        else if (along < -box.half[i])
            along = -box.half[i];
        out[0] += axis[0] * along;
        out[1] += axis[1] * along;
    }
}

// 0x005191d0
float SquaredDistanceToBox(const Bounds2D& box, const float p[2])
{
    float d[2] = { p[0] - box.centre[0], p[1] - box.centre[1] };
    float sum = 0.0f;
    for (int i = 0; i < 2; ++i) {
        float axis[2] = { box.m[i * 2], box.m[i * 2 + 1] };   // a row
        float along = d[0] * axis[0] + d[1] * axis[1];
        float out = 0.0f;
        if (along < -box.half[i])
            out = box.half[i] + along;
        else if (along > box.half[i])
            out = along - box.half[i];
        sum += out * out;
    }
    return sum;
}

// 0x0051a270
bool BoxContains(const Bounds2D& box, const float p[2])
{
    float nearest[2];
    ClosestPointOnBox(box, p, nearest);
    float dx = nearest[0] - p[0], dy = nearest[1] - p[1];
    return dx * dx + dy * dy < 0.0001f;
}

// 0x0051a320: the two boxes touch when the squared distances from each
// centre to the other box add up to no more than the squared distance
// between the centres. This is looser than an exact overlap test: boxes
// a little apart still count, as in the original.
static bool BoxBox(const Bounds2D& a, const Bounds2D& b)
{
    float da = SquaredDistanceToBox(b, a.centre);
    float db = SquaredDistanceToBox(a, b.centre);
    float dx = a.centre[0] - b.centre[0], dy = a.centre[1] - b.centre[1];
    return dx * dx + dy * dy >= da + db;
}

// 0x0051a2c0
static bool BoxCircle(const Bounds2D& box, const Bounds2D& circle)
{
    float nearest[2];
    ClosestPointOnBox(box, circle.centre, nearest);
    float dx = nearest[0] - circle.centre[0], dy = nearest[1] - circle.centre[1];
    return dx * dx + dy * dy <= circle.radius * circle.radius;
}

// 0x0051a180: the squared radii are added, not the radii.
static bool CircleCircle(const Bounds2D& a, const Bounds2D& b)
{
    float dx = b.centre[0] - a.centre[0], dy = b.centre[1] - a.centre[1];
    return dx * dx + dy * dy <= b.radius * b.radius + a.radius * a.radius;
}

// 0x005197d0. TODO: the shape lists (type 5).
bool BoundsIntersect(const Bounds2D& a, const Bounds2D& b)
{
    if (a.type == BOUNDS_BOX && b.type == BOUNDS_BOX)
        return BoxBox(a, b);
    if (a.type == BOUNDS_BOX && b.type == BOUNDS_CIRCLE)
        return BoxCircle(a, b);
    if (a.type == BOUNDS_CIRCLE && b.type == BOUNDS_BOX)
        return BoxCircle(b, a);
    if (a.type == BOUNDS_CIRCLE && b.type == BOUNDS_CIRCLE)
        return CircleCircle(a, b);
    return false;
}

} // namespace SMB_1
