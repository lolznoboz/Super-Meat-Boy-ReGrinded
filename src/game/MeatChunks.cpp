// The meat chunks (SuperMeatBoy\Src\DefaultMeatBoy.cpp)
#include "MeatChunks.h"
#include "MeatBoyCharactor.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Bounds.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/LevelBase.h"
#include "engine/VertexBuffer.h"

namespace SMB_1 {

static const float kGravity = 550.0f;   // units per second squared
static const float kLifetime = 5.0f;

// 0x004d8ee0. TODO: CreateBuffers / ReleaseBuffers as device callbacks
// (0x004f3570 / 0x004f3610).
MeatChunks::MeatChunks()
{
    CreateBuffers();
}

MeatChunks::~MeatChunks()
{
    ReleaseBuffers();
}

// 0x004d91d0
void MeatChunks::CreateBuffers()
{
    VertexBufferDesc desc = {};
    desc.size = NUM_CHUNKS * 6 * 8;   // two triangles of float2 each
    desc.stride = 8;
    desc.usage = 5;
    desc.frequency = 1;
    m_writeBuffer = VertexBuffer_Create(desc);   // 0x00515d70
    m_drawBuffer = VertexBuffer_Create(desc);
    m_stream = VertexStream_Create(1, NUM_CHUNKS * 2, NUM_CHUNKS * 6, PRIM_TRIANGLELIST,
                                   &m_drawBuffer, g_declPos2);   // 0x00515fb0
}

// 0x004d92b0
void MeatChunks::ReleaseBuffers()
{
    delete m_writeBuffer;
    m_writeBuffer = nullptr;
    delete m_drawBuffer;
    m_drawBuffer = nullptr;
    delete m_stream;
    m_stream = nullptr;
}

// 0x004d92f0
void MeatChunks::Spawn(const float* origin)
{
    if (g_game->m_playMode >= 2)
        return;
    m_origin[0] = origin[0];
    m_origin[1] = origin[1];
    m_time = 0.0f;
    // At most ten big chunks; the rest are small.
    int big = 0;
    for (Chunk& c : m_chunks) {
        c.velocity[0] = (float)RandomInt(-200, 200);   // 0x00452f00
        c.velocity[1] = (float)RandomInt(-100, 500);
        c.alive = 1;
        if (big < 10) {
            c.size = (float)RandomInt(100, 300) / 100.0f;
            if (2.5f < c.size)
                ++big;
        } else {
            c.size = (float)RandomInt(100, 249) / 100.0f;
        }
    }
}

// 0x004d9420
void MeatChunks::Update(MeatBoyCharactor* owner)
{
    if (kLifetime < m_time || g_game->m_playMode >= 2 || g_game->m_playMode == 10)
        return;
    TileLevel* level = g_game->m_level;
    if (!level || !m_writeBuffer)
        return;
    float* vertices = (float*)VertexBuffer_Lock(m_writeBuffer);   // 0x00515e60
    if (!vertices)
        return;
    int numVertices = 0;
    // The hazards only, for the big chunks (0x00489d10 / 0x00489cf0).
    SMBPalette* palette = SMBPalette_Current();
    if (palette) {
        palette->AddChecks(PALCHECK_HAZARDS);
        palette->ClearChecks(0x3b);
    }
    Bounds2D hitCircle;
    float t = m_time;
    for (Chunk& c : m_chunks) {
        if (c.alive != 1)
            continue;
        float pos[2] = { m_origin[0] + c.velocity[0] * t,
                         m_origin[1] + c.velocity[1] * t - t * t * kGravity };
        int column, row;
        level->TileAt(pos, &column, &row);   // 0x0050c3e0
        const LevelTile* tile = level->TileAtCell(column, row);
        if ((*tile & 0xff) == 0) {
            // In the air: a square, unless a big one hit a hazard.
            hitCircle.SetCircle(pos, 1.0f);
            // The original tests a scene object of its own at the chunk.
            if (c.size <= 2.5f || !palette || !palette->CheckHazards(nullptr, hitCircle)) {   // 0x0048e550
                float s = c.size;
                float* v = vertices + numVertices * 2;
                v[0] = pos[0] - s;  v[1] = pos[1] - s;
                v[2] = pos[0] - s;  v[3] = pos[1] + s;
                v[4] = pos[0] + s;  v[5] = pos[1] + s;
                v[6] = pos[0] + s;  v[7] = pos[1] + s;
                v[8] = pos[0] + s;  v[9] = pos[1] - s;
                v[10] = pos[0] - s; v[11] = pos[1] - s;
                numVertices += 6;
            } else {
                c.alive = 0;
            }
            continue;
        }
        // Into a tile: it stops, and the face it came through gets blood.
        c.alive = 0;
        float centre[2] = { pos[0], pos[1] };
        float before = t - (float)g_engine->TimeStep();
        float prev[2] = { m_origin[0] + c.velocity[0] * before,
                          m_origin[1] + c.velocity[1] * before - before * before * kGravity };
        level->TileAt(pos, centre, &column, &row);   // 0x0050e0e0(pos, 1.0): the tile's centre
        int corner = SlopeCorner(tile, centre);      // 0x0048bba0
        float at[2];
        at[0] = pos[0] - kTileSize; at[1] = pos[1];
        level->TileAt(at, &column, &row);
        LevelTile left = *level->TileAtCell(column, row);
        at[0] = pos[0] + kTileSize;
        level->TileAt(at, &column, &row);
        LevelTile right = *level->TileAtCell(column, row);
        at[0] = pos[0]; at[1] = pos[1] - kTileSize;
        level->TileAt(at, &column, &row);
        LevelTile below = *level->TileAtCell(column, row);
        level->TileAt(prev, &column, &row);
        LevelTile came = *level->TileAtCell(column, row);
        // Which way it came in, by the tile it was in before (compared by
        // contents, as the original does).
        int side;
        if (came == left)
            side = 8;
        else if (came == right)
            side = 4;
        else
            side = came != below ? 2 : 1;
        // Only a face that is open (bits 6-9 of the second word).
        uint16_t word = ((const uint16_t*)tile)[1];
        if (side & (word >> 6))
            g_game->m_bloodyTiles.Mark(tile, side, centre, corner, owner->SplatClip());   // 0x0046b760 / 0x004e0f50
    }
    VertexBuffer_Unlock(m_writeBuffer);   // 0x00515f50
    m_time += (float)g_engine->TimeStep();
    // The buffer just written is drawn; the other is written next.
    VertexBuffer* written = m_writeBuffer;
    m_writeBuffer = m_drawBuffer;
    m_drawBuffer = written;
    m_stream->primitiveCount = numVertices / 3;
    m_stream->vertexCount = numVertices;
    m_stream->streams[0] = m_drawBuffer;   // 0x00516270
}

// 0x004d90a0. TODO: hidden during the race countdown (DAT_0070aca8 with
// DAT_0070acf0 < 0).
void MeatChunks::Render()
{
    if (kLifetime < m_time || g_game->m_playMode >= 2 || g_game->m_playMode == 10 || !m_stream)
        return;
    g_graphics->ClearPixelStages();   // 0x004f2af0
    g_graphics->ClearTexGens();       // 0x004f2b10
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->EditMatrix(0).SetIdentity();
    g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    static const float kMeat[4] = { 0.380392f, 0.0745098f, 0.0745098f, 1.0f };   // 0x3ec2c2c3, 0x3d989899
    g_graphics->SetPixelConstant(0, kMeat);
    g_graphics->Draw(m_stream, nullptr);   // 0x004f2390
}

} // namespace SMB_1
