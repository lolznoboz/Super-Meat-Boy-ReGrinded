// Src\LevelBase.cpp
#include "Audio.h"
#include "LevelBase.h"
#include "SceneObject2D.h"
#include "Camera.h"
#include "Engine.h"
#include "Graphics.h"
#include "D3DGraphics.h"
#include "Log.h"
#include "Win32/File.h"

#include <math.h>
#include <string.h>

namespace SMB_1 {

static const uint32_t kMagicTL01 = 0x544c3031;   // "TL01" read as a little-endian dword
static const uint32_t kMagicTL02 = 0x544c3032;

// ---------------------------------------------------------------------------
// Objects and layers

// 0x0050da40
void TileLevelSetPiece::Render()
{
    m_level->m_palette->DrawObject(this, 0);
}

// The layer tint every level layer starts its drawing with.
static void SetLayerTint(RenderLayer* layer)
{
    g_graphics->SetFogStage(SRC_OUTCOLOR, 0, SRC_CONSTANT2, 0, OP_LERP_X);
    g_graphics->SetShaderParams(layer->m_shaderParam, 0.0f, 0.0f, 0.0f);
    g_graphics->SetPixelConstant(1, layer->m_color);
}

// 0x0050d570
void LevelRenderLayer::Render()
{
#if defined(SMB_HIDE_COVERED)
    if (m_index == 5)
        m_level->BeginCovers();
#endif
    SetLayerTint(this);
    RenderLayerObject* obj = m_first;
    if (m_index == 0 && obj) {
        // Layer 0's first object is the game's blood (BloodyTiles), drawn
        // before the palette's extras.
        obj->Render();
        obj = obj->m_next;
    }
    m_level->m_palette->DrawLayerExtras(m_index);
#if defined(SMB_SKIP_UNSEEN)
    m_level->m_palette->FindCovers(this);
#endif
    for (; obj; obj = obj->m_next)
        obj->Render();
#if defined(SMB_SKIP_UNSEEN)
    m_level->m_palette->FindCovers(nullptr);
#endif
    g_graphics->DisableFog();
}

// Part of 0x0050d630: the tiles under the screen's corners and between them.
static void TilesInView(const TileLevel* level, int* firstColumn, int* lastColumn, int* firstRow, int* lastRow)
{
    if (level->m_camera == nullptr) {
        *firstColumn = 0;
        *lastColumn = level->m_width - 1;
        *firstRow = 0;
        *lastRow = level->m_height - 1;
        return;
    }
    float corner[3], world[3];
    corner[0] = -1.0f; corner[1] = -1.0f;
    level->m_camera->ScreenToWorld(world, corner, 0.0f);   // 0x005046c0
    int topRow;
    level->TileAt(world, firstColumn, &topRow);
    corner[0] = 1.0f; corner[1] = 1.0f;
    level->m_camera->ScreenToWorld(world, corner, 0.0f);
    int bottomRow;
    level->TileAt(world, lastColumn, &bottomRow);
    *firstRow = (uint16_t)bottomRow;
    *lastRow = (uint16_t)topRow;
    *firstColumn = (uint16_t)*firstColumn;
    *lastColumn = (uint16_t)*lastColumn;
}

// Part of 0x0050d630: what the tiles are drawn with.
static void SetTileStates()
{
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 1);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetSamplerState(0, SS_MINFILTER, 2);
    g_graphics->SetSamplerState(0, SS_MAGFILTER, 2);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
}

#if defined(SMB_HIDE_COVERED)
void TileLevelLayer::MarkCovered(const TileLevelLayer* other)
{
    TileLevel* level = m_level;
    const bool clear = g_d3dGraphics->DepthIsClear();
    SetLayerTint(this);   // the same as in Render, so that it is the same shader
    GameCamera().Apply(1);
    SetTileStates();
    level->m_palette->BeginTiles();
    ::Platform::Gfx_SetCovers(::Platform::GFX_COVERS_MARK);
    int firstColumn, lastColumn, firstRow, lastRow;
    TilesInView(level, &firstColumn, &lastColumn, &firstRow, &lastRow);
    for (int column = firstColumn; column <= lastColumn; ++column) {
        for (int row = firstRow; row <= lastRow; ++row) {
            const int at = level->m_width * row + column;
            const LevelTile* tile = &m_tiles[at];
            if (!level->m_palette->IsSolid(tile)) {
                if (!other || !level->m_palette->IsSolid(&other->m_tiles[at]))
                    continue;
                tile = &other->m_tiles[at];
            }
            float pos[2] = { level->m_origin[0] + (float)column * kTileSize + kTileSize * 0.5f,
                             level->m_origin[1] + (float)row * kTileSize + kTileSize * 0.5f };
            level->m_palette->AddTile(tile, pos);
        }
    }
    level->m_palette->FlushTiles();
    ::Platform::Gfx_SetCovers(::Platform::GFX_COVERS_KEEP);
    if (clear)
        g_d3dGraphics->DepthCleared();   // a mark is nothing that was drawn
}

