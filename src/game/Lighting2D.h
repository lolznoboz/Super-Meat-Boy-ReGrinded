// The level lights (SuperMeatBoy\Src\Lighting2D.cpp): up to ten lights,
// each drawn as a soft circle (or cone) into a render target, with the
// tiles' shadows masked out through the depth buffer. The light layer then
// adds the target over the level.
#pragma once

#include "engine/Texture.h"
#include "engine/VertexBuffer.h"
#include <stdint.h>

namespace SMB_1 {

class TileLevel;

enum LightType
{
    LIGHT_OFF = 0,
    LIGHT_POINT = 1,
    LIGHT_CONE = 2,           // the cone mesh, turned by the rotation
    LIGHT_POINT_MOVING = 3,   // shadows rebuilt by UpdateMovingShadows
    LIGHT_CONE_MOVING = 4,
};

// One light (0x34 bytes). The first eleven fields are what AddLight copies.
struct Light2D
{
    float         position[4] = {};   // +0x00
    float         colour[4] = {};     // +0x10
    float         radius = 1.0f;      // +0x20
    float         rotation = 0.0f;    // +0x24 radians; creeps while the light is on
    int           type = LIGHT_OFF;   // +0x28 LightType
    VertexStream* shadows = nullptr;  // +0x2c the shadow triangles
    int           dirty = 1;          // +0x30 the shadows must be rebuilt
#if defined(SMB_SMALL_SHADOWS)
    float         shadowReach = 0.0f; // how far from the light they were made
#endif
};

// 0x220 bytes, at the game object's +0x360.
class Lighting2D
{
public:
    enum { MAX_LIGHTS = 10 };

    // 0x0046c110
    Lighting2D();
    // 0x0046c280
    ~Lighting2D();

    // 0x0046c380: copies `desc` into the first free slot; NULL when all
    // ten are used.
    Light2D* AddLight(const Light2D& desc);
    // 0x0046cae0: turns the light off and forgets the caller's pointer.
    static void RemoveLight(Light2D** light);
    // 0x0046cb00: every light off, its shadow stream released.
    void ClearLights();
    // 0x0046f0e0: every light off (the streams are kept for reuse).
    void Reset();
    // 0x0046f080: every light's shadows are rebuilt before the next draw
    // (a new level, a tile taken out).
    void MarkDirty();
    // 0x0046f040
    Light2D& Light(int index);
    // 0x0046f1a0: the lights that are on.
    int Count() const;

    // 0x0046cd90: the level the shadows come from; the shadow buffers
    // grow to hold its tiles.
    void SetLevel(TileLevel* level);
    // 0x0046cdf0: the lights and their shadows into the light target.
    void Render();
    // 0x0046efa0: the moving lights' shadows, rebuilt in full.
    void UpdateMovingShadows();

    Texture* Target() const { return m_target; }

private:
    // 0x0046c4c0 / 0x0046cbd0: the device resources (the original
    // registers them as device reset / release callbacks).
    void CreateResources();
    void ReleaseResources();
    VertexStream* CreateShadowStream();
    // 0x0046d210: the shadow triangles of `light` from every tile of tile
    // layer 0 that blocks light, into `out` (x, y and an unused colour per
    // vertex). Returns the vertex count.
    int BuildShadows(const Light2D& light, float* out);
    void FillShadows(Light2D& light);

    Light2D       m_lights[MAX_LIGHTS];   // +0x000
    Texture*      m_target = nullptr;     // +0x208 window size (half below high detail)
    TileLevel*    m_level = nullptr;      // +0x20c
    uint32_t      m_bufferSize = 0;       // +0x210 bytes of shadow per light
    VertexStream* m_circle = nullptr;     // +0x214 a 40-sided fan, white in the middle
    VertexStream* m_cone = nullptr;       // +0x218 one triangle
    void*         m_camera = nullptr;     // +0x21c the game camera (set with the level)
};

// DAT_006f66f8: the lights are drawn (off at low detail).
extern int g_lightsOn;

} // namespace SMB_1
