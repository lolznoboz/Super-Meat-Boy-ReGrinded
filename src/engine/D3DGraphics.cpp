// Src\D3DGraphics.cpp
#include "D3DGraphics.h"
#include "GPUState.h"
#include "Graphics.h"
#include "ShaderFragments.h"
#include "Texture.h"
#include "VertexBuffer.h"
#include "Log.h"
#include "ShaderLibrary.h"
#include "Window.h"
#include "platform/PlatformDisplay.h"
#include "platform/PlatformWindow.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

D3DGraphics*          g_d3dGraphics = nullptr;   // DAT_00711148
ShaderLibrary*        g_pixelShaders = nullptr;  // DAT_00711140
ShaderLibrary*        g_vertexShaders = nullptr; // DAT_00711144
uint32_t              g_maxTextureWidth = 0;
uint32_t              g_maxTextureHeight = 0;
uint32_t              g_maxSimultaneousTextures = 0;
uint32_t              g_refreshRate = 60;
int                   g_deviceLost = 0;
VideoMode             g_videoMode = { 0, 0, 0 };   // DAT_006f8d80
const char*           g_rendererName = nullptr;   // DAT_0070b594: "DirectX 9"

// 0x006271d0. Errors here are thrown as TommunismEngineD3DError in the
// original (0x006276b0 builds the message); we report them as fatal errors.
D3DGraphics::D3DGraphics()
{
    g_d3dGraphics = this;
    Platform::GfxInfo info;
    char error[0x200] = "";
    if (!Platform::Gfx_Open(g_window->Handle(), g_window->Width(), g_window->Height(), &info, error, sizeof(error)))
        FatalError(error);
    g_maxTextureHeight = info.maxTextureHeight;
    g_maxTextureWidth = info.maxTextureWidth;
    g_maxSimultaneousTextures = info.maxSimultaneousTextures;
    g_rendererName = info.name;
    // The original also sets a "has shaders" flag in the Graphics object
    // (+0x3ec) here.

    Platform::DisplayMode mode;
    Platform::Display_CurrentMode(&mode);
    g_refreshRate = mode.refreshRate;

    // Registers LoadShaderLibraries as a device-reset callback
    // (0x004f3570), then runs it once.
    LoadShaderLibraries();
    // The size the device has, for the later resets (DAT_006f8d80..88).
    g_videoMode.width = g_window->Width();
    g_videoMode.height = g_window->Height();
    g_videoMode.fullscreen = g_window->Fullscreen() ? 1 : 0;
}

// 0x006278d0
D3DGraphics::~D3DGraphics()
{
    Platform::Gfx_Close();
    delete g_vertexShaders;
    g_vertexShaders = nullptr;
    delete g_pixelShaders;
    g_pixelShaders = nullptr;
    // Unregisters the LoadShaderLibraries reset callback (0x004f3bf0).
    if (g_d3dGraphics == this)
        g_d3dGraphics = nullptr;
}

// 0x00628980 (the present size and the window's) and 0x00628160 (the
// reset, the window's style and place, the back buffer and viewport).
bool D3DGraphics::ResetDevice(uint16_t width, uint16_t height, uint32_t fullscreen)
{
    if (!CanReset())
        return false;
    g_window->SetMode(width, height, fullscreen);
    if (!Platform::Gfx_Reset(width, height)) {
        Log_Printf(g_engineLog, "Could not recreate device");
        return false;
    }
    Platform::Window_SetMode(g_window->Handle(), width, height, fullscreen != 0);
    Platform::Gfx_SetViewport(0, 0, width, height);
    return true;
}

void D3DGraphics::BeginScene() { Platform::Gfx_BeginScene(); }   // 0x006285f0
void D3DGraphics::EndScene() { Platform::Gfx_EndScene(); }       // 0x00628880

// 0x006288a0 (DAT_0070acb4 is a present mode; 0 and 3 present)
void D3DGraphics::Present()
{
    if (Platform::Gfx_Present())
        g_deviceLost = 1;
}

// 0x00628050
void D3DGraphics::LoadShaderLibraries()
{
    if (!g_pixelShaders)
        g_pixelShaders = new ShaderLibrary("psshaders.frags", ShaderLibrary::PIXEL);
    else
        g_pixelShaders->OnDeviceReset();
    if (!g_vertexShaders)
        g_vertexShaders = new ShaderLibrary("vsshaders.frags", ShaderLibrary::VERTEX);
    else
        g_vertexShaders->OnDeviceReset();
}

// 0x00628740
void D3DGraphics_Create()
{
    if (!g_d3dGraphics)
        new D3DGraphics();
}

