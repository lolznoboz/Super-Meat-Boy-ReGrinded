// SceneObject2D (Src\SceneObject2D.cpp)
#include "SceneObject2D.h"

#include <math.h>

namespace SMB_1 {

// 0x005177b0
void SceneObject2D::Integrate(float dt)
{
    m_prevPosition[0] = m_position[0];
    m_prevPosition[1] = m_position[1];
    m_velocity[0] += m_acceleration[0] * dt;
    m_velocity[1] += m_acceleration[1] * dt;
    if (m_speed > 0.0f) {
        float k = m_drag * dt;
        float d0 = m_velocity[0] * k, d1 = m_velocity[1] * k;
        m_velocity[0] -= d0;
        m_velocity[1] -= d1;
    }
    m_moveVelocity[0] = m_velocity[0] + m_impulse[0];
    m_moveVelocity[1] = m_velocity[1] + m_impulse[1];
    m_position[0] += m_moveVelocity[0] * dt;
    m_position[1] += m_moveVelocity[1] * dt;
    m_acceleration[0] = m_acceleration[1] = 0.0f;
    m_impulse[0] = m_impulse[1] = 0.0f;
    m_dirty = 1;
    m_speed = sqrtf(m_moveVelocity[0] * m_moveVelocity[0] + m_moveVelocity[1] * m_moveVelocity[1]);   // 0x00455260
}

const float* SceneObject2D::HalfSize() const
{
    return m_ownerHalfSize ? m_ownerHalfSize : m_halfSize;
}

} // namespace SMB_1
