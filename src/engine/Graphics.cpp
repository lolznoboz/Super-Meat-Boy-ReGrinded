// Src\Graphics.cpp
#include "Graphics.h"
#include "D3DGraphics.h"
#include "Log.h"

Graphics* g_graphics = nullptr;   // DAT_0070b590

// 0x004f1ee0
Graphics::Graphics()
{
    if (g_graphics)
        FatalError("The graphics interface has already been created");
    g_graphics = this;
    // TODO: GPUState init (0x004f1e70 x2), dirty flag 0x20, matrices to identity (0x00450920 x4).
    D3DGraphics_Create();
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

// 0x004f2300 -> 0x00628690. Bit 1 of `flags` clears the depth buffer; the
// colour target is cleared when bit 0 or 2 is set (as the export reads).
void Graphics::Clear(const Color& c, int flags)
{
    auto to8 = [](float v) { return (unsigned)(int)(v * 255.0f) & 0xff; };   // _ftol, as the original
    D3DCOLOR color = D3DCOLOR_ARGB(to8(c.a), to8(c.r), to8(c.g), to8(c.b));
    DWORD d3dFlags = (flags & 2) | ((flags & 5) != 0 ? D3DCLEAR_TARGET : 0);
    g_d3dGraphics->Device()->Clear(0, nullptr, d3dFlags, color, 1.0f, 0);
}

void Graphics::EndFrame()
{
    g_d3dGraphics->EndScene();
    g_d3dGraphics->Present();
}
