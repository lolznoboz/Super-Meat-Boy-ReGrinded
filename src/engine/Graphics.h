// Platform-independent graphics interface (Src\Graphics.cpp). 0x9cc bytes
// in the original: four 4x4 matrices at +0x000, two GPUState blocks
// (desired at +0x688, current at +0x34c, 0x33c bytes each) that
// D3D state changes are diffed against, and the D3DGraphics back end.
//
// Only device setup, clearing and presenting are reconstructed so far;
// the GPUState machinery (0x004f2060 ... 0x00627a70) comes next.
#pragma once

#include <stdint.h>

struct Color { float r, g, b, a; };

class Graphics
{
public:
    // 0x004f1ee0
    Graphics();
    // thunk 0x006287b0 path
    ~Graphics();

    void BeginFrame();                    // 0x006285f0 BeginScene + 0x004f29d0 ...
    void Clear(const Color& color, int flags);   // 0x004f2300 -> 0x00628690
    void EndFrame();                      // 0x00628880 EndScene + 0x006288a0 Present
};

extern Graphics* g_graphics;   // DAT_0070b590
