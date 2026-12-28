// Windows backend of PlatformGraphics.h: Direct3D 9.
//
// The original links d3dx9_43 for shader profiles, shader compiling and
// texture loading. The reconstruction avoids D3DX (it is not in current
// Windows SDKs): profiles come from the device caps, shaders are compiled
// by d3dcompiler_47 and images decoded by WIC. Each replacement is marked
// "D3DX replacement".
//
// D3D9Ex replacement: the original resets the device after releasing
// every default-pool resource through the device-lost callbacks and
// making them again through the device-reset callbacks (0x004f3700 /
// 0x004f3a30). Those callbacks are not rebuilt, so the device is made
// with Direct3D 9Ex, whose ResetEx keeps the resources.
#include "platform/PlatformGraphics.h"
#include "platform/common/TexturePack.h"

#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <stdio.h>
#include <string.h>
#include <utility>
#include <vector>

#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace Platform {

struct GfxTexture
{
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;   // level 0, for render targets
};

static IDirect3D9*           g_d3d = nullptr;          // D3DGraphics +0x04
static IDirect3DDevice9*     g_device = nullptr;       // +0x00
static IDirect3DSurface9*    g_backBuffer = nullptr;   // +0x08
static IDirect3D9Ex*         g_d3dEx = nullptr;        // D3D9Ex replacement
static IDirect3DDevice9Ex*   g_deviceEx = nullptr;
static D3DPRESENT_PARAMETERS g_presentParams;          // DAT_00711100
static const char*           g_pixelShaderProfile = nullptr;    // DAT_007111b4
static const char*           g_vertexShaderProfile = nullptr;   // DAT_0071119c

// Buffers, layouts and shaders are the Direct3D objects themselves.
static IDirect3DVertexBuffer9* Native(GfxBuffer* buffer) { return reinterpret_cast<IDirect3DVertexBuffer9*>(buffer); }
static IDirect3DVertexDeclaration9* Native(GfxLayout* layout)
{
    return reinterpret_cast<IDirect3DVertexDeclaration9*>(layout);
}

// ---- The device ----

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

// The Direct3D part of 0x006271d0.
bool Gfx_Open(void* window, uint32_t width, uint32_t height, GfxInfo* info, char* error, size_t errorSize)
{
    // D3D9Ex replacement (see above); plain Direct3D 9 when 9Ex is
    // missing, where video modes then change at the next start.
    if (SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION, &g_d3dEx))) {
        g_d3d = g_d3dEx;
    } else {
        g_d3dEx = nullptr;
        g_d3d = Direct3DCreate9(D3D_SDK_VERSION);   // 0x20
    }
    if (!g_d3d) {
        snprintf(error, errorSize, "Could not create Direct3D 9");
        return false;
    }

    memset(&g_presentParams, 0, sizeof(g_presentParams));
    D3DCAPS9 caps = {};
    g_d3d->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps);
    info->maxTextureHeight = caps.MaxTextureHeight;
    info->maxTextureWidth = caps.MaxTextureWidth;
    info->maxSimultaneousTextures = caps.MaxSimultaneousTextures;

    g_presentParams.BackBufferFormat = D3DFMT_X8R8G8B8;   // 0x16
    g_presentParams.BackBufferCount = 1;
    g_presentParams.BackBufferHeight = height;
    g_presentParams.BackBufferWidth = width;
    g_presentParams.SwapEffect = D3DSWAPEFFECT_DISCARD;
    g_presentParams.AutoDepthStencilFormat = D3DFMT_D24X8;   // 0x4d
    g_presentParams.hDeviceWindow = (HWND)window;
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
    if (g_d3dEx) {
        hr = g_d3dEx->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, (HWND)window, behaviour,
                                     &g_presentParams, nullptr, &g_deviceEx);
        g_device = g_deviceEx;
    } else {
        hr = g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, (HWND)window, behaviour,
                                 &g_presentParams, &g_device);
    }
    if (FAILED(hr)) {
        snprintf(error, errorSize,
                 "Could not create graphics device. \nFailed with Error: %i \nFormat: %i \nRes: %i x %i \nWindowed: %i",
                 (int)hr, (int)g_presentParams.BackBufferFormat, (int)g_presentParams.BackBufferWidth,
                 (int)g_presentParams.BackBufferHeight, (int)g_presentParams.Windowed);
        return false;
    }

    if (!g_pixelShaderProfile)
        g_pixelShaderProfile = PixelShaderProfile(caps);
    if (!g_vertexShaderProfile)
        g_vertexShaderProfile = VertexShaderProfile(caps);
    const char* problem = nullptr;
    if (!g_pixelShaderProfile)
        problem = "Could not get Pixel Shader version. Pixel Shader 2.0 is required";
    else if (!g_vertexShaderProfile)
        problem = "Could not get Vertex Shader version. Vertex Shader 2.0 is required";
    else if (strcmp(g_vertexShaderProfile, "vs_1_1") == 0)
        problem = "Your graphics card does not support the minimum of Vertex Shader 2.0";
    else if (strncmp(g_pixelShaderProfile, "ps_1_", 5) == 0)
        problem = "Your graphics card does not support the minimum of Pixel Shader 2.0";
    if (problem) {
        snprintf(error, errorSize, "%s", problem);
        return false;
    }

    g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &g_backBuffer);
    info->name = "DirectX 9";
    return true;
}

