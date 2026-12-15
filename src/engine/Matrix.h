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

    // 0x004526b0(m, fov, aspect, near, far): left-handed perspective
    // projection, `fov` the vertical field of view in radians.
    void SetPerspective(float fov, float aspect, float zNear, float zFar)
    {
        for (int i = 0; i < 16; ++i)
            m[i] = 0.0f;
        float yScale = 1.0f / tanf(fov * 0.5f);
        m[5] = yScale;
        m[0] = yScale / aspect;
        m[10] = zFar / (zFar - zNear);
        m[11] = -((zNear * zFar) / (zFar - zNear));
        m[14] = 1.0f;
    }

    // 0x00452870(m, eye, at, up): left-handed view matrix. The vectors
    // have four components; the fourth takes part in the dot products.
    void SetLookAt(const float* eye, const float* at, const float* up)
    {
        float f[4] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2], at[3] - eye[3] };
        float len = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2] + f[3] * f[3]);
        if (len > 1e-05f)
            for (float& v : f) v /= len;
        float r[4] = { up[1] * f[2] - up[2] * f[1], up[2] * f[0] - up[0] * f[2], up[0] * f[1] - up[1] * f[0], 0.0f };
        len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (len > 1e-05f)
            for (float& v : r) v /= len;
        float u[3] = { f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0] };
        m[0] = r[0]; m[1] = r[1]; m[2] = r[2];
        m[3] = -(eye[0] * r[0] + eye[1] * r[1] + eye[2] * r[2] + eye[3] * r[3]);
        m[4] = u[0]; m[5] = u[1]; m[6] = u[2];
        m[7] = -(eye[0] * u[0] + eye[1] * u[1] + eye[2] * u[2]);
        m[8] = f[0]; m[9] = f[1]; m[10] = f[2];
        m[11] = -(eye[0] * f[0] + eye[1] * f[1] + eye[2] * f[2] + eye[3] * f[3]);
        m[12] = m[13] = m[14] = 0.0f;
        m[15] = 1.0f;
    }

    // 0x00451b50(m, scale, rotation, translation): rotation (a quaternion
    // x, y, z, w) times scale (x, y, z), then the translation. Any argument
    // may be NULL.
    void SetScaleQuatTranslate(const float* scale, const float* q, const float* translation)
    {
        float sx = scale ? scale[0] : 1.0f, sy = scale ? scale[1] : 1.0f, sz = scale ? scale[2] : 1.0f;
        float r[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        if (q) {
            float x = q[0], y = q[1], z = q[2], w = q[3];
            r[0] = 1 - 2 * (y * y + z * z); r[1] = 2 * (x * y - w * z);     r[2] = 2 * (x * z + w * y);
            r[3] = 2 * (x * y + w * z);     r[4] = 1 - 2 * (x * x + z * z); r[5] = 2 * (y * z - w * x);
            r[6] = 2 * (x * z - w * y);     r[7] = 2 * (y * z + w * x);     r[8] = 1 - 2 * (x * x + y * y);
        }
        m[0] = r[0] * sx; m[1] = r[1] * sy; m[2] = r[2] * sz;  m[3] = 0.0f;
        m[4] = r[3] * sx; m[5] = r[4] * sy; m[6] = r[5] * sz;  m[7] = 0.0f;
        m[8] = r[6] * sx; m[9] = r[7] * sy; m[10] = r[8] * sz; m[11] = 0.0f;
        m[12] = m[13] = m[14] = 0.0f;
        m[15] = 1.0f;
        if (translation) {
            m[3] = translation[0];
            m[7] = translation[1];
            m[11] = translation[2];
        }
    }

    // 0x00452520(out, in, m, point): transforms a 2D vector; `point`
    // adds the translation.
    void Transform2(float* out, const float* in, bool point) const
    {
        float w = point ? 1.0f : 0.0f;
        float x = in[0], y = in[1];
        out[0] = m[1] * y + m[0] * x + m[3] * w;
        out[1] = m[5] * y + m[4] * x + m[7] * w;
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
