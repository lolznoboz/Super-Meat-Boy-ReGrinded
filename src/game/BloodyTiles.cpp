// The blood left on the tiles (SuperMeatBoy\Src\SuperMeatBoy.cpp)
#include "BloodyTiles.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Matrix.h"

#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

static const float kPi = 3.14159274f;       // 0x40490fdb
static const float kHalfPi = 1.57079637f;   // 0x3fc90fdb
static const float kQuarterPi = 0.785398185f;   // 0x3f490fdb

// 0x0046b6f0
BloodyTiles::~BloodyTiles()
{
    free(m_records);
    free(m_cells);
}

// 0x0046bea0. The original holds the lock DAT_0070a280 meanwhile.
void BloodyTiles::Setup()
{
    TileLevel* level = g_game->m_level;
    int numCells = (int)level->Width() * (int)level->Height();
    uint32_t size = (uint32_t)numCells * 4;
    if (!m_records) {
        m_cellsSize = size;
        m_cells = (int32_t*)malloc(size);
    } else if (m_cellsSize < size) {
        m_cells = (int32_t*)realloc(m_cells, size);
        m_cellsSize = size;
    }
    int numRecords = 0;
    const LevelTile* tiles = level->TileAtCell(0, 0, 0);   // 0x0050c370
    for (int i = 0; i < numCells; ++i) {
        if ((tiles[i] & 0xff) == 0)
            m_cells[i] = -1;
        else
            m_cells[i] = numRecords++;
    }
    if (m_numRecords < numRecords) {
        m_records = (BloodyTile*)realloc(m_records, numRecords * sizeof(BloodyTile));
        m_numRecords = numRecords;
    }
    memset(m_records, 0, m_numRecords * sizeof(BloodyTile));
}

// 0x0046bb00
int BloodyTiles::SetSide(const LevelTile* tile, const float* centre, int side, int* record, int corner)
{
    (void)tile;
    int column, row;
    int cell = g_game->m_level->TileAt(centre, &column, &row);   // 0x0050c560
    *record = m_cells[cell];
    // No record: a block that wasn't there when the level began, one of Steve's.
    // The original looks at `cell` here and writes in front of its records.
    if (*record == -1)
        return 0;
    uint32_t bits = 0;
    if (side == 4)
        bits = 1;
    else if (side == 8)
        bits = 2;
    else if (side == 1)
        bits = 4;
    else if (side == 2)
        bits = 8;
    // A slope's touched faces block the others of its corner.
    if (corner == 2) {
        if (side == 1 || side == 4)
            bits |= 5;
    } else if (corner == 3) {
        if (side == 1 || side == 8)
            bits |= 6;
    } else if (corner == 0) {
        if (side == 2 || side == 4)
            bits |= 9;
    } else if (corner == 1) {
        if (side == 2 || side == 8)
            bits |= 10;
    }
    BloodyTile& r = m_records[*record];
    if (bits & r.flags)
        return 1;
    r.flags |= bits;
    return 0;
}