// The Direct3D part of 0x006278d0.
void Gfx_Close()
{
    if (g_backBuffer) g_backBuffer->Release();
    if (g_device) g_device->Release();
    if (g_d3d) g_d3d->Release();
    g_backBuffer = nullptr;
    g_device = nullptr;
    g_deviceEx = nullptr;
    g_d3d = nullptr;
    g_d3dEx = nullptr;
}

bool Gfx_CanReset() { return g_deviceEx != nullptr; }

// The Direct3D part of 0x00628980 and 0x00628160.
bool Gfx_Reset(uint32_t width, uint32_t height)
{
    if (!g_deviceEx)
        return false;
    g_presentParams.BackBufferWidth = width;
    g_presentParams.BackBufferHeight = height;
    if (g_backBuffer) {
        g_backBuffer->Release();
        g_backBuffer = nullptr;
    }
    if (FAILED(g_deviceEx->ResetEx(&g_presentParams, nullptr)))
        return false;
    g_device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &g_backBuffer);
    return true;
}

void Gfx_BeginScene() { g_device->BeginScene(); }   // 0x006285f0
void Gfx_EndScene() { g_device->EndScene(); }       // 0x00628880

// 0x006288a0 (DAT_0070acb4 is a present mode; 0 and 3 present)
bool Gfx_Present()
{
    return g_device->Present(nullptr, nullptr, nullptr, nullptr) == D3DERR_DEVICELOST;
}

// The device is made for several threads (D3DCREATE_MULTITHREADED).
void Gfx_ReleaseThread() {}

// ---- Drawing ----

void Gfx_Clear(bool target, bool depth, uint32_t argb)   // 0x00628690
{
    g_device->Clear(0, nullptr, (target ? D3DCLEAR_TARGET : 0) | (depth ? D3DCLEAR_ZBUFFER : 0), argb, 1.0f, 0);
}

void Gfx_SetTarget(GfxTexture* texture)
{
    g_device->SetRenderTarget(0, texture ? texture->surface : g_backBuffer);
}

void Gfx_SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    D3DVIEWPORT9 vp = { x, y, width, height, 0.0f, 1.0f };
    g_device->SetViewport(&vp);
}

void Gfx_SetScissor(const GfxArea* area)
{
    if (area) {
        const RECT rect = { (LONG)area->x, (LONG)area->y, (LONG)(area->x + area->width), (LONG)(area->y + area->height) };
        g_device->SetScissorRect(&rect);
    }
    g_device->SetRenderState(D3DRS_SCISSORTESTENABLE, area != nullptr);
}

void Gfx_NameFrames(const char*) {}

bool Gfx_TexturesWaiting() { return false; }

void Gfx_SetTexture(GfxTexture* texture)
{
    g_device->SetTexture(0, texture ? texture->texture : nullptr);
}

void Gfx_SetSamplerState(GfxSamplerState state, uint32_t value)
{
    // DAT_006bbea0
    static const D3DSAMPLERSTATETYPE kIds[GFX_SAMP_COUNT] = {
        D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DSAMP_ADDRESSW, D3DSAMP_MAGFILTER, D3DSAMP_MINFILTER,
        D3DSAMP_MIPFILTER, D3DSAMP_MIPMAPLODBIAS, D3DSAMP_MAXMIPLEVEL, D3DSAMP_MAXANISOTROPY,
    };
    g_device->SetSamplerState(0, kIds[state], value);
}