// thunk 0x006287b0
void D3DGraphics_Destroy()
{
    delete g_d3dGraphics;
    g_d3dGraphics = nullptr;
}

// --- state ------------------------------------------------------------------

// 0x00628610
void D3DGraphics::SetRenderTarget(const D3DTexture* target)
{
    Platform::Gfx_SetTarget(target->texture);
    Platform::Gfx_SetViewport(0, 0, target->width, target->height);
}

// 0x00628960
void D3DGraphics::RestoreBackBuffer(int viewportMode)
{
    Platform::Gfx_SetTarget(nullptr);
    ResetViewport(viewportMode);
}

// 0x00628530
void D3DGraphics::ResetViewport(int viewportMode)
{
    uint32_t width = g_window->Width();
    uint32_t height = g_window->Height();
    if (m_split != 0)
        viewportMode = 1;
    if (viewportMode == 1)
        height = (uint32_t)((float)width / 1.7777778f);   // 0x00681c80
    else if (viewportMode == 2)
        width = (uint32_t)((float)height * 1.3333334f);   // 0x00692ab0
    // On a window wider than the shape (mode 1) or narrower (mode 2) the
    // original asks for a viewport larger than the target, which Direct3D
    // refuses, so the whole target stays in use.
    if (width > g_window->Width() || height > g_window->Height()) {
        width = g_window->Width();
        height = g_window->Height();
    }
    uint32_t x = (g_window->Width() - width) >> 1, y = (g_window->Height() - height) >> 1;
    if (m_split != 0) {
        // As on the Switch, with a line of one pixel between the halves.
        const uint32_t half = width / 2, shorter = height * 4 / 5;
        y += (height - shorter) / 2;
        width = m_split == 1 ? half - 1 : half;
        if (m_split != 1)
            x += half;
        height = shorter;
    }
    Platform::Gfx_SetViewport(x, y, width, height);
#if defined(SMB_SKIP_UNSEEN)
    m_viewport = Platform::GfxArea{ x, y, width, height };
#endif
}

void D3DGraphics::SetSplit(int half)
{
    m_split = half;
    ResetViewport(g_graphics->ViewportMode());
}

// Render-state translation (PTR_DAT_006fd3f8 tables): the numbers are
// Direct3D's.
static const uint8_t kZEnable[] = { 0, 1, 2, 0 };                 // 0x006bbed0
static const uint8_t kCompare[] = { 1, 2, 3, 4, 5, 6, 7, 8 };     // 0x006bbe8c / 0x006bbe94
static const uint8_t kFillMode[] = { 1, 3, 2, 0 };                // 0x006bbe70
static const uint8_t kBlendOp[] = { 1, 2, 3, 4, 5 };              // 0x006bbe74
static const uint8_t kBlend[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };  // 0x006bbe7c
static const uint8_t kCull[] = { 1, 3, 2, 0 };                    // 0x006bbe88
static const uint8_t kColorWrite[] = { 0, 0xf };                  // 0x006bbe9c
static const uint8_t* const kRenderStateValues[RS_COUNT] = {
    kZEnable, kCompare, kFillMode, nullptr, kBlendOp, kBlend, kBlend, kCull,
    nullptr, nullptr, kCompare, nullptr, kColorWrite,
};

// Sampler-state translation (PTR_DAT_006fd42c tables).
static const uint8_t kAddress[] = { 1, 2, 3, 4, 5 };   // 0x006bbeac
static const uint8_t kFilter[] = { 0, 1, 2, 3 };       // 0x006bbeb4
static const uint8_t* const kSamplerStateValues[SS_COUNT] = {
    kAddress, kAddress, kAddress, kFilter, kFilter, kFilter, nullptr, nullptr, nullptr,
};

// The platform layer's states and primitives are the engine's.
static_assert((int)RS_COUNT == Platform::GFX_RS_COUNT && (int)SS_COUNT == Platform::GFX_SAMP_COUNT, "state slots");

// Records the shader inputs the vertex declaration provides. The vertex
// library gets the fragments that pass each element through; the pixel
// library gets declaration-only calls for position and colour.
static void RecordDeclaration(const GPUState& s, bool vertex, bool pixel)
{
    if (!s.declaration)
        return;
    int texCoord = 0;
    for (int i = 0; i < s.declaration->numElements; ++i) {
        const VertexElement& e = s.declaration->elements[i];
        if (e.stream == 0xff)
            break;
        if (e.usage == VE_POSITION) {
            if (vertex) g_vertexShaders->Add(kVsPositionTransform);
            if (pixel) g_pixelShaders->Add(kPsInputPosition);
        } else if (e.usage == VE_TEXCOORD) {
            if (vertex) {
                g_vertexShaders->Add(kVsTexCoordOut[texCoord]);
                if (texCoord < s.numTexGens && s.texGens[texCoord].enabled)
                    g_vertexShaders->Add(kVsTexCoordTransforms[s.texGens[texCoord].transform]);
            }
            ++texCoord;
        } else if (e.usage == VE_COLOR) {
            if (vertex) g_vertexShaders->Add(kVsColor);
            if (pixel) g_pixelShaders->Add(kPsInputColor);
        }
    }
}