void TileLevel::BeginCovers()
{
    m_covers = false;
    if (m_renderMode != 0 || !m_palette || !g_d3dGraphics->DepthIsClear() ||
        !::Platform::Gfx_SetCovers(::Platform::GFX_COVERS_OFF))
        return;
    // Layer 0 has to come later in the frame, and layer 2, if it is there,
    // before it.
    const TileLevelLayer* back = nullptr;
    const RenderLayer* next = &m_layer5;
    for (; next && next != &m_layer0; next = next->m_nextLayer)
        if (next == &m_layer2 && next->m_enabled == 1)
            back = &m_layer2;
    if (!next || next->m_enabled != 1)
        return;
    // Layer 5 has to find everything as it would without this: some of what
    // it draws counts on states that were set long before.
    const GPUState before = g_graphics->Desired();
    Matrix44 matrices[Graphics::NUM_MATRICES];
    for (int i = 0; i < Graphics::NUM_MATRICES; ++i)
        matrices[i] = g_graphics->Matrix(i);
    m_layer0.MarkCovered(back);
    m_palette->EndTiles();
    g_graphics->Desired() = before;
    g_graphics->Desired().dirty |= DIRTY_STREAMS | DIRTY_DECLARATION | DIRTY_TEXTURE | DIRTY_SAMPLERS | DIRTY_RENDERSTATES;
    for (int i = 0; i < Graphics::NUM_MATRICES; ++i)
        g_graphics->SetMatrix(i, &matrices[i]);
    m_covers = true;
}
#endif

// 0x0050d630
void TileLevelLayer::Render()
{
    TileLevel* level = m_level;
    if (m_index != 0 && m_index != 2 && m_index != 1 && g_detailLevel == DETAIL_ULTRALOW) {
        level->m_palette->DrawLayerExtras(m_index);
        return;
    }
    SetLayerTint(this);
    GameCamera().Apply(1);
    SetTileStates();
#if defined(SMB_HIDE_COVERED)
    if (level->m_covers) {
        // These tiles go over the marks. Layer 2 leaves those of layer 0.
        ::Platform::Gfx_SetCovers(::Platform::GFX_COVERS_OFF);
        level->m_covers = m_index == 2;
    }
#endif
    level->m_palette->BeginTiles();

    if (level->m_renderMode == 0) {
        int firstColumn, lastColumn, firstRow, lastRow;
        TilesInView(level, &firstColumn, &lastColumn, &firstRow, &lastRow);
        for (int column = firstColumn; column <= lastColumn; ++column) {
            for (int row = firstRow; row <= lastRow; ++row) {
                const LevelTile* tile = &m_tiles[level->m_width * row + column];
                if ((*tile & 0xff) == 0)
                    continue;
                float pos[2] = { level->m_origin[0] + (float)column * kTileSize + kTileSize * 0.5f,
                                 level->m_origin[1] + (float)row * kTileSize + kTileSize * 0.5f };
#if defined(SMB_HIDE_COVERED)
                if (level->m_covers && level->m_palette->IsSolid(&level->m_layer0.m_tiles[level->m_width * row + column])) {
                    level->m_palette->AddHiddenTile(tile, pos);
                    continue;
                }
#endif
#if defined(SMB_TILE_BATCHES)
                level->m_palette->AddTile(tile, pos);
#else
                level->m_palette->DrawTile(tile, pos);
#endif
            }
        }
#if defined(SMB_TILE_BATCHES)
        level->m_palette->FlushTiles();
#endif
#if defined(SMB_HIDE_COVERED)
        if (level->m_covers)
            ::Platform::Gfx_SetCovers(::Platform::GFX_COVERS_KEEP);
#endif
    } else if (level->m_renderMode == 1) {
        level->m_palette->DrawCachedTiles(m_cache);
    }

    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    LevelRenderLayer::Render();
    g_graphics->DisableFog();
    SetLayerTint(this);
    g_graphics->DisableFog();
    level->m_palette->EndTiles();
    g_graphics->DisableFog();
}

