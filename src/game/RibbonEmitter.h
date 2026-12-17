// SMB_1::RibbonEmitter (vtable 0x00693fd8): a strip that follows a point,
// drawn with a width and colour that fade from its newest point to its
// oldest. Jill, Runman and Naija each trail one.
#pragma once

#include <stdint.h>

struct VertexBuffer;
struct VertexStream;

namespace SMB_1 {

// The creation block 0x0051c130 copies (0x2c bytes).
struct RibbonDesc
{
    float halfWidth[2];   // +0x00 newest, oldest
    float colour[2][4];   // +0x08 newest, oldest (r, g, b, a)
    int   numPoints;      // +0x28
};

class RibbonEmitter
{
public:
    explicit RibbonEmitter(const RibbonDesc& desc);   // 0x0051c130
    virtual ~RibbonEmitter();                         // 0x0051c240

    // 0x0051c330: `point` becomes the newest point.
    void AddPoint(const float* point);
    virtual void Draw();      // +0x04, 0x0051c500
    virtual void Build();     // +0x08, 0x0051c5a0: refills the strip
    virtual void Restart();   // +0x0c, 0x0051c580: forgets every point

private:
    void CreateBuffers();     // 0x0051c380 (also the device-created callback)
    void ReleaseBuffers();    // 0x0051c480 (the device-released callback)

    float*        m_points = nullptr;       // +0x0c numPoints x float2
    float         m_halfWidth[2] = {};      // +0x10
    float         m_colour[2][4] = {};      // +0x18
    int           m_numPoints = 0;          // +0x38
    int           m_next = 0;               // +0x3c where the next point goes
    int           m_count = 0;              // +0x40 points held
    VertexBuffer* m_writeBuffer = nullptr;  // +0x44
    VertexBuffer* m_drawBuffer = nullptr;   // +0x48
    VertexStream* m_stream = nullptr;       // +0x4c
};

} // namespace SMB_1
