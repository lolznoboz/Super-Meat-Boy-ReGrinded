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

#include <stdio.h>
#include <string.h>

#pragma comment(lib, "d3d9.lib")

D3DGraphics*          g_d3dGraphics = nullptr;   // DAT_00711148
D3DPRESENT_PARAMETERS g_presentParams;           // DAT_00711100
ShaderLibrary*        g_pixelShaders = nullptr;  // DAT_00711140
ShaderLibrary*        g_vertexShaders = nullptr; // DAT_00711144
const char*           g_pixelShaderProfile = nullptr;
const char*           g_vertexShaderProfile = nullptr;
uint32_t              g_maxTextureWidth = 0;
uint32_t              g_maxTextureHeight = 0;
uint32_t              g_maxSimultaneousTextures = 0;
uint32_t              g_refreshRate = 60;
int                   g_deviceLost = 0;
VideoMode             g_videoMode = { 0, 0, 0 };   // DAT_006f8d80
const char*           g_rendererName = nullptr;   // DAT_0070b594: "DirectX 9"

// D3DX replacement for D3DXGetPixelShaderProfile / D3DXGetVertexShaderProfile:
// the highest profile the caps allow, spelled the way D3DX spells it.
static const char* PixelShaderProfile(const D3DCAPS9& caps)
{
    DWORD v = caps.PixelShaderVersion;
    if (v >= D3DPS_VERSION(3, 0)) return "ps_3_0";
    if (v >= D3DPS_VERSION(2, 0)) {
        if (caps.PS20Caps.NumTemps >= 32 && (caps.PS20Caps.Caps & D3DPS20CAPS_ARBITRARYSWIZZLE)) return "ps_2_a";
        if (caps.PS20Caps.NumTemps >= 32) return "ps_2_b";
        return "ps_2_0";
    }
    if (v >= D3DPS_VERSION(1, 4)) return "ps_1_4";
    if (v >= D3DPS_VERSION(1, 3)) return "ps_1_3";
    if (v >= D3DPS_VERSION(1, 2)) return "ps_1_2";
    if (v >= D3DPS_VERSION(1, 1)) return "ps_1_1";
    return nullptr;
}

static const char* VertexShaderProfile(const D3DCAPS9& caps)
{
    DWORD v = caps.VertexShaderVersion;
    if (v >= D3DVS_VERSION(3, 0)) return "vs_3_0";
    if (v >= D3DVS_VERSION(2, 0)) return caps.VS20Caps.NumTemps >= 13 ? "vs_2_a" : "vs_2_0";
    if (v >= D3DVS_VERSION(1, 1)) return "vs_1_1";
    return nullptr;
}

// Errors here are thrown as TommunismEngineD3DError in the original
// (0x006276b0 builds the message); we report them as fatal errors.
[[noreturn]] static void DeviceError(const char* msg)
{
    FatalError(msg);
}