// ---------------------------------------------------------------------------
// TileLevel

static LevelPaths* g_levelPaths = nullptr;   // DAT_0070c248

// 0x0050a410 (with the layer set-up the loader does, 0x0050cfa6)
TileLevel::TileLevel()
{
    LevelRenderLayer* layers[NUM_LAYERS] = { &m_layer0, &m_layer1, &m_layer2, &m_layer3,
                                             &m_layer4, &m_layer5, &m_layer6, &m_layer7 };
    for (int i = 0; i < NUM_LAYERS; ++i) {
        layers[i]->m_level = this;
        layers[i]->m_index = i;
    }
    g_levelPaths = &m_paths;   // 0x00513120
    // TODO: the cached tile vertex buffers
    // (0x0050ba10, re-made when the device is reset: 0x004f3570 /
    // 0x004f3610 with 0x0050bee0).
}

// 0x0050adf0 / 0x0050b230 for the objects
TileLevel::~TileLevel()
{
    if (SMB_1::g_audio)
        SMB_1::g_audio->StopSounds(1);   // 0x004fb090: sounds at the level's objects
    RemoveLayers();
    LevelRenderLayer* layers[NUM_LAYERS] = { &m_layer0, &m_layer1, &m_layer2, &m_layer3,
                                             &m_layer4, &m_layer5, &m_layer6, &m_layer7 };
    for (LevelRenderLayer* layer : layers)
        while (layer->m_first)
            layer->RemoveObject(layer->m_first);
    delete[] m_objects;
    delete[] m_tileData[0];
    if (g_levelPaths == &m_paths)
        g_levelPaths = nullptr;
}

LevelPaths* LevelPaths::Current()
{
    return g_levelPaths;
}

int LevelPaths::Load(File& file, TileLevel* level)
{
    uint32_t count = 0;
    file.ReadU32LE(count);
    for (int i = 0; i < (int)count; ++i) {
        uint32_t index = 0;
        file.ReadU32LE(index);
        if ((int)index > 400)
            return 0;
        uint8_t numNodes = 0;
        file.ReadValue(numNodes);
        LevelPath* path = nullptr;
        if (level && (int)index < TileLevel::MAX_OBJECTS) {   // the original has no check for 400
            m_paths.push_back(LevelPath());   // 0x00513b60(obj, 0)
            path = &m_paths.back();
            path->obj = &level->m_objects[index];
        }
        for (int k = 0; k < numNodes; ++k) {
            PathNode node;
            for (int j = 0; j < 3; ++j)
                file.ReadF32LE(node.position[j]);
            node.position[3] = 0.0f;
            file.ReadF32LE(node.scale[0]);
            file.ReadF32LE(node.scale[1]);
            file.ReadF32LE(node.rotation);
            file.ReadF32LE(node.time);
            if (path && path->nodes.size() < 10)
                path->nodes.push_back(node);
        }
    }
    return 1;
}

void LevelPaths::Reset()
{
    for (LevelPath& path : m_paths) {
        path.node = 0;
        path.time = 0.0f;
        TileLevelSetPiece* obj = path.obj;
        if (!obj || path.nodes.empty())
            continue;
        const PathNode& first = path.nodes[0];
        for (int j = 0; j < 4; ++j)
            obj->m_position[j] = first.position[j];
        obj->m_scale[0] = first.scale[0];
        obj->m_scale[1] = first.scale[1];
        path.prevPosition[0] = obj->m_position[0];
        path.prevPosition[1] = obj->m_position[1];
        if (obj->m_level && obj->m_level->m_palette && obj->m_level->m_palette->TurnsOnPath(obj) == 1)
            obj->m_rotation = first.rotation;
    }
}

