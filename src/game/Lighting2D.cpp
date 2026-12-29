// The level lights (SuperMeatBoy\Src\Lighting2D.cpp).
//
// Each light is drawn into the light target in two passes over the depth
// buffer, with no stencil:
//   1. colour writes off: a huge quad far away (z 9000) sets the depth
//      everywhere, then the light's shadow triangles (z 0) are written over
//      it;
//   2. the light's circle or cone (z 0) is added with a "less" depth test,
//      so it only lands where no shadow was written.
// The shadows are the tile edges that face away from the light, pulled
// 1000 times their distance away from it, plus the tiles themselves.
#include "Lighting2D.h"
#include "SMBPalette.h"
#include "engine/Camera.h"
#include "engine/D3DGraphics.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/LevelBase.h"
#include "engine/Log.h"
#include "engine/Matrix.h"
#include "engine/Texture.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"

#include "platform/PlatformGraphics.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <memory>

namespace SMB_1 {

int g_lightsOn = 1;   // DAT_006f66f8

// DAT_0070a2c4: the light target's clear colour, and the colour at the
// rim of a light (never set: black).
static const Color kAmbient = { 0.0f, 0.0f, 0.0f, 0.0f };
// DAT_006f689c: the colour at the middle of a light.
static const float kLightMiddle[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

static const uint32_t kShadowStride = 12;          // float2 position, D3DCOLOR (unused)
#if defined(SMB_SMALL_SHADOWS)
static const uint32_t kShadowBufferStart = 0x4000;
#else
static const uint32_t kShadowBufferStart = 0x1c200;
#endif
static const uint32_t kShadowBytesPerTile = 0x120;  // room for 24 vertices

// A colour as the vertex format's D3DCOLOR (each channel * 255, truncated).
static uint32_t PackColour(const float* c)
{
    uint32_t r = (uint32_t)(int)(c[0] * 255.0f), g = (uint32_t)(int)(c[1] * 255.0f);
    uint32_t b = (uint32_t)(int)(c[2] * 255.0f), a = (uint32_t)(int)(c[3] * 255.0f);
    return (a & 0xff) << 24 | (r & 0xff) << 16 | (g & 0xff) << 8 | (b & 0xff);
}

static VertexBuffer* CreateDynamicBuffer(uint32_t size)
{
    VertexBufferDesc desc = {};
    desc.size = size;
    desc.stride = kShadowStride;
    desc.usage = 5;
    desc.frequency = 1;
    return VertexBuffer_Create(desc);   // 0x00515d70
}

// Half the window's size below high detail. A PS4 Pro's 2160p has them at half,
// too: the lights are soft, and there are 30 MB less to find for each game.
static bool SmallTarget()
{
#if defined(SMB_CONSOLE)
    if (g_window->Width() > 1920)
        return true;
#endif
    return g_detailLevel != DETAIL_HIGH;
}

// Writes one vertex (x, y and a zero colour) and moves `count` on.
static void EmitVertex(float* out, int& count, float x, float y)
{
    float* v = out + count * 3;
    v[0] = x;
    v[1] = y;
    v[2] = 0.0f;
    ++count;
}

static void FreeStream(VertexStream*& stream)
{
    if (!stream)
        return;
    delete stream->streams[0];
    delete stream;   // 0x00508e30
    stream = nullptr;
}

// 0x0046c110
Lighting2D::Lighting2D()
{
    CreateResources();
}

// 0x0046c280
Lighting2D::~Lighting2D()
{
    ReleaseResources();
}

VertexStream* Lighting2D::CreateShadowStream()
{
    VertexBuffer* buffer = CreateDynamicBuffer(kShadowBufferStart);
    return VertexStream_Create(1, 0, 0, PRIM_TRIANGLELIST, &buffer, g_declPos2Color);   // 0x00515fb0
}

// 0x0046c380
Light2D* Lighting2D::AddLight(const Light2D& desc)
{
    for (Light2D& light : m_lights) {
        if (light.type != LIGHT_OFF)
            continue;
        for (int i = 0; i < 4; ++i) {
            light.position[i] = desc.position[i];
            light.colour[i] = desc.colour[i];
        }
        light.radius = desc.radius;
        light.rotation = desc.rotation;
        light.type = desc.type;
        if (!light.shadows)
            light.shadows = CreateShadowStream();
        return &light;
    }
    return nullptr;
}

// 0x0046c4c0
void Lighting2D::CreateResources()
{
    // The circle: a fan of 40 triangles around a white middle, its rim
    // black and a little uneven (each rim point 0.8 to 1.2 out).
    {
        VertexBuffer* buffer = CreateDynamicBuffer(42 * kShadowStride);
        uint8_t* data = (uint8_t*)VertexBuffer_Lock(buffer);   // 0x00515e60
        memset(data, 0, 42 * kShadowStride);
        float* v = (float*)data;
        uint32_t middle = PackColour(kLightMiddle), rim = PackColour(&kAmbient.r);
        v[0] = 0.0f;
        v[1] = 0.0f;
        memcpy(&v[2], &middle, 4);
        // 0x3e24f951: 2 pi / 39, so the 40th rim point lands back on the
        // first and the fan closes.
        const float step = 0.16110732f;
        Matrix44 turn;
        turn.SetScaleRotateTranslate(nullptr, &step, nullptr);   // 0x00452280
        float point[2] = { 0.0f, 1.0f };
        for (int i = 1; i <= 40; ++i) {
            turn.Transform2(point, point, true);   // 0x00452520
            float scale = 1.0f - (float)RandomInt(-10, 10) / 50.0f;   // 0x00452f00
            float* p = v + i * 3;
            p[0] = point[0] * scale;
            p[1] = point[1] * scale;
            memcpy(&p[2], &rim, 4);
        }
        VertexBuffer_Unlock(buffer);   // 0x00515f50
        m_circle = VertexStream_Create(1, 40, 42, PRIM_TRIANGLEFAN, &buffer, g_declPos2Color);
    }
    // The cone: one triangle from a white tip at the light down to (+-1, -2).
    {
        VertexBuffer* buffer = CreateDynamicBuffer(3 * kShadowStride);
        float* v = (float*)VertexBuffer_Lock(buffer);
        uint32_t middle = PackColour(kLightMiddle), rim = PackColour(&kAmbient.r);
        const float points[3][2] = { { 0.0f, 0.0f }, { 1.0f, -2.0f }, { -1.0f, -2.0f } };
        for (int i = 0; i < 3; ++i) {
            v[i * 3 + 0] = points[i][0];
            v[i * 3 + 1] = points[i][1];
            memcpy(&v[i * 3 + 2], i == 0 ? &middle : &rim, 4);
        }
        VertexBuffer_Unlock(buffer);
        m_cone = VertexStream_Create(1, 1, 3, PRIM_TRIANGLELIST, &buffer, g_declPos2Color);
    }
    // The light target: the window's size, or half of it below high detail.
    TextureDesc desc;
    desc.width = g_window->Width();
    desc.height = g_window->Height();
    if (SmallTarget()) {
        desc.width >>= 1;
        desc.height >>= 1;
    }
    desc.format = 1;
    desc.flags = TEX_RENDER_TARGET;
    desc.levels = 1;
    m_target = Texture_Create(desc);   // 0x005167e0
    // The lights that are on get their shadow streams back.
    for (Light2D& light : m_lights)
        if (light.type != LIGHT_OFF && !light.shadows)
            light.shadows = CreateShadowStream();
}

// 0x0046cbd0
void Lighting2D::ReleaseResources()
{
    for (Light2D& light : m_lights)
        FreeStream(light.shadows);
    delete m_target;
    m_target = nullptr;
    FreeStream(m_circle);
    FreeStream(m_cone);
}

// 0x0046cae0
void Lighting2D::RemoveLight(Light2D** light)
{
    if (*light) {
        (*light)->type = LIGHT_OFF;
        *light = nullptr;
    }
}

// 0x0046cb00
void Lighting2D::ClearLights()
{
    for (Light2D& light : m_lights) {
        FreeStream(light.shadows);
        light.type = LIGHT_OFF;
        light.dirty = 1;
    }
}

// 0x0046f0e0
void Lighting2D::Reset()
{
    for (Light2D& light : m_lights) {
        light.type = LIGHT_OFF;
        light.dirty = 1;
    }
}

// 0x0046f080
void Lighting2D::MarkDirty()
{
    for (Light2D& light : m_lights)
        light.dirty = 1;
}

// 0x0046f040
Light2D& Lighting2D::Light(int index)
{
    if (index > 9)
        FatalError("iIndex < iMaxLights && \"Invalid light index\"");
    return m_lights[index];
}

// 0x0046f1a0
int Lighting2D::Count() const
{
    int count = 0;
    for (const Light2D& light : m_lights)
        if (light.type != LIGHT_OFF)
            ++count;
    return count;
}

// 0x0046cd90
void Lighting2D::SetLevel(TileLevel* level)
{
    m_level = level;
    if (!level)
        return;
    m_bufferSize = (uint32_t)level->m_width * level->m_height * kShadowBytesPerTile;
#if !defined(SMB_SMALL_SHADOWS)
    for (Light2D& light : m_lights)
        if (light.shadows && light.shadows->streams[0]->size < m_bufferSize)
            VertexBuffer_Resize(light.shadows->streams[0], m_bufferSize);   // 0x00515ea0
#endif
}

#if defined(SMB_LIGHT_AREAS) || defined(SMB_SMALL_SHADOWS)
// How far from its position a light can shine: the circle's rim is up to 1.2
// out, the cone's corners sqrt(5).
static float LightReach(const Light2D& light)
{
    const bool cone = light.type == LIGHT_CONE || light.type == LIGHT_CONE_MOVING;
    return fabsf(light.radius) * (cone ? 2.25f : 1.25f);
}
#endif

// Makes the light's shadows.
void Lighting2D::FillShadows(Light2D& light)
{
    VertexBuffer* buffer = light.shadows->streams[0];
#if defined(SMB_SMALL_SHADOWS)
    // The original has room for every tile's shadow for each light, up to 6 MB
    // each. That much is made room for once, and each light gets what it needs.
    light.shadowReach = LightReach(light);
    static std::unique_ptr<float[]> s_room;
    static uint32_t s_size = 0;
    if (!s_room || s_size < m_bufferSize) {
        s_size = m_bufferSize;
        s_room.reset();
        s_room.reset(new float[s_size / sizeof(float) * 5 / 4]);   // a tile alone has 30 vertices
    }
    const int count = BuildShadows(light, s_room.get());
    const uint32_t bytes = (uint32_t)count * kShadowStride;
    if (buffer->size < bytes)
        VertexBuffer_Resize(buffer, (bytes + 0x3fff) & ~0x3fffu);
    if (float* out = (float*)VertexBuffer_Lock(buffer))
        memcpy(out, s_room.get(), bytes);
#else
    float* out = (float*)VertexBuffer_Lock(buffer);
    const int count = out ? BuildShadows(light, out) : 0;
#endif
    VertexBuffer_Unlock(buffer);
    light.shadows->vertexCount = count;
    light.shadows->primitiveCount = count / 3;
}

#if defined(SMB_LIGHT_AREAS)
// The part of the target, of width x height, the light can reach; false if
// none. The original sets the depth of the whole target for every light,
// but only what is under the light's own shape is ever looked at.
static bool LightArea(const Light2D& light, uint32_t width, uint32_t height, Platform::GfxArea* area)
{
    const float reach = LightReach(light);
    Matrix44 m;
    Matrix44::Multiply(m, GameCamera().m_view, GameCamera().m_projection);
    float low[2] = { 1.0f, 1.0f }, high[2] = { -1.0f, -1.0f };
    for (int corner = 0; corner < 4; ++corner) {
        const float x = light.position[0] + (corner & 1 ? reach : -reach);
        const float y = light.position[1] + (corner & 2 ? reach : -reach);
        const float w = m.m[12] * x + m.m[13] * y + m.m[15];
        if (!(w > 0.0f)) {   // it goes behind the camera
            *area = Platform::GfxArea{ 0, 0, width, height };
            return true;
        }
        for (int i = 0; i < 2; ++i) {
            const float at = (m.m[i * 4] * x + m.m[i * 4 + 1] * y + m.m[i * 4 + 3]) / w;
            low[i] = std::min(low[i], at);
            high[i] = std::max(high[i], at);
        }
    }
    // In pixels, y down, with some room for rounding.
    const float left = (low[0] + 1.0f) * 0.5f * (float)width - 2.0f, right = (high[0] + 1.0f) * 0.5f * (float)width + 2.0f;
    const float top = (1.0f - high[1]) * 0.5f * (float)height - 2.0f, bottom = (1.0f - low[1]) * 0.5f * (float)height + 2.0f;
    const uint32_t x0 = left > 0.0f ? (uint32_t)std::min(left, (float)width) : 0;
    const uint32_t x1 = right > 0.0f ? (uint32_t)std::min(right + 1.0f, (float)width) : 0;
    const uint32_t y0 = top > 0.0f ? (uint32_t)std::min(top, (float)height) : 0;
    const uint32_t y1 = bottom > 0.0f ? (uint32_t)std::min(bottom + 1.0f, (float)height) : 0;
    if (x0 >= x1 || y0 >= y1)
        return false;
    *area = Platform::GfxArea{ x0, y0, x1 - x0, y1 - y0 };
    return true;
}
#endif

// 0x0046cdf0
void Lighting2D::Render()
{
    // The original re-creates the target when the device is reset; here
    // the device survives a reset, so the target follows the window.
    uint32_t width = g_window->Width(), height = g_window->Height();
    if (SmallTarget()) {
        width >>= 1;
        height >>= 1;
    }
    if (m_target && (m_target->m_width != width || m_target->m_height != height)) {
        delete m_target;
        TextureDesc desc;
        desc.width = width;
        desc.height = height;
        desc.format = 1;
        desc.flags = TEX_RENDER_TARGET;
        desc.levels = 1;
        m_target = Texture_Create(desc);
    }
    if (!m_target)
        return;

    Graphics* g = g_graphics;
    g->SetRenderTarget(m_target);   // 0x004f22a0
    g->Clear(kAmbient, 1);
    GameCamera().Apply(1);   // 0x00504750
    SetLevel(m_level);
    static const float kZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (Light2D& light : m_lights) {
        if (light.type == LIGHT_OFF)
            continue;
#if defined(SMB_LIGHT_AREAS)
        Platform::GfxArea area;
        const bool seen = LightArea(light, width, height, &area);
        if (!seen && light.dirty == 0) {   // else its shadows get made below
            if (g_engine->Ticked())
                light.rotation += 0.001f;
            continue;
        }
        if (!seen)
            area = Platform::GfxArea{ 0, 0, 1, 1 };
        Platform::Gfx_SetScissor(&area);
#endif
#if defined(SMB_SMALL_SHADOWS)
        if (light.shadowReach < LightReach(light))   // the editor made it larger
            light.dirty = 1;
#endif
        // Depth only: far away everywhere, then near where the shadows are.
        g->SetRenderState(RS_COLORWRITEENABLE, 0);
        g->SetRenderState(RS_ZWRITEENABLE, 1);
        g->SetRenderState(RS_ZFUNC, 7);   // always
        g->SetRenderState(RS_CULLMODE, 0);
        g->SetRenderState(RS_ALPHABLENDENABLE, 0);
        g->ClearPixelStages();
        g->ClearTexGens();
        g->SetRenderState(RS_SRCBLEND, 0);
        g->SetRenderState(RS_DESTBLEND, 0);
        g->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
        g->SetPixelConstant(0, kZero);
        const float farScale[3] = { 10000.0f, 10000.0f, 1.0f };
        const float farPosition[3] = { 0.0f, 0.0f, 9000.0f };
        g->EditMatrix(0).SetScaleQuatTranslate(farScale, nullptr, farPosition);   // 0x00451b50
        g->Draw(g_fullscreenQuad, nullptr);
        g->EditMatrix(0).SetIdentity();
        if (light.type != LIGHT_POINT_MOVING && light.type != LIGHT_CONE_MOVING && light.dirty == 1) {
            FillShadows(light);
            light.dirty = 0;
        }
        if (light.shadows->primitiveCount)
            g->Draw(light.shadows, nullptr);

        // The light itself, added where the depth test finds no shadow.
        g->SetRenderState(RS_ZWRITEENABLE, 1);
        g->ClearPixelStages();
        g->ClearTexGens();
        g->SetRenderState(RS_ZFUNC, 7);
        g->SetPixelStage(SRC_VERTEXCOLOR, 0, SRC_CONSTANT1, 0, OP_MODULATE, OUT_RESULT);
        g->SetPixelConstant(0, light.colour);
        g->SetRenderState(RS_ALPHABLENDENABLE, 1);
        g->SetRenderState(RS_SRCBLEND, 1);    // one
        g->SetRenderState(RS_DESTBLEND, 1);   // one
        g->SetRenderState(RS_ZFUNC, 1);       // less
        g->SetRenderState(RS_COLORWRITEENABLE, 1);
        if (g_engine->Ticked())   // 0x004f8d30
            light.rotation += 0.001f;
        const float scale[2] = { light.radius, light.radius };
        g->EditMatrix(0).SetScaleRotateTranslate(scale, &light.rotation, light.position);   // 0x00452280
        bool cone = light.type == LIGHT_CONE || light.type == LIGHT_CONE_MOVING;
        g->Draw(cone ? m_cone : m_circle, nullptr);
    }
#if defined(SMB_LIGHT_AREAS)
    Platform::Gfx_SetScissor(nullptr);
#endif
    g->RestoreBackBuffer();   // 0x004f29d0
    g->SetViewportMode(0);
    g_d3dGraphics->ResetViewport(0);
    g->SetRenderState(RS_ZFUNC, 7);
    g->ClearPixelStages();
    g->ClearTexGens();
    g->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g->SetRenderState(RS_SRCBLEND, 4);
    g->SetRenderState(RS_DESTBLEND, 5);
    g->SetRenderState(RS_ZWRITEENABLE, 0);
    g->Clear(kAmbient, 3);
    g->SetViewportMode(1);
    g_d3dGraphics->ResetViewport(1);
}

// 0x0046efa0 (no caller found in this build).
void Lighting2D::UpdateMovingShadows()
{
    for (Light2D& light : m_lights) {
        if (light.type != LIGHT_POINT_MOVING && light.type != LIGHT_CONE_MOVING)
            continue;
#if !defined(SMB_SMALL_SHADOWS)
        if (light.shadows->streams[0]->size < m_bufferSize)
            VertexBuffer_Resize(light.shadows->streams[0], m_bufferSize);
#endif
        FillShadows(light);
    }
}

namespace {

// A tile edge: from p0 to p1, its normal pointing out of the tile.
struct Edge
{
    float p0[2];
    float p1[2];
    float normal[2];
};

// An edge `offset` (x0, y0, x1, y1) from the point `c`.
Edge MakeEdge(const float* c, float x0, float y0, float x1, float y1, float nx, float ny)
{
    Edge e = { { c[0] + x0, c[1] + y0 }, { c[0] + x1, c[1] + y1 }, { nx, ny } };
    return e;
}

// 0x0046cc40: an edge that faces away from the light throws a shadow: a
// quad from the edge out to 1000 times its distance from the light.
bool EdgeShadow(const Edge& edge, const float* light, int& count, float* out)
{
    float toLight[2] = { light[0] - edge.p0[0], light[1] - edge.p0[1] };   // 0x004553f0
    float facing = toLight[0] * edge.normal[0] + toLight[1] * edge.normal[1];   // 0x004551e0
    if (!(facing < 0.0f))
        return false;
    float far0[2] = { edge.p0[0] + (edge.p0[0] - light[0]) * 1000.0f, edge.p0[1] + (edge.p0[1] - light[1]) * 1000.0f };
    float far1[2] = { edge.p1[0] + (edge.p1[0] - light[0]) * 1000.0f, edge.p1[1] + (edge.p1[1] - light[1]) * 1000.0f };
    EmitVertex(out, count, edge.p0[0], edge.p0[1]);
    EmitVertex(out, count, far0[0], far0[1]);
    EmitVertex(out, count, edge.p1[0], edge.p1[1]);
    EmitVertex(out, count, edge.p1[0], edge.p1[1]);
    EmitVertex(out, count, far0[0], far0[1]);
    EmitVertex(out, count, far1[0], far1[1]);
    return true;
}

// The tile's open faces (the tile's second word >> 6).
enum { FACE_BOTTOM = 1, FACE_TOP = 2, FACE_RIGHT = 4, FACE_LEFT = 8 };

} // namespace

// 0x0046d210. The original holds the level lock (DAT_0070a2ac) while it
// reads the tiles. An open face that faces the light does not cast, and
// the tile's own shape is then pulled in by one unit on that side so the
// light reaches the face's edge.
int Lighting2D::BuildShadows(const Light2D& light, float* out)
{
    TileLevel* level = m_level;
    SMBPalette* palette = SMBPalette_Current();
    if (!level || !palette)
        return 0;
    const float* at = light.position;
    const float h = kTileSize * 0.5f;
    static const float s = 1.0f / sqrtf(2.0f);   // DAT_0070a2d4 / DAT_0070a2d8
    int count = 0;
    int firstColumn = 0, lastColumn = level->m_width - 1, firstRow = 0, lastRow = level->m_height - 1;
#if defined(SMB_SMALL_SHADOWS)
    // Shadows point away from the light, so a tile the light doesn't reach
    // darkens nothing that is lit. The original takes the whole level.
    const float reach = LightReach(light) + 1.0f;
    auto cellOf = [](float distance, int last) {
        const float cell = floorf(distance / kTileSize);
        return !(cell > 0.0f) ? 0 : cell < (float)last ? (int)cell : last;
    };
    // (Beyond the edge of the level this keeps one row or column too many.)
    firstColumn = cellOf(at[0] - reach - level->m_origin[0], lastColumn);
    lastColumn = cellOf(at[0] + reach - level->m_origin[0], lastColumn);
    firstRow = cellOf(at[1] - reach - level->m_origin[1], lastRow);
    lastRow = cellOf(at[1] + reach - level->m_origin[1], lastRow);
    // Whole tiles above each other with no open face are drawn as one.
    int solidRow = -1;   // the lowest of them
#endif
    for (int column = firstColumn; column <= lastColumn; ++column) {
        for (int row = firstRow; row <= lastRow; ++row) {
            const LevelTile* tile = level->TileAtCell(column, row);   // 0x0050c370
            const uint16_t flags = TileWord(tile, 1);
            const uint32_t faces = flags >> 6;
            const int shape = (flags >> 2) & 3;
#if defined(SMB_SMALL_SHADOWS)
            if ((*tile & 0xff) == 0)
                continue;
            if (shape == TILESHAPE_FULL && (faces & 0xf) == 0 && palette->BlocksLight(tile)) {
                if (solidRow < 0)
                    solidRow = row;
                if (row < lastRow) {
                    const LevelTile* next = level->TileAtCell(column, row + 1);
                    const uint16_t nextFlags = TileWord(next, 1);
                    if (((nextFlags >> 2) & 3) == TILESHAPE_FULL && ((nextFlags >> 6) & 0xf) == 0 && palette->BlocksLight(next))
                        continue;
                }
                const float x = level->m_origin[0] + (float)column * kTileSize + h;
                const float low = level->m_origin[1] + (float)solidRow * kTileSize + h - h;
                const float high = level->m_origin[1] + (float)row * kTileSize + h + h;
                EmitVertex(out, count, x - h, high);
                EmitVertex(out, count, x + h, high);
                EmitVertex(out, count, x - h, low);
                EmitVertex(out, count, x - h, low);
                EmitVertex(out, count, x + h, low);
                EmitVertex(out, count, x + h, high);
                solidRow = -1;
                continue;
            }
#endif
            if (!palette->BlocksLight(tile))   // 0x0048cd40
                continue;
            const int corner = flags >> 14;
            float c[2] = { level->m_origin[0] + (float)column * kTileSize + h,   // 0x0050c6a0
                           level->m_origin[1] + (float)row * kTileSize + h };
            if (shape == TILESHAPE_FULL) {
                float left = -h, right = h, top = h, bottom = -h;
                if ((faces & FACE_TOP) && !EdgeShadow(MakeEdge(c, -10, 10, 10, 10, 0, 1), at, count, out))
                    top = 9.0f;
                if ((faces & FACE_LEFT) && !EdgeShadow(MakeEdge(c, -10, 10, -10, -10, -1, 0), at, count, out))
                    left = -9.0f;
                if ((faces & FACE_RIGHT) && !EdgeShadow(MakeEdge(c, 10, 10, 10, -10, 1, 0), at, count, out))
                    right = 9.0f;
                if ((faces & FACE_BOTTOM) && !EdgeShadow(MakeEdge(c, -10, -10, 10, -10, 0, -1), at, count, out))
                    bottom = -9.0f;
                EmitVertex(out, count, c[0] + left, c[1] + top);
                EmitVertex(out, count, c[0] + right, c[1] + top);
                EmitVertex(out, count, c[0] + left, c[1] + bottom);
                EmitVertex(out, count, c[0] + left, c[1] + bottom);
                EmitVertex(out, count, c[0] + right, c[1] + bottom);
                EmitVertex(out, count, c[0] + right, c[1] + top);
            } else if (shape == TILESHAPE_HALF) {
                // Half extents (hx, hy) about the half's own middle c + o;
                // the box (left, right, top, bottom) about the tile's.
                float hx = h, hy = h, o[2] = { 0.0f, 0.0f };
                float left = -h, right = h, top = h, bottom = -h;
                switch (corner) {
                case 0: hy = h * 0.5f; bottom = 0.0f; o[1] = hy; break;    // the top half
                case 1: hy = h * 0.5f; top = 0.0f; o[1] = -hy; break;      // the bottom half
                case 2: hx = h * 0.5f; right = 0.0f; o[0] = -hx; break;    // the left half
                case 3: hx = h * 0.5f; left = 0.0f; o[0] = hx; break;      // the right half
                }
                float m[2] = { c[0] + o[0], c[1] + o[1] };
                if ((faces & FACE_TOP) && !EdgeShadow(MakeEdge(m, -hx, hy, hx, hy, 0, 1), at, count, out))
                    top -= 1.0f;
                if ((faces & FACE_LEFT) && !EdgeShadow(MakeEdge(m, -hx, hy, -hx, -hy, -1, 0), at, count, out))
                    left += 1.0f;
                if ((faces & FACE_RIGHT) && !EdgeShadow(MakeEdge(m, hx, hy, hx, -hy, 1, 0), at, count, out))
                    right -= 1.0f;
                if ((faces & FACE_BOTTOM) && !EdgeShadow(MakeEdge(m, -hx, -hy, hx, -hy, 0, -1), at, count, out))
                    bottom += 1.0f;
                EmitVertex(out, count, c[0] + left, c[1] + top);
                EmitVertex(out, count, c[0] + right, c[1] + top);
                EmitVertex(out, count, c[0] + left, c[1] + bottom);
                EmitVertex(out, count, c[0] + left, c[1] + bottom);
                EmitVertex(out, count, c[0] + right, c[1] + bottom);
                EmitVertex(out, count, c[0] + right, c[1] + top);
            } else if (shape == TILESHAPE_SLOPE) {
                // A triangle; the long side's normal is diagonal. A face
                // flag on either of its two sides stands for the long side.
                float left = -h, right = h, top = h, bottom = -h;
                float v[3][2];
                if (corner == 1) {   // filled below and right of the long side
                    if ((faces & (FACE_TOP | FACE_LEFT)) && !EdgeShadow(MakeEdge(c, h, h, -h, -h, -s, s), at, count, out)) {
                        top -= 1.0f;
                        left += 1.0f;
                    }
                    if ((faces & FACE_RIGHT) && !EdgeShadow(MakeEdge(c, 10, 10, 10, -10, 1, 0), at, count, out))
                        right -= 1.0f;
                    if ((faces & FACE_BOTTOM) && !EdgeShadow(MakeEdge(c, -10, -10, 10, -10, 0, -1), at, count, out))
                        bottom += 1.0f;
                    float t[3][2] = { { right, bottom }, { right, top }, { left, bottom } };
                    memcpy(v, t, sizeof(v));
                } else if (corner == 0) {   // below and left
                    if ((faces & (FACE_TOP | FACE_RIGHT)) && !EdgeShadow(MakeEdge(c, h, -h, -h, h, s, s), at, count, out)) {
                        top -= 1.0f;
                        right -= 1.0f;
                    }
                    if ((faces & FACE_LEFT) && !EdgeShadow(MakeEdge(c, -10, 10, -10, -10, -1, 0), at, count, out))
                        left += 1.0f;
                    if ((faces & FACE_BOTTOM) && !EdgeShadow(MakeEdge(c, -10, -10, 10, -10, 0, -1), at, count, out))
                        bottom += 1.0f;
                    float t[3][2] = { { left, bottom }, { left, top }, { right, bottom } };
                    memcpy(v, t, sizeof(v));
                } else if (corner == 3) {   // above and right
                    if ((faces & (FACE_LEFT | FACE_BOTTOM)) && !EdgeShadow(MakeEdge(c, -h, h, h, -h, -s, -s), at, count, out)) {
                        bottom += 1.0f;
                        left += 1.0f;
                    }
                    if ((faces & FACE_RIGHT) && !EdgeShadow(MakeEdge(c, 10, 10, 10, -10, 1, 0), at, count, out))
                        right -= 1.0f;
                    if ((faces & FACE_TOP) && !EdgeShadow(MakeEdge(c, -10, 10, 10, 10, 0, 1), at, count, out))
                        top -= 1.0f;
                    float t[3][2] = { { right, top }, { left, top }, { right, bottom } };
                    memcpy(v, t, sizeof(v));
                } else {   // 2: above and left
                    if ((faces & (FACE_RIGHT | FACE_BOTTOM)) && !EdgeShadow(MakeEdge(c, h, h, -h, -h, s, -s), at, count, out)) {
                        bottom += 1.0f;
                        right -= 1.0f;
                    }
                    if ((faces & FACE_LEFT) && !EdgeShadow(MakeEdge(c, -10, 10, -10, -10, -1, 0), at, count, out))
                        left += 1.0f;
                    if ((faces & FACE_TOP) && !EdgeShadow(MakeEdge(c, -10, 10, 10, 10, 0, 1), at, count, out))
                        top -= 1.0f;
                    float t[3][2] = { { left, top }, { right, top }, { left, bottom } };
                    memcpy(v, t, sizeof(v));
                }
                for (int i = 0; i < 3; ++i)
                    EmitVertex(out, count, c[0] + v[i][0], c[1] + v[i][1]);
            }
            // The small slopes throw no shadow.
        }
    }
    return count;
}

} // namespace SMB_1
