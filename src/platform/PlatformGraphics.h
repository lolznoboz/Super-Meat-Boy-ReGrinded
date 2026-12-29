// Platform graphics: the small layer between the engine's renderer
// (engine/D3DGraphics.cpp, Texture.cpp, VertexBuffer.cpp and
// ShaderLibrary.cpp) and the system's graphics API. It follows what the
// original asks of Direct3D 9, and win32/PlatformGraphics_D3D9.cpp makes
// just those calls. Where a number means something, it means what it does in
// Direct3D 9: clip space has z from 0 to 1, the y of a texture runs down,
// pixel centres are at whole numbers, matrices come in rows.
//
// One thread draws at a time (see Gfx_ReleaseThread). Textures, buffers and
// layouts may be made, filled and destroyed on any thread.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Platform {

struct GfxTexture;
struct GfxBuffer;
struct GfxLayout;
struct GfxShader;

// ---- The device ----

struct GfxInfo
{
    const char* name = "";                  // "DirectX 9"
    uint32_t    maxTextureWidth = 0;
    uint32_t    maxTextureHeight = 0;
    uint32_t    maxSimultaneousTextures = 0;
};

// Opens the device on `window` with a back buffer of width x height. False,
// with the reason in `error`, if that fails.
bool Gfx_Open(void* window, uint32_t width, uint32_t height, GfxInfo* info, char* error, size_t errorSize);
// What was made with the device may be destroyed later.
void Gfx_Close();
// Whether Gfx_Reset works; it keeps the textures, buffers and shaders.
bool Gfx_CanReset();
// Gives the back buffer another size.
bool Gfx_Reset(uint32_t width, uint32_t height);

void Gfx_BeginScene();
void Gfx_EndScene();
// Shows the back buffer. True if the device was found to be lost.
bool Gfx_Present();
// What the log calls the frames from now on, where it says how long they
// take (the PS3).
void Gfx_NameFrames(const char* name);
// This thread stops drawing for now, and another one starts.
void Gfx_ReleaseThread();
// Whether some textures still have to be sent to the graphics chip. The
// thread that draws then sends more of them with each frame, while the one
// that asks has nothing else to do.
bool Gfx_TexturesWaiting();
#if defined(SMB_SCREEN_PACE)
// How long the last frame waited until there was a picture to draw in, in
// Time_Ticks. Asking sets it back.
int64_t Gfx_TakeScreenWait();
// For the log: the engine began a frame this much later because of that.
void Gfx_CountScreenShift(int64_t ticks);
#endif

// ---- Drawing ----

// `argb` is the colour if `target`; the depth becomes 1 if `depth`.
void Gfx_Clear(bool target, bool depth, uint32_t argb);
// Draws into `texture`, a render target, or the back buffer (null).
void Gfx_SetTarget(GfxTexture* texture);
void Gfx_SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
// Draws (but clears nothing) only inside this part of the target, until it
// is null again. The ports use it to draw less; Windows never does.
struct GfxArea
{
    uint32_t x = 0, y = 0, width = 0, height = 0;
};
void Gfx_SetScissor(const GfxArea* area);
// The texture of sampler 0.
void Gfx_SetTexture(GfxTexture* texture);

// Sampler 0's states and the render states, with the values of their
// Direct3D 9 namesakes (D3DSAMP_*, D3DRS_*).
enum GfxSamplerState
{
    GFX_SAMP_ADDRESSU = 0, GFX_SAMP_ADDRESSV, GFX_SAMP_ADDRESSW, GFX_SAMP_MAGFILTER, GFX_SAMP_MINFILTER,
    GFX_SAMP_MIPFILTER, GFX_SAMP_MIPMAPLODBIAS, GFX_SAMP_MAXMIPLEVEL, GFX_SAMP_MAXANISOTROPY, GFX_SAMP_COUNT
};
enum GfxRenderState
{
    GFX_RS_ZENABLE = 0, GFX_RS_ZFUNC, GFX_RS_FILLMODE, GFX_RS_ZWRITEENABLE, GFX_RS_BLENDOP, GFX_RS_SRCBLEND,
    GFX_RS_DESTBLEND, GFX_RS_CULLMODE, GFX_RS_ALPHABLENDENABLE, GFX_RS_ALPHATESTENABLE, GFX_RS_ALPHAFUNC,
    GFX_RS_ALPHAREF, GFX_RS_COLORWRITEENABLE, GFX_RS_COUNT
};
void Gfx_SetSamplerState(GfxSamplerState state, uint32_t value);
void Gfx_SetRenderState(GfxRenderState state, uint32_t value);

// `count` constants of four floats from register `reg` on. See
// resources/Shaders/ShaderMacros.h for what the registers hold.
void Gfx_SetVertexConstants(uint32_t reg, const float* values, uint32_t count);
void Gfx_SetPixelConstants(uint32_t reg, const float* values, uint32_t count);