void Gfx_SetRenderState(GfxRenderState state, uint32_t value)
{
    // DAT_006bbec0
    static const D3DRENDERSTATETYPE kIds[GFX_RS_COUNT] = {
        D3DRS_ZENABLE, D3DRS_ZFUNC, D3DRS_FILLMODE, D3DRS_ZWRITEENABLE, D3DRS_BLENDOP, D3DRS_SRCBLEND,
        D3DRS_DESTBLEND, D3DRS_CULLMODE, D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC,
        D3DRS_ALPHAREF, D3DRS_COLORWRITEENABLE,
    };
    g_device->SetRenderState(kIds[state], value);
}

void Gfx_SetVertexConstants(uint32_t reg, const float* values, uint32_t count)
{
    g_device->SetVertexShaderConstantF(reg, values, count);
}

void Gfx_SetPixelConstants(uint32_t reg, const float* values, uint32_t count)
{
    g_device->SetPixelShaderConstantF(reg, values, count);
}

void Gfx_Draw(GfxPrimitive primitive, uint32_t primitiveCount)
{
    // DAT_006bbeb8
    static const D3DPRIMITIVETYPE kTypes[] = {
        D3DPT_TRIANGLELIST, D3DPT_TRIANGLEFAN, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLELIST,
        D3DPT_POINTLIST, D3DPT_LINELIST,
    };
    g_device->DrawPrimitive(kTypes[primitive], 0, primitiveCount);
}

// ---- Textures ----

// The Direct3D part of 0x00628f30.
GfxTexture* Gfx_CreateTexture(uint32_t width, uint32_t height, uint32_t levels, GfxFormat format,
                              bool renderTarget, bool dynamic)
{
    // DAT_006bc278
    static const D3DFORMAT kFormats[] = { D3DFMT_R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_A16B16G16R16F };
    DWORD usage = (renderTarget ? D3DUSAGE_RENDERTARGET : 0) | (dynamic ? D3DUSAGE_DYNAMIC : 0);
    GfxTexture result = {};
    g_device->CreateTexture(width, height, levels, usage, kFormats[format], D3DPOOL_DEFAULT, &result.texture, nullptr);
    if (!result.texture)
        return nullptr;
    if (renderTarget)
        result.texture->GetSurfaceLevel(0, &result.surface);
    return new GfxTexture(result);
}

float Gfx_SolidFrom(const GfxTexture*, bool*) { return 1.0f; }

// Fills a system-memory copy, then uploads it to the default pool (where
// D3DX puts it too). `rows` rows of `rowBytes`: of pixels, or of DXT blocks.
static IDirect3DTexture9* NewImage(UINT w, UINT h, D3DFORMAT format, const uint8_t* pixels, UINT rowBytes, UINT rows)
{
    IDirect3DTexture9* staging = nullptr;
    IDirect3DTexture9* result = nullptr;
    if (FAILED(g_device->CreateTexture(w, h, 1, 0, format, D3DPOOL_SYSTEMMEM, &staging, nullptr)))
        return nullptr;
    D3DLOCKED_RECT lr;
    if (SUCCEEDED(staging->LockRect(0, &lr, nullptr, 0))) {
        for (UINT y = 0; y < rows; ++y)
            memcpy((uint8_t*)lr.pBits + y * lr.Pitch, pixels + (size_t)y * rowBytes, rowBytes);
        staging->UnlockRect(0);
    }
    if (SUCCEEDED(g_device->CreateTexture(w, h, 1, 0, format, D3DPOOL_DEFAULT, &result, nullptr)))
        g_device->UpdateTexture(staging, result);
    staging->Release();
    return result;
}

static bool TakesFormat(D3DFORMAT format)
{
    return SUCCEEDED(g_d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, format));
}

