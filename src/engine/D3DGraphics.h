// Direct3D 9 back end (Src\D3DGraphics.cpp).
//
// The original links d3dx9_43 for shader profiles, shader compiling and
// texture loading. The reconstruction avoids D3DX (it is not in current
// Windows SDKs): profiles come from the device caps, and later shader
// compiling will use d3dcompiler_47 / texture loading WIC. Each
// replacement is marked "D3DX replacement".
//
// D3D9Ex replacement: the original resets the device after releasing
// every default-pool resource through the device-lost callbacks and
// making them again through the device-reset callbacks (0x004f3700 /
// 0x004f3a30). Those callbacks are not rebuilt, so the device is made
// with Direct3D 9Ex, whose ResetEx keeps the resources.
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
    // Whether the device can be reset while the resources live (D3D9Ex).
    bool CanReset() const { return m_deviceEx != nullptr; }

    // 0x00628980 / 0x00628160: the back buffer becomes `width` x
    // `height`, and the window a centred one of that size or (`fullscreen`
    // 1) a borderless one covering the screen. False when the device could
    // not be reset.
    bool ResetDevice(uint16_t width, uint16_t height, uint32_t fullscreen);

    // 0x006285f0 / 0x00628880 / 0x006288a0
    void BeginScene();
    void EndScene();
    void Present();    // sets g_deviceLost on D3DERR_DEVICELOST

    // 0x00628610: binds a render-target texture and a viewport covering it.
    void SetRenderTarget(struct D3DTexture* target);
    // 0x00628960: binds the back buffer again and resets the viewport.
    void RestoreBackBuffer(int viewportMode);
    // 0x00628530: viewport for the window. Mode 0 is all of it, 1 the
    // 16:9 part in its middle (bars above and below on a taller screen), 2
    // the 4:3 part (bars at the sides).
    void ResetViewport(int viewportMode);
    // The picture of a two-player race: from now on every viewport is the
    // left (1) or right (2) half, or again as above (0). Each half is half
    // the width of the 16:9 picture and four fifths of its height.
    void SetSplit(int half);

    // 0x00627a70: sends the dirty parts of `desired` that differ from
    // `current` to the device, building shaders as needed, then copies
    // desired over current.
    void ApplyState(struct GPUState& current, struct GPUState& desired);
    // 0x006287e0: ApplyState, then the draw call.
    void DrawState(struct GPUState& current, struct GPUState& desired);

    // 0x00628050: (re)loads the pixel and vertex shader libraries.
    static void LoadShaderLibraries();

private:
    int m_split = 0;   // SetSplit
    IDirect3DDevice9*  m_device;       // +0x00
    IDirect3D9*        m_d3d;          // +0x04
    IDirect3DSurface9* m_backBuffer;   // +0x08 (sizeof == 0x0c)
    IDirect3D9Ex*       m_d3dEx = nullptr;      // D3D9Ex replacement
    IDirect3DDevice9Ex* m_deviceEx = nullptr;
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
// DAT_0070b588: 0 fine; 1 lost (Present); 4 a new video mode was asked
// for; 2 the reset failed (tried again each frame); 3 resetting.
extern int                   g_deviceLost;           // DAT_0070b588

// DAT_006f8d80..88: the size and full screen setting the device is reset
// to.
struct VideoMode
{
    int width;
    int height;
    int fullscreen;
};
extern VideoMode             g_videoMode;