enum GfxPrimitive
{
    GFX_TRIANGLELIST = 0, GFX_TRIANGLEFAN, GFX_TRIANGLESTRIP, GFX_TRIANGLELIST2, GFX_POINTLIST, GFX_LINELIST
};
void Gfx_Draw(GfxPrimitive primitive, uint32_t primitiveCount);

// ---- Textures ----

enum GfxFormat { GFX_R8G8B8 = 0, GFX_A8R8G8B8 = 1, GFX_A16B16G16R16F = 2 };

// An empty texture; null if that fails. `levels` 0 is all of them.
GfxTexture* Gfx_CreateTexture(uint32_t width, uint32_t height, uint32_t levels, GfxFormat format,
                              bool renderTarget, bool dynamic);
// A texture of an image file (PNG) in memory, and the image's size. Null,
// with the size left alone, if it can't be read.
GfxTexture* Gfx_CreateImageTexture(const void* data, uint32_t size, uint32_t* width, uint32_t* height);
// The part of an image texture's height, from 0 (its first row) to 1, from
// which on down hardly anything shines through it, less than an eighth, or
// nothing at all (`opaque`); 1 if there is no such part or it isn't known. The
// ports use it to draw less.
float Gfx_SolidFrom(const GfxTexture* texture, bool* opaque);
#if defined(SMB_HIDE_COVERED)
// Whether an image texture has no pixel that anything shines through between
// these texture coordinates and right beside them. False if it isn't known.
bool Gfx_IsOpaque(const GfxTexture* texture, float left, float top, float right, float bottom);

// To leave out what later draws will cover. With GFX_COVERS_MARK a draw into
// the back buffer changes no colour but marks its pixels in the depth buffer;
// from GFX_COVERS_KEEP on the draws, unless they write depth, leave marked
// pixels alone and are as ever elsewhere; GFX_COVERS_OFF ends it. False if
// the graphics can't do that.
enum GfxCovers { GFX_COVERS_OFF, GFX_COVERS_MARK, GFX_COVERS_KEEP };
bool Gfx_SetCovers(GfxCovers covers);
#endif
void Gfx_DestroyTexture(GfxTexture* texture);

// ---- Vertices ----

// Null, with the system's error code in *error, if that fails.
GfxBuffer* Gfx_CreateBuffer(uint32_t size, bool dynamic, bool writeOnly, int* error);
void  Gfx_DestroyBuffer(GfxBuffer* buffer);
// The buffer's first `size` bytes for writing. `discard`: what a dynamic
// buffer held is not needed any more.
void* Gfx_LockBuffer(GfxBuffer* buffer, uint32_t size, bool discard);
void  Gfx_UnlockBuffer(GfxBuffer* buffer);

enum GfxUsage { GFX_USAGE_POSITION = 0, GFX_USAGE_TEXCOORD, GFX_USAGE_NORMAL, GFX_USAGE_COLOR };
// GFX_COLOR is four bytes, 0xAARRGGBB in the machine's own byte order.
enum GfxElementFormat { GFX_FLOAT1 = 0, GFX_FLOAT2, GFX_FLOAT3, GFX_FLOAT4, GFX_COLOR };

// One element of a vertex. A list ends with stream 0xff.
struct GfxElement
{
    uint8_t  stream;
    uint16_t offset;
    uint32_t usage;
    uint32_t format;
    uint32_t usageIndex;
};
GfxLayout* Gfx_CreateLayout(const GfxElement* elements, uint32_t count);
void Gfx_DestroyLayout(GfxLayout* layout);

void Gfx_SetLayout(GfxLayout* layout);
void Gfx_SetStream(uint32_t stream, GfxBuffer* buffer, uint32_t stride);
// D3DSTREAMSOURCE_*: type 0 is once per vertex, 1 indexed data, 2 instance
// data.
void Gfx_SetStreamFrequency(uint32_t stream, uint32_t type, uint32_t frequency);

// ---- Shaders ----

// A shader is a list of calls of the small functions ("fragments") in
// resources/Shaders/*.frags; see engine/ShaderLibrary.h.
struct GfxFragment
{
    enum { MAX_ARGS = 10 };
    const char* name;   // null: only says which inputs there are
    const char* args[MAX_ARGS];
    int         numArgs;
};
struct GfxShaderDesc
{
    bool               vertex = false;   // else a pixel shader
    const char*        source = "";      // the HLSL: the fragments, then _fragMain
    size_t             sourceSize = 0;
    const GfxFragment* fragments = nullptr;   // the same calls, for the others
    int                numFragments = 0;
};
// Null, with the reason in `error`, if that fails.
GfxShader* Gfx_CreateShader(const GfxShaderDesc& desc, char* error, size_t errorSize);
void Gfx_DestroyShader(GfxShader* shader);
void Gfx_SetVertexShader(GfxShader* shader);
void Gfx_SetPixelShader(GfxShader* shader);

} // namespace Platform
