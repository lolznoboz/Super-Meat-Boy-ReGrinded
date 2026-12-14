// Src\Camera.cpp (part)
#include "Camera.h"
#include "Graphics.h"

namespace SMB_1 {

Camera::Camera()
{
    m_projection.SetIdentity();
    m_view.SetIdentity();
    m_ortho.SetIdentity();
}

// 0x005047e0
void Camera::SetOrtho(float top, float bottom, float left, float right, float zNear, float zFar)
{
    m_mode = 2;
    m_ortho.SetOrtho(top, bottom, left, right, zNear, zFar);   // 0x00452780
}

// 0x00504750
void Camera::Apply(int mode)
{
    if (mode != 0 && mode != m_mode)
        m_mode = mode;
    if (m_mode == 1) {
        g_graphics->SetMatrix(3, &m_projection);
        g_graphics->SetMatrix(2, &m_view);
        g_graphics->SetMatrixMode(1);
        return;
    }
    g_graphics->SetMatrix(3, &m_ortho);
    g_graphics->SetMatrixMode(0);
    g_graphics->EditMatrix(2).SetIdentity();
}

Camera& GameCamera()
{
    static Camera camera;
    return camera;
}

} // namespace SMB_1
