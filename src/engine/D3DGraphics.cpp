// Src\D3DGraphics.cpp
#include "D3DGraphics.h"
#include "Log.h"
#include "ShaderLibrary.h"
#include "Window.h"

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
    // TODO: fullscreen goes through a device Reset later (0x004f8ef0 area).

    DWORD behaviour = D3DCREATE_MULTITHREADED |
        ((caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) ? (D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_PUREDEVICE)
                                                          : D3DCREATE_SOFTWARE_VERTEXPROCESSING);
    HRESULT hr = m_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_window->Handle(), behaviour,
                                     &g_presentParams, &m_device);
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

    DEVMODEA mode = {};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    g_refreshRate = mode.dmDisplayFrequency;

    // Registers LoadShaderLibraries as a device-reset callback
    // (0x004f3570), then runs it once.
    LoadShaderLibraries();
    // TODO: copies the final back-buffer size into the window and the
    // current-resolution globals (DAT_006f8d80..88).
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
