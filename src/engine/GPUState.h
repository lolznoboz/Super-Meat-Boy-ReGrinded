// The render state the engine tracks (0x33c bytes). Graphics keeps two:
// the desired state, which the setters write and mark dirty, and the
// current state, which mirrors the device. Before each draw,
// D3DGraphics::ApplyState (0x00627a70) sends the dirty parts that differ
// and builds the shaders, then copies desired over current.
#pragma once

#include <stdint.h>

namespace SMB_1 { class Texture; }
struct VertexBuffer;
struct VertexDeclaration;
struct VertexStream;
namespace Platform { struct GfxShader; }

// Dirty bits (+0xb8)
enum GPUStateDirty : uint32_t
{
    DIRTY_TEXTURE       = 0x0002,
    DIRTY_INDICES       = 0x0008,
    DIRTY_MATRICES      = 0x0010,
    DIRTY_RENDERSTATES  = 0x0020,
    DIRTY_SAMPLERS      = 0x0040,
    DIRTY_STREAMS       = 0x0080,
    DIRTY_PIXELSHADER   = 0x0100,
    DIRTY_VERTEXSHADER  = 0x0200,
    DIRTY_DECLARATION   = 0x1000,
};

// Render-state slots (+0x84); each value is translated through a table
// before it reaches the device (DAT_006bbec0 / PTR_DAT_006fd3f8).
enum RenderStateSlot
{
    RS_ZENABLE = 0, RS_ZFUNC, RS_FILLMODE, RS_ZWRITEENABLE, RS_BLENDOP, RS_SRCBLEND,
    RS_DESTBLEND, RS_CULLMODE, RS_ALPHABLENDENABLE, RS_ALPHATESTENABLE, RS_ALPHAFUNC,
    RS_ALPHAREF, RS_COLORWRITEENABLE, RS_COUNT
};

// Sampler-state slots (+0xbc, 9 per sampler; DAT_006bbea0 / PTR_DAT_006fd42c)
enum SamplerStateSlot
{
    SS_ADDRESSU = 0, SS_ADDRESSV, SS_ADDRESSW, SS_MAGFILTER, SS_MINFILTER, SS_MIPFILTER,
    SS_MIPMAPLODBIAS, SS_MAXMIPLEVEL, SS_MAXANISOTROPY, SS_COUNT
};

// Pixel stage inputs (PixelStage::channel1/channel2)
enum StageSource
{
    SRC_NONE = 0, SRC_CONSTANT1 = 1, SRC_CONSTANT2, SRC_CONSTANT3, SRC_VERTEXCOLOR = 4,
    SRC_TEXTURE0 = 5,    // ... SRC_TEXTURE0 + 15
    SRC_OUTCOLOR = 21,
};
inline int SourceTexture(int slot) { return SRC_TEXTURE0 + slot; }   // 0x004f2b30

enum StageOperation
{
    OP_NONE = 0, OP_ADD = 1, OP_UNUSED2 = 2, OP_MODULATE = 3,
    OP_LERP_X = 4, OP_LERP_Y, OP_LERP_Z, OP_LERP_W,   // by vShaderParams.x..w
    OP_FOG_CHANNEL1 = 8, OP_FOG_CHANNEL2 = 9,
};

enum StageOutput
{
    OUT_NONE = 0, OUT_CHANNEL1 = 1, OUT_CHANNEL2 = 2, OUT_RESULT = 3,
    OUT_CHANNEL1_TO_OP = 4, OUT_CHANNEL2_TO_OP = 5,
};

// One pixel stage (0x18 bytes, +0x1f0). Texcoords are 1-based (0 = none).
struct PixelStage
{
    int channel1;          // +0x00 StageSource
    int channel1TexCoord;  // +0x04
    int channel2;          // +0x08
    int channel2TexCoord;  // +0x0c
    int operation;         // +0x10 StageOperation
    int output;            // +0x14 StageOutput
};

// Texture-coordinate generation for one texcoord element (0xc bytes, +0x2d0)
struct TexGen
{
    int unk0;
    int enabled;           // +0x04
    int transform;         // +0x08 index into kVsTexCoordTransforms
};

struct GPUState
{
    enum { MAX_STREAMS = 16, MAX_SAMPLERS = 8, MAX_PIXEL_STAGES = 8, MAX_TEXGENS = 8 };

    VertexBuffer*      streams[MAX_STREAMS];   // +0x000
    void*              indices;                // +0x040 TODO: IndexBuffer
    Platform::GfxShader* vertexShader;          // +0x044
    Platform::GfxShader* pixelShader;           // +0x048
    SMB_1::Texture*    texture;                // +0x04c (sampler 0 only on PC)
    uint8_t            unk50[0x1c];            // +0x050
    VertexDeclaration* declaration;            // +0x06c
    VertexStream*      vertexStream;           // +0x070
    uint8_t            numStreams;             // +0x074
    uint32_t           primitiveCount;         // +0x078
    uint32_t           vertexCount;            // +0x07c
    uint32_t           primitiveType;          // +0x080
    uint32_t           renderStates[RS_COUNT]; // +0x084 0xffffffff = unset
    uint32_t           dirty;                  // +0x0b8
    uint32_t           samplerStates[MAX_SAMPLERS][SS_COUNT];   // +0x0bc
    float              shaderParams[4];        // +0x1dc vShaderParams (c3)
    int                numPixelStages;         // +0x1ec
    PixelStage         pixelStages[MAX_PIXEL_STAGES];   // +0x1f0
    int                fogEnabled;             // +0x2b0
    PixelStage         fogStage;               // +0x2b4
    int                numTexGens;             // +0x2cc
    TexGen             texGens[MAX_TEXGENS];   // +0x2d0
    int                matricesChanged;        // +0x330
    int                matrixMode;             // +0x334 0: skip matrix 2, 1: all four, else none
    int                unk338;                 // +0x338

    void Reset();   // 0x004f1e70
};
