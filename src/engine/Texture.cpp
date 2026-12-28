// Src\Texture.cpp and Src\D3DTexture.cpp
#include "Texture.h"
#include "D3DGraphics.h"
#include "Engine.h"
#include "Graphics.h"
#include "Log.h"
#include "ResourcePool.h"
#include "Win32/File.h"
#include "platform/PlatformFile.h"
#include "platform/PlatformThread.h"
#include "platform/common/TexturePack.h"
#include "formats/TexturePackage.h"

#include <assert.h>
#include <atomic>
#include <map>
#include <vector>

static std::atomic<int> g_textureCount{ 0 };   // DAT_0070c2b4

// ---------------------------------------------------------------------------
// Not in the original, which has one game: the two of a two-player race load
// the same pictures. The graphics get each of them once.

namespace {

struct SharedImage
{
    Platform::GfxTexture* texture;
    uint32_t              width, height;
    int                   users;
};
typedef std::pair<uint64_t, uint32_t> ImageKey;   // of the picture's checksums; its size
struct SharedImages
{
    Platform::Mutex                 lock;
    std::map<ImageKey, SharedImage> images;
    std::map<Platform::GfxTexture*, ImageKey> keys;
};
SharedImages& Shared()
{
    static SharedImages& s_shared = *new SharedImages;   // textures may outlive all statics
    return s_shared;
}

// The picture if there is one like it already. With `made`, a new one like it:
// it is kept, or let go of for one that was made in the meantime.
Platform::GfxTexture* ShareImage(const ImageKey& key, Platform::GfxTexture* made, uint32_t* width, uint32_t* height)
{
    SharedImages& shared = Shared();
    Platform::GfxTexture* unused = nullptr;
    Platform::GfxTexture* result = nullptr;
    {
        std::lock_guard<Platform::Mutex> lock(shared.lock);
        auto found = shared.images.find(key);
        if (found != shared.images.end()) {
            ++found->second.users;
            *width = found->second.width;
            *height = found->second.height;
            result = found->second.texture;
            unused = made;
        } else if (made) {
            shared.images[key] = SharedImage{ made, *width, *height, 1 };
            shared.keys[made] = key;
            result = made;
        }
    }
    if (unused)
        Platform::Gfx_DestroyTexture(unused);
    return result;
}

Platform::GfxTexture* CreateImage(const void* data, uint32_t size, uint32_t* width, uint32_t* height)
{
    const ImageKey key(Platform::TexturePack_Key((const uint8_t*)data, size), size);
    if (key.first == 0)   // no PNG
        return Platform::Gfx_CreateImageTexture(data, size, width, height);
    if (Platform::GfxTexture* there = ShareImage(key, nullptr, width, height))
        return there;
    Platform::GfxTexture* made = Platform::Gfx_CreateImageTexture(data, size, width, height);
    return made ? ShareImage(key, made, width, height) : nullptr;
}

void ReleaseImage(Platform::GfxTexture* texture)
{
    {
        SharedImages& shared = Shared();
        std::lock_guard<Platform::Mutex> lock(shared.lock);
        auto found = shared.keys.find(texture);
        if (found != shared.keys.end()) {
            auto image = shared.images.find(found->second);
            if (--image->second.users > 0)
                return;
            shared.images.erase(image);
            shared.keys.erase(found);
        }
    }
    Platform::Gfx_DestroyTexture(texture);
}

} // namespace

namespace SMB_1 {

static const uint32_t kAtlasMagic = 0x49583031;   // "10XI"

Texture::~Texture()
{
    if (g_resourcePool)
        g_resourcePool->Untrack(this);
    if (m_d3d) {
        ReleaseImage(m_d3d->texture);
        delete m_d3d;
    }
}
}

// 0x00628f30
D3DTexture* D3DTexture_Create(TextureDesc& desc)
{
    Platform::GfxTexture* texture = nullptr;
    if (desc.height > g_maxTextureHeight) desc.height = g_maxTextureHeight;
    if (desc.width > g_maxTextureWidth) desc.width = g_maxTextureWidth;

    if (desc.fileName) {
        // D3DX reads the file from disk itself (not through File, so it
        // isn't logged and never comes from the .dat archives).
        if (Platform::FileStream* file = Platform::Stream_Open(desc.fileName, Platform::FILE_OPEN_READ, nullptr, nullptr)) {
            uint32_t size = Platform::Stream_Size(file);
            std::vector<uint8_t> bytes(size);
            if (size && Platform::Stream_Read(file, bytes.data(), size) == size)
                texture = CreateImage(bytes.data(), size, &desc.width, &desc.height);
            Platform::Stream_Close(file);
        }
    } else if (desc.flags & TEX_PROCEDURAL) {
        // The original creates the texture, then asserts "Procedural
        // Textures need to be implemented, wait for material system".
    } else if (desc.flags & TEX_FROM_MEMORY) {
        if (!desc.data)
            FatalError("Invalid Texture ID to create from package");
        texture = CreateImage(desc.data, desc.dataSize, &desc.width, &desc.height);
    } else {
        texture = Platform::Gfx_CreateTexture(desc.width, desc.height, (uint8_t)desc.levels,
                                              (Platform::GfxFormat)desc.format,
                                              (desc.flags & TEX_RENDER_TARGET) != 0, (desc.flags & TEX_DYNAMIC) != 0);
        if (!texture)
            FatalError("Could not create Render Target, please email tommy@supermeatboy.com with your system specs");
    }

    D3DTexture* d3d = new D3DTexture;
    d3d->texture = texture;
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
    ++g_textureCount;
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
