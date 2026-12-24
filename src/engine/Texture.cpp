// Src\Texture.cpp and Src\D3DTexture.cpp
#include "Texture.h"
#include "D3DGraphics.h"
#include "Engine.h"
#include "Graphics.h"
#include "Log.h"
#include "ResourcePool.h"
#include "Win32/File.h"
#include "formats/TexturePackage.h"

#include <wincodec.h>
#include <assert.h>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

// DAT_006bc278: format index -> D3DFORMAT
static const D3DFORMAT kTextureFormats[] = { D3DFMT_R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_A16B16G16R16F };

static volatile LONG g_textureCount = 0;   // DAT_0070c2b4

namespace SMB_1 {

static const uint32_t kAtlasMagic = 0x49583031;   // "10XI"

Texture::~Texture()
{
    if (g_resourcePool)
        g_resourcePool->Untrack(this);
    if (m_d3d) {
        if (m_d3d->surface) m_d3d->surface->Release();
        if (m_d3d->texture) m_d3d->texture->Release();
        delete m_d3d;
    }
}
}

// D3DX replacement for D3DXCreateTextureFromFileExA and
// D3DXCreateTextureFromFileInMemoryEx: decodes the image with WIC into a
// single-level A8R8G8B8 texture of the image's own size. (D3DX with
// D3DX_DEFAULT sizes rounds up to a power of two and rescales; texture
// coordinates are 0..1 either way.) Returns the texture and the image size.
static IDirect3DTexture9* LoadImageTexture(const void* data, uint32_t size, uint32_t& width, uint32_t& height)
{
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

    {
        // Fill a system-memory copy, then upload to the default pool
        // (where D3DX puts it too).
        IDirect3DDevice9* device = g_d3dGraphics->Device();
        IDirect3DTexture9* staging = nullptr;
        if (FAILED(device->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging, nullptr)))
            goto done;
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(staging->LockRect(0, &lr, nullptr, 0))) {
            for (UINT y = 0; y < h; ++y)
                memcpy((uint8_t*)lr.pBits + y * lr.Pitch, &pixels[(size_t)y * w * 4], w * 4);
            staging->UnlockRect(0);
        }
        if (SUCCEEDED(device->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &result, nullptr)))
            device->UpdateTexture(staging, result);
        staging->Release();
        width = w;
        height = h;
    }

done:
    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return result;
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
        // D3DX reads the file from disk itself (not through File, so it
        // isn't logged and never comes from the .dat archives).
        HANDLE h = CreateFileA(desc.fileName, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD size = GetFileSize(h, nullptr), got = 0;
            std::vector<uint8_t> bytes(size);
            if (size && ReadFile(h, bytes.data(), size, &got, nullptr) && got == size)
                texture = LoadImageTexture(bytes.data(), size, desc.width, desc.height);
            CloseHandle(h);
        }
    } else if (desc.flags & TEX_PROCEDURAL) {
        // The original creates the texture, then asserts "Procedural
        // Textures need to be implemented, wait for material system".
    } else if (desc.flags & TEX_FROM_MEMORY) {
        if (!desc.data)
            FatalError("Invalid Texture ID to create from package");
        texture = LoadImageTexture(desc.data, desc.dataSize, desc.width, desc.height);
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
        File::Exists(desc.fileName, 1);
        SMB_1::Texture* cached = (SMB_1::Texture*)g_resourcePool->Find(desc.fileName);
        Log_Printf(g_engineLog, "Creating Texture From File: %s", desc.fileName);
        if (cached) {
            Log_Printf(g_engineLog, "Finished Creating Texture");
            return cached;
        }
    }
    SMB_1::Texture* tex = new SMB_1::Texture;   // 0x00508790(0x1c, desc.tracked)
    if (desc.tracked == 1)
        g_resourcePool->Track(tex);
    tex->m_d3d = D3DTexture_Create(desc);
    tex->m_width = desc.width;
    tex->m_height = desc.height;
    tex->m_isRenderTarget = (desc.flags & TEX_RENDER_TARGET) ? 1 : 0;
    desc.created = 1;
    if (desc.fileName)
        g_resourcePool->SetName(tex, desc.fileName);
    InterlockedIncrement(&g_textureCount);
    Log_Printf(g_engineLog, "Finished Creating Texture");
    return tex;
}

