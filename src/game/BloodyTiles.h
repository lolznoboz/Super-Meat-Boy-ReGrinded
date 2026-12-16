// The blood Meat Boy leaves on the tiles he touches (vtable 0x0067fdc4,
// SuperMeatBoy\Src\SuperMeatBoy.cpp). It sits at +0x2c in the game object
// and draws in level layer 0, before that layer's other objects.
#pragma once

#include "engine/LevelBase.h"
#include "engine/RenderLayer.h"

#include <stdint.h>

namespace SMB_1 {

class FlashLibraryInstance;

// One side's splat (0x18 bytes).
struct BloodSplat
{
    FlashLibraryInstance* clip = nullptr;   // +0x00 the character's "splat"
    float position[2] = {};                 // +0x04
    float scale = 0.0f;                     // +0x0c
    float rotation = 0.0f;                  // +0x10 radians
    float time = 0.0f;                      // +0x14 seconds into the clip
};

// A tile's blood (100 bytes): its four sides and which are bloody.
struct BloodyTile
{
    // 0 the right side (touched moving left, side 4), 1 the left (8),
    // 2 the bottom (1), 3 the top (2).
    BloodSplat sides[4];
    // +0x60 1 / 2 / 4 / 8: sides 4 / 8 / 1 / 2 are bloody; a slope's
    // touched side also blocks its other faces.
    uint32_t flags = 0;
};

class BloodyTiles : public RenderLayerObject
{
public:
    // 0x0046b6b0
    BloodyTiles() {}
    // 0x0046b6f0
    ~BloodyTiles() override;

    // 0x0046bbf0: the splats in view; each clip plays once.
    void Render() override;

    // 0x0046bea0: no blood; a record for each tile of the level's layer 0
    // that is not empty.
    void Setup();

    // 0x0046b760: blood on side `side` (1 the bottom, 2 the top, 4 the
    // right, 8 the left: the direction the character touched it moving) of
    // `tile`, centred at `centre`. `slope` is the character's slope field;
    // 5 is a half tile's.
    void Mark(const LevelTile* tile, int side, const float* centre, int slope,
              FlashLibraryInstance* clip);

private:
    // 0x0046bb00: sets the side's bit in the tile's record; 1 when it was
    // already bloody. `record` gets the record index (-1: none).
    int SetSide(const LevelTile* tile, const float* centre, int side, int* record, int corner);

    int32_t*    m_cells = nullptr;     // +0x10 a record index per tile (-1: none)
    BloodyTile* m_records = nullptr;   // +0x14
    int         m_numRecords = 0;      // +0x18
    uint32_t    m_cellsSize = 0;       // +0x1c bytes
};

} // namespace SMB_1