// 0x006271d0
D3DGraphics::D3DGraphics()
    : m_device(nullptr), m_d3d(nullptr), m_backBuffer(nullptr)
{
    // D3D9Ex replacement (see the header); plain Direct3D 9 when 9Ex is
    // missing, where video modes then change at the next start.
    if (SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION, &m_d3dEx)))
        m_d3d = m_d3dEx;
    else
        m_d3d = Direct3DCreate9(D3D_SDK_VERSION);   // 0x20
    g_d3dGraphics = this;
    if (!m_d3d)
        DeviceError("Could not create Direct3D 9");

    memset(&g_presentParams, 0, sizeof(g_presentParams));
    D3DCAPS9 caps = {};
    m_d3d->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps);
    g_maxTextureHeight = caps.MaxTextureHeight;
    g_maxTextureWidth = caps.MaxTextureWidth;
    g_maxSimultaneousTextures = caps.MaxSimultaneousTextures;

    g_presentParams.BackBufferFormat = D3DFMT_X8R8G8B8;   // 0x16
    g_presentParams.BackBufferCount = 1;
    g_presentParams.BackBufferHeight = g_window->Height();
    g_presentParams.BackBufferWidth = g_window->Width();
    g_presentParams.SwapEffect = D3DSWAPEFFECT_DISCARD;
    g_presentParams.AutoDepthStencilFormat = D3DFMT_D24X8;   // 0x4d
    g_presentParams.hDeviceWindow = g_window->Handle();
    g_presentParams.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    g_presentParams.Windowed = TRUE;
    g_presentParams.EnableAutoDepthStencil = TRUE;
    // Always windowed: the original never takes the screen over either. Its
    // "fullscreen" is a borderless window the size of the desktop, onto
    // which Direct3D stretches the chosen resolution.

    DWORD behaviour = D3DCREATE_MULTITHREADED |
        ((caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) ? (D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_PUREDEVICE)
                                                          : D3DCREATE_SOFTWARE_VERTEXPROCESSING);
    HRESULT hr;
    if (m_d3dEx) {
        hr = m_d3dEx->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_window->Handle(), behaviour,
                                     &g_presentParams, nullptr, &m_deviceEx);
        m_device = m_deviceEx;
    } else {
        hr = m_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_window->Handle(), behaviour,
                                 &g_presentParams, &m_device);
    }
    if (FAILED(hr)) {
        char msg[0x200];
        sprintf(msg, "Could not create graphics device. \nFailed with Error: %i \nFormat: %i \nRes: %i x %i \nWindowed: %i",
                (int)hr, (int)g_presentParams.BackBufferFormat, (int)g_presentParams.BackBufferWidth,
                (int)g_presentParams.BackBufferHeight, (int)g_presentParams.Windowed);
        DeviceError(msg);
    }

    if (!g_pixelShaderProfile)
        g_pixelShaderProfile = PixelShaderProfile(caps);
    if (!g_vertexShaderProfile)
        g_vertexShaderProfile = VertexShaderProfile(caps);
    if (!g_pixelShaderProfile)
        DeviceError("Could not get Pixel Shader version. Pixel Shader 2.0 is required");
    if (!g_vertexShaderProfile)
        DeviceError("Could not get Vertex Shader version. Vertex Shader 2.0 is required");
    if (strcmp(g_vertexShaderProfile, "vs_1_1") == 0)
        DeviceError("Your graphics card does not support the minimum of Vertex Shader 2.0");
    if (strcmp(g_pixelShaderProfile, "ps_1_1") == 0 || strcmp(g_pixelShaderProfile, "ps_1_2") == 0 ||
        strcmp(g_pixelShaderProfile, "ps_1_3") == 0 || strcmp(g_pixelShaderProfile, "ps_1_4") == 0)
        DeviceError("Your graphics card does not support the minimum of Pixel Shader 2.0");

    m_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &m_backBuffer);
    g_rendererName = "DirectX 9";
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
    if (m_backBuffer) m_backBuffer->Release();
    if (m_device) m_device->Release();
    if (m_d3d) m_d3d->Release();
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
    if (!m_deviceEx)
        return false;
    g_presentParams.BackBufferWidth = width;
    g_presentParams.BackBufferHeight = height;
    g_window->SetMode(width, height, fullscreen);

    if (m_backBuffer) {
        m_backBuffer->Release();
        m_backBuffer = nullptr;
    }
    if (FAILED(m_deviceEx->ResetEx(&g_presentParams, nullptr))) {
        Log_Printf(g_engineLog, "Could not recreate device");
        return false;
    }

    HWND hwnd = g_window->Handle();
    int x = 0, y = 0, w, h;
    LONG style, exStyle;
    if (fullscreen == 0) {
        style = WS_OVERLAPPEDWINDOW;   // 0x00cf0000
        exStyle = WS_EX_APPWINDOW | WS_EX_WINDOWEDGE;   // 0x40100
        RECT rc;
        SetRect(&rc, 0, 0, width, height);
        AdjustWindowRectEx(&rc, style, FALSE, exStyle);
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
        x = (g_window->ScreenWidth() >> 1) - (w >> 1);
        y = (g_window->ScreenHeight() >> 1) - (h >> 1);
    } else {
        style = WS_POPUP;
        exStyle = WS_EX_APPWINDOW;   // 0x40000
        w = g_window->ScreenWidth();
        h = g_window->ScreenHeight();
    }
    SetWindowLongA(hwnd, GWL_EXSTYLE, exStyle);
    SetWindowLongA(hwnd, GWL_STYLE, style | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    // SWP_SHOWWINDOW: the style above has no WS_VISIBLE.
    SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);   // 0x160

    m_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &m_backBuffer);
    D3DVIEWPORT9 vp = { 0, 0, width, height, 0.0f, 1.0f };
    m_device->SetViewport(&vp);
    return true;
}

