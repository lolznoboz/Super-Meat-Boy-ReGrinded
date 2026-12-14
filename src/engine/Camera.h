// The game camera (Src\Camera.cpp). Only the parts the loading screen
// needs are rebuilt: the orthographic projection and handing the matrices
// to Graphics.
#pragma once

#include "Matrix.h"

namespace SMB_1 {

class Camera
{
public:
    Camera();

    // 0x005047e0: sets the ortho matrix and switches to mode 2.
    void SetOrtho(float top, float bottom, float left, float right, float zNear, float zFar);

    // 0x00504750: mode 1 sends the perspective projection and view
    // (MATRIX 3 and 2, all four matrices used); any other mode sends the
    // ortho matrix as MATRIX 3 and clears MATRIX 2 (matrix mode 0 skips
    // it anyway). `mode` 0 keeps the current mode.
    void Apply(int mode);

    Matrix44 m_projection;   // +0x000
    Matrix44 m_view;         // +0x040
    Matrix44 m_ortho;        // +0x0c0
    int      m_mode = 0;     // +0x1dc
};

// The camera the game object keeps at +0x20 ((DAT_0070a1a0)+0x20). The
// game object is not rebuilt that far yet, so it lives here.
Camera& GameCamera();

} // namespace SMB_1
