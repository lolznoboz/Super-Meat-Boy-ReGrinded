// SMB_1::RibbonEmitter
#include "RibbonEmitter.h"

#include "engine/Graphics.h"
#include "engine/VertexBuffer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

static const uint32_t kVertexStride = 12;   // float2 position, D3DCOLOR

// 0x0046bfd0: a colour as the vertex format's D3DCOLOR.
static uint32_t PackColour(const float* c)
{
    uint32_t a = (uint32_t)(int)(c[3] * 255.0f), r = (uint32_t)(int)(c[0] * 255.0f);
    uint32_t g = (uint32_t)(int)(c[1] * 255.0f), b = (uint32_t)(int)(c[2] * 255.0f);
    return (a & 0xff) << 24 | (r & 0xff) << 16 | (g & 0xff) << 8 | (b & 0xff);
}

// 0x0051c130
RibbonEmitter::RibbonEmitter(const RibbonDesc& desc)
{
    m_halfWidth[0] = desc.halfWidth[0];
    m_halfWidth[1] = desc.halfWidth[1];
    memcpy(m_colour, desc.colour, sizeof(m_colour));
    m_numPoints = desc.numPoints;
    m_points = (float*)calloc((size_t)m_numPoints, 2 * sizeof(float));
    CreateBuffers();
    // TODO: registers CreateBuffers / ReleaseBuffers as device callbacks
    // (0x004f3570 / 0x004f3610).
}

// 0x0051c240
RibbonEmitter::~RibbonEmitter()
{
    ReleaseBuffers();
    free(m_points);
}

// 0x0051c380
void RibbonEmitter::CreateBuffers()
{
    VertexBufferDesc desc = {};
    desc.size = (uint32_t)m_numPoints * 2 * kVertexStride;
    desc.stride = kVertexStride;
    desc.usage = 5;
    desc.frequency = 1;
    m_writeBuffer = VertexBuffer_Create(desc);   // 0x00515d70
    m_drawBuffer = VertexBuffer_Create(desc);
    m_stream = VertexStream_Create(1, (uint32_t)m_numPoints * 2 - 2, (uint32_t)m_numPoints * 2,
                                   PRIM_TRIANGLESTRIP, &m_drawBuffer, g_declPos2Color);   // 0x00515fb0
}

// 0x0051c480
void RibbonEmitter::ReleaseBuffers()
{
    delete m_drawBuffer;
    m_drawBuffer = nullptr;
    delete m_writeBuffer;
    m_writeBuffer = nullptr;
    delete m_stream;
    m_stream = nullptr;
}

void RibbonEmitter::AddPoint(const float* point)
{
    m_points[m_next * 2] = point[0];
    m_points[m_next * 2 + 1] = point[1];
    m_count = m_count + 1 < m_numPoints ? m_count + 1 : m_numPoints;
    int next = m_next + 1;
    if (m_numPoints - 1 < next)
        next = 0;
    else if (next < 0)
        next = m_numPoints - 1;
    m_next = next;
}

void RibbonEmitter::Draw()
{
    if (!m_stream || m_count < 2)
        return;
    g_graphics->ClearPixelStages();   // 0x004f2af0
    g_graphics->ClearTexGens();       // 0x004f2b10
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    // The vertex colour times the first constant.
    g_graphics->SetPixelStage(SRC_VERTEXCOLOR, 0, SRC_CONSTANT1, 0, OP_MODULATE, OUT_RESULT);
    g_graphics->EditMatrix(0).SetIdentity();
    g_graphics->Draw(m_stream, nullptr);   // 0x004f2390
}

void RibbonEmitter::Build()
{
    if (!m_stream || m_count < 2)
        return;
    uint8_t* out = (uint8_t*)VertexBuffer_Lock(m_writeBuffer);   // 0x00515e60
    if (!out)
        return;

    // The newest point's index.
    int newest = m_next - 1;
    if (m_numPoints - 1 < newest)
        newest = 0;
    else if (newest < 0)
        newest = m_numPoints - 1;
    // The original wraps the older indices one further than it needs to
    // (index - 1 + count); kept as it is.
    auto older = [&](int age) {
        int i = newest - age;
        return i < 0 ? i - 1 + m_numPoints : i;
    };

    const float* p = &m_points[newest * 2];
    uint32_t colour = PackColour(m_colour[0]);
    float* v = (float*)out;
    v[0] = p[0];
    v[1] = p[1] + m_halfWidth[0];
    ((uint32_t*)v)[2] = colour;
    v[3] = p[0];
    v[4] = p[1] - m_halfWidth[0];
    ((uint32_t*)v)[5] = colour;

    int numVertices = 2;
    for (int i = 1; i < m_count; ++i) {
        float t = (float)i / (float)(m_count - 1);
        float c[4];
        for (int k = 0; k < 4; ++k)   // 0x004a1560
            c[k] = m_colour[0][k] + (m_colour[1][k] - m_colour[0][k]) * t;
        float halfWidth = (1.0f - t) * m_halfWidth[0] + m_halfWidth[1] * t;
        int ia = newest - i + 1;
        if (ia < 0)
            ia = newest - i + m_numPoints;
        const float* a = &m_points[ia * 2];
        const float* b = &m_points[older(i) * 2];
        // Across the segment: (y, -x) of b to a (0x00455200), normalised.
        float across[2] = { a[1] - b[1], -(a[0] - b[0]) };
        float length = sqrtf(across[0] * across[0] + across[1] * across[1]);   // 0x00455260
        if (0.0f < length) {
            across[0] /= length;
            across[1] /= length;
        }
        uint32_t packed = PackColour(c);
        float* w = (float*)(out + numVertices * kVertexStride);
        w[0] = across[0] * halfWidth + b[0];
        w[1] = across[1] * halfWidth + b[1];
        ((uint32_t*)w)[2] = packed;
        w[3] = b[0] - across[0] * halfWidth;
        w[4] = b[1] - across[1] * halfWidth;
        ((uint32_t*)w)[5] = packed;
        numVertices += 2;
    }
    VertexBuffer_Unlock(m_writeBuffer);   // 0x00515f50

    VertexBuffer* written = m_writeBuffer;
    m_writeBuffer = m_drawBuffer;
    m_drawBuffer = written;
    m_stream->streams[0] = m_drawBuffer;   // 0x00516270
    m_stream->vertexCount = (uint32_t)numVertices;
    m_stream->primitiveCount = (uint32_t)numVertices - 2;
}

void RibbonEmitter::Restart()
{
    m_next = 0;
    m_count = 0;
}

} // namespace SMB_1
