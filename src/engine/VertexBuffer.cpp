// Src\VertexBuffer.cpp, Src\D3DVertexBuffer.cpp, Src\D3DVertexDeclaration.cpp
#include "VertexBuffer.h"
#include "D3DGraphics.h"
#include "Log.h"

#include <stdio.h>
#include <string.h>

static volatile LONG g_vertexBufferCount = 0;   // DAT_0070c288

// 0x00628c20. usage bit 0 -> D3DUSAGE_DYNAMIC, bit 2 -> D3DUSAGE_WRITEONLY.
// The buffer lives in the default pool, so it is lost on a device reset
// (the engine's device callbacks recreate it).
static IDirect3DVertexBuffer9* CreateD3DBuffer(uint32_t size, uint32_t usageBits)
{
    DWORD usage = ((usageBits & 1) << 8 | (usageBits & 4)) * 2;
    IDirect3DVertexBuffer9* d3d = nullptr;
    HRESULT hr = g_d3dGraphics->Device()->CreateVertexBuffer(size, usage, 0, D3DPOOL_DEFAULT, &d3d, nullptr);
    if (FAILED(hr)) {
        char msg[0x80];
        sprintf(msg, "Vertex Buffer Creation Failed with code %i", (int)hr);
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
        void* dst = nullptr;
        if (SUCCEEDED(vb->d3d->Lock(0, desc.size, &dst, vb->dynamic ? D3DLOCK_DISCARD : 0))) {
            memcpy(dst, desc.data, desc.size);
            vb->d3d->Unlock();
        }
    }
    InterlockedIncrement(&g_vertexBufferCount);
    return vb;
}

// 0x00515ea0. The original holds the graphics lock (0x004f2050) around
// it and recreates the buffer dynamic and write-only.
void VertexBuffer_Resize(VertexBuffer* vb, uint32_t size)
{
    if (vb->size < size) {
        vb->d3d->Release();   // 0x00628df0
        vb->d3d = CreateD3DBuffer(size, 5);
        vb->dynamic = true;
        vb->size = size;
    }
}

// 0x00515e60 (lock count at +0x1c; only the first lock reaches D3D)
void* VertexBuffer_Lock(VertexBuffer* vb)
{
    void* data = nullptr;
    if (++vb->lockCount == 1) {
        if (FAILED(vb->d3d->Lock(0, vb->size, &data, vb->dynamic ? D3DLOCK_DISCARD : 0)))
            data = nullptr;
        vb->lockedData = data;
    }
    return vb->lockedData;
}

// 0x00515f50
void VertexBuffer_Unlock(VertexBuffer* vb)
{
    if (vb->lockCount == 1)
        vb->d3d->Unlock();
    --vb->lockCount;
}

VertexDeclaration::~VertexDeclaration()
{
    if (d3d) d3d->Release();
    delete[] elements;
}

// 0x0051d700
VertexDeclaration* VertexDeclaration_Create(const VertexElement* elements, uint16_t count)
{
    VertexDeclaration* decl = new VertexDeclaration;
    decl->numElements = count;
    decl->elements = new VertexElement[count];
    memcpy(decl->elements, elements, count * sizeof(VertexElement));

    // 0x00629330: translate to D3DVERTEXELEMENT9.
    D3DVERTEXELEMENT9* d3dElements = new D3DVERTEXELEMENT9[count];
    for (uint16_t i = 0; i < count; ++i) {
        D3DVERTEXELEMENT9& out = d3dElements[i];
        const VertexElement& in = elements[i];
        if (in.stream == 0xff) {
            out = D3DDECL_END();
            break;
        }
        out.Stream = in.stream;
        out.Offset = in.offset;
        out.UsageIndex = (BYTE)in.usageIndex;
        out.Method = D3DDECLMETHOD_DEFAULT;
        switch (in.format) {
        case VF_FLOAT1: out.Type = D3DDECLTYPE_FLOAT1; break;
        case VF_FLOAT2: out.Type = D3DDECLTYPE_FLOAT2; break;
        case VF_FLOAT3: out.Type = D3DDECLTYPE_FLOAT3; break;
        case VF_COLOR:  out.Type = D3DDECLTYPE_D3DCOLOR; break;
        default:        out.Type = D3DDECLTYPE_FLOAT4; break;
        }
        switch (in.usage) {
        case VE_TEXCOORD: out.Usage = D3DDECLUSAGE_TEXCOORD; break;
        case VE_NORMAL:   out.Usage = D3DDECLUSAGE_NORMAL; break;
        case VE_COLOR:    out.Usage = D3DDECLUSAGE_COLOR; break;
        default:          out.Usage = D3DDECLUSAGE_POSITION; break;
        }
    }
    g_d3dGraphics->Device()->CreateVertexDeclaration(d3dElements, &decl->d3d);
    delete[] d3dElements;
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
