// Tile levels (Src\LevelBase.cpp): the .smbl file, its three tile layers
// and placed objects, and the eight render layers that draw them.
//
// A level is a grid of 20 x 20 unit tiles centred on the origin, y up. Its
// eight layers (index: what) draw, back to front, as
//   5, 4, 2 (background tiles), 3, 0 (the tiles Meat Boy stands on),
//   the game layer (Meat Boy, hazards ...), 7, 1 (foreground tiles), 6.
// Each layer has a colour and a fog amount, and a list of objects
// (backgrounds, parallax strips, set pieces, animations, obstacles).
// The level palette (SMBPalette) knows how to draw tiles and objects; the
// level calls it through the TilePalette interface.
//
// .smbl layout: see docs/FORMATS.md.
#pragma once

#include "RenderLayer.h"

#include <stdint.h>
#include <string>

class File;

namespace SMB_1 {

class Camera;
class SceneObject2D;
struct TileContacts;
class TileLevel;
class TileLevelSetPiece;

static const float kTileSize = 20.0f;   // DAT_006f94c4

// A tile: the low byte of the first word is the tile number (0 = none);
// bits 12-13 turn the quad, 14-15 flip it; in the second word bits 0-1
// turn the texture and bits 2-3 pick the shape (full, half, triangle,
// small triangle).
typedef uint32_t LevelTile;

// The interface the level palette gives the level (vtable 0x006807b8, at
// +0x08 in SMBPalette).
class TilePalette
{
public:
    virtual ~TilePalette() {}
    virtual void BeginTiles() = 0;                                    // 0  0x0051c0f0
    virtual void EndTiles() = 0;                                      // 1  0x0051c0d0
    virtual void DrawTile(const LevelTile* tile, const float* pos) = 0;   // 2  0x00491e60
    virtual void DrawCachedTiles(void* cache) {}                      // 3  0x00492030 TODO
    virtual void DrawObject(TileLevelSetPiece* object, int unused) = 0;   // 5  0x00490b70
    virtual void DrawLayerExtras(int layerIndex) {}                   // 6  0x00494500 TODO (the entities)
    // 8 (0x004864e0): pushes `obj` (at `pos`, from `prevPos`, moving at
    // `velocity`) out of `tile`, whose centre is `centre`, when it moved
    // into the face `side` (1 up, 2 down, 4 left, 8 right). Returns 1 on a
    // hit; `pos` and `velocity` are changed.
    virtual int CollideTile(LevelTile* tile, float* pos, const float* prevPos, float* velocity,
                            SceneObject2D* obj, const float* centre, int side, int useTileMask) { return 0; }
};

// One placed object (0x50 bytes; constructor 0x0050a6b0, vtable 0x00693648).
// The id's low byte picks the sprite, clip or background; 0x100 marks a
// parallax strip, 0x200 a background, 0x1000 an animation clip and 0x2000
// (with 0x1000) an obstacle clip; bits 10-11 flip it.
class TileLevelSetPiece : public RenderLayerObject
{
public:
    // 0x0050da40: level->palette->DrawObject(this, 0).
    void Render() override;

    uint16_t   m_id = 0;              // +0x10
    float      m_position[4] = {};    // +0x14 x, y, z (and an unused fourth)
    float      m_scale[2] = { 1.0f, 1.0f };   // +0x24
    float      m_rotation = 0.0f;     // +0x2c radians
    float      m_time = 0.0f;         // +0x30 clip time
    float      m_speed = 1.0f;        // +0x34 clip speed ("TL" files only)
    float      m_timeOffset = 0.0f;   // +0x38 added to the clip time
    float      m_interval = 0.0f;     // +0x3c a shooter's seconds between shots (0: one)
    float      m_unk40 = 0.0f;        // +0x40
    int32_t    m_delay = 0;           // +0x44 a shooter's milliseconds before it starts
    int32_t    m_shotSpeed = 0;       // +0x48 a butthole's speed added to its shots
    TileLevel* m_level = nullptr;     // +0x4c
};

// A render layer of the level (0x390 bytes, vtable 0x00693660).
class LevelRenderLayer : public RenderLayer
{
public:
    // 0x0050d570: the first object (layer 0 only), the palette's extras for
    // this layer, then the other objects, tinted by the layer's colour.
    void Render() override;

    TileLevel* m_level = nullptr;   // +0x384
    int        m_index = 0;         // +0x388
    void*      m_buffer = nullptr;  // +0x38c TODO: the cached vertex buffers
};

// A layer with tiles (0x398 bytes, vtable 0x0069366c).
class TileLevelLayer : public LevelRenderLayer
{
public:
    // 0x0050d630: the tiles in view, through the palette, then the
    // objects (0x0050d570).
    void Render() override;

