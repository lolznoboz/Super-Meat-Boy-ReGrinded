// Src\Graphics.cpp
#include "Graphics.h"
#include "D3DGraphics.h"
#include "Engine.h"
#include "GameInterface.h"
#include "Log.h"
#include "Texture.h"
#include "VertexBuffer.h"

#include <string.h>

Graphics* g_graphics = nullptr;   // DAT_0070b590
uint32_t  g_frameCounter = 0;     // DAT_0070bed4

// 0x004f1e70
void GPUState::Reset()
{
    memset(this, 0xff, sizeof(*this));
    vertexStream = nullptr;
    dirty = 0;
    texture = nullptr;
    memset(unk50, 0, sizeof(unk50));
    // +0x1dc..+0x2b0: shader params, pixel stages
    memset(shaderParams, 0, sizeof(shaderParams));
    numPixelStages = 0;
    memset(pixelStages, 0, sizeof(pixelStages));
    matrixMode = 1;
    fogEnabled = 1;
    unk338 = 0;
}

#if defined(_M_IX86)
static_assert(sizeof(GPUState) == 0x33c, "GPUState layout");
#endif

// 0x004f2a60. The original's 0x004f27d0 also waits for the worker
// thread and runs the device-lost callbacks (0x004f3700, 0x00508e70),
// and 0x004f2730 the device-reset ones (0x004f3a30); with the D3D9Ex
// device the resources survive the reset (see D3DGraphics.h). The game
// is told (slot 4) when the reset fails, (1, 1), and when it worked, (0, 1).
void Graphics::ResetDevice(const VideoMode& mode)
{
    if (g_deviceLost == 1 || g_deviceLost == 4) {
        // 0x004f27d0: every cached state is forgotten.
        m_current.Reset();
        m_desiredStorage.Reset();
        m_desired = &m_desiredStorage;
    }
    if (g_d3dGraphics->ResetDevice((uint16_t)mode.width, (uint16_t)mode.height, (uint32_t)mode.fullscreen)) {
        // 0x004f2730
        g_deviceLost = 3;
        D3DGraphics::LoadShaderLibraries();   // the reset callback 0x00628050
        m_current.Reset();
        g_deviceLost = 0;
        if (g_engine && g_engine->Game())
            g_engine->Game()->OnDeviceLost(0, 1);
    } else {
        g_deviceLost = 2;
        if (g_engine && g_engine->Game())
            g_engine->Game()->OnDeviceLost(1, 1);
    }
    m_desired = &m_desiredStorage;
    m_desired->dirty |= DIRTY_RENDERSTATES;
    m_desired->renderStates[RS_CULLMODE] = 1;
}

// 0x004f1ee0
Graphics::Graphics()
{
    m_current.Reset();
    m_desiredStorage.Reset();
    m_desired = &m_desiredStorage;
    if (g_graphics)
        FatalError("The graphics interface has already been created");
    g_graphics = this;
    m_desired->dirty |= DIRTY_RENDERSTATES;
    m_desired->renderStates[RS_CULLMODE] = 1;   // translates to D3DCULL_CCW
    D3DGraphics_Create();
    for (int i = 0; i < NUM_MATRICES; ++i)
        m_matrices[i].SetIdentity();
    m_numPushed = 0;
}

Graphics::~Graphics()
{
    D3DGraphics_Destroy();
    if (g_graphics == this)
        g_graphics = nullptr;
}

void Graphics::BeginFrame()
{
    g_d3dGraphics->BeginScene();
}

void Graphics::EndFrame()
{
    g_d3dGraphics->EndScene();
    g_d3dGraphics->Present();
}

// 0x004f2300 -> 0x00628690. Bit 1 of `flags` clears the depth buffer; the
// colour target is cleared when bit 0 or 2 is set (as the export reads).
void Graphics::Clear(const Color& c, int flags)
{
    auto to8 = [](float v) { return (unsigned)(int)(v * 255.0f) & 0xff; };   // _ftol, as the original
    D3DCOLOR color = D3DCOLOR_ARGB(to8(c.a), to8(c.r), to8(c.g), to8(c.b));
    DWORD d3dFlags = (flags & 2) | ((flags & 5) != 0 ? D3DCLEAR_TARGET : 0);
    g_d3dGraphics->Device()->Clear(0, nullptr, d3dFlags, color, 1.0f, 0);
}

// 0x004f22a0
void Graphics::SetRenderTarget(SMB_1::Texture* target)
{
    if (target->m_isRenderTarget != 1)
        FatalError("The texture is not a render target");
    ReleaseRenderTarget();
    g_d3dGraphics->SetRenderTarget(target->m_d3d);   // 0x00628610
    m_renderTarget = target;
}