void LevelPaths::Update(float step)
{
    for (LevelPath& path : m_paths) {
        if (path.nodes.empty()) {   // the original reads past an empty list
            path.time += step;
            continue;
        }
        int count = (int)path.nodes.size();
        if (path.nodes[path.node].time < path.time) {
            ++path.node;
            if (path.node >= count) {
                path.node = 0;
                path.time = 0.0f;
            }
        }
        TileLevelSetPiece* obj = path.obj;
        if (obj) {
            int previous = path.node - 1;
            if (previous < 0)
                previous = 0;
            const PathNode& a = path.nodes[previous];
            const PathNode& b = path.nodes[path.node];
            path.prevPosition[0] = obj->m_position[0];
            path.prevPosition[1] = obj->m_position[1];
            float t = 0.0f;
            if (b.time - a.time != 0.0f)
                t = (path.time - a.time) / (b.time - a.time);
            for (int j = 0; j < 4; ++j)   // 0x004622c0
                obj->m_position[j] = a.position[j] * (1.0f - t) + b.position[j] * t;
            for (int j = 0; j < 2; ++j)   // 0x00462310
                obj->m_scale[j] = a.scale[j] * (1.0f - t) + b.scale[j] * t;
            // 0x004553f0, then 0x00455550 (times 1 / step); the original
            // divides by 0 on a step that did not tick.
            if (step != 0.0f) {
                float inverse = 1.0f / step;
                path.velocity[0] = (obj->m_position[0] - path.prevPosition[0]) * inverse;
                path.velocity[1] = (obj->m_position[1] - path.prevPosition[1]) * inverse;
            }
            if (obj->m_level && obj->m_level->m_palette && obj->m_level->m_palette->TurnsOnPath(obj) == 1)
                obj->m_rotation = (1.0f - t) * a.rotation + b.rotation * t;
        }
        path.time += step;
    }
}

LevelPath* LevelPaths::Find(const TileLevelSetPiece* obj)
{
    for (LevelPath& path : m_paths)
        if (path.obj == obj)
            return &path;
    return nullptr;
}

// 0x0050fb80
LevelRenderLayer* TileLevel::Layer(int index)
{
    switch (index) {
    case 1: return &m_layer1;
    case 2: return &m_layer2;
    case 3: return &m_layer3;
    case 4: return &m_layer4;
    case 5: return &m_layer5;
    case 6: return &m_layer6;
    case 7: return &m_layer7;
    default: return &m_layer0;
    }
}

// 0x0050b3c0
void TileLevel::InsertLayers(RenderLayer* gameLayer)
{
    RenderLayer_InsertBefore(&m_layer5, gameLayer);
    RenderLayer_InsertBefore(&m_layer4, gameLayer);
    RenderLayer_InsertBefore(&m_layer2, gameLayer);
    RenderLayer_InsertBefore(&m_layer3, gameLayer);
    RenderLayer_InsertBefore(&m_layer0, gameLayer);
    RenderLayer_InsertAfter(&m_layer6, gameLayer);
    RenderLayer_InsertAfter(&m_layer1, gameLayer);
    RenderLayer_InsertAfter(&m_layer7, gameLayer);
}

void TileLevel::RemoveLayers()
{
    for (int i = 0; i < NUM_LAYERS; ++i)
        RenderLayer_Remove(Layer(i));
}

// 0x0050c560
int TileLevel::TileAt(const float* pos, float* centre, int* column, int* row) const
{
    int index = TileAt(pos, column, row);
    centre[0] = m_origin[0] + (float)*column * kTileSize + kTileSize * 0.5f;
    centre[1] = m_origin[1] + (float)*row * kTileSize + kTileSize * 0.5f;
    return index;
}

// 0x0050eb00
int TileLevel::LineOfSight(const float* from, const float* to, float* hit) const
{
    hit[0] = to[0];
    hit[1] = to[1];
    float dir[2] = { to[0] - from[0], to[1] - from[1] };   // 0x004553f0
    float length = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);   // 0x00455260
    if (length <= 0.0f)
        return 1;
    float inverse = 1.0f / length;   // 0x00455550
    dir[0] *= inverse;
    dir[1] *= inverse;
    int steps = (int)(float)ceil((double)(length / (kTileSize * 0.5f)));
    float stepLength = length / (float)steps;
    float at[2] = { from[0], from[1] };
    for (int i = 0; i < steps; ++i) {
        int column, row;
        TileAt(at, &column, &row);
        if ((m_tileData[0][m_width * row + column] & 0xff) != 0) {
            hit[0] = at[0];
            hit[1] = at[1];
            return 0;
        }
        at[0] += dir[0] * stepLength;
        at[1] += dir[1] * stepLength;
    }
    return 1;
}