// Not in the original: the picture from textures.dat, if the player has made
// one, or null. Direct3D 9 only takes DXT whose sides are multiples of 4.
static IDirect3DTexture9* FromPack(const void* png, uint32_t size, UINT* width, UINT* height)
{
    if (!TexturePack_Exists())
        return nullptr;
    static const bool s_dxt = TakesFormat(D3DFMT_DXT1) && TakesFormat(D3DFMT_DXT5);
    uint32_t w, h;
    TexturePackFormat format;
    std::vector<uint8_t> pixels;
    if (!TexturePack_Find((const uint8_t*)png, size, &w, &h, &format) ||
        (format != TEXPACK_ARGB && (!s_dxt || w % 4 || h % 4)) ||
        !TexturePack_Load((const uint8_t*)png, size, &w, &h, &format, &pixels))
        return nullptr;
    *width = w;
    *height = h;
    if (format == TEXPACK_ARGB) {
        for (size_t i = 0; i < pixels.size(); i += 4) {   // to B, G, R, A
            std::swap(pixels[i], pixels[i + 3]);
            std::swap(pixels[i + 1], pixels[i + 2]);
        }
        return NewImage(w, h, D3DFMT_A8R8G8B8, pixels.data(), w * 4, h);
    }
    const bool dxt1 = format == TEXPACK_DXT1;
    return NewImage(w, h, dxt1 ? D3DFMT_DXT1 : D3DFMT_DXT5, pixels.data(), w / 4 * (dxt1 ? 8 : 16), h / 4);
}

// D3DX replacement for D3DXCreateTextureFromFileExA and
// D3DXCreateTextureFromFileInMemoryEx: decodes the image with WIC into a
// single-level A8R8G8B8 texture of the image's own size. (D3DX with
// D3DX_DEFAULT sizes rounds up to a power of two and rescales; texture
// coordinates are 0..1 either way.)
GfxTexture* Gfx_CreateImageTexture(const void* data, uint32_t size, uint32_t* width, uint32_t* height)
{
    {
        UINT w = 0, h = 0;
        if (IDirect3DTexture9* ready = FromPack(data, size, &w, &h)) {
            *width = w;
            *height = h;
            return new GfxTexture{ ready, nullptr };
        }
    }
    static thread_local bool comStarted = false;   // textures also load on loader threads
    if (!comStarted) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        comStarted = true;
    }
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    IDirect3DTexture9* result = nullptr;
    std::vector<uint8_t> pixels;
    UINT w = 0, h = 0;

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        goto done;
    if (FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory((BYTE*)data, size)) ||
        FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)) ||
        FAILED(converter->GetSize(&w, &h)))
        goto done;
    pixels.resize((size_t)w * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data())))
        goto done;

    result = NewImage(w, h, D3DFMT_A8R8G8B8, pixels.data(), w * 4, h);
    *width = w;
    *height = h;

done:
    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return result ? new GfxTexture{ result, nullptr } : nullptr;
}

void Gfx_DestroyTexture(GfxTexture* texture)
{
    if (!texture)
        return;
    if (texture->surface) texture->surface->Release();
    if (texture->texture) texture->texture->Release();
    delete texture;
}

// ---- Vertices ----

// 0x00628c20. The buffer lives in the default pool.
GfxBuffer* Gfx_CreateBuffer(uint32_t size, bool dynamic, bool writeOnly, int* error)
{
    DWORD usage = (dynamic ? D3DUSAGE_DYNAMIC : 0) | (writeOnly ? D3DUSAGE_WRITEONLY : 0);
    IDirect3DVertexBuffer9* buffer = nullptr;
    HRESULT hr = g_device->CreateVertexBuffer(size, usage, 0, D3DPOOL_DEFAULT, &buffer, nullptr);
    if (FAILED(hr)) {
        *error = (int)hr;
        return nullptr;
    }
    return reinterpret_cast<GfxBuffer*>(buffer);
}

void Gfx_DestroyBuffer(GfxBuffer* buffer)   // 0x00628df0
{
    if (buffer)
        Native(buffer)->Release();
}

void* Gfx_LockBuffer(GfxBuffer* buffer, uint32_t size, bool discard)
{
    void* data = nullptr;
    return SUCCEEDED(Native(buffer)->Lock(0, size, &data, discard ? D3DLOCK_DISCARD : 0)) ? data : nullptr;
}

void Gfx_UnlockBuffer(GfxBuffer* buffer)
{
    Native(buffer)->Unlock();
}

