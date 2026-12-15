// Src\Camera.cpp
#include "Camera.h"
#include "Graphics.h"
#include "Window.h"

#include <math.h>

namespace SMB_1 {

// 0x005044f0
Camera::Camera()
{
    m_projection.SetIdentity();
    m_view.SetIdentity();
    m_viewProj.SetIdentity();
    if (g_window && g_window->Height() != 0)
        m_aspect = (float)g_window->Width() / (float)g_window->Height();
    UpdateMatrices();
    m_ortho.SetIdentity();
}

// 0x005047e0
void Camera::SetOrtho(float top, float bottom, float left, float right, float zNear, float zFar)
{
    m_mode = 2;
    m_ortho.SetOrtho(top, bottom, left, right, zNear, zFar);   // 0x00452780
}

// 0x00504850
void Camera::UpdateMatrices()
{
    m_projection.SetPerspective(m_fov, m_aspect, m_near, m_far);   // 0x004526b0
    m_view.SetLookAt(m_eye, m_at, m_up);                           // 0x00452870
    Matrix44::Multiply(m_viewProj, m_view, m_projection);          // 0x00451490
    float h = tanf(m_fovY * 0.5f) * (m_eye[2] - 0.0f);
    m_viewHalfSize[0] = fabsf(m_aspect * h);
    m_viewHalfSize[1] = fabsf(h);
    m_dirty = 0;
}

// 0x005046c0
void Camera::ScreenToWorld(float* out, const float* ndc, float z) const
{
    float h = tanf(m_fov * 0.5f) * (m_eye[2] - z);
    out[0] = -(ndc[0] * h * m_aspect) + m_eye[0];
    out[1] = ndc[1] * h + m_eye[1];
    out[2] = z;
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
