// Src\VertexBuffer.cpp, Src\D3DVertexBuffer.cpp, Src\D3DVertexDeclaration.cpp
#include "VertexBuffer.h"
#include "Log.h"

#include <stdio.h>
#include <string.h>
#include <atomic>

static std::atomic<int> g_vertexBufferCount{ 0 };   // DAT_0070c288

// 0x00628c20. usage bit 0 -> D3DUSAGE_DYNAMIC, bit 2 -> D3DUSAGE_WRITEONLY.
// The buffer lives in the default pool, so it is lost on a device reset
// (the engine's device callbacks recreate it).
static Platform::GfxBuffer* CreateD3DBuffer(uint32_t size, uint32_t usageBits)
{
    int error = 0;
    Platform::GfxBuffer* d3d = Platform::Gfx_CreateBuffer(size, (usageBits & 1) != 0, (usageBits & 4) != 0, &error);
    if (!d3d) {
        char msg[0x80];
        sprintf(msg, "Vertex Buffer Creation Failed with code %i", error);
        FatalError(msg);
    }
    return d3d;
}

// 0x00515d70
VertexBuffer* VertexBuffer_Create(const VertexBufferDesc& desc)
{
    if (desc.size == 0)
        FatalError("Invalid Size requested in VertexBuffer creation");
    VertexBuffer* vb = new VertexBuffer;
    vb->size = desc.size;
    vb->stride = (uint16_t)desc.stride;
    vb->frequencyType = desc.frequencyType;
    vb->frequency = desc.frequency;
    vb->dynamic = (desc.usage & 1) != 0;
    vb->d3d = CreateD3DBuffer(desc.size, desc.usage);
    if (desc.data) {
        if (void* dst = Platform::Gfx_LockBuffer(vb->d3d, desc.size, vb->dynamic)) {
            memcpy(dst, desc.data, desc.size);
            Platform::Gfx_UnlockBuffer(vb->d3d);
        }
    }
    ++g_vertexBufferCount;
    return vb;
}

// 0x00515ea0. The original holds the graphics lock (0x004f2050) around
// it and recreates the buffer dynamic and write-only.
void VertexBuffer_Resize(VertexBuffer* vb, uint32_t size)
{
    if (vb->size < size) {
        Platform::Gfx_DestroyBuffer(vb->d3d);   // 0x00628df0
        vb->d3d = CreateD3DBuffer(size, 5);
        vb->dynamic = true;
        vb->size = size;
    }
}

// 0x00515e60 (lock count at +0x1c; only the first lock reaches D3D)
void* VertexBuffer_Lock(VertexBuffer* vb)
{
    if (++vb->lockCount == 1)
        vb->lockedData = Platform::Gfx_LockBuffer(vb->d3d, vb->size, vb->dynamic);
    return vb->lockedData;
}

// 0x00515f50
void VertexBuffer_Unlock(VertexBuffer* vb)
{
    if (vb->lockCount == 1)
        Platform::Gfx_UnlockBuffer(vb->d3d);
    --vb->lockCount;
}

VertexDeclaration::~VertexDeclaration()
{
    Platform::Gfx_DestroyLayout(d3d);
    delete[] elements;
}

// 0x0051d700
VertexDeclaration* VertexDeclaration_Create(const VertexElement* elements, uint16_t count)
{
    VertexDeclaration* decl = new VertexDeclaration;
    decl->numElements = count;
    decl->elements = new VertexElement[count];
    memcpy(decl->elements, elements, count * sizeof(VertexElement));

    decl->d3d = Platform::Gfx_CreateLayout(elements, count);   // 0x00629330
    return decl;
}

// 0x00515fb0
VertexStream* VertexStream_Create(uint8_t numStreams, uint32_t primitiveCount, uint32_t vertexCount,
                                  uint32_t primitiveType, VertexBuffer* const* streams,
                                  VertexDeclaration* declaration)
{
    VertexStream* vs = new VertexStream;
    vs->primitiveCount = primitiveCount;
    vs->vertexCount = vertexCount;
    vs->primitiveType = primitiveType;
    for (uint8_t i = 0; i < numStreams && i < 16; ++i)
        vs->streams[i] = streams[i];
    // numStreams ends up as the number of non-null streams.
    vs->numStreams = 0;
    for (int i = 0; i < 16; ++i)
        if (vs->streams[i])
            ++vs->numStreams;
    vs->declaration = declaration;
    return vs;
}
