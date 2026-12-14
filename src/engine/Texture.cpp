// Src\Texture.cpp and Src\D3DTexture.cpp
#include "Texture.h"
#include "D3DGraphics.h"
#include "Log.h"

// DAT_006bc278: format index -> D3DFORMAT
static const D3DFORMAT kTextureFormats[] = { D3DFMT_R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_A16B16G16R16F };

static int g_textureCount = 0;   // DAT_0070c2b4

namespace SMB_1 {
Texture::~Texture()
{
    if (m_d3d) {
        if (m_d3d->surface) m_d3d->surface->Release();
        if (m_d3d->texture) m_d3d->texture->Release();
        delete m_d3d;
    }
}
}

// 0x00628f30
D3DTexture* D3DTexture_Create(TextureDesc& desc)
{
    IDirect3DDevice9* device = g_d3dGraphics->Device();
    IDirect3DTexture9* texture = nullptr;
    IDirect3DSurface9* surface = nullptr;
    if (desc.height > g_maxTextureHeight) desc.height = g_maxTextureHeight;
    if (desc.width > g_maxTextureWidth) desc.width = g_maxTextureWidth;

    if (desc.fileName) {
        // TODO: D3DXCreateTextureFromFileExA (D3DX replacement: WIC).
    } else if (desc.flags & TEX_PROCEDURAL) {
        // The original creates the texture, then asserts "Procedural
        // Textures need to be implemented, wait for material system".
    } else if (desc.flags & TEX_FROM_MEMORY) {
        // TODO: D3DXCreateTextureFromFileInMemoryEx (D3DX replacement: WIC).
    } else {
        DWORD usage = ((desc.flags >> 4) & 1) | ((desc.flags & 1) << 9);   // RENDERTARGET, DYNAMIC
        device->CreateTexture(desc.width, desc.height, (UINT)(uint8_t)desc.levels, usage,
                              kTextureFormats[desc.format], D3DPOOL_DEFAULT, &texture, nullptr);
        if (!texture)
            FatalError("Could not create Render Target, please email tommy@supermeatboy.com with your system specs");
        if (desc.flags & TEX_RENDER_TARGET)
            texture->GetSurfaceLevel(0, &surface);
    }

    D3DTexture* d3d = new D3DTexture;
    d3d->texture = texture;
    d3d->surface = surface;
    d3d->width = desc.width;
    d3d->height = desc.height;
    return d3d;
}

// 0x005167e0
SMB_1::Texture* Texture_Create(TextureDesc& desc)
{
    if (!desc.fileName) {
        Log_Printf(g_engineLog, "Creating Texture in Memory");
    } else {
        // TODO: the original first checks the resource cache (0x00508b50)
        // and returns the cached texture if the file was loaded before.
        Log_Printf(g_engineLog, "Creating Texture From File: %s", desc.fileName);
    }
    SMB_1::Texture* tex = new SMB_1::Texture;   // 0x00508790(0x1c, desc.tracked)
    tex->m_d3d = D3DTexture_Create(desc);
    tex->m_width = desc.width;
    tex->m_height = desc.height;
    tex->m_isRenderTarget = (desc.flags & TEX_RENDER_TARGET) ? 1 : 0;
    desc.created = 1;
    // TODO: named textures are registered with the resource cache (0x005091d0).
    ++g_textureCount;
    Log_Printf(g_engineLog, "Finished Creating Texture");
    return tex;
}
