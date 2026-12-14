// 4x4 float matrix, row-major, translation in the last column (m[3],
// m[7], m[11]): points are column vectors, p' = M * p.
#pragma once

#include <math.h>

struct Matrix44
{
    float m[16];

    // 0x00450920
    void SetIdentity()
    {
        for (int i = 0; i < 16; ++i)
            m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }

    // 0x00451490(out, a, b): out = b * a. Safe when out aliases a or b.
    static void Multiply(Matrix44& out, const Matrix44& a, const Matrix44& b)
    {
        Matrix44 r;
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col)
                r.m[row * 4 + col] = b.m[row * 4 + 0] * a.m[0 * 4 + col] + b.m[row * 4 + 1] * a.m[1 * 4 + col] +
                                     b.m[row * 4 + 2] * a.m[2 * 4 + col] + b.m[row * 4 + 3] * a.m[3 * 4 + col];
        out = r;
    }

    // 0x00451af0: identity with a 2D scale.
    void SetScale(float sx, float sy)
    {
        SetIdentity();
        m[0] = sx;
        m[5] = sy;
    }

    // 0x00452280: 2D scale, then rotation by `rotation` radians, then
    // translation. Any argument may be NULL.
    void SetScaleRotateTranslate(const float* scale, const float* rotation, const float* translation)
    {
        SetScaleSkewTranslateImpl(scale, rotation, rotation, translation);
    }

    // 0x004523d0: like SetScaleRotateTranslate, but the x and y axes turn
    // by separate angles (Flash skew): skew[0] turns the y axis, skew[1]
    // the x axis.
    void SetScaleSkewTranslate(const float* scale, const float* skew, const float* translation)
    {
        SetScaleSkewTranslateImpl(scale, skew ? &skew[1] : nullptr, skew, translation);
    }

    // 0x00452c90: moves the translation into the third column, the layout
    // the texture-transform shader constants use.
    void ToTextureTransform()
    {
        m[6] = m[7];
        m[2] = m[3];
        m[10] = m[11];
        m[11] = 0.0f;
        m[7] = 0.0f;
        m[3] = 0.0f;
    }

    // 0x00452780(m, top, bottom, left, right, near, far)
    void SetOrtho(float top, float bottom, float left, float right, float zNear, float zFar)
    {
        for (int i = 0; i < 16; ++i)
            m[i] = 0.0f;
        m[15] = 1.0f;
        m[0] = 2.0f / (right - left);
        m[10] = 2.0f / (zFar - zNear);
        m[5] = 2.0f / (top - bottom);
        m[11] = -((zNear + zFar) / (zFar - zNear));
        m[3] = -((left + right) / (right - left));
        m[7] = -((top + bottom) / (top - bottom));
    }

private:
    // xAngle turns the x axis (column 0), yAngle the y axis (column 1).
    void SetScaleSkewTranslateImpl(const float* scale, const float* xAngle, const float* yAngle,
                                   const float* translation)
    {
        m[0] = scale ? scale[0] : 1.0f;
        m[5] = scale ? scale[1] : 1.0f;
        m[1] = m[4] = m[8] = m[9] = m[12] = m[13] = 0.0f;
        if (xAngle && yAngle) {
            float sx = m[0], sy = m[5];
            m[0] = cosf(*xAngle) * sx;
            m[4] = sinf(*xAngle) * sx;
            m[1] = -(sinf(*yAngle) * sy);
            m[5] = cosf(*yAngle) * sy;
        }
        m[3] = translation ? translation[0] : 0.0f;
        m[7] = translation ? translation[1] : 0.0f;
        m[15] = 1.0f;
        m[11] = m[2] = m[6] = m[14] = 0.0f;
        m[10] = 1.0f;
    }
};