// 0x004f2f30
void Graphics::ReleaseRenderTarget()
{
    if (m_renderTarget) {
        // thunk 0x00628530: resets the viewport.
        g_d3dGraphics->ResetViewport(m_viewportMode);
        m_renderTarget = nullptr;
    }
}

// 0x004f29d0
void Graphics::RestoreBackBuffer()
{
    ReleaseRenderTarget();
    g_d3dGraphics->RestoreBackBuffer(m_viewportMode);   // 0x00628960
}

// 0x004f2e50. The PC build tracks one texture (sampler 0); `slot` is
// ignored. The texture is stamped with the frame it was last bound in.
int Graphics::SetTexture(int slot, SMB_1::Texture* texture)
{
    (void)slot;
    m_desired->dirty |= DIRTY_TEXTURE;
    m_desired->texture = texture;
    if (texture)
        texture->m_unk18 = (int)g_frameCounter;
    return 0;
}

// 0x004f2190
void Graphics::SetTexGen(int unk0, int enabled, int transform, int index)
{
    GPUState& s = *m_desired;
    if (index == -1)
        index = s.numTexGens++;
    else if (s.numTexGens <= index)
        s.numTexGens = index + 1;
    if (index >= s.numTexGens || index >= GPUState::MAX_TEXGENS)
        FatalError("Invalid Pixel Stage, check the iIDX");
    TexGen& g = s.texGens[index];
    g.unk0 = unk0;
    g.enabled = enabled;
    g.transform = transform;
    const TexGen& c = m_current.texGens[index];
    if (g.unk0 != c.unk0 || g.enabled != c.enabled || g.transform != c.transform)
        s.dirty |= DIRTY_VERTEXSHADER;
}

// 0x004f2bc0
void Graphics::SetFogStage(int channel1, int channel1TexCoord, int channel2, int channel2TexCoord,
                           int operation, int output)
{
    PixelStage& f = m_desired->fogStage;
    f.channel1 = channel1;
    f.channel1TexCoord = channel1TexCoord;
    f.channel2 = channel2;
    f.channel2TexCoord = channel2TexCoord;
    f.operation = operation;
    f.output = output;
    if (memcmp(&f, &m_current.fogStage, sizeof(PixelStage)) != 0)
        m_desired->dirty |= DIRTY_PIXELSHADER;
}

// 0x004f2d20
void Graphics::SetShaderParams(float x, float y, float z, float w)
{
    float* p = m_desired->shaderParams;
    p[0] = x; p[1] = y; p[2] = z; p[3] = w;
}

// 0x004f2c90
void Graphics::SetMatrix(int index, const Matrix44* src)
{
    m_desired->dirty |= DIRTY_MATRICES;
    if (src)
        m_matrices[index] = *src;
    else
        m_matrices[index].SetIdentity();
    m_desired->matricesChanged = 1;
}

// Rebuilds MATRIX 1 from the stack. Like the original, this marks the
// matrices dirty without setting matricesChanged: the next EditMatrix
// (every draw path makes one) uploads the product.
static void RebuildStackProduct(Matrix44& out, const Matrix44* stack, int count)
{
    out.SetIdentity();
    for (int j = count - 1; j >= 0; --j)
        Matrix44::Multiply(out, out, stack[j]);
}

// 0x004f28d0
void Graphics::PushMatrix(int index)
{
    m_desired->dirty |= DIRTY_MATRICES;
    if (m_numPushed >= MAX_PUSHED)
        FatalError("Not enough matrix memory");
    m_stack[m_numPushed++] = m_matrices[index];
    RebuildStackProduct(m_matrices[1], m_stack, m_numPushed);
}

// 0x004f26c0
void Graphics::PopMatrix()
{
    m_desired->dirty |= DIRTY_MATRICES;
    if (m_numPushed > 0)
        --m_numPushed;
    RebuildStackProduct(m_matrices[1], m_stack, m_numPushed);
}

// 0x004f2e30 -> 0x00628ac0. Register table DAT_006bc1b8: the 3x4
// transforms from c4, the 2x4 ones (slots 8..15) from c28.
void Graphics::SetTexGenMatrix(int slot, const Matrix44& m)
{
    static const int kRegisters[16] = { 4, 7, 10, 13, 16, 19, 22, 25, 28, 30, 32, 34, 36, 38, 40, 42 };
    g_d3dGraphics->Device()->SetVertexShaderConstantF(kRegisters[slot], m.m, 3);
}

// 0x004f2dc0
void Graphics::SetRenderState(int slot, uint32_t value)
{
    m_desired->dirty |= DIRTY_RENDERSTATES;
    m_desired->renderStates[slot & 0xff] = value;
}

// 0x004f2df0
void Graphics::SetSamplerState(int sampler, int slot, uint32_t value)
{
    m_desired->dirty |= DIRTY_SAMPLERS;
    m_desired->samplerStates[sampler & 0xff][slot & 0xff] = value;
}

