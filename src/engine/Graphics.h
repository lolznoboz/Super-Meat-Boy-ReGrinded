// Platform-independent graphics interface (Src\Graphics.cpp), 0x9cc bytes
// in the original:
//   +0x000  four matrices (MATRIX_*), multiplied into matWorld
//   +0x340  ?
//   +0x348  viewport mode (0 full window; 1/2 letterbox, see 0x00628530)
//   +0x34c  current GPUState
//   +0x688  desired GPUState (+0x9c4 points at it)
//   +0x9c8  bound render-target texture
#pragma once

#include "GPUState.h"
#include "Matrix.h"

#include <stdint.h>

struct Color { float r, g, b, a; };

class Graphics
{
public:
    enum { NUM_MATRICES = 4 };

    Graphics();    // 0x004f1ee0
    ~Graphics();   // thunk 0x006287b0 path

    // Frame
    void BeginFrame();                              // 0x006285f0 BeginScene
    void EndFrame();                                // 0x00628880 EndScene + 0x006288a0 Present
    void Clear(const Color& color, int flags);      // 0x004f2300 -> 0x00628690 (1 target, 2 depth)

    // Render targets
    void SetRenderTarget(SMB_1::Texture* target);   // 0x004f22a0
    void RestoreBackBuffer();                       // 0x004f29d0
    void ReleaseRenderTarget();                     // 0x004f2f30

    // Desired state
    // 0x004f2e50. Returns the texture slot used (always 0 on PC).
    int  SetTexture(int slot, SMB_1::Texture* texture);
    void SetRenderState(int slot, uint32_t value);                // 0x004f2dc0
    void SetSamplerState(int sampler, int slot, uint32_t value);  // 0x004f2df0
    void ClearPixelStages();                                      // 0x004f2af0
    // 0x004f2060. index -1 appends a stage.
    void SetPixelStage(int channel1, int channel1TexCoord, int channel2, int channel2TexCoord,
                       int operation, int output, int index = -1);
    void ClearTexGens();                                          // 0x004f2b10
    // 0x004f2a60: while g_deviceLost is set, the device is reset to
    // g_videoMode (with 0x004f27d0 before and 0x004f2730 after).
    void ResetDevice(const struct VideoMode& mode);
    // 0x004f2190. index -1 appends a generator.
    void SetTexGen(int unk0, int enabled, int transform, int index = -1);
    void DisableFog();                                            // 0x004f2320
    // 0x004f2360 / 0x004f2640: turns the fog stage off / back on.
    void SetFogEnabled(int enabled);
    // 0x004f2b80 -> 0x006289f0: pixel constant 4 = p[0..3], 5 = (p[4], p[5], 0, 0).
    void SetDepthFog(const float* p);
    // 0x004f2bc0: the stage appended to every draw while fog is enabled
    // (render layers use it to tint everything by the layer colour).
    void SetFogStage(int channel1, int channel1TexCoord, int channel2, int channel2TexCoord,
                     int operation, int output = OUT_RESULT);
    void SetShaderParams(float x, float y, float z, float w);     // 0x004f2d20
    // 0x004f2c90: copies `src` into matrix `index` (identity if NULL).
    void SetMatrix(int index, const Matrix44* src);
    // 0x004f28d0 / 0x004f26c0: push matrix `index` onto the stack, whose
    // product (outermost push applied last) is kept in MATRIX 1.
    void PushMatrix(int index);
    void PopMatrix();
    // 0x004f2e30 -> 0x00628ac0: a texture-coordinate transform (3 rows)
    // straight to its vertex shader constants.
    void SetTexGenMatrix(int slot, const Matrix44& m);
    Matrix44& EditMatrix(int index);                              // 0x004f2690
    void SetMatrixMode(int mode);                                 // 0x004f2ce0
    void SetViewportMode(int mode) { m_viewportMode = mode; }     // 0x004f2680
    int ViewportMode() const { return m_viewportMode; }
    void SetPixelConstant(int reg, const float* value);           // 0x004f2d00 -> 0x006289d0
    void Draw(VertexStream* stream, void* indices);               // 0x004f2390

    GPUState&       Desired()        { return *m_desired; }
    GPUState&       Current()        { return m_current; }
    const Matrix44& Matrix(int i) const { return m_matrices[i]; }

private:
    enum { MAX_PUSHED = 8 };
    Matrix44        m_matrices[NUM_MATRICES];   // +0x000
    Matrix44        m_stack[MAX_PUSHED];        // +0x100
    int             m_numPushed = 0;            // +0x340
    int             m_viewportMode = 0;         // +0x348
    GPUState        m_current;                  // +0x34c
    GPUState        m_desiredStorage;           // +0x688
    GPUState*       m_desired;                  // +0x9c4
    SMB_1::Texture* m_renderTarget = nullptr;   // +0x9c8
};

extern Graphics* g_graphics;   // DAT_0070b590
extern uint32_t  g_frameCounter;   // DAT_0070bed4
