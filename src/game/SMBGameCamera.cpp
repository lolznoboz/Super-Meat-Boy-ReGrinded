// The level camera (SuperMeatBoy\Src\SuperMeatBoy.cpp)
#include "SMBGameCamera.h"
#include "MeatBoyCharactor.h"
#include "SMBBoss.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/LevelBase.h"

#include <math.h>

namespace SMB_1 {

static const float kQuarterPi = 0.785398185f;   // 0x3f490fdb
static const float kWideAspect = 1.77777779f;    // 0x3fe38e39

// 0x00462360
SMBGameCamera::SMBGameCamera()
{
    Camera& c = GameCamera();
    c.m_fov = kQuarterPi;
    c.m_aspect = kWideAspect;   // TODO: dev mode uses the window's (0x00455190)
    c.m_eye[0] = 0.0f; c.m_eye[1] = 0.0f; c.m_eye[2] = -800.0f; c.m_eye[3] = 0.0f;
    c.m_at[0] = c.m_at[1] = c.m_at[2] = c.m_at[3] = 0.0f;
    c.m_up[0] = 0.0f; c.m_up[1] = 1.0f; c.m_up[2] = 0.0f; c.m_up[3] = 0.0f;
    c.m_near = 1.0f;
    c.m_far = 10000.0f;
    c.m_dirty = 1;
}

// 0x00462a20
void SMBGameCamera::ResetPoints(const float* start)
{
    for (CameraPoint& p : m_points)
        p = CameraPoint();
    m_first = m_last = &m_points[0];
    m_first->position[0] = start[0];
    m_first->position[1] = start[1];
    m_first->position[2] = -500.0f;
    m_current = nullptr;
    m_railTime = 0.0f;
}

// 0x00462680
CameraPoint* SMBGameCamera::AddPoint(const CameraPoint& point)
{
    for (CameraPoint& p : m_points) {
        if (p.prev != nullptr || p.next != nullptr || &p == m_first)
            continue;
        p = point;
        p.prev = m_last;
        p.next = nullptr;
        if (!m_first)
            m_first = &p;
        if (m_last)
            m_last->next = &p;
        m_last = &p;
        return &p;
    }
    return nullptr;
}

static void Lerp4(float* out, const float* a, const float* b, float t)   // 0x004622c0
{
    for (int i = 0; i < 4; ++i)
        out[i] = a[i] + (b[i] - a[i]) * t;
}

// 0x004627c0
void SMBGameCamera::RemovePoint(CameraPoint* point)
{
    if (point->next)
        point->next->prev = point->prev;
    else
        m_last = point->prev;
    if (point->prev)
        point->prev->next = point->next;
    else
        m_first = point->next;
    if (m_current == point)
        m_current = nullptr;
    *point = CameraPoint();
}

void SMBGameCamera::Snap()
{
    m_railTime = 0.0f;
    m_segmentStart = 0.0f;
    m_segmentEnd = (m_first && m_first->next) ? m_first->next->time : 0.0f;
    m_current = m_first;
    m_mode = 0;
    m_shake = 0.0f;
    m_shakeTime = 0.0f;
    if (!m_first) {
        m_eye[0] = 0.0f;
        m_eye[1] = 0.0f;
        m_eye[2] = -500.0f;
        m_eye[3] = 0.0f;
        return;
    }
    m_eye[0] = m_first->position[0];
    m_eye[1] = m_first->position[1];
    m_eye[2] = m_first->position[2];
    m_eye[3] = 0.0f;
    // The camera itself goes there too, so its view box (which the
    // character's off-screen check reads) is right on the level's first
    // step. TODO: the level's bounds clamp, as in Update.
    Camera& c = GameCamera();
    c.m_eye[0] = m_eye[0]; c.m_eye[1] = m_eye[1]; c.m_eye[2] = m_eye[2]; c.m_eye[3] = 0.0f;
    c.m_at[0] = m_eye[0]; c.m_at[1] = m_eye[1]; c.m_at[2] = 0.0f; c.m_at[3] = 0.0f;
    c.m_dirty = 1;
    c.UpdateIfDirty();   // 0x00504970
}

// The rail part of 0x00462a90, for a level with several camera points: the
// camera goes from point to point, reaching each at its time, and stays at
// the last. While Meat Boy is ahead of it, it follows him instead.
float SMBGameCamera::FollowRail(float* from, float* to)
{
    if (m_current != m_last || m_railTime <= m_segmentEnd) {
        if (m_railTime > m_segmentEnd) {
            if (m_current && m_current->next)
                m_current = m_current->next;
            if (m_current && m_current->next) {
                m_segmentStart = m_current->time;
                m_segmentEnd = m_current->next->time;
            } else {
                m_segmentStart = m_railTime;
            }
        }
    } else {
        m_railTime = m_segmentEnd;
    }
    const CameraPoint* point = m_current ? m_current : m_first;
    const CameraPoint* next = point->next ? point->next : point;
    for (int i = 0; i < 4; ++i) {
        from[i] = point->position[i];
        to[i] = next->position[i];
    }
    float t = 0.0f;
    if (m_segmentEnd > 0.0f && m_segmentEnd != m_segmentStart) {   // (the original divides by 0)
        t = (m_railTime - m_segmentStart) / (m_segmentEnd - m_segmentStart);
        if (t > 1.0f)
            t = 1.0f;
    }

    float target[4] = {};
    LevelTarget(target);
    float at[4];
    Lerp4(at, from, to, t);
    float ahead = (to[0] - from[0]) * (target[0] - at[0]) + (to[1] - from[1]) * (target[1] - at[1]);
    if (ahead > 0.0f) {
        to[0] = target[0];
        to[1] = target[1];
    } else if (ahead == 0.0f && g_aspectMode == 2) {
        // A window less wide than 16:9 pans sideways over what it cuts off.
        const Camera& c = GameCamera();
        float full = fabsf(tanf(c.m_fovY * 0.5f) * at[2]) * kWideAspect;
        float shown = fabsf(tanf(c.m_fov * 0.5f) * at[2]) * c.m_aspect;
        float reach = fabsf(shown - full);
        float x = target[0];
        if (x > from[0] + reach)
            x = from[0] + reach;
        if (x < from[0] - reach)
            x = from[0] - reach;
        to[0] = x;
    } else {
        return t;
    }
    to[2] = at[2];
    to[3] = 0.0f;
    for (int i = 0; i < 4; ++i)
        from[i] = m_eye[i];
    return 0.25f;
}

// 0x00466c60: what the boss wants shown, else Meat Boy's position; the
// level start without him.
void SMBGameCamera::LevelTarget(float* to) const
{
    if (g_boss) {
        g_boss->CameraTarget(to);
    } else if (g_game->m_player) {
        to[0] = g_game->m_player->CameraTarget()[0];
        to[1] = g_game->m_player->CameraTarget()[1];
    } else if (g_game->m_level) {
        to[0] = g_game->m_level->m_start[0];
        to[1] = g_game->m_level->m_start[1];
    }
}

// 0x00462a90
void SMBGameCamera::Update()
{
    Camera& c = GameCamera();
    c.m_aspect = kWideAspect;   // TODO: dev mode (0x00455190)
    float aspect = c.m_aspect;
    c.m_fov = kQuarterPi;
    c.m_fovY = kQuarterPi;
    if (g_aspectMode == 1) {
        c.m_fov = kQuarterPi / (g_aspectExtra + 1.0f);
        c.m_aspect = aspect * (g_aspectExtra + 1.0f);
    } else if (g_aspectMode == 2) {
        c.m_aspect = aspect / (g_aspectExtra + 1.0f);
    }

    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (m_following == 1 && m_mode == 0 && level) {
        float distance = -500.0f;
        float from[4] = {};
        float to[4] = {};
        float t = 0.0f;
        if (m_first && m_first->next == nullptr) {
            from[0] = m_eye[0]; from[1] = m_eye[1]; from[2] = m_eye[2]; from[3] = m_eye[3];
            LevelTarget(to);
            to[2] = m_first->position[2];
            t = 0.25f;
            if (m_jump) {
                // Through a portal: straight there, from Meat Boy himself
                // (his camera target is only set on his next move).
                if (g_game->m_player) {
                    to[0] = g_game->m_player->m_position[0];
                    to[1] = g_game->m_player->m_position[1];
                }
                t = 1.0f;
                m_jump = 0;
            }
            bool wide = g_aspectMode == 2 &&
                        fabsf(level->m_boundsMax[0] - level->m_boundsMin[0]) >
                        fabsf(level->m_boundsMax[1] - level->m_boundsMin[1]);
            float z = m_first->position[2];
            if (z < -799.0f || (wide && z < -699.0f))
                distance = z;
        } else if (m_first) {
            t = FollowRail(from, to);
            distance = from[2] + (to[2] - from[2]) * t;
        }

        // Keep the view inside the level's bounds; a level smaller than
        // the view is centred instead.
        float halfH = fabsf(tanf(c.m_fov * 0.5f) * distance);
        float halfHY = fabsf(tanf(c.m_fovY * 0.5f) * distance);
        const float* bmin = level->m_boundsMin;
        const float* bmax = level->m_boundsMax;
        float boundsW = fabsf(bmax[0] - bmin[0]);
        float boundsH = fabsf(bmax[1] - bmin[1]);
        float centreX = boundsW * 0.5f + bmin[0];
        float centreY = boundsH * 0.5f + bmin[1];
        float viewH = halfH * 2.0f;
        float viewW = viewH * c.m_aspect;
        float spanW = viewW < boundsW ? boundsW : viewW;
        float spanH = boundsH <= viewH ? viewH : boundsH;
        float minW = halfHY * 2.0f * aspect;
        float minH = halfHY * 2.0f;
        float limitW = boundsW <= minW ? minW : boundsW;
        float limitH = boundsH <= minH ? minH : boundsH;
        float lowY = centreY - limitH * 0.5f + halfH;
        float highY = centreY + limitH * 0.5f - halfH;
        float lowX = centreX - limitW * 0.5f + c.m_aspect * halfH;
        float highX = centreX + limitW * 0.5f - c.m_aspect * halfH;

        float p[4];
        Lerp4(p, from, to, t);
        float x, y;
        if (viewW <= spanW) {
            x = p[0] < highX ? p[0] : highX;
            if (x < lowX)
                x = lowX;
        } else {
            x = centreX;
        }
        if (viewH <= spanH) {
            y = p[1] < highY ? p[1] : highY;
            if (y < lowY)
                y = lowY;
        } else {
            y = centreY;
        }
        c.m_eye[0] = x; c.m_eye[1] = y; c.m_eye[2] = p[2]; c.m_eye[3] = 0.0f;
        c.m_at[0] = x; c.m_at[1] = y; c.m_at[2] = 0.0f; c.m_at[3] = 0.0f;
        c.m_dirty = 1;
        m_eye[0] = x; m_eye[1] = y; m_eye[2] = p[2]; m_eye[3] = 0.0f;
        m_railTime += (float)g_engine->TimeStep();
    } else if (m_mode == 3 && g_game && g_game->m_player) {
        // The end of a level: towards Meat Boy (0x0046b3a0(1), the one
        // played, not a ghost), a little above him, moving in a tenth of
        // the way and closer each frame.
        const float* at = g_game->m_player->m_position;
        float target[2] = { at[0], at[1] + 30.0f };
        float x = (target[0] - c.m_eye[0]) * 0.1f + c.m_eye[0];   // 0x00462310
        float y = (target[1] - c.m_eye[1]) * 0.1f + c.m_eye[1];
        c.m_eye[0] = x; c.m_eye[1] = y;
        c.m_at[0] = x;  c.m_at[1] = y;
        c.m_eye[2] = c.m_eye[2] * 0.9f - 20.0f;
        c.m_dirty = 1;
        c.Apply(1);   // 0x00504750
    }
    if (m_shakeTime <= 0.0f) {
        c.UpdateIfDirty();   // 0x00504970
    } else {
        // Shaking: the view moves up by the amount and left or right at
        // random for this frame only.
        float eye[4], at[4];
        for (int i = 0; i < 4; ++i) {
            eye[i] = c.m_eye[i];
            at[i] = c.m_at[i];
        }
        RandomInt(0, 100);   // 0x00452f00, unused
        c.m_at[1] += m_shake;
        c.m_eye[1] += m_shake;
        if (RandomInt(0, 100) < 0x33) {
            c.m_at[0] += m_shake;
            c.m_eye[0] += m_shake;
        } else {
            c.m_at[0] -= m_shake;
            c.m_eye[0] -= m_shake;
        }
        m_shakeTime -= (float)g_engine->TimeStep();
        if (m_shakeTime <= 0.0f) {
            for (int i = 0; i < 4; ++i) {
                c.m_eye[i] = eye[i];
                c.m_at[i] = at[i];
            }
        }
        c.m_dirty = 1;
        c.UpdateIfDirty();   // 0x00504970
        for (int i = 0; i < 4; ++i) {
            c.m_eye[i] = eye[i];
            c.m_at[i] = at[i];
        }
    }
    if (!g_engine->LoadingThreadRunning())
        c.Apply(1);
}

SMBGameCamera& LevelCamera()
{
    static SMBGameCamera camera;
    return camera;
}

} // namespace SMB_1