// 0x004f2af0
void Graphics::ClearPixelStages()
{
    m_desired->numPixelStages = 0;
}

// 0x004f2060
void Graphics::SetPixelStage(int channel1, int channel1TexCoord, int channel2, int channel2TexCoord,
                             int operation, int output, int index)
{
    GPUState& s = *m_desired;
    if (index == -1)
        index = s.numPixelStages++;
    if (index >= s.numPixelStages || index >= GPUState::MAX_PIXEL_STAGES)
        FatalError("Invalid Pixel Stage, check the iIDX");
    PixelStage& stage = s.pixelStages[index];
    stage.channel1 = channel1;
    stage.channel1TexCoord = channel1TexCoord;
    stage.channel2 = channel2;
    stage.channel2TexCoord = channel2TexCoord;
    stage.operation = operation;
    stage.output = output;
    if (memcmp(&stage, &m_current.pixelStages[index], sizeof(PixelStage)) != 0)
        s.dirty |= DIRTY_PIXELSHADER;
}

// 0x004f2b10
void Graphics::ClearTexGens()
{
    m_desired->numTexGens = 0;
}

// 0x004f2320
void Graphics::DisableFog()
{
    m_desired->dirty |= DIRTY_PIXELSHADER;
    m_desired->fogStage.channel1 = 0;
    m_desired->fogStage.channel2 = 0;
}

// 0x004f2360 (0) / 0x004f2640 (1)
void Graphics::SetFogEnabled(int enabled)
{
    m_desired->dirty |= DIRTY_PIXELSHADER;
    m_desired->fogEnabled = enabled;
}

// 0x004f2b80 -> 0x006289f0
void Graphics::SetDepthFog(const float* p)
{
    IDirect3DDevice9* dev = g_d3dGraphics->Device();
    dev->SetPixelShaderConstantF(4, p, 1);
    float c[4] = { p[4], p[5], 0.0f, 0.0f };
    dev->SetPixelShaderConstantF(5, c, 1);
}

// 0x004f2690
Matrix44& Graphics::EditMatrix(int index)
{
    m_desired->dirty |= DIRTY_MATRICES;
    m_desired->matricesChanged = 1;
    return m_matrices[index];
}

// 0x004f2ce0
void Graphics::SetMatrixMode(int mode)
{
    m_desired->matrixMode = mode;
}

// 0x004f2d00
void Graphics::SetPixelConstant(int reg, const float* value)
{
    g_d3dGraphics->Device()->SetPixelShaderConstantF(reg, value, 1);
}

// 0x004f2390. The original holds a lock (DAT_0070b5b0) for the whole call.
void Graphics::Draw(VertexStream* stream, void* indices)
{
    GPUState& s = *m_desired;
    if ((s.dirty & DIRTY_STREAMS) || s.vertexStream != stream) {
        for (int i = 0; i < GPUState::MAX_STREAMS; ++i)
            s.streams[i] = i < stream->numStreams ? stream->streams[i] : nullptr;
        s.numStreams = stream->numStreams;
        s.primitiveType = stream->primitiveType;
        s.vertexCount = stream->vertexCount;
        s.primitiveCount = stream->primitiveCount;
        if (s.declaration != stream->declaration) {
            s.dirty |= DIRTY_DECLARATION;
            s.declaration = stream->declaration;
        }
        s.vertexStream = stream;
        s.dirty |= DIRTY_STREAMS;
    }
    s.dirty |= DIRTY_INDICES;
    s.indices = indices;

    // Fog: the last stage writes to the op register instead of the final
    // colour, and the fog stage is appended for this draw only.
    bool fog = false;
    PixelStage saved = {};
    if (s.fogEnabled == 1 && s.fogStage.channel1 != 0 && s.fogStage.channel2 != 0) {
        PixelStage& last = s.pixelStages[s.numPixelStages - 1];
        saved = last;
        if (last.output == OUT_RESULT) last.output = OUT_NONE;
        else if (last.output == OUT_CHANNEL1) last.output = OUT_CHANNEL1_TO_OP;
        else if (last.output == OUT_CHANNEL2) last.output = OUT_CHANNEL2_TO_OP;
        s.pixelStages[s.numPixelStages] = s.fogStage;
        ++s.numPixelStages;
        fog = true;
    }

    if (s.numStreams != 0 && s.vertexCount != 0 && s.primitiveCount != 0)
        g_d3dGraphics->DrawState(m_current, s);   // 0x006287e0

    if (fog) {
        --s.numPixelStages;
        s.pixelStages[s.numPixelStages - 1] = saved;
        s.dirty |= DIRTY_PIXELSHADER;
    }
}