// 0x0046b760
void BloodyTiles::Mark(const LevelTile* tile, int side, const float* centre, int slope,
                       FlashLibraryInstance* clip)
{
    SMBPalette* palette = SMBPalette_Current();
    int conveyorTile = palette ? palette->ConveyorTile() : -1;   // +0x2eb4
    int number = *tile & 0xff;
    if (palette && palette->IsSpecialTile(number))   // 0x0048cee0
        return;
    if (number == 0)
        return;
    uint16_t word = TileWord(tile, 1);
    if ((word & 0xc) == 0xc)   // a small slope
        return;
    if (number == conveyorTile)   // no blood on the belts
        return;
    int record = 0;
    int corner = SlopeCorner(tile, centre);   // 0x0048bba0
    if (SetSide(tile, centre, side, &record, corner) != 0 || record == -1)
        return;

    // The splat sits on the side's edge, turned to face out of it.
    float offset[2] = { 0.0f, kTileSize * 0.5f };
    float scale = 1.2f;   // 0x0067fdcc
    float rotation = 0.0f;
    uint16_t shape = (word >> 2) & 3;
    if (slope == 5 && shape != TILESHAPE_SLOPE) {
        // A half tile (or a full one while standing on a half tile).
        if (side == 4)
            rotation = -kHalfPi;
        else if (side == 8)
            rotation = kHalfPi;
        else if (side == 1)
            rotation = kPi;
        if (shape == TILESHAPE_HALF) {
            // A half tile: its long faces at its edge (or its middle); its
            // ends half size, a quarter tile off centre.
            int half = HalfTileSide(tile, centre);   // 0x0048b650
            // The sides facing out of the half / into it / its two ends.
            int out = 0, in = 0, endPlus = 0, endMinus = 0;
            if (half == 1)      { out = 1; in = 2; endPlus = 4; endMinus = 8; }
            else if (half == 0) { out = 2; in = 1; endPlus = 8; endMinus = 4; }
            else if (half == 3) { out = 4; in = 8; endPlus = 2; endMinus = 1; }
            else if (half == 2) { out = 8; in = 4; endPlus = 1; endMinus = 2; }
            if (out != 0) {
                if (side == out) {
                    offset[1] = kTileSize * 0.5f;
                } else if (side == in) {
                    offset[1] = 0.0f;
                } else if (side == endPlus) {
                    offset[0] = kTileSize * 0.25f;
                    scale = 0.5f;
                } else if (side == endMinus) {
                    offset[0] = kTileSize * -0.25f;
                    scale = 0.5f;
                }
            }
        }
    } else if ((corner == 0 && (side == 2 || side == 4)) ||
               (corner == 3 && (side == 1 || side == 8))) {
        // A slope's long face, down to the right.
        offset[1] = 0.0f;
        rotation = -kQuarterPi;
        scale = 1.5f;   // 0x0067fdd0
    } else if ((corner == 1 && (side == 2 || side == 8)) ||
               (corner == 2 && (side == 1 || side == 4))) {
        offset[1] = 0.0f;
        rotation = kQuarterPi;
        scale = 1.5f;
    } else if (side == 4) {
        rotation = -kHalfPi;
    } else if (side == 8) {
        rotation = kHalfPi;
    } else if (side == 1) {
        rotation = kPi;
    }
    int index = 0;
    switch (side) {
    case 1: index = 2; break;
    case 2: index = 3; break;
    case 4: index = 0; break;
    case 8: index = 1; break;
    }
    Matrix44 turn;
    turn.SetScaleRotateTranslate(nullptr, &rotation, nullptr);   // 0x00452280
    turn.Transform2(offset, offset, true);                       // 0x00452520
    BloodSplat& splat = m_records[record].sides[index];
    splat.clip = clip;
    splat.position[0] = centre[0] + offset[0];   // 0x00455390
    splat.position[1] = centre[1] + offset[1];
    splat.rotation = rotation;
    splat.time = 0.0f;
    splat.scale = scale;
}

// 0x0046bbf0
void BloodyTiles::Render()
{
    if (g_game->m_state == 2)
        return;
    TileLevel* level = g_game->m_level;
    if (!level || !m_cells)
        return;
    // The tiles under the screen.
    Camera& camera = GameCamera();
    float ndc[2] = { -1.0f, -1.0f };
    float world[4] = {};
    int firstColumn, lastRow, lastColumn, firstRow;
    camera.ScreenToWorld(world, ndc, 0.0f);   // 0x005046c0
    level->TileAt(world, &firstColumn, &lastRow);
    ndc[0] = 1.0f;
    ndc[1] = 1.0f;
    camera.ScreenToWorld(world, ndc, 0.0f);
    level->TileAt(world, &lastColumn, &firstRow);
    int width = level->Width();
    for (int column = (uint16_t)firstColumn; column <= (uint16_t)lastColumn; ++column) {
        for (int row = (uint16_t)firstRow; row <= (uint16_t)lastRow; ++row) {
            int record = m_cells[width * row + column];
            if (record == -1)
                continue;
            BloodyTile& r = m_records[record];
            if (r.flags == 0)
                continue;
            for (BloodSplat& splat : r.sides) {
                FlashLibraryInstance* clip = splat.clip;
                if (!clip)
                    continue;
                clip->m_position[0] = splat.position[0];
                clip->m_position[1] = splat.position[1];
                clip->m_time = splat.time;
                clip->m_skew[0] = splat.rotation;
                clip->m_skew[1] = splat.rotation;
                clip->m_scale[0] = splat.scale;
                clip->Render();
                // Played once: it stays on its last frame.
                float length = ClipLength(clip->m_library->Entry(clip->m_entry));   // 0x005016b0 / 0x005013e0
                float time = (float)g_engine->TimeStep() + splat.time;
                splat.time = time < length ? time : length;
            }
        }
    }
}

} // namespace SMB_1
