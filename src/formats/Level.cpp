#include "Level.h"
#include "../core/ByteReader.h"
#include <string.h>
#include <stdio.h>

namespace smb {

static const u32 kTL01 = SMB_FOURCC_LE('1', '0', 'L', 'T');   // 0x544C3031
static const u32 kTL02 = SMB_FOURCC_LE('2', '0', 'L', 'T');   // 0x544C3032
static const u32 kTEND = SMB_FOURCC_LE('T', 'E', 'N', 'D');

Level::Level()
    : magic(0), version(0), flag(0), hdrA(0), hdrB(0), width(0), height(0),
      smbDecoded(false), smbFlag(0), hasTendFooter(false)
{
    memset(layerParams, 0, sizeof(layerParams));
    boundsMin[0] = boundsMin[1] = boundsMax[0] = boundsMax[1] = 0.0f;
    startPos[0] = startPos[1] = startPos[2] = 0.0f;
}

static bool fail(std::string* err, const char* msg)
{
    if (err) *err = msg;
    return false;
}

// Decodes the parts of the SMB trailer we understand: the light list, a
// flag byte, and the spawn position. The rest stays in smbData.
static void decodeSmbTrailer(Level& lv)
{
    ByteReader r(lv.smbData);
    u8 numLights = r.u8_();
    for (u32 i = 0; i < numLights; ++i) {
        LevelLight L;
        r.f32Array(L.pos, 3);
        r.f32Array(L.color, 3);
        L.unk0 = r.f32_();
        L.radius = r.f32_();
        L.unk1 = r.f32_();
        L.flags = r.u32_();
        lv.lights.push_back(L);
    }
    lv.smbFlag = r.u8_();
    r.f32Array(lv.startPos, 3);
    lv.smbDecoded = r.ok();
    if (!lv.smbDecoded) {
        lv.lights.clear();
        lv.startPos[0] = lv.startPos[1] = lv.startPos[2] = 0.0f;
    }
}

bool loadLevel(const std::vector<u8>& data, Level& lv, std::string* error)
{
    lv = Level();
    ByteReader r(data);

    u32 first = r.u32_();
    if (first == kTL01 || first == kTL02) {
        lv.magic = first;
        lv.version = r.u32_();
    } else {
        lv.magic = 0;          // pre-TL01 file: first dword is the version
        lv.version = first;
    }

    lv.flag = r.u8_();
    lv.palette = r.fixedStr(256);
    lv.hdrA = r.u32_();
    lv.hdrB = r.u32_();
    lv.width = r.u16_();
    lv.height = r.u16_();
    if (!r.ok()) return fail(error, "truncated header");
    if (lv.width == 0 || lv.height == 0 || lv.width > 4096 || lv.height > 4096)
        return fail(error, "bad level dimensions");

    for (int i = 0; i < 8; ++i) {
        r.f32Array(lv.layerParams[i].color, 4);
        lv.layerParams[i].value = r.f32_();
    }

    // Tile layers: run-length encoded, 3 run counts up front.
    // Each run is a u32: top 10 bits = run length, low 22 bits = value.
    const size_t cells = (size_t)lv.width * lv.height;
    u32 runCounts[3];
    r.u32Array(runCounts, 3);
    for (int L = 0; L < 3; ++L) {
        lv.tiles[L].assign(cells, 0);
        size_t at = 0;
        for (u32 i = 0; i < runCounts[L]; ++i) {
            u32 v = r.u32_();
            u32 len = v >> 22;
            u32 value = v & 0x3FFFFF;
            if (at + len > cells) return fail(error, "tile run overflows layer");
            for (u32 k = 0; k < len; ++k) lv.tiles[L][at++] = value;
        }
        if (!r.ok()) return fail(error, "truncated tile data");
        if (at != cells) return fail(error, "tile runs do not fill the layer");
    }

    // Objects: 8 lists.
    u32 objCounts[8];
    r.u32Array(objCounts, 8);
    const bool extended = lv.magic != 0;
    for (u32 layer = 0; layer < 8; ++layer) {
        if (objCounts[layer] > 100000) return fail(error, "bad object count");
        for (u32 i = 0; i < objCounts[layer]; ++i) {
            LevelObject o;
            memset(&o, 0, sizeof(o));
            o.layer = layer;
            r.f32Array(o.pos, 3);
            r.f32Array(o.scale, 2);
            o.u2C = r.u32_();
            o.id10 = r.u16_();
            if (extended) {
                o.u34 = r.u32_();
                o.u38 = r.u32_();
                r.f32Array(o.f3C, 2);
                r.f32Array(o.f44, 2);
            }
            lv.objects.push_back(o);
        }
        if (!r.ok()) return fail(error, "truncated object data");
    }

    r.f32Array(lv.boundsMin, 2);
    r.f32Array(lv.boundsMax, 2);
    if (!r.ok()) return fail(error, "truncated bounds");

    // Remainder: SMB trailer (+ optional "TEND" footer on TL02 files).
    size_t end = data.size();
    if (end >= 4 && end - 4 >= r.pos()) {
        u32 tail;
        memcpy(&tail, &data[end - 4], 4);
        if (fromLE32(tail) == kTEND) {
            lv.hasTendFooter = true;
            end -= 4;
        }
    }
    lv.smbData.assign(data.begin() + r.pos(), data.begin() + end);
    if (lv.version >= 4) decodeSmbTrailer(lv);
    return true;
}

} // namespace smb
