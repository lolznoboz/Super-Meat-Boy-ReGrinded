// SuperMeatBoy\Src\SMBPalette.cpp (the parts that draw a level)
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/Log.h"
#include "engine/PropertiesFile.h"
#include "engine/Sprite.h"
#include "engine/Texture.h"
#include "engine/TexturePackage.h"
#include "engine/VertexBuffer.h"

#include <math.h>
#include <stdlib.h>

namespace SMB_1 {

static const float kPi = 3.14159274f;
static const float kHalfPi = 1.57079637f;

// Two bits of a tile as a quarter-turn angle.
static float QuarterTurns(unsigned bits)
{
    switch (bits & 3) {
    case 1: return kHalfPi;
    case 2: return kPi;
    case 3: return -kHalfPi;
    default: return 0.0f;
    }
}

// The object flip in bits 10-11 of an id: 1 mirrors x, 2 y, 3 both.
static void ObjectFlip(uint16_t id, float* x, float* y)
{
    unsigned bits = (id >> 10) & 3;
    *x = 1.0f;
    *y = 1.0f;
    if (bits == 1) {
        *x = -1.0f;
    } else if (bits == 2) {
        *y = -1.0f;
    } else if (bits == 3) {
        *x = -1.0f;
        *y = -1.0f;
    }
}

// A z rotation as a quaternion (x, y, z, w).
static void ZRotation(float* q, float angle)
{
    q[0] = 0.0f;
    q[1] = 0.0f;
    q[2] = sinf(angle * 0.5f);
    q[3] = cosf(angle * 0.5f);
}

static VertexStream* MakeStream(const float* vertices, int numVertices, uint32_t primitiveType,
                                uint32_t numPrimitives)
{
    VertexBufferDesc desc = {};
    desc.size = numVertices * 0x10;
    desc.stride = 0x10;
    desc.usage = 5;
    desc.data = vertices;
    desc.frequencyType = 0;
    desc.frequency = 1;
    desc.tracked = 0;
    VertexBuffer* vb = VertexBuffer_Create(desc);
    return VertexStream_Create(1, numPrimitives, numVertices, primitiveType, &vb, g_declPos2Tex2);
}

static const char* Value(const PropertiesBlock* block, const char* key)
{
    const PropertiesValue* v = PropertiesFile::FindValue(block, key);
    return v ? v->value : "";
}

// 0x00512130
static int CountBlocks(const PropertiesFile& file, const char* name)
{
    const PropertiesBlock* block = nullptr;
    int count = 0;
    for (int at = file.FindBlock(&block, name); block; at = file.FindBlock(&block, name, at))
        ++count;
    return count;
}

// The texture `index` of package `path`.
static Texture* LoadPackageTexture(const std::string& path, int index)
{
    TexturePackage package(path.c_str());   // 0x0051b770
    return package.CreateTexture(index);    // 0x0051ba20
}

// ---------------------------------------------------------------------------
// Construction

// 0x0047dc00
SMBPalette::SMBPalette(const char* name)
    : m_name(name)
{
    Log_Printf(g_engineLog, "P1: Loading Palette: %s", name);
    Log::Indent(g_engineLog);
    m_folder = PlatformPath("/LevelPalettes/");   // 0x00453d80
    // TODO: 0x0048c970 (the entity lists) and 0x004801c0 (the obstacle
    // clip table defaults).

    m_file = new PropertiesFile;   // 0x00511620
    m_file->Load((m_folder + name).c_str(), 0);
    const PropertiesBlock* tiles = nullptr;
    m_file->FindBlock(&tiles, "tiles");
    m_numTiles = atoi(Value(tiles, "numtiles"));
    // TODO: +0x2e98 = numtiles and +0x2ea0 ... = numtiles - 1 ... - 4 (the
    // special tiles the cached buffers leave out).
    m_backgrounds.resize(CountBlocks(*m_file, "background"), nullptr);
    m_parallax.resize(CountBlocks(*m_file, "paralax"), nullptr);
    CreateGraphics();
    m_numSetPieces = m_setPieces ? m_setPieces->Count() : 0;

    m_levelEndLibrary = new FlashLibrary((m_folder + "levelends.am").c_str());
    m_glitch = m_levelEndLibrary->FindMovieClip("glitch");
    m_levelEnd1 = m_levelEndLibrary->FindMovieClip("levelend1");
    m_levelEnd2 = m_levelEndLibrary->FindMovieClip("levelend2");

    const PropertiesBlock* block = nullptr;
    m_file->FindBlock(&block, "animation");
    if (block) {
        m_animationLibrary = new FlashLibrary((m_folder + Value(block, "animationpackage")).c_str());
        m_numAnimations = m_animationLibrary->NumClips();
        m_animation = m_animationLibrary->CreateInstance(0);
    }
    block = nullptr;
    m_file->FindBlock(&block, "obstacles");
    if (block) {
        m_obstacleLibrary = new FlashLibrary((m_folder + Value(block, "animationpackage")).c_str());
        m_numObstacles = m_obstacleLibrary->NumClips();
        m_obstacle = m_obstacleLibrary->CreateInstance(0);
        m_obstacle2 = m_obstacleLibrary->CreateInstance(0);
        m_levelEndClip = m_obstacleLibrary->FindClipIndex("levelend1");
        m_bandaidClip = m_obstacleLibrary->FindClipIndex("bandaid");
        // TODO: the rest of the obstacle clip table (bandaidpickup, warp
        // close, platform, breakblock1break ... the lasers) and the
        // entity records at +0x1de4.
    }
    // TODO: "transition" (trans.am: trans%i-1 / -2, warptext), "animals"
    // (0x004d4f50) and "Pickup" (drfetuspickup); the device callbacks
    // (0x004f3570 with 0x00488410).
    Log::Unindent(g_engineLog);
}

// 0x00481010 (the parts rebuilt)
SMBPalette::~SMBPalette()
{
    delete m_obstacle2;
    delete m_obstacle;
    delete m_obstacleLibrary;
    delete m_animation;
    delete m_animationLibrary;
    delete m_levelEnd2;
    delete m_levelEnd1;
    delete m_glitch;
    delete m_levelEndLibrary;
    delete m_setPieces;
    for (Sprite* s : m_parallax)
        delete s;
    for (Sprite* s : m_backgrounds)
        delete s;
    delete m_tiles;
    delete m_halfTile;
    delete m_triangle;
    delete m_smallTriangle;
    delete m_file;
}

// 0x00488410
void SMBPalette::CreateGraphics()
{
    m_fullTile = g_fullscreenQuad;
    static const float triangle[12] = {
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
        -1.0f, -1.0f, 0.0f, 1.0f,
    };
    m_triangle = MakeStream(triangle, 3, PRIM_TRIANGLELIST, 1);
    static const float smallTriangle[12] = {
        -1.0f, 1.0f, 0.0f, 0.0f,
         0.0f, 1.0f, 0.5f, 0.0f,
        -1.0f, 0.0f, 0.0f, 0.5f,
    };
    m_smallTriangle = MakeStream(smallTriangle, 3, PRIM_TRIANGLELIST, 1);
    static const float halfTile[16] = {
        -1.0f, 1.0f, 0.0f, 0.0f,
         1.0f, 1.0f, 1.0f, 0.0f,
        -1.0f, 0.0f, 0.0f, 0.5f,
         1.0f, 0.0f, 1.0f, 0.5f,
    };
    m_halfTile = MakeStream(halfTile, 4, PRIM_TRIANGLESTRIP, 2);

    // The tile sheet: a square grid of numtiles cells.
    const PropertiesBlock* block = nullptr;
    m_file->FindBlock(&block, "tiles");
    if (block && Value(block, "texturepackage")[0] != '\0') {
        Texture* texture = LoadPackageTexture(m_folder + Value(block, "texturepackage"),
                                              atoi(Value(block, "packageindex")));
        int side = (int)sqrt((double)(float)atof(Value(block, "numtiles")));
        m_tiles = new TileSheet(texture, side, side);   // 0x00516500
    }

    // Backgrounds fill the screen behind everything.
    int at = 0;
    for (size_t i = 0; i < m_backgrounds.size(); ++i) {
        at = m_file->FindBlock(&block, "background", at);
        Texture* texture = LoadPackageTexture(m_folder + Value(block, "texturepackage"),
                                              atoi(Value(block, "packageindex")));
        m_backgrounds[i] = new Sprite(texture);   // 0x0051bb40
        m_backgrounds[i]->m_flags |= SPRITE_FULLSCREEN;
    }

    // Parallax strips: drawn by DrawParallax.
    at = 0;
    for (size_t i = 0; i < m_parallax.size(); ++i) {
        at = m_file->FindBlock(&block, "paralax", at);
        Texture* texture = LoadPackageTexture(m_folder + Value(block, "texturepackage"),
                                              atoi(Value(block, "packageindex")));
        m_parallax[i] = new Sprite(texture);
        m_parallax[i]->m_flags |= SPRITE_KEEP_TEXGENS;
    }

    // Set pieces: one atlas.
    block = nullptr;
    m_file->FindBlock(&block, "setpieces");
    if (block) {
        Texture* texture = LoadPackageTexture(m_folder + Value(block, "texturepackage"),
                                              atoi(Value(block, "packageindex")));
        m_setPieces = new TextureAtlas(texture, (m_folder + Value(block, "textureindex")).c_str());   // 0x00516300
    }
}

// ---------------------------------------------------------------------------
// Tiles

// 0x0051c0f0
void SMBPalette::BeginTiles()
{
    g_graphics->ClearTexGens();
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(SRC_TEXTURE0, 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    m_lastTile = 0xffffffff;
}

// 0x0051c0d0
void SMBPalette::EndTiles()
{
    m_lastTile = 0xffffffff;
    g_graphics->ClearTexGens();
}

// 0x00491e60
void SMBPalette::DrawTile(const LevelTile* tile, const float* pos)
{
    const uint16_t* words = (const uint16_t*)tile;
    int8_t index = (int8_t)(words[0] & 0xff);
    if (index == 0)
        return;
    if (*tile != m_lastTile) {
        // A different tile from the last one: bind its cell, the texture
        // turned by bits 0-1 of the second word.
        float textureTurn = QuarterTurns(words[1]);
        m_tileSlot = m_tiles->Bind(0xff, index, &textureTurn);   // 0x005170a0
    }
    float turn = QuarterTurns(words[0] >> 12);
    float flipX = 1.0f, flipY = 1.0f;
    switch (words[0] >> 14) {
    case 1: flipX = -1.0f; break;
    case 2: flipY = -1.0f; break;
    case 3: flipX = -1.0f; flipY = -1.0f; break;
    }
    float scale[2] = { kTileSize * flipX * 0.5f, kTileSize * flipY * 0.5f };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(scale, &turn, pos);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(SourceTexture(m_tileSlot), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    VertexStream* shape;
    switch ((words[1] >> 2) & 3) {
    default: shape = m_fullTile; break;
    case 1:  shape = m_halfTile; break;
    case 2:  shape = m_triangle; break;
    case 3:  shape = m_smallTriangle; break;
    }
    g_graphics->Draw(shape, nullptr);
    m_lastTile = *tile;
}

// ---------------------------------------------------------------------------
// Objects

// 0x00490b70
void SMBPalette::DrawObject(TileLevelSetPiece* obj, int)
{
    if (g_game->m_state == 2)
        return;
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    GameCamera().Apply(1);
    uint16_t id = obj->m_id;
    if (id & 0x200)
        DrawBackground(obj);
    else if (id & 0x100)
        DrawParallax(obj);
    else if (id & 0x1000)
        DrawClip(obj);
    else
        DrawSetPiece(obj);
}

// 0x00490b70, id & 0x200: a background, on its own fullscreen camera.
void SMBPalette::DrawBackground(TileLevelSetPiece* obj)
{
    if (m_backgrounds.empty())
        return;
    size_t index = obj->m_id & 0xff;
    if (index >= m_backgrounds.size())
        return;   // the original does not check
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 1);
    g_graphics->SetRenderState(RS_DESTBLEND, 0);
    m_backgrounds[index]->Render();
    g_graphics->SetRenderState(RS_ZFUNC, 3);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
}

// 0x00490b70, id & 0x100: a parallax strip. The sprite is 100 times as
// wide as its scale says, with its texture repeated across it, and a
// second pass stretches its bottom row of texels 100 times further down.
// The fog fades it towards the layer colour by its depth.
void SMBPalette::DrawParallax(TileLevelSetPiece* obj)
{
    if (m_parallax.empty() || g_detailLevel == DETAIL_LOW || g_detailLevel == DETAIL_ULTRALOW)
        return;
    g_graphics->SetRenderState(RS_ZFUNC, 1);
    int last = (int)m_parallax.size() - 1;
    int index = obj->m_id & 0xff;
    if (index > (last < 0 ? 0 : last))
        index = last < 0 ? 0 : last;
    Sprite* sprite = m_parallax[index];
    Texture* texture = sprite->GetTexture();
    float texW = (float)(uint16_t)texture->m_width;
    float texH = (float)(uint16_t)texture->m_height;
    float size[2] = { obj->m_scale[0] * 100.0f * 1000.0f, texH / texW * obj->m_scale[1] * 1000.0f };
    sprite->SetScale(size);   // 0x0049b580
    g_graphics->ClearTexGens();
    g_graphics->SetTexGen(0, 2, 8);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);

    float flip[3] = { 1.0f, 1.0f, 1.0f };
    ObjectFlip(obj->m_id, &flip[0], &flip[1]);
    float q[4];
    ZRotation(q, obj->m_rotation);
    g_graphics->EditMatrix(0).SetScaleQuatTranslate(flip, q, obj->m_position);   // 0x00451b50
    g_graphics->PushMatrix(0);
    float stretch[3] = { 1.0f, 100.0f, 1.0f };
    float below[3] = { 0.0f, sprite->m_scale[1] * -101.0f, 0.0f };
    g_graphics->EditMatrix(0).SetScaleQuatTranslate(stretch, nullptr, below);
    g_graphics->PushMatrix(0);

    // First pass: the strip below, from the texture's bottom row.
    Matrix44 texgen;
    float texScale[2] = { 1.0f / texW, 1.0f / texH };
    float texMove[2] = { 0.0f, (texH - 2.0f) / texH };
    texgen.SetScaleRotateTranslate(texScale, nullptr, texMove);
    texgen.ToTextureTransform();
    g_graphics->SetTexGenMatrix(8, texgen);
    sprite->m_flags |= SPRITE_KEEP_STAGES;
    g_graphics->SetFogEnabled(0);   // 0x004f2360
    sprite->Bind();
    int s = sprite->m_sampler;
    g_graphics->SetSamplerState(s, SS_ADDRESSU, 2);
    g_graphics->SetSamplerState(s, SS_ADDRESSV, 2);
    g_graphics->SetSamplerState(s, SS_MINFILTER, 2);
    g_graphics->SetSamplerState(s, SS_MAGFILTER, 2);
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(SourceTexture(s), 1, SRC_CONSTANT2, 0, OP_LERP_X, OUT_NONE);
    g_graphics->SetPixelStage(SRC_OUTCOLOR, 0, SRC_CONSTANT2, 0, OP_LERP_Y, OUT_RESULT);
    RenderLayer* layer = obj->m_layer;
    // TODO: in the editor (state 1) an object with no layer takes the
    // colour of the layer being edited (DAT_0070a46c + 0x90).
    float depth = fabsf(obj->m_position[2]);
    float fog[6] = { layer->m_color[0], layer->m_color[1], layer->m_color[2], layer->m_color[3], 0.002f, depth };
    g_graphics->SetShaderParams(layer->m_shaderParam, depth * 0.002f, 0.0f, 0.0f);
    g_graphics->SetPixelConstant(1, layer->m_color);
    g_graphics->SetDepthFog(fog);   // 0x004f2b80
    sprite->DrawBound();            // 0x0051be80
    g_graphics->PopMatrix();

    // Second pass: the strip itself, repeated across.
    g_graphics->SetSamplerState(s, SS_ADDRESSU, 0);
    g_graphics->SetSamplerState(s, SS_ADDRESSV, 2);
    g_graphics->SetSamplerState(s, SS_MINFILTER, 2);
    g_graphics->SetSamplerState(s, SS_MAGFILTER, 2);
    texgen.SetScale(100.0f, 1.0f);   // 0x00451af0
    texgen.ToTextureTransform();
    g_graphics->SetTexGenMatrix(8, texgen);
    sprite->DrawBound();
    g_graphics->ClearTexGens();
    g_graphics->PopMatrix();
    g_graphics->ClearPixelStages();
    g_graphics->SetFogEnabled(1);   // 0x004f2640
    g_graphics->SetSamplerState(s, SS_ADDRESSU, 2);
    g_graphics->SetSamplerState(s, SS_ADDRESSV, 2);
}

// 0x00490b70, id & 0x1000: a frame of an animation clip (or, with 0x2000,
// an obstacle clip) drawn through the palette's one shared instance.
void SMBPalette::DrawClip(TileLevelSetPiece* obj)
{
    int index = obj->m_id & 0xff;
    // TODO: a bandage already collected (the save's flag for the level,
    // 0x00479040) is not drawn, outside dev mode.
    FlashLibraryInstance* instance = (obj->m_id & 0x2000) ? m_obstacle : m_animation;
    if (!instance)
        return;
    float flip[2];
    ObjectFlip(obj->m_id, &flip[0], &flip[1]);

    if ((obj->m_id & 0x2000) && index == m_levelEndClip) {
        // Bandage Girl, from levelends.am (levelend2 when playing
        // character 7). TODO: the glitch and the warp zone level ends
        // (+0x5a, +0xdb8; game +0x240 / +0x23c).
        FlashLibraryInstance* end = m_levelEnd1;
        if (end) {
            end->m_position[0] = obj->m_position[0];
            end->m_position[1] = obj->m_position[1];
            end->m_position[2] = obj->m_position[2];
            end->m_unk30 = obj->m_position[3];
            end->m_scale[0] = obj->m_scale[0] * flip[0];
            end->m_scale[1] = obj->m_scale[1] * flip[1];
            end->m_skew[0] = obj->m_rotation;
            end->m_skew[1] = obj->m_rotation;
            end->Render();
        }
        return;
    }
    // TODO: the entities' clips (0x0048ceb0 and the ones at +0x2ef8,
    // +0x2ff0 ...) are drawn by the entities, not here; the crumbling
    // blocks' cracks (+0x2fbc ...) draw extra triangles.

    g_graphics->SetRenderState(RS_ZFUNC, 7);
    float time = obj->m_time;
    instance->m_position[0] = obj->m_position[0];
    instance->m_position[1] = obj->m_position[1];
    instance->m_position[2] = obj->m_position[2];
    instance->m_unk30 = obj->m_position[3];
    instance->m_scale[0] = obj->m_scale[0] * flip[0];
    instance->m_scale[1] = obj->m_scale[1] * flip[1];
    instance->m_skew[0] = obj->m_rotation;
    instance->m_skew[1] = obj->m_rotation;
    instance->m_entry = index;
    instance->m_time = time + obj->m_timeOffset;
    instance->m_speed = obj->m_speed;
    // TODO: five entity clips (0x0048d4f0) always play at speed 1 from
    // obj->m_time; obstacles off screen (0x005197d0 against the camera)
    // only advance their time.
    instance->Render();
    if (!g_engine->Ticked() || g_game->m_state == 2)
        obj->m_time = time;
    else
        obj->m_time = instance->m_time - obj->m_timeOffset;
    g_graphics->SetRenderState(RS_CULLMODE, 1);
}

// 0x00490b70, anything else: a set piece, a sprite of the set piece atlas.
void SMBPalette::DrawSetPiece(TileLevelSetPiece* obj)
{
    if (!m_setPieces || g_detailLevel == DETAIL_ULTRALOW)
        return;
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    int index = obj->m_id & 0xff;
    float w, h;
    m_setPieces->SpriteSize(index, &w, &h);   // 0x00516c50
    float flip[2];
    ObjectFlip(obj->m_id, &flip[0], &flip[1]);
    float scale[3] = { obj->m_scale[0] * w * flip[0], obj->m_scale[1] * h * flip[1], 1.0f };
    float q[4];
    ZRotation(q, obj->m_rotation);
    g_graphics->EditMatrix(0).SetScaleQuatTranslate(scale, q, obj->m_position);   // 0x00451b50
    int slot = m_setPieces->Bind(0xff, index, false);   // 0x00516d00
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(SourceTexture(slot), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    g_graphics->ClearPixelStages();
}

// ---------------------------------------------------------------------------
// The current palette

static SMBPalette* g_palette = nullptr;   // the preloader's palette (game + 0x378, + 8)

// 0x00469430
SMBPalette* SMBPalette_Load(const char* name)
{
    if (g_palette && g_palette->Name() == name)
        return g_palette;
    delete g_palette;
    g_palette = new SMBPalette(name);
    return g_palette;
}

SMBPalette* SMBPalette_Current()
{
    return g_palette;
}

} // namespace SMB_1
