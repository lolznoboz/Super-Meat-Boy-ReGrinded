// What the level editor does to a level (the rest of Src\LevelBase.cpp, and
// the paths' own file): a new one, a bigger one, tiles and objects put in
// and taken out, and the .smbl file written.
#include "Graphics.h"
#include "LevelBase.h"
#include "VertexBuffer.h"
#include "Win32/File.h"
#include "platform/PlatformFile.h"

#include <math.h>
#include <string.h>

namespace SMB_1 {

static const uint32_t kMagicTL02 = 0x544c3032;   // DAT_00693648

// 0x004a5450
void TileLevelSetPiece::CopyFrom(const TileLevelSetPiece& other)
{
    m_id = other.m_id;
    memcpy(m_position, other.m_position, sizeof(m_position));
    memcpy(m_scale, other.m_scale, sizeof(m_scale));
    m_rotation = other.m_rotation;
    m_time = other.m_time;
    m_speed = other.m_speed;
    m_timeOffset = other.m_timeOffset;
    m_interval = other.m_interval;
    m_unk40 = other.m_unk40;
    m_delay = other.m_delay;
    m_shotSpeed = other.m_shotSpeed;
}

// ---------------------------------------------------------------------------
// The level

void TileLevel::SetTiles(LevelTile* tiles, int count)
{
    delete[] m_tileData[0];
    m_tileData[0] = tiles;
    m_tileData[2] = tiles + count;
    m_tileData[1] = tiles + count * 2;
    m_layer0.m_tiles = m_tileData[0];
    m_layer2.m_tiles = m_tileData[2];
    m_layer1.m_tiles = m_tileData[1];
}

// 0x0050b6d0
TileLevel* TileLevel::New(int width, int height)
{
    TileLevel* level = new TileLevel;
    level->m_width = (uint16_t)width;
    level->m_height = (uint16_t)height;
    const int count = width * height;
    level->SetTiles(new LevelTile[count * 3](), count);
    level->m_objects = new TileLevelSetPiece[MAX_OBJECTS];
    // The first object is a background (of the palette's first picture).
    TileLevelSetPiece& background = level->m_objects[0];
    background.m_id |= 0x200;
    background.m_level = level;
    level->Layer(5)->AddObject(&background);
    level->m_numObjects = 1;
    for (int column = 0; column < width; ++column) {
        level->SetTile(column, 0, 1, 0);
        level->SetTile(column, height - 1, 1, 0);
    }
    for (int row = 0; row < height; ++row) {
        level->SetTile(0, row, 1, 0);
        level->SetTile(width - 1, row, 1, 0);
    }
    level->m_origin[0] = (float)width * kTileSize * -0.5f;
    level->m_origin[1] = (float)height * kTileSize * -0.5f;
    level->m_loaded = 1;
    return level;
}

// 0x0050c010
void TileLevel::Resize(int width, int height)
{
    if (height < m_height && width < m_width)
        return;
    const int count = width * height;
    LevelTile* tiles = new LevelTile[count * 3]();
    // The old cells stay where they are in the world, as near as whole
    // cells allow.
    int left = (int)floor((m_origin[0] - (float)width * kTileSize * -0.5f) / kTileSize);
    int bottom = (int)floor((m_origin[1] - (float)height * kTileSize * -0.5f) / kTileSize);
    left = left < 0 ? 0 : (left > width - 1 ? width - 1 : left);
    bottom = bottom < 0 ? 0 : (bottom > height - 1 ? height - 1 : bottom);
    LevelTile* to[NUM_TILE_LAYERS] = { tiles, tiles + count * 2, tiles + count };
    for (int layer = 0; layer < NUM_TILE_LAYERS; ++layer) {
        for (int row = 0; row < m_height && row + bottom < height; ++row) {
            for (int column = 0; column < m_width && column + left < width; ++column)
                to[layer][(row + bottom) * width + column + left] = m_tileData[layer][row * m_width + column];
        }
    }
    SetTiles(tiles, count);
    m_width = (uint16_t)width;
    m_height = (uint16_t)height;
    m_origin[0] = (float)width * kTileSize * -0.5f;
    m_origin[1] = (float)height * kTileSize * -0.5f;
}

// 0x0050d460
void TileLevel::SetTile(int column, int row, LevelTile tile, int layer)
{
    m_tileData[layer == 1 || layer == 2 ? layer : 0][m_width * row + column] = tile;
}

bool TileLevel::Owns(const RenderLayerObject* object) const
{
    const TileLevelSetPiece* piece = static_cast<const TileLevelSetPiece*>(object);
    return m_objects && piece >= m_objects && piece < m_objects + MAX_OBJECTS;
}

// 0x0050d3d0
TileLevelSetPiece* TileLevel::AddObject(const TileLevelSetPiece& piece, int layer)
{
    for (int i = 0; i < MAX_OBJECTS; ++i) {
        TileLevelSetPiece& slot = m_objects[i];
        if (slot.m_level)
            continue;
        slot.CopyFrom(piece);
        slot.m_level = this;
        LevelRenderLayer* list = Layer(layer);
        RenderLayerObject* before = list->m_first;
        while (before) {
            // (The original looks at the blood as if it were an object.)
            if (Owns(before)) {
                const TileLevelSetPiece* other = static_cast<const TileLevelSetPiece*>(before);
                if (!(other->m_id & 0x200) && piece.m_position[2] > other->m_position[2])
                    break;
            }
            before = before->m_next;
        }
        list->InsertObject(&slot, before);
        ++m_numObjects;
        return &slot;
    }
    return nullptr;
}

// 0x0050d510
void TileLevel::RemoveObject(TileLevelSetPiece* object)
{
    if (!object || !Owns(object) || !object->m_level)
        return;
    if (object->m_layer)
        object->m_layer->RemoveObject(object);
    object->m_level = nullptr;
    --m_numObjects;
}

// 0x0050e0e0
void TileLevel::SnapPoint(float* pos, float step) const
{
    const float cell = kTileSize * step;
    const uint16_t size[2] = { m_width, m_height };
    for (int i = 0; i < 2; ++i) {
        int index = (int)floor((pos[i] - m_origin[i]) / cell);
        int last = (int)((float)size[i] / step) - 1;
        index = index < 0 ? 0 : (index > last ? last : index);
        pos[i] = (float)index * cell + m_origin[i] + cell * 0.5f;
    }
}

// 0x0050c6a0
void TileLevel::CellCentre(int column, int row, float* centre) const
{
    centre[0] = (float)column * kTileSize + m_origin[0] + kTileSize * 0.5f;
    centre[1] = (float)row * kTileSize + m_origin[1] + kTileSize * 0.5f;
}

// The order the file has the layers in.
static const int kFileOrder[TileLevel::NUM_LAYERS] = { 3, 4, 5, 2, 0, 1, 6, 7 };

static void WriteFloats(File& file, const float* values, int count)
{
    for (int i = 0; i < count; ++i)
        file.WriteF32LE(values[i]);
}

// 0x0050daa0
bool TileLevel::Save(const char* path, const char* paletteName, int version, TrailerWriter trailer)
{
    // The original does not check, and ends the game when the file cannot
    // be made.
    Platform::File_MakeFolder("Levels");
    if (!Platform::File_CanWrite(path))
        return false;

    // Tiles: runs of up to 0x3ff the same, the count in the top 10 bits.
    const int count = m_width * m_height;
    std::vector<uint32_t> runs;
    uint32_t numRuns[NUM_TILE_LAYERS];
    const LevelTile* layers[NUM_TILE_LAYERS] = { m_tileData[0], m_tileData[2], m_tileData[1] };
    for (int i = 0; i < NUM_TILE_LAYERS; ++i) {
        size_t start = runs.size();
        LevelTile tile = layers[i][0] & 0x3fffff;
        uint32_t length = 0;
        for (int at = 0; at < count; ++at) {
            if ((layers[i][at] & 0x3fffff) == tile && length < 0x3ff) {
                ++length;
            } else {
                runs.push_back(tile | length << 22);
                tile = layers[i][at] & 0x3fffff;
                length = 1;
            }
        }
        runs.push_back(tile | length << 22);
        numRuns[i] = (uint32_t)(runs.size() - start);
    }

    FileDesc desc;
    desc.path = path;
    desc.mode = "wb";
    File file(desc);
    file.WriteU32LE(kMagicTL02);
    file.WriteU32LE((uint32_t)version);
    // The original writes the length of any name below 0xff as 0xff, and
    // 0x100 bytes from the name on: what follows the name in memory. The
    // name reads back the same.
    size_t nameLength = strlen(paletteName);
    if (nameLength > 0xfe)
        nameLength = 0xfe;
    file.WriteU8((uint8_t)nameLength);
    file.Write(paletteName, (uint32_t)nameLength);
    file.WriteU8(0);
    WriteFloats(file, m_start, 2);
    file.WriteU16LE(m_width);
    file.WriteU16LE(m_height);
    for (int index : kFileOrder) {
        const LevelRenderLayer* layer = Layer(index);
        WriteFloats(file, layer->m_color, 4);
        file.WriteF32LE(layer->m_shaderParam);
    }
    for (uint32_t n : numRuns)
        file.WriteU32LE(n);
    for (uint32_t run : runs)
        file.WriteU32LE(run);
    for (int index : kFileOrder) {
        uint32_t objects = 0;
        for (const RenderLayerObject* obj = Layer(index)->m_first; obj; obj = obj->m_next)
            objects += Owns(obj) ? 1 : 0;
        file.WriteU32LE(objects);
    }
    for (int index : kFileOrder) {
        for (const RenderLayerObject* obj = Layer(index)->m_first; obj; obj = obj->m_next) {
            if (!Owns(obj))
                continue;
            const TileLevelSetPiece* piece = static_cast<const TileLevelSetPiece*>(obj);
            WriteFloats(file, piece->m_position, 3);
            WriteFloats(file, piece->m_scale, 2);
            file.WriteF32LE(piece->m_rotation);
            file.WriteU16LE(piece->m_id);
            file.WriteF32LE(piece->m_speed);
            file.WriteF32LE(piece->m_timeOffset);
            file.WriteF32LE(piece->m_interval);
            file.WriteF32LE(piece->m_unk40);
            file.WriteU32LE((uint32_t)piece->m_delay);
            file.WriteU32LE((uint32_t)piece->m_shotSpeed);
        }
    }
    WriteFloats(file, m_boundsMin, 2);
    WriteFloats(file, m_boundsMax, 2);
    if (trailer)
        trailer(file, this);
    file.WriteU32LE(0x54454e44);   // "TEND"
    return true;
}

// ---------------------------------------------------------------------------
// The paths

static PathNode NodeAt(const TileLevelSetPiece* obj)
{
    PathNode node;
    memcpy(node.position, obj->m_position, sizeof(node.position));
    node.scale[0] = obj->m_scale[0];
    node.scale[1] = obj->m_scale[1];
    node.rotation = obj->m_rotation;
    return node;
}

// 0x00513b60
LevelPath* LevelPaths::Add(TileLevelSetPiece* obj)
{
    m_paths.push_back(LevelPath());
    LevelPath* path = &m_paths.back();
    path->obj = obj;
    path->nodes.push_back(NodeAt(obj));
    return path;
}

// 0x00513a80
void LevelPaths::Remove(const TileLevelSetPiece* obj)
{
    for (size_t i = 0; i < m_paths.size();) {
        if (m_paths[i].obj == obj)
            m_paths.erase(m_paths.begin() + i);
        else
            ++i;
    }
}

// 0x00513f30
void LevelPaths::MoveFirstNodes()
{
    for (LevelPath& path : m_paths) {
        if (!path.obj || path.nodes.empty())
            continue;
        PathNode node = NodeAt(path.obj);
        node.time = path.nodes[0].time;
        path.nodes[0] = node;
    }
}

static void PlaceAt(TileLevelSetPiece* obj, const PathNode& node)
{
    memcpy(obj->m_position, node.position, sizeof(node.position));
    obj->m_scale[0] = node.scale[0];
    obj->m_scale[1] = node.scale[1];
    obj->m_rotation = node.rotation;
}

// 0x00513ea0 / 0x00514c10
void LevelPaths::Draw(const LevelPath* selected)
{
    static const float kSelectedColour[4] = { 1.0f, 0.65f, 0.0f, 1.0f };   // DAT_006f95c8
    static const float kOtherColour[4] = { 0.0f, 0.0f, 0.0f, 1.0f };       // DAT_006f95b8
    static VertexStream* lines = nullptr;   // DAT_0070c244
    if (!lines) {
        VertexBufferDesc desc = {};
        desc.size = MAX_NODES * 2 * 2 * sizeof(float);
        desc.stride = 2 * sizeof(float);
        desc.usage = 1;
        desc.frequency = 1;
        VertexBuffer* buffer = VertexBuffer_Create(desc);
        lines = VertexStream_Create(1, MAX_NODES, MAX_NODES * 2, PRIM_LINELIST, &buffer, g_declPos2);
    }
    for (LevelPath& path : m_paths) {
        TileLevelSetPiece* obj = path.obj;
        if (!obj || path.nodes.empty())
            continue;
        if (path.nodes.size() > 1) {
            float* out = (float*)VertexBuffer_Lock(lines->streams[0]);
            int points = 0;
            for (size_t i = 1; out && i < path.nodes.size() && i < MAX_NODES; ++i) {
                for (const PathNode* node : { &path.nodes[i - 1], &path.nodes[i] }) {
                    out[points * 2] = node->position[0];
                    out[points * 2 + 1] = node->position[1];
                    ++points;
                }
            }
            VertexBuffer_Unlock(lines->streams[0]);
            lines->vertexCount = points;
            lines->primitiveCount = points / 2;
            g_graphics->ClearPixelStages();
            g_graphics->ClearTexGens();
            g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
            g_graphics->SetPixelConstant(0, &path == selected ? kSelectedColour : kOtherColour);
            g_graphics->EditMatrix(0).SetIdentity();
            g_graphics->Draw(lines, nullptr);
        }
        for (const PathNode& node : path.nodes) {
            PlaceAt(obj, node);
            obj->Render();
        }
        PlaceAt(obj, path.nodes[0]);
    }
}

// 0x00515150
void LevelPaths::Save(File& file, TileLevel* level) const
{
    // Only the paths whose object is in the level (the original counts
    // them all, and then leaves the others out).
    std::vector<std::pair<const LevelPath*, uint32_t>> found;
    for (const LevelPath& path : m_paths) {
        uint32_t index = 0;
        bool there = false;
        for (int layer : kFileOrder) {
            for (const RenderLayerObject* obj = level->Layer(layer)->m_first; obj && !there; obj = obj->m_next) {
                if (obj == path.obj)
                    there = true;
                else if (level->Owns(obj))
                    ++index;
            }
            if (there)
                break;
        }
        if (there)
            found.push_back({ &path, index });
    }
    file.WriteU32LE((uint32_t)found.size());
    for (const auto& entry : found) {
        file.WriteU32LE(entry.second);
        const std::vector<PathNode>& nodes = entry.first->nodes;
        file.WriteU8((uint8_t)nodes.size());
        for (const PathNode& node : nodes) {
            WriteFloats(file, node.position, 3);
            WriteFloats(file, node.scale, 2);
            file.WriteF32LE(node.rotation);
            file.WriteF32LE(node.time);
        }
    }
}

} // namespace SMB_1