// 0x0050c9d0
bool TileLevel::Contains(const float* pos) const
{
    int column = (int)floor((pos[0] - m_origin[0]) / kTileSize);
    int row = (int)floor((pos[1] - m_origin[1]) / kTileSize);
    return column >= 0 && column <= m_width - 1 && row >= 0 && row <= m_height - 1;
}

// 0x0050c370
LevelTile* TileLevel::TileAtCell(int column, int row, int layer) const
{
    if (column < 0)
        column = 0;
    if (column > m_width - 1)
        column = m_width - 1;
    if (row < 0)
        row = 0;
    if (row > m_height - 1)
        row = m_height - 1;
    int index = m_width * row + column;
    if (layer == 1)
        return m_tileData[1] + index;   // +0x04
    if (layer == 2)
        return m_tileData[2] + index;   // +0x08
    return m_tileData[0] + index;
}

// 0x0050c4e0
void TileLevel::CellOf(const LevelTile* tile, int* column, int* row) const
{
    // The original tells the layers apart by comparing addresses; here by
    // which layer's cells hold the tile.
    ptrdiff_t cells = (ptrdiff_t)m_width * m_height;
    ptrdiff_t index = 0;
    for (LevelTile* data : m_tileData) {
        if (data && tile >= data && tile < data + cells) {
            index = tile - data;
            break;
        }
    }
    int c = m_width > 0 ? (int)(index % m_width) : 0;
    int r = m_width > 0 ? (int)(index / m_width) : 0;
    if (c < 0) c = 0;
    if (c > m_width - 1) c = m_width - 1;
    if (r < 0) r = 0;
    if (r > m_height - 1) r = m_height - 1;
    *column = c;
    *row = r;
}

// 0x0050e230
void TileLevel::Collide(SceneObject2D* obj, TileContacts* contacts)
{
    float end[2] = { obj->m_position[0], obj->m_position[1] };
    float start[2] = { obj->m_prevPosition[0], obj->m_prevPosition[1] };
    float delta[2] = { end[0] - start[0], end[1] - start[1] };
    float distance = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    float halfTile = kTileSize * 0.5f;
    if (distance <= halfTile) {
        CollideStep(obj, obj->m_prevPosition, contacts);
        return;
    }
    float dir[2];
    if (obj->m_speed > 0.0f) {
        dir[0] = obj->m_moveVelocity[0] / obj->m_speed;   // 0x00455510
        dir[1] = obj->m_moveVelocity[1] / obj->m_speed;
    } else {
        dir[0] = 0.0f;
        dir[1] = 1.0f;
    }
    int steps = (int)(float)ceil((double)(distance / halfTile));
    float step = distance / (float)steps;
    float at[2] = { start[0], start[1] };
    for (int i = 0; i < steps; ++i) {
        float from[2] = { at[0], at[1] };
        at[0] += dir[0] * step;
        at[1] += dir[1] * step;
        obj->m_dirty = 1;
        obj->m_position[0] = at[0];
        obj->m_position[1] = at[1];
        if (CollideStep(obj, from, contacts) == 1) {
            // Stopped: the blocked axis stays where the hit left it, the
            // other one moves on to the end.
            float result[2] = { end[0], end[1] };
            if (contacts->ySide != 0)
                result[1] = obj->m_position[1];
            if (contacts->xSide != 0)
                result[0] = obj->m_position[0];
            obj->m_dirty = 1;
            obj->m_position[0] = result[0];
            obj->m_position[1] = result[1];
            return;
        }
    }
    obj->m_dirty = 1;
    obj->m_position[0] = end[0];
    obj->m_position[1] = end[1];
}

