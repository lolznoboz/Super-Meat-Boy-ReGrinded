// Textures (Src\Texture.cpp, Src\D3DTexture.cpp).
#pragma once

#include "platform/PlatformGraphics.h"

#include <stdint.h>
#include <vector>
#include "Matrix.h"

// Creation block (0x2c bytes) passed to Texture_Create.
struct TextureDesc
{
    const char*  fileName = nullptr;   // [0]  load from a file (D3DX in the original)
    const void*  data = nullptr;       // [1]  in-memory image (with flag TEX_FROM_MEMORY)
    uint32_t     dataSize = 0;         // [2]
    uint32_t     width = 0;            // [3]  clamped to the device maximum
    uint32_t     height = 0;           // [4]
    uint32_t     unk5 = 0;             // [5]
    uint32_t     format = 1;           // [6]  Platform::GfxFormat (DAT_006bc278)
    uint32_t     flags = 0;            // [7]  TextureFlags
    uint32_t     levels = 1;           // [8]
    uint32_t     tracked = 0;          // [9]  1 = allocate through the resource pool
    uint32_t     created = 0;          // [10] set to 1 by Texture_Create
};

enum TextureFlags : uint32_t
{
    TEX_DYNAMIC       = 0x01,
    TEX_UNK04         = 0x04,
    TEX_RENDER_TARGET = 0x10,
    TEX_FROM_MEMORY   = 0x20,
    TEX_PROCEDURAL    = 0x40,
};

// D3D side of a texture (0x10 bytes, 0x00628f30).
struct D3DTexture
{
    uint32_t              width, height;
    Platform::GfxTexture* texture;   // with its surface, for render targets
};

namespace SMB_1 {

// BaseResource { vtable; refCount; } + Texture fields (0x1c bytes).
class Texture
{
public:
    virtual ~Texture();
    int         m_refCount = 1;     // +0x04
    uint32_t    m_width = 0;        // +0x08
    uint32_t    m_height = 0;       // +0x0c
    int         m_isRenderTarget = 0; // +0x10
    D3DTexture* m_d3d = nullptr;    // +0x14
    int         m_unk18 = 0;        // +0x18
};

} // namespace SMB_1

// 0x005167e0: logs "Creating Texture in Memory" / "Creating Texture From
// File: %s" ... "Finished Creating Texture".
SMB_1::Texture* Texture_Create(TextureDesc& desc);

// 0x00628f30
D3DTexture* D3DTexture_Create(TextureDesc& desc);

namespace SMB_1 {

// One sprite in a texture atlas (_coords.itx): a rectangle in texture
// coordinates, and 0 or pi/2 if the packer rotated the sprite.
struct AtlasRect   // 0x14 bytes
{
    float u, v, w, h;
    float rotation;
};

// A texture plus its _coords.itx sprite list (0x10 bytes, 0x00516300).
// The file is an optional "10XI" magic, then AtlasRects to the end.
// Not in the original: a sprite can be on another sheet than the first
// (see formats/TexturePackage.h); a plain file has everything on sheet 0.
class TextureAtlas
{
public:
    TextureAtlas(Texture* texture, const char* coordsPath);
    ~TextureAtlas();

    int              Count() const     { return m_count; }
    const AtlasRect& Rect(int i) const { return m_rects[i]; }
    Texture*         GetTexture() const { return m_texture; }

    // The sheets the file names, and the textures of those after the
    // first. The atlas owns them.
    uint32_t SheetCount() const { return m_sheetCount; }
    void     AddSheet(Texture* texture) { m_moreSheets.push_back(texture); }

    // 0x00516d00: binds the atlas texture and sets texture-coordinate
    // generator 0 to map the 0..1 quad onto sprite `index`. A "10XI" atlas
    // insets each sprite by its padding (5, 3.75 or 3 texels by detail
    // level); for `singleTexel` (the "dot" marker sprites) it samples just
    // the sprite's centre. Returns the texture slot, or -1 (nothing bound,
    // draw nothing) if the sprite's sheet has no texture.
    int Bind(int slot, int index, bool singleTexel) const;

    // 0x00516c50: the size of sprite `index` in texture coordinates, as
    // drawn (width and height swapped for a rotated sprite).
    void SpriteSize(int index, float* w, float* h) const;

private:
    AtlasRect* m_rects = nullptr;   // +0x00
    int        m_count = 0;         // +0x04
    uint32_t   m_magic = 0;         // +0x08 "10XI" or 0
    Texture*   m_texture = nullptr; // +0x0c

    Texture* SheetTexture(int index) const;
    uint32_t              m_sheetCount = 1;
    std::vector<uint32_t> m_sheets;       // the sheet of each sprite
    std::vector<Texture*> m_moreSheets;   // sheets 1, 2, ...
};

// A texture cut into a grid of equal cells, the level palette's tiles
// (0x14 bytes; constructor 0x00516500, from SuperMeatBoy\Src\SMBPalette.cpp).
// Tile numbers start at 1, row by row.
class TileSheet
{
public:
    TileSheet(Texture* texture, int columns, int rows);
    ~TileSheet();

    // 0x005170a0: binds the texture and sets texture-coordinate generator
    // 0 to map the 0..1 quad onto tile `tile`, turned by `*rotation`
    // radians. The cell is inset by 10 texels. Returns the texture slot.
    int Bind(int slot, int tile, const float* rotation) const;

    // 0x00516af0: maps four texture coordinates (pairs at uv[0], uv[2],
    // uv[4], uv[6]) onto tile `tile` the same way.
    void MapCoords(int tile, const float* rotation, float* uv) const;

    Texture* GetTexture() const { return m_texture; }

private:
    void CellTransform(Matrix44& m, int tile, const float* rotation) const;

    Texture* m_texture = nullptr;   // +0x00
    float    m_cellU = 0;           // +0x04 1 / rows
    float    m_cellV = 0;           // +0x08 1 / columns
    int      m_columns = 0;         // +0x0c
    int      m_rows = 0;            // +0x10
};

} // namespace SMB_1
