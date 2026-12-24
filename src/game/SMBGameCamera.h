// The level camera (the game object's camera at +0x20, 0xd08 bytes,
// constructor 0x00462360, SuperMeatBoy\Src\SuperMeatBoy.cpp). The engine
// Camera is its base; this keeps the rest: the camera points a level
// defines (one point: follow Meat Boy; more: a rail the camera moves
// along) and the follow state.
#pragma once

namespace SMB_1 {

class TileLevel;

// One camera point (0x1c bytes).
struct CameraPoint
{
    float        position[4] = {};   // +0x00 x, y, z (the distance), unused
    float        time = 0.0f;        // +0x10 seconds to reach it
    CameraPoint* next = nullptr;     // +0x14
    CameraPoint* prev = nullptr;     // +0x18
};

class SMBGameCamera
{
public:
    enum { MAX_POINTS = 100 };

    // 0x00462360: a pi/4 field of view, 16:9, eye at z -800.
    SMBGameCamera();

    // 0x00462a20: one point at `start`, 500 back.
    void ResetPoints(const float* start);
    // 0x00462680: appends a point; NULL when all 100 are used.
    CameraPoint* AddPoint(const CameraPoint& point);
    // 0x004627c0: takes a point out (the editor; never the first).
    void RemovePoint(CameraPoint* point);

    // 0x00462a90 (from the render setup layer): moves towards its target
    // inside the level's bounds and sends the matrices.
    void Update();

    // 0x00462830: back on its first point at once, following again and
    // not shaking (the level start and a restart after a death).
    void Snap();
    // 0x00462760: zooms in on Meat Boy (the end of a level), not in a
    // warp zone (side 2 on), which goes straight on.
    void ZoomIn();
    // Meat Boy went through a portal: the next update goes straight to him
    // instead of a quarter of the way. (Not traced in the original; the
    // real game cuts to the far portal.)
    void JumpToPlayer() { m_jump = 1; }
    // 0x00462980: shakes by `amount` for `time` seconds.
    void Shake(float amount, float time) { m_shake = amount; m_shakeTime = time; }

private:
    void LevelTarget(float* to) const;
    // Fills where the camera moves from and to; returns how far along.
    float FollowRail(float* from, float* to);
public:
    CameraPoint  m_points[MAX_POINTS];   // +0x1e0
    CameraPoint* m_first = nullptr;      // +0xcd0
    CameraPoint* m_last = nullptr;       // +0xcd4
    int          m_mode = 0;             // +0xcd8 0 follow, 3 zooming in on Meat Boy (the end of a level)
    CameraPoint* m_current = nullptr;    // +0xcdc the rail point last passed
    float        m_eye[4] = {};          // +0xce0 where the eye was last frame
    int          m_following = 0;        // +0xcf0 set while the level is drawn
    float        m_railTime = 0.0f;      // +0xcf4
    float        m_segmentStart = 0.0f;  // +0xcf8
    float        m_segmentEnd = 0.0f;    // +0xcfc
    float        m_shake = 0.0f;         // +0xd00 how far a shake moves the camera
    float        m_shakeTime = 0.0f;     // +0xd04 seconds of shaking left
    int          m_jump = 0;             // JumpToPlayer: the next follow is all the way
};

SMBGameCamera& LevelCamera();

} // namespace SMB_1