// 0x0050e440
int TileLevel::CollideStep(SceneObject2D* obj, const float* prevPos, TileContacts* c)
{
    c->floorTile = c->floorTile2 = c->wallTile2 = c->wallTile = nullptr;
    c->ySide = c->xSide = 0;
    float pos[2] = { obj->m_position[0], obj->m_position[1] };
    float velocity[2] = { obj->m_velocity[0], obj->m_velocity[1] };
    float move[2] = { obj->m_moveVelocity[0], obj->m_moveVelocity[1] };
    const float* half = obj->HalfSize();
    float hw = half[0], hh = half[1];
    int hit = 0;
    LevelTile* wallHits[2] = {};
    int numWallHits = 0;
    int column, row;

    // Sideways: the two corners in front, at the old height.
    if (move[0] != 0.0f) {
        int side = move[0] > 0.0f ? 8 : 4;
        float x = move[0] > 0.0f ? hw : -hw;
        float probe[2] = { pos[0] + x, prevPos[1] - hh };
        LevelTile* tile = m_tileData[0] + TileAt(probe, c->wallPoint, &column, &row);
        if (m_palette->CollideTile(tile, pos, prevPos, velocity, obj, c->wallPoint, side, 0) == 1) {
            c->xSide = side;
            c->wallTile = tile;
            wallHits[numWallHits++] = tile;
            hit = 1;
        }
        probe[0] = pos[0] + x;
        probe[1] = prevPos[1] + hh;
        tile = m_tileData[0] + TileAt(probe, c->wallPoint2, &column, &row);
        if (m_palette->CollideTile(tile, pos, prevPos, velocity, obj, c->wallPoint2, side, 0) == 1) {
            c->xSide = side;
            wallHits[numWallHits++] = tile;
            c->wallTile2 = tile;
            hit = 1;
        }
    }

    // Up or down: the two corners in front, at the old x.
    if (move[1] != 0.0f) {
        int side = move[1] > 0.0f ? 1 : 2;
        float y = move[1] > 0.0f ? hh : -hh;
        float* points[2] = { c->floorPoint, c->floorPoint2 };
        float xs[2] = { hw, -hw };
        for (int i = 0; i < 2; ++i) {
            float probe[2] = { prevPos[0] + xs[i], pos[1] + y };
            LevelTile* tile = m_tileData[0] + TileAt(probe, points[i], &column, &row);
            bool skip = false;
            if (c->skipWallTiles != 0) {
                for (int j = 0; j < numWallHits; ++j)
                    if (wallHits[j] == tile)
                        skip = true;
            }
            if (skip) {
                if (i == 0)
                    continue;
                break;
            }
            if (m_palette->CollideTile(tile, pos, prevPos, velocity, obj, points[i], side, 0) == 1) {
                c->ySide = side;
                if (i == 0)
                    c->floorTile = tile;
                else
                    c->floorTile2 = tile;
                hit = 1;
            }
        }
    }

    obj->m_dirty = 1;
    obj->m_position[0] = pos[0];
    obj->m_position[1] = pos[1];
    obj->m_velocity[0] = velocity[0];
    obj->m_velocity[1] = velocity[1];
    return hit;
}

int TileLevel::TileAt(const float* pos, int* column, int* row) const
{
    int c = (int)floor((pos[0] - m_origin[0]) / kTileSize);
    *column = c < 0 ? 0 : (c > m_width - 1 ? m_width - 1 : c);
    int r = (int)floor((pos[1] - m_origin[1]) / kTileSize);
    *row = r < 0 ? 0 : (r > m_height - 1 ? m_height - 1 : r);
    return m_width * *row + *column;
}

// Reads the magic and version: "TL01" / "TL02" files have both, older
// ones start with the version.
static void ReadHeader(File& file, uint32_t* magic, uint32_t* version)
{
    file.ReadU32LE(*magic);
    if (*magic == kMagicTL01 || *magic == kMagicTL02) {
        file.ReadU32LE(*version);
    } else {
        *version = *magic;
        *magic = 0xffffffff;
    }
}

static void ReadFloats(File& file, float* out, int count)
{
    for (int i = 0; i < count; ++i)
        file.ReadF32LE(out[i]);
}

static std::string ReadName(File& file)
{
    uint8_t length = 0;
    file.ReadValue(length);   // 0x00454200
    std::string name(length + 1, '\0');
    file.Read(&name[0], length + 1);   // 0x00454170
    return std::string(name.c_str());
}

// 0x0050c700
std::string TileLevel::ReadPaletteName(const char* path)
{
    if (!File::Exists(path, 0))
        return std::string();
    FileDesc desc;
    desc.path = path;
    File file(desc);
    return ReadPaletteName(file);
}