    LevelTile* m_tiles = nullptr;   // +0x390 width x height, row 0 at the bottom
    void*      m_cache = nullptr;   // +0x394 TODO: the cached tile vertices
};

// The level (0x1d4c bytes, constructor 0x0050a410).
class TileLevel
{
public:
    enum { NUM_LAYERS = 8, MAX_OBJECTS = 400, NUM_TILE_LAYERS = 3 };

    TileLevel();
    ~TileLevel();

    // 0x0050caa0: reads a .smbl file. `trailer` (DAT_0070c190, the game's
    // 0x0047bbd0) reads what follows the objects. Returns NULL if the file
    // is missing.
    typedef void (*TrailerReader)(File& file, TileLevel* level, int version);
    static TileLevel* Load(const char* path, TrailerReader trailer);

    // 0x0050c700: the palette name from a .smbl file's header.
    static std::string ReadPaletteName(const char* path);

    // 0x0050fb80: the layer with index `index` (0..7).
    LevelRenderLayer* Layer(int index);

    // 0x0050b3c0: puts the layers around the game layer `gameLayer`: 5, 4,
    // 2, 3 and 0 before it, 7, 1 and 6 after it.
    void InsertLayers(RenderLayer* gameLayer);
    // 0x0050d4a0 (part): takes the layers out of the layer list.
    void RemoveLayers();

    // 0x0050c560: the tile column and row under `pos`, clamped to the level.
    int TileAt(const float* pos, int* column, int* row) const;
    // 0x0050c560 with its centre output: also the centre of the tile.
    int TileAt(const float* pos, float* centre, int* column, int* row) const;
    // 0x0050c370: the tile at (column, row), clamped to the level, in tile
    // layer `layer` (0 the one that collides).
    LevelTile* TileAtCell(int column, int row, int layer = 0) const;
    // 0x0050c4e0: the column and row of `tile` (in any of the three tile
    // layers), clamped to the level.
    void CellOf(const LevelTile* tile, int* column, int* row) const;

    // 0x0050e230: moves `obj` from its previous position to its position
    // in steps of half a tile, stopping it at the first tile it hits.
    void Collide(SceneObject2D* obj, TileContacts* contacts);
    // 0x0050e440: one step: the tiles in front of the box's corners.
    int CollideStep(SceneObject2D* obj, const float* prevPos, TileContacts* contacts);

    // 0x0050c9d0: whether `pos` is over one of the level's cells.
    bool Contains(const float* pos) const;
    uint16_t Width() const  { return m_width; }
    uint16_t Height() const { return m_height; }

    LevelTile*   m_tileData[NUM_TILE_LAYERS] = {};   // +0x00 layers 0, 1, 2 (file order 0, 2, 1)
    float        m_origin[2] = {};                   // +0x18 bottom-left corner
    uint16_t     m_width = 32;                       // +0x20
    uint16_t     m_height = 32;                      // +0x22
    TilePalette* m_palette = nullptr;                // +0x24
    Camera*      m_camera = nullptr;                 // +0x28 set when the level is shown (limits the tiles drawn)
    TileLevelSetPiece* m_objects = nullptr;          // +0x34 MAX_OBJECTS
    int          m_numObjects = 0;                   // +0x38
    LevelRenderLayer m_layer5;                       // +0x003c
    LevelRenderLayer m_layer4;                       // +0x03cc
    LevelRenderLayer m_layer3;                       // +0x075c
    TileLevelLayer   m_layer2;                       // +0x0aec background tiles
    TileLevelLayer   m_layer0;                       // +0x0e84 the tiles that collide
    TileLevelLayer   m_layer1;                       // +0x121c foreground tiles
    LevelRenderLayer m_layer7;                       // +0x15b4
    LevelRenderLayer m_layer6;                       // +0x1944
    std::string  m_paletteName;                      // +0x1d14
    float        m_start[2] = {};                    // +0x1d2c the camera's first point
    int          m_renderMode = 0;                   // +0x1d34 0: tile by tile, 1: cached buffers
    float        m_boundsMin[2] = { -1e8f, -1e8f };  // +0x1d38 what the camera may show
    float        m_boundsMax[2] = { 1e8f, 1e8f };    // +0x1d40
    int          m_loaded = 0;                       // +0x1d48
};

} // namespace SMB_1