// 0x00629330: translates to D3DVERTEXELEMENT9.
GfxLayout* Gfx_CreateLayout(const GfxElement* elements, uint32_t count)
{
    std::vector<D3DVERTEXELEMENT9> d3dElements(count);
    for (uint32_t i = 0; i < count; ++i) {
        D3DVERTEXELEMENT9& out = d3dElements[i];
        const GfxElement& in = elements[i];
        if (in.stream == 0xff) {
            out = D3DDECL_END();
            break;
        }
        out.Stream = in.stream;
        out.Offset = in.offset;
        out.UsageIndex = (BYTE)in.usageIndex;
        out.Method = D3DDECLMETHOD_DEFAULT;
        switch (in.format) {
        case GFX_FLOAT1: out.Type = D3DDECLTYPE_FLOAT1; break;
        case GFX_FLOAT2: out.Type = D3DDECLTYPE_FLOAT2; break;
        case GFX_FLOAT3: out.Type = D3DDECLTYPE_FLOAT3; break;
        case GFX_COLOR:  out.Type = D3DDECLTYPE_D3DCOLOR; break;
        default:         out.Type = D3DDECLTYPE_FLOAT4; break;
        }
        switch (in.usage) {
        case GFX_USAGE_TEXCOORD: out.Usage = D3DDECLUSAGE_TEXCOORD; break;
        case GFX_USAGE_NORMAL:   out.Usage = D3DDECLUSAGE_NORMAL; break;
        case GFX_USAGE_COLOR:    out.Usage = D3DDECLUSAGE_COLOR; break;
        default:                 out.Usage = D3DDECLUSAGE_POSITION; break;
        }
    }
    IDirect3DVertexDeclaration9* declaration = nullptr;
    g_device->CreateVertexDeclaration(d3dElements.data(), &declaration);
    return reinterpret_cast<GfxLayout*>(declaration);
}

void Gfx_DestroyLayout(GfxLayout* layout)
{
    if (layout)
        Native(layout)->Release();
}

void Gfx_SetLayout(GfxLayout* layout)
{
    g_device->SetVertexDeclaration(Native(layout));
}

void Gfx_SetStream(uint32_t stream, GfxBuffer* buffer, uint32_t stride)
{
    g_device->SetStreamSource(stream, Native(buffer), 0, stride);
}

void Gfx_SetStreamFrequency(uint32_t stream, uint32_t type, uint32_t frequency)
{
    g_device->SetStreamSourceFreq(stream, frequency | (type == 1 ? D3DSTREAMSOURCE_INDEXEDDATA
                                                      : type == 2 ? D3DSTREAMSOURCE_INSTANCEDATA : 0));
}

// ---- Shaders ----

// 0x0052d8a0 (Shader::Create) -> 0x006296c0 (vertex) / 0x00629a10 (pixel).
// D3DX replacement: the original calls D3DXCompileShader with the macro
// COMPILEFORDX9=1, entry point "_fragMain", the device's best profile and
// D3DXSHADER_ENABLE_BACKWARDS_COMPATIBILITY (0x1000). D3DCompile from the
// Windows SDK takes the same arguments.
GfxShader* Gfx_CreateShader(const GfxShaderDesc& desc, char* error, size_t errorSize)
{
    static const D3D_SHADER_MACRO macros[] = { { "COMPILEFORDX9", "1" }, { nullptr, nullptr } };
    const char* profile = desc.vertex ? g_vertexShaderProfile : g_pixelShaderProfile;
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    HRESULT hr = D3DCompile(desc.source, desc.sourceSize, nullptr, macros, nullptr, "_fragMain", profile,
                            D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY, 0, &code, &errors);
    if (FAILED(hr))
        snprintf(error, errorSize, "%s", errors ? (const char*)errors->GetBufferPointer() : "(no message)");
    if (errors) errors->Release();
    if (FAILED(hr))
        return nullptr;

    IUnknown* shader = nullptr;
    if (desc.vertex) {
        IDirect3DVertexShader9* vs = nullptr;
        g_device->CreateVertexShader((const DWORD*)code->GetBufferPointer(), &vs);
        shader = vs;
    } else {
        IDirect3DPixelShader9* ps = nullptr;
        g_device->CreatePixelShader((const DWORD*)code->GetBufferPointer(), &ps);
        shader = ps;
    }
    code->Release();
    if (!shader)
        error[0] = 0;   // no reason to give; the original goes on without it
    return reinterpret_cast<GfxShader*>(shader);
}

void Gfx_DestroyShader(GfxShader* shader)
{
    if (shader)
        reinterpret_cast<IUnknown*>(shader)->Release();
}

void Gfx_SetVertexShader(GfxShader* shader)
{
    g_device->SetVertexShader(static_cast<IDirect3DVertexShader9*>(reinterpret_cast<IUnknown*>(shader)));
}

void Gfx_SetPixelShader(GfxShader* shader)
{
    g_device->SetPixelShader(static_cast<IDirect3DPixelShader9*>(reinterpret_cast<IUnknown*>(shader)));
}

} // namespace Platform