std::string TileLevel::ReadPaletteName(File& file)
{
    uint32_t magic, version;
    ReadHeader(file, &magic, &version);
    return ReadName(file);
}

// 0x0050caa0. The original keeps opened level files in a cache keyed by
// the FNV-1a hash of the path (0x00510040 / 0x0050b020) and reads the
// file again from it; this opens it each time.
TileLevel* TileLevel::Load(const char* path, TrailerReader trailer)
{
    if (!File::Exists(path, 0))
        return nullptr;
    FileDesc desc;
    desc.path = path;
    File file(desc);
    return Load(file, trailer);
}

TileLevel* TileLevel::Load(File& file, TrailerReader trailer)
{
    TileLevel* level = new TileLevel;
    uint32_t magic, version;
    ReadHeader(file, &magic, &version);
    level->m_paletteName = ReadName(file);
    ReadFloats(file, level->m_start, 2);
    file.ReadU16LE(level->m_width);
    file.ReadU16LE(level->m_height);

    // The layers' colours and fog amounts, then their objects, come in
    // this order.
    LevelRenderLayer* fileOrder[NUM_LAYERS] = { &level->m_layer3, &level->m_layer4, &level->m_layer5,
                                                &level->m_layer2, &level->m_layer0, &level->m_layer1,
                                                &level->m_layer6, &level->m_layer7 };
    for (LevelRenderLayer* layer : fileOrder) {
        ReadFloats(file, layer->m_color, 4);
        file.ReadF32LE(layer->m_shaderParam);
    }

    // Tiles: one block for the three layers, run-length coded; each run
    // is a dword with the count in the top 10 bits.
    const int count = level->m_width * level->m_height;
    level->SetTiles(new LevelTile[count * 3](), count);
    LevelTile* fileTiles[NUM_TILE_LAYERS] = { level->m_tileData[0], level->m_tileData[2], level->m_tileData[1] };
    uint32_t runs[NUM_TILE_LAYERS] = {};
    for (uint32_t& n : runs)
        file.ReadU32LE(n);
    for (int i = 0; i < NUM_TILE_LAYERS; ++i) {
        int at = 0;
        for (uint32_t r = 0; r < runs[i]; ++r) {
            uint32_t run = 0;
            file.ReadU32LE(run);
            uint32_t length = run >> 22;
            for (uint32_t n = 0; n < length && at < count; ++n)
                fileTiles[i][at++] = run & 0x3fffff;
        }
    }
    level->m_origin[0] = (float)level->m_width * kTileSize * -0.5f;
    level->m_origin[1] = (float)level->m_height * kTileSize * -0.5f;

    // Objects
    level->m_objects = new TileLevelSetPiece[MAX_OBJECTS];
    uint32_t numObjects[NUM_LAYERS] = {};
    for (uint32_t& n : numObjects)
        file.ReadU32LE(n);
    for (int list = 0; list < NUM_LAYERS; ++list) {
        for (uint32_t i = 0; i < numObjects[list]; ++i) {
            TileLevelSetPiece scratch;
            TileLevelSetPiece* obj = level->m_numObjects < MAX_OBJECTS ? &level->m_objects[level->m_numObjects] : &scratch;
            ReadFloats(file, obj->m_position, 3);
            ReadFloats(file, obj->m_scale, 2);
            file.ReadF32LE(obj->m_rotation);
            file.ReadU16LE(obj->m_id);
            if (magic != 0xffffffff) {
                file.ReadF32LE(obj->m_speed);
                file.ReadF32LE(obj->m_timeOffset);
                file.ReadF32LE(obj->m_interval);
                file.ReadF32LE(obj->m_unk40);
                uint32_t value = 0;
                file.ReadU32LE(value);
                obj->m_delay = (int32_t)value;
                value = 0;
                file.ReadU32LE(value);
                obj->m_shotSpeed = (int32_t)value;
            }
            obj->m_level = level;
            if (obj != &scratch) {
                fileOrder[list]->AddObject(obj);
                ++level->m_numObjects;
            }
        }
    }

    ReadFloats(file, level->m_boundsMin, 2);
    ReadFloats(file, level->m_boundsMax, 2);
    if (trailer)
        trailer(file, level, (int)version);   // DAT_0070c190
    level->m_loaded = 1;
    return level;
}

} // namespace SMB_1
