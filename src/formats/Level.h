// .smbl level file (Levels/*.smbl).
//
// Engine part reverse-engineered from the Xbox 360 loader
// Function_82215688 in default.xex.c (Tommunism engine "TL01"/"TL02").
// The SMB-specific trailer is read by a callback the game registers
// (DAT_827617cc = LAB_8211df10, not decompiled in the export). Our decode
// of it comes from the data alone; see docs/FORMATS.md.
#pragma once

#include "../core/Types.h"
#include <string>
#include <vector>

namespace smb {

class ByteReader;

// One record per object layer, read before the tile data. In the 360
// runtime they sit right before the matching layer container
// (e.g. +0x39f*4 just before the +0x3a8*4 layer).
struct LevelLayerParams
{
    f32 color[4];   // RGBA
    f32 value;      // usually 0; 0.45 seen on some layers
};

struct LevelObject
{
    u32 layer;          // 0..7, index into the 8 object lists
    f32 pos[3];         // runtime +0x14
    f32 scale[2];       // runtime +0x24
    u32 u2C;            // runtime +0x2c
    u16 id10;           // runtime +0x10 (looks like an asset hash/id)
    // TL01/TL02 only (older files have defaults):
    u32 u34;            // runtime +0x34 (1.0f as bits in most files)
    u32 u38;            // runtime +0x38
    f32 f3C[2];         // runtime +0x3c
    f32 f44[2];         // runtime +0x44
};

struct LevelLight
{
    f32 pos[3];
    f32 color[3];
    f32 unk0;
    f32 radius;
    f32 unk1;
    u32 flags;
};

struct Level
{
    // header
    u32 magic;          // SMB_FOURCC_LE('1','0','L','T') / ('2','0','L','T'), 0 if absent
    u32 version;        // game data version passed to the SMB callback (4..7)
    u8  flag;
    std::string palette;   // e.g. "forest.lp" (char[256] in file)
    u32 hdrA, hdrB;
    u16 width, height;  // in tiles

    LevelLayerParams layerParams[8];

    // 3 tile layers, width*height each. Low 22 bits = tile value.
    std::vector<u32> tiles[3];

    std::vector<LevelObject> objects;

    f32 boundsMin[2];   // runtime +0x9c7
    f32 boundsMax[2];   // runtime +0x9c9

    // ---- SMB trailer (game callback) ----
    std::vector<u8> smbData;     // raw bytes, always kept for re-saving
    bool  smbDecoded;            // true when the fields below are valid
    std::vector<LevelLight> lights;
    u8    smbFlag;
    f32   startPos[3];           // Meat Boy spawn (x, y, z)
    bool  hasTendFooter;         // TL02 files end with "TEND"

    Level();
    u32 tile(int layer, int x, int y) const { return tiles[layer][(size_t)y * width + x]; }
};

// Returns false with a message on failure.
bool loadLevel(const std::vector<u8>& data, Level& out, std::string* error = NULL);

} // namespace smb
