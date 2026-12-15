// The game camera (Src\Camera.cpp): a perspective camera looking down +z
// from m_eye, plus an orthographic matrix for the menus and cutscenes.
#pragma once

#include "Matrix.h"

namespace SMB_1 {

class Camera
{
public:
    // 0x005044f0: eye (0, 0, -1), up +y, a 90 degree field of view, the
    // window's aspect, near 1, far 10000; mode 1.
    Camera();

    // 0x005047e0: sets the ortho matrix and switches to mode 2.
    void SetOrtho(float top, float bottom, float left, float right, float zNear, float zFar);

    // 0x00504750: mode 1 sends the perspective projection and view
    // (MATRIX 3 and 2, all four matrices used); any other mode sends the
    // ortho matrix as MATRIX 3 and clears MATRIX 2 (matrix mode 0 skips
    // it anyway). `mode` 0 keeps the current mode.
    void Apply(int mode);

    // 0x00504850: rebuilds the projection and view from the fields below,
    // and the half size of the view at z = 0.
    void UpdateMatrices();
    // 0x00504970: UpdateMatrices if a field changed.
    void UpdateIfDirty() { if (m_dirty) UpdateMatrices(); }

    // 0x005046c0: the point at depth `z` under screen position `ndc`
    // (-1..1 on both axes).
    void ScreenToWorld(float* out, const float* ndc, float z) const;

    Matrix44 m_projection;   // +0x000
    Matrix44 m_view;         // +0x040
    Matrix44 m_viewProj;     // +0x080 view * projection
    Matrix44 m_ortho;        // +0x0c0
    float m_eye[4] = { 0.0f, 0.0f, -1.0f, 0.0f };   // +0x100
    float m_at[4] = {};                             // +0x110
    float m_up[4] = { 0.0f, 1.0f, 0.0f, 0.0f };    // +0x120
    float m_fov = 1.5707964f;    // +0x130 vertical, radians
    float m_fovY = 1.5707964f;   // +0x134 used for the camera's limits
    float m_aspect = 1.0f;       // +0x138
    float m_near = 1.0f;         // +0x13c
    float m_far = 10000.0f;      // +0x140
    float m_viewHalfSize[2] = {};// +0x144 box (0x00518370): the half size of the view at z = 0
    int   m_dirty = 1;           // +0x1d8
    int   m_mode = 1;            // +0x1dc
};

// The camera the game object keeps at +0x20 ((DAT_0070a1a0)+0x20). The
// game object is not rebuilt that far yet, so it lives here.
Camera& GameCamera();

} // namespace SMB_1
