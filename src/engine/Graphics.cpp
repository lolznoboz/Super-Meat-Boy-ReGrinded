// Src\Graphics.cpp
#include "Graphics.h"
#include "D3DGraphics.h"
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
    m_unk340 = 0;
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
void Graphics::SetTexture(int slot, SMB_1::Texture* texture)
{
    (void)slot;
    m_desired->dirty |= DIRTY_TEXTURE;
    m_desired->texture = texture;
    if (texture)
        texture->m_unk18 = (int)g_frameCounter;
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