namespace SMB_1 {

// 0x00516300
TextureAtlas::TextureAtlas(Texture* texture, const char* coordsPath)
    : m_texture(texture)
{
    FileDesc desc;
    desc.path = coordsPath;
    File file(desc);
    std::vector<uint8_t> bytes(file.Size());
    bytes.resize(file.Read(bytes.data(), (uint32_t)bytes.size()));
    smb::AtlasFile atlas;
    smb::readTextureAtlas(bytes.data(), bytes.size(), atlas);
    m_magic = atlas.packed ? kAtlasMagic : 0;
    m_count = (int)atlas.rects.size();
    m_rects = new AtlasRect[m_count];
    for (int i = 0; i < m_count; ++i) {
        const smb::AtlasRect& r = atlas.rects[i];
        m_rects[i] = { r.u, r.v, r.w, r.h, r.rotation };
    }
    m_sheetCount = atlas.sheetCount;
    m_sheets.assign(atlas.sheets.begin(), atlas.sheets.end());
    // The original then takes a reference on the texture (vtable slot 1)
    // and the loading job drops its own one (0x00508e30), so the atlas
    // ends up the only owner. Reference counting is not rebuilt yet.
}

TextureAtlas::~TextureAtlas()
{
    delete[] m_rects;
    delete m_texture;
    for (Texture* sheet : m_moreSheets)
        delete sheet;
}

// The texture sprite `index` is on; NULL if a sheet after the first is
// missing or its image could not be read.
Texture* TextureAtlas::SheetTexture(int index) const
{
    const uint32_t sheet = index >= 0 ? m_sheets[index] : 0;
    if (sheet == 0)
        return m_texture;
    if (sheet > m_moreSheets.size())
        return nullptr;
    Texture* texture = m_moreSheets[sheet - 1];
    return texture->m_d3d->texture ? texture : nullptr;
}

// 0x00516c50
void TextureAtlas::SpriteSize(int index, float* w, float* h) const
{
    if (index > m_count - 1)
        index = m_count - 1;
    const AtlasRect& r = m_rects[index];
    if (r.rotation == 0.0f) {
        *w = r.w;
        *h = r.h;
    } else {
        *w = r.h;
        *h = r.w;
    }
}

// 0x00516d00
int TextureAtlas::Bind(int slot, int index, bool singleTexel) const
{
    assert(m_texture && "No Texture Specified");
    if (index > m_count - 1)
        index = m_count - 1;
    Texture* texture = SheetTexture(index);
    if (!texture)
        return -1;
    g_graphics->ClearTexGens();
    int used = g_graphics->SetTexture(slot, texture);
    g_graphics->SetTexGen(0, 2, 8);   // 2x4 transform of texcoord 0

    // Centre the quad's 0..1 texcoords on the origin, then scale, rotate
    // and move them onto the sprite.
    Matrix44 m, sprite;
    const float centre[2] = { -0.5f, -0.5f };
    m.SetScaleRotateTranslate(nullptr, nullptr, centre);
    const AtlasRect& r = m_rects[index];
    const float texW = (float)(uint16_t)texture->m_width;
    const float texH = (float)(uint16_t)texture->m_height;
    float scale[2], move[2];
    float rotation = r.rotation;
    if (m_magic == kAtlasMagic) {
        if (!singleTexel) {
            float pad = g_detailLevel == DETAIL_HIGH ? 5.0f : g_detailLevel == DETAIL_MED ? 3.75f : 3.0f;
            float padU = pad / texW, padV = pad / texH;
            float w = r.w - padU * 2.0f, h = r.h - padV * 2.0f;
            if (rotation == 0.0f) {
                scale[0] = w; scale[1] = h;
            } else {
                scale[0] = h; scale[1] = w;
            }
            move[0] = w * 0.5f;
            move[1] = h * 0.5f;
            sprite.SetScaleRotateTranslate(scale, &rotation, move);
            Matrix44::Multiply(m, m, sprite);
            m.m[3] += r.u + padU;
            m.m[7] += r.v + padV;
        } else {
            float texel = 1.0f / texW;
            scale[0] = scale[1] = texel;
            move[0] = move[1] = texel * 0.5f;
            sprite.SetScaleRotateTranslate(scale, &rotation, move);
            Matrix44::Multiply(m, m, sprite);
            m.m[3] += r.w * 0.5f + r.u;
            m.m[7] += r.h * 0.5f + r.v;
        }
    } else {
        // Older atlases: a fixed 2-texel inset on the far edges.
        float insetU = 2.0f / texW, insetV = 2.0f / texH;
        if (rotation == 0.0f) {
            scale[0] = r.w - insetU; scale[1] = r.h - insetV;
        } else {
            scale[0] = r.h - insetV; scale[1] = r.w - insetU;
        }
        move[0] = r.w * 0.5f;
        move[1] = r.h * 0.5f;
        sprite.SetScaleRotateTranslate(scale, &rotation, move);
        Matrix44::Multiply(m, m, sprite);
        m.m[3] += r.u;
        m.m[7] += r.v;
    }
    m.ToTextureTransform();   // 0x00452c90
    g_graphics->SetTexGenMatrix(8, m);
    return used;
}

// ---------------------------------------------------------------------------
// TileSheet

// 0x00516500. The original also takes a reference on the texture.
TileSheet::TileSheet(Texture* texture, int columns, int rows)
    : m_texture(texture), m_columns(columns), m_rows(rows)
{
    m_cellU = 1.0f / (float)rows;
    m_cellV = 1.0f / (float)columns;
}

TileSheet::~TileSheet()
{
    delete m_texture;
}

// The shared part of 0x005170a0 and 0x00516af0: centre the 0..1 square on
// the origin, scale it to the inset cell, rotate it, move it back and
// onto the tile's cell.
void TileSheet::CellTransform(Matrix44& m, int tile, const float* rotation) const
{
    int row = (tile - 1) / m_rows;
    int column = (tile - 1) - m_columns * row;
    const float centre[2] = { -0.5f, -0.5f };
    float size[2] = { m_cellU - 10.0f / (float)(uint16_t)m_texture->m_width,
                      m_cellV - 10.0f / (float)(uint16_t)m_texture->m_height };
    float half[2] = { m_cellU * 0.5f, m_cellV * 0.5f };
    Matrix44 cell;
    m.SetScaleRotateTranslate(nullptr, nullptr, centre);
    cell.SetScaleRotateTranslate(size, rotation, half);
    Matrix44::Multiply(m, m, cell);
    m.m[3] += (float)column * m_cellU;
    m.m[7] += (float)row * m_cellV;
}

// 0x005170a0
int TileSheet::Bind(int slot, int tile, const float* rotation) const
{
    g_graphics->ClearTexGens();
    int used = g_graphics->SetTexture(slot, m_texture);
    g_graphics->SetTexGen(0, 2, 8);
    Matrix44 m;
    CellTransform(m, tile, rotation);
    m.ToTextureTransform();   // 0x00452c90
    g_graphics->SetTexGenMatrix(8, m);
    return used;
}

// 0x00516af0
void TileSheet::MapCoords(int tile, const float* rotation, float* uv) const
{
    Matrix44 m;
    CellTransform(m, tile, rotation);
    for (int i = 0; i < 4; ++i)
        m.Transform2(&uv[i * 2], &uv[i * 2], true);
}

} // namespace SMB_1