#if defined(SMB_SKIP_UNSEEN)
static Matrix44 g_sentMatrix;   // the last one that went to the vertex shader
#endif

// 0x00627a70
void D3DGraphics::ApplyState(GPUState& current, GPUState& s)
{
    uint32_t dirty = s.dirty;
    bool streamsOrShaders = (dirty & (DIRTY_STREAMS | DIRTY_INDICES | DIRTY_DECLARATION)) != 0;

    if (dirty & (DIRTY_DECLARATION | DIRTY_PIXELSHADER | DIRTY_VERTEXSHADER)) {
        // The declaration decides the shader inputs, so both shaders are
        // rebuilt.
        streamsOrShaders = true;
        dirty |= DIRTY_PIXELSHADER | DIRTY_VERTEXSHADER;
    }

    if (dirty & DIRTY_TEXTURE) {
        if (!s.texture)
            Platform::Gfx_SetTexture(nullptr);
        else if (current.texture != s.texture)
            Platform::Gfx_SetTexture(s.texture->m_d3d->texture);
    }

    if (dirty & DIRTY_SAMPLERS) {
        // Only sampler 0 is sent on PC.
        for (int i = 0; i < SS_COUNT; ++i) {
            uint32_t v = s.samplerStates[0][i];
            if (v == current.samplerStates[0][i] || v == 0xffffffff)
                continue;
            if (kSamplerStateValues[i])
                v = kSamplerStateValues[i][v];
            Platform::Gfx_SetSamplerState((Platform::GfxSamplerState)i, v);
        }
    }

    if (dirty & DIRTY_PIXELSHADER) {
        // The original records the declaration inputs only when the
        // declaration changes and appends the stages to whatever the pixel
        // library already holds; recording from scratch gives the shader
        // that was meant.
        g_pixelShaders->Begin();
        RecordDeclaration(s, false, true);
        for (int i = 0; i < s.numPixelStages; ++i) {
            const PixelStage& st = s.pixelStages[i];
            if (st.channel1) {
                if (st.channel1TexCoord)
                    g_pixelShaders->Add(kPsTexCoordToRegister[st.channel1TexCoord]);
                g_pixelShaders->Add(kPsChannel1Sources[st.channel1]);
            }
            if (st.channel2) {
                if (st.channel2TexCoord)
                    g_pixelShaders->Add(kPsTexCoordToRegister[st.channel2TexCoord]);
                g_pixelShaders->Add(kPsChannel2Sources[st.channel2]);
            }
            if (st.operation)
                g_pixelShaders->Add(kPsOperations[st.operation]);
            if (st.output)
                g_pixelShaders->Add(kPsOutputs[st.output]);
        }
        s.pixelShader = g_pixelShaders->GetShader();
        if (current.pixelShader != s.pixelShader)
            Platform::Gfx_SetPixelShader(s.pixelShader);
        Platform::Gfx_SetPixelConstants(3, s.shaderParams, 1);   // 0x004f2da0
    }

    if (streamsOrShaders) {
        if (dirty & DIRTY_STREAMS) {
            for (int i = 0; i < GPUState::MAX_STREAMS; ++i) {
                VertexBuffer* vb = s.streams[i];
                if (current.streams[i] != vb)
                    Platform::Gfx_SetStream(i, vb ? vb->d3d : nullptr, vb ? vb->stride : 0);
                if (vb && (vb->frequencyType == 1 || vb->frequencyType == 2))
                    Platform::Gfx_SetStreamFrequency(i, vb->frequencyType, vb->frequency);
            }
        }
        // The original also sends the index buffer here (+0x14 of the
        // object); nothing in the game has one.
        if (dirty & DIRTY_DECLARATION) {
            Platform::Gfx_SetLayout(s.declaration ? s.declaration->d3d : nullptr);
            dirty |= DIRTY_VERTEXSHADER;
        }
        if (dirty & DIRTY_VERTEXSHADER) {
            g_vertexShaders->Begin();
            RecordDeclaration(s, true, false);
            s.vertexShader = g_vertexShaders->GetShader();
            if (current.vertexShader != s.vertexShader)
                Platform::Gfx_SetVertexShader(s.vertexShader);
        }
    }

    if (dirty & DIRTY_RENDERSTATES) {
        for (int i = 0; i < RS_COUNT; ++i) {
            uint32_t v = s.renderStates[i];
            if (v == 0xffffffff || current.renderStates[i] == v)
                continue;
            if (kRenderStateValues[i])
                v = kRenderStateValues[i][v];
            Platform::Gfx_SetRenderState((Platform::GfxRenderState)i, v);
        }
    }

    if (dirty & DIRTY_MATRICES) {
        if (s.matricesChanged == 1) {
            Matrix44 world;
            world.SetIdentity();
            bool any = false;
            for (int i = 0; i < Graphics::NUM_MATRICES; ++i) {
                if ((s.matrixMode == 0 && i != 2) || s.matrixMode == 1) {
                    Matrix44::Multiply(world, world, g_graphics->Matrix(i));
                    any = true;
                }
            }
            // Rows of the matrix go to c0..c3; HLSL reads them as the
            // columns of matWorld, and _fragPosTrans does mul(pos, matWorld).
            if (any) {
                Platform::Gfx_SetVertexConstants(0, world.m, 4);
#if defined(SMB_SKIP_UNSEEN)
                g_sentMatrix = world;
#endif
            }
        }
        s.matricesChanged = 0;
    }

    s.dirty = 0;
    current = s;
}