void D3DGraphics::BeginScene() { m_device->BeginScene(); }   // 0x006285f0
void D3DGraphics::EndScene() { m_device->EndScene(); }       // 0x00628880

// 0x006288a0 (DAT_0070acb4 is a present mode; 0 and 3 present)
void D3DGraphics::Present()
{
    HRESULT hr = m_device->Present(nullptr, nullptr, nullptr, nullptr);
    if (hr != D3D_OK && hr == D3DERR_DEVICELOST)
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
void D3DGraphics::SetRenderTarget(D3DTexture* target)
{
    m_device->SetRenderTarget(0, target->surface);
    D3DVIEWPORT9 vp = { 0, 0, target->width, target->height, 0.0f, 1.0f };
    m_device->SetViewport(&vp);
}

// 0x00628960
void D3DGraphics::RestoreBackBuffer(int viewportMode)
{
    m_device->SetRenderTarget(0, m_backBuffer);
    ResetViewport(viewportMode);
}

// 0x00628530
void D3DGraphics::ResetViewport(int viewportMode)
{
    DWORD width = g_window->Width();
    DWORD height = g_window->Height();
    if (m_split != 0)
        viewportMode = 1;
    if (viewportMode == 1)
        height = (DWORD)((float)width / 1.7777778f);   // 0x00681c80
    else if (viewportMode == 2)
        width = (DWORD)((float)height * 1.3333334f);   // 0x00692ab0
    // On a window wider than the shape (mode 1) or narrower (mode 2) the
    // original asks for a viewport larger than the target, which Direct3D
    // refuses, so the whole target stays in use.
    if (width > g_window->Width() || height > g_window->Height()) {
        width = g_window->Width();
        height = g_window->Height();
    }
    D3DVIEWPORT9 vp = { (g_window->Width() - width) >> 1, (g_window->Height() - height) >> 1,
                        width, height, 0.0f, 1.0f };
    if (m_split != 0) {
        // As on the Switch, with a line of one pixel between the halves.
        vp.Width = width / 2;
        vp.Height = height * 4 / 5;
        vp.Y += (height - vp.Height) / 2;
        if (m_split == 1)
            vp.Width -= 1;
        else
            vp.X += width / 2;
    }
    m_device->SetViewport(&vp);
}

void D3DGraphics::SetSplit(int half)
{
    m_split = half;
    ResetViewport(g_graphics->ViewportMode());
}

// Render-state translation (DAT_006bbec0 ids, PTR_DAT_006fd3f8 tables).
static const D3DRENDERSTATETYPE kRenderStateIds[RS_COUNT] = {
    D3DRS_ZENABLE, D3DRS_ZFUNC, D3DRS_FILLMODE, D3DRS_ZWRITEENABLE, D3DRS_BLENDOP, D3DRS_SRCBLEND,
    D3DRS_DESTBLEND, D3DRS_CULLMODE, D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC,
    D3DRS_ALPHAREF, D3DRS_COLORWRITEENABLE,
};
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

// Sampler-state translation (DAT_006bbea0 ids, PTR_DAT_006fd42c tables).
static const D3DSAMPLERSTATETYPE kSamplerStateIds[SS_COUNT] = {
    D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DSAMP_ADDRESSW, D3DSAMP_MAGFILTER, D3DSAMP_MINFILTER,
    D3DSAMP_MIPFILTER, D3DSAMP_MIPMAPLODBIAS, D3DSAMP_MAXMIPLEVEL, D3DSAMP_MAXANISOTROPY,
};
static const uint8_t kAddress[] = { 1, 2, 3, 4, 5 };   // 0x006bbeac
static const uint8_t kFilter[] = { 0, 1, 2, 3 };       // 0x006bbeb4
static const uint8_t* const kSamplerStateValues[SS_COUNT] = {
    kAddress, kAddress, kAddress, kFilter, kFilter, kFilter, nullptr, nullptr, nullptr,
};

// DAT_006bbeb8
static const D3DPRIMITIVETYPE kPrimitiveTypes[] = {
    D3DPT_TRIANGLELIST, D3DPT_TRIANGLEFAN, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLELIST,
    D3DPT_POINTLIST, D3DPT_LINELIST,
};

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

// 0x00627a70
void D3DGraphics::ApplyState(GPUState& current, GPUState& s)
{
    IDirect3DDevice9* dev = m_device;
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
            dev->SetTexture(0, nullptr);
        else if (current.texture != s.texture)
            dev->SetTexture(0, s.texture->m_d3d->texture);
    }

    if (dirty & DIRTY_SAMPLERS) {
        // Only sampler 0 is sent on PC.
        for (int i = 0; i < SS_COUNT; ++i) {
            uint32_t v = s.samplerStates[0][i];
            if (v == current.samplerStates[0][i] || v == 0xffffffff)
                continue;
            if (kSamplerStateValues[i])
                v = kSamplerStateValues[i][v];
            dev->SetSamplerState(0, kSamplerStateIds[i], v);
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
            dev->SetPixelShader((IDirect3DPixelShader9*)s.pixelShader);
        dev->SetPixelShaderConstantF(3, s.shaderParams, 1);   // 0x004f2da0
    }

    if (streamsOrShaders) {
        if (dirty & DIRTY_STREAMS) {
            for (int i = 0; i < GPUState::MAX_STREAMS; ++i) {
                VertexBuffer* vb = s.streams[i];
                if (current.streams[i] != vb)
                    dev->SetStreamSource(i, vb ? vb->d3d : nullptr, 0, vb ? vb->stride : 0);
                if (vb && vb->frequencyType == 1)
                    dev->SetStreamSourceFreq(i, vb->frequency | D3DSTREAMSOURCE_INDEXEDDATA);
                else if (vb && vb->frequencyType == 2)
                    dev->SetStreamSourceFreq(i, vb->frequency | D3DSTREAMSOURCE_INSTANCEDATA);
            }
        }
        if (dirty & DIRTY_INDICES)
            dev->SetIndices(nullptr);   // TODO: IndexBuffer (+0x14 of the object)
        if (dirty & DIRTY_DECLARATION) {
            dev->SetVertexDeclaration(s.declaration ? s.declaration->d3d : nullptr);
            dirty |= DIRTY_VERTEXSHADER;
        }
        if (dirty & DIRTY_VERTEXSHADER) {
            g_vertexShaders->Begin();
            RecordDeclaration(s, true, false);
            s.vertexShader = g_vertexShaders->GetShader();
            if (current.vertexShader != s.vertexShader)
                dev->SetVertexShader((IDirect3DVertexShader9*)s.vertexShader);
        }
    }

    if (dirty & DIRTY_RENDERSTATES) {
        for (int i = 0; i < RS_COUNT; ++i) {
            uint32_t v = s.renderStates[i];
            if (v == 0xffffffff || current.renderStates[i] == v)
                continue;
            if (kRenderStateValues[i])
                v = kRenderStateValues[i][v];
            dev->SetRenderState(kRenderStateIds[i], v);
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
            if (any)
                dev->SetVertexShaderConstantF(0, world.m, 4);
        }
        s.matricesChanged = 0;
    }

    s.dirty = 0;
    current = s;
}

// 0x006287e0
void D3DGraphics::DrawState(GPUState& current, GPUState& desired)
{
    ApplyState(current, desired);
    HRESULT hr;
    if (!current.indices)
        hr = m_device->DrawPrimitive(kPrimitiveTypes[current.primitiveType], 0, current.primitiveCount);
    else
        hr = m_device->DrawIndexedPrimitive(kPrimitiveTypes[current.primitiveType], 0, 0, current.vertexCount, 0,
                                            current.primitiveCount);
    (void)hr;   // the original calls DebugBreak on a failed DrawPrimitive
    for (int i = 0; i < current.numStreams; ++i) {
        VertexBuffer* vb = current.streams[i];
        if (vb && (vb->frequencyType == 1 || vb->frequencyType == 2))
            m_device->SetStreamSourceFreq(i, 1);
    }
}
