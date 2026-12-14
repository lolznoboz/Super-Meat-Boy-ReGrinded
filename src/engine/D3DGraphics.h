// Direct3D 9 back end (Src\D3DGraphics.cpp).
//
// The original links d3dx9_43 for shader profiles, shader compiling and
// texture loading. The reconstruction avoids D3DX (it is not in current
// Windows SDKs): profiles come from the device caps, and later shader
// compiling will use d3dcompiler_47 / texture loading WIC. Each
// replacement is marked "D3DX replacement".
#pragma once

#include <d3d9.h>
#include <stdint.h>

class ShaderLibrary;

class D3DGraphics
{
public:
    // 0x006271d0: creates the device for g_window. Fatal on failure.
    D3DGraphics();
    // 0x006278d0
    ~D3DGraphics();

    IDirect3DDevice9* Device() const { return m_device; }

    // 0x006285f0 / 0x00628880 / 0x006288a0
    void BeginScene();
    void EndScene();
    void Present();    // sets g_deviceLost on D3DERR_DEVICELOST

    // 0x00628610: binds a render-target texture and a viewport covering it.
    void SetRenderTarget(struct D3DTexture* target);
    // 0x00628960: binds the back buffer again and resets the viewport.
    void RestoreBackBuffer(int viewportMode);
    // 0x00628530: viewport for the window (mode 0 full; 1/2 letterbox, TODO).
    void ResetViewport(int viewportMode);

    // 0x00627a70: sends the dirty parts of `desired` that differ from
    // `current` to the device, building shaders as needed, then copies
    // desired over current.
    void ApplyState(struct GPUState& current, struct GPUState& desired);
    // 0x006287e0: ApplyState, then the draw call.
    void DrawState(struct GPUState& current, struct GPUState& desired);

    // 0x00628050: (re)loads the pixel and vertex shader libraries.
    static void LoadShaderLibraries();

private:
    IDirect3DDevice9*  m_device;       // +0x00
    IDirect3D9*        m_d3d;          // +0x04
    IDirect3DSurface9* m_backBuffer;   // +0x08 (sizeof == 0x0c)
};

// 0x00628740: creates g_d3dGraphics if it doesn't exist yet.
void D3DGraphics_Create();
// thunk 0x006287b0
void D3DGraphics_Destroy();

extern D3DGraphics*          g_d3dGraphics;       // DAT_00711148
extern D3DPRESENT_PARAMETERS g_presentParams;     // DAT_00711100
extern ShaderLibrary*        g_pixelShaders;      // DAT_00711140
extern ShaderLibrary*        g_vertexShaders;     // DAT_00711144
extern const char*           g_pixelShaderProfile;   // DAT_007111b4
extern const char*           g_vertexShaderProfile;  // DAT_0071119c
extern uint32_t              g_maxTextureWidth;      // DAT_006fd450
extern uint32_t              g_maxTextureHeight;     // DAT_006fd454
extern uint32_t              g_maxSimultaneousTextures; // DAT_006f8d08
extern uint32_t              g_refreshRate;          // DAT_0070b598
extern int                   g_deviceLost;           // DAT_0070b588