#if defined(SMB_SKIP_UNSEEN)
// Whether any of a quad's picture can fall into the viewport. The original
// leaves that to the video card, but a level can have hundreds of pieces out
// of sight, and to send each is what takes the time.
bool D3DGraphics::QuadInView(GPUState& s) const
{
    if ((s.dirty & DIRTY_MATRICES) && s.matricesChanged == 1) {
        // As ApplyState does; a later draw may count on this one having
        // sent it.
        Matrix44 world;
        world.SetIdentity();
        bool any = false;
        for (int i = 0; i < Graphics::NUM_MATRICES; ++i) {
            if ((s.matrixMode == 0 && i != 2) || s.matrixMode == 1) {
                Matrix44::Multiply(world, world, g_graphics->Matrix(i));
                any = true;
            }
        }
        if (any) {
            Platform::Gfx_SetVertexConstants(0, world.m, 4);
            g_sentMatrix = world;
        }
        s.matricesChanged = 0;
    }
    // The corners are at -1 and 1. All of them beyond the same edge?
    const float* m = g_sentMatrix.m;
    int beyond[4] = {}, hidden = 0;
    for (int corner = 0; corner < 4; ++corner) {
        const float x = corner & 1 ? 1.0f : -1.0f, y = corner & 2 ? 1.0f : -1.0f;
        const float w = m[12] * x + m[13] * y + m[15];
        const float edge = w + fabsf(w) * 0.01f;   // some room for rounding
        const float at[2] = { m[0] * x + m[1] * y + m[3], m[4] * x + m[5] * y + m[7] };
        for (int i = 0; i < 2; ++i) {
            beyond[i * 2] += at[i] > edge;
            beyond[i * 2 + 1] += -at[i] > edge;
        }
        hidden += w > 0.0f && at[1] < (m_hiddenBelow - 0.01f) * w;
    }
    return beyond[0] < 4 && beyond[1] < 4 && beyond[2] < 4 && beyond[3] < 4 && hidden < 4;
}

Platform::GfxArea D3DGraphics::AreaInSight() const
{
    Platform::GfxArea area = m_viewport;
    if (m_hiddenBelow > -1.0f)
        area.height = std::min(area.height, (uint32_t)std::max(1.0f, (1.0f - m_hiddenBelow) * 0.5f * (float)area.height + 2.0f));
    return area;
}
#endif

// 0x006287e0
void D3DGraphics::DrawState(GPUState& current, GPUState& desired)
{
#if defined(SMB_SKIP_UNSEEN)
    if (desired.vertexStream == g_fullscreenQuad && !QuadInView(desired))
        return;   // what has changed is sent with the next draw
    if (desired.renderStates[RS_ZWRITEENABLE] != 0)
        m_depthDrawn = true;
#endif
    ApplyState(current, desired);
    // With an index buffer the original calls DrawIndexedPrimitive; nothing
    // in the game has one. It calls DebugBreak on a failed DrawPrimitive.
    Platform::Gfx_Draw((Platform::GfxPrimitive)current.primitiveType, current.primitiveCount);
    for (int i = 0; i < current.numStreams; ++i) {
        VertexBuffer* vb = current.streams[i];
        if (vb && (vb->frequencyType == 1 || vb->frequencyType == 2))
            Platform::Gfx_SetStreamFrequency(i, 0, 1);
    }
}
