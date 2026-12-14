// 4x4 float matrix, row-major, translation in the last column (m[3],
// m[7], m[11]): points are column vectors, p' = M * p.
#pragma once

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
};
