// Vertex buffers, declarations and streams (Src\VertexBuffer.cpp,
// Src\D3DVertexBuffer.cpp, Src\D3DVertexDeclaration.cpp).
#pragma once

#include <d3d9.h>
#include <stdint.h>

// Creation block for VertexBuffer_Create (0x1c bytes).
struct VertexBufferDesc
{
    uint32_t    size;          // [0] bytes
    uint32_t    stride;        // [1]
    uint32_t    usage;         // [2] bit 0 dynamic, bit 2 points (as for textures)
    const void* data;          // [3] optional initial contents
    uint32_t    frequencyType; // [4] 0 normal, 1 indexed data, 2 instance data
    uint32_t    frequency;     // [5]
    uint32_t    tracked;       // [6]
};

// SMB_1::VertexBuffer (0x20 bytes).
struct VertexBuffer
{
    uint32_t                size;          // +0x08
    uint16_t                stride;        // +0x0c
    uint32_t                frequencyType; // +0x10
    uint32_t                frequency;     // +0x14
    IDirect3DVertexBuffer9* d3d;           // +0x18
    int                     lockCount = 0; // +0x1c
    bool                    dynamic = false;
    void*                   lockedData = nullptr;
    ~VertexBuffer() { if (d3d) d3d->Release(); }
};

// 0x00515d70 (D3D side 0x00628c20)
VertexBuffer* VertexBuffer_Create(const VertexBufferDesc& desc);

// One vertex element (0x10 bytes). A list ends with stream 0xff.
struct VertexElement
{
    uint8_t  stream;      // +0x00
    uint16_t offset;      // +0x02
    uint32_t usage;       // +0x04 VE_POSITION ...
    uint32_t format;      // +0x08 VF_FLOAT1 ...
    uint32_t usageIndex;  // +0x0c
};

enum VertexUsage  { VE_POSITION = 0, VE_TEXCOORD = 1, VE_NORMAL = 2, VE_COLOR = 3 };
enum VertexFormat { VF_FLOAT1 = 0, VF_FLOAT2 = 1, VF_FLOAT3 = 2, VF_FLOAT4 = 3, VF_COLOR = 4 };

// SMB_1::VertexDeclaration (0x14 bytes).
struct VertexDeclaration
{
    IDirect3DVertexDeclaration9* d3d = nullptr;   // +0x08
    VertexElement* elements = nullptr;            // +0x0c (copy, end marker included)
    uint16_t numElements = 0;                     // +0x10
    ~VertexDeclaration();
};

// 0x0051d700 (copy 0x0051d580, D3D side 0x00629330)
VertexDeclaration* VertexDeclaration_Create(const VertexElement* elements, uint16_t count);

// SMB_1::VertexStream (0x5c bytes, 0x00515fb0): what a draw call takes.
struct VertexStream
{
    uint8_t            numStreams = 0;          // +0x08
    uint32_t           primitiveCount = 0;      // +0x0c
    uint32_t           vertexCount = 0;         // +0x10
    uint32_t           primitiveType = 0;       // +0x14 PRIM_* (DAT_006bbeb8)
    VertexBuffer*      streams[16] = {};        // +0x18
    VertexDeclaration* declaration = nullptr;   // +0x58
};

enum PrimitiveType { PRIM_TRIANGLELIST = 0, PRIM_TRIANGLEFAN = 1, PRIM_TRIANGLESTRIP = 2,
                     PRIM_TRIANGLELIST2 = 3, PRIM_POINTLIST = 4, PRIM_LINELIST = 5 };

// 0x00515fb0
VertexStream* VertexStream_Create(uint8_t numStreams, uint32_t primitiveCount, uint32_t vertexCount,
                                  uint32_t primitiveType, VertexBuffer* const* streams,
                                  VertexDeclaration* declaration);

// 0x00515e60 / 0x00515f50: lock the whole buffer for writing (discarding
// a dynamic buffer) and unlock it.
void* VertexBuffer_Lock(VertexBuffer* vb);
void  VertexBuffer_Unlock(VertexBuffer* vb);
// 0x00515ea0: grows the buffer to at least `size` bytes (contents lost).
void  VertexBuffer_Resize(VertexBuffer* vb, uint32_t size);

// Shared device resources, created with the device (Engine.cpp, 0x005158a0).
extern VertexDeclaration* g_declPos2Tex2;    // DAT_0070c264
extern VertexDeclaration* g_declPos3Tex2;    // DAT_0070c268
extern VertexDeclaration* g_declPos2Color;   // DAT_0070c26c
extern VertexDeclaration* g_declPos2;        // DAT_0070c270
// A triangle strip over -1..1 with 0..1 texcoords.
extern VertexStream*      g_fullscreenQuad;  // DAT_0070c260
