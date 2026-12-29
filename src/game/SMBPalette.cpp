// SuperMeatBoy\Src\SMBPalette.cpp (the parts that draw a level)
#include "SMBPalette.h"
#include "SMBEditor.h"
#include "SMBMenu.h"
#include "Lighting2D.h"
#include "SMBAnimal.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "MeatHUD.h"
#include "MeatBoyCharactor.h"
#include "PalettePreload.h"
#include "ParticleEmitter.h"
#include "RibbonEmitter.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Bounds.h"
#include "engine/Camera.h"
#include "engine/D3DGraphics.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/LevelBase.h"
#include "engine/Log.h"
#include "engine/PropertiesFile.h"
#include "engine/SceneObject2D.h"
#include "engine/Sprite.h"
#include "engine/Texture.h"
#include "engine/TexturePackage.h"
#include "engine/VertexBuffer.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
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
    // The sheet's last five cells are the special tiles.
    m_crumbleTile = m_numTiles;
    m_lockTile = m_numTiles - 1;
    m_conveyorTile = m_numTiles - 2;
    m_onOffTile = m_numTiles - 3;
    m_missileTile = m_numTiles - 4;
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
        LoadObstacleTypes();
    }
    block = nullptr;
    m_file->FindBlock(&block, "transition");
    if (block) {
        m_transLibrary = new FlashLibrary((m_folder + Value(block, "animationpackage")).c_str());
        if (FlashTextField* text = m_transLibrary->FindTextField("warptext1"))
            text->SetText(LocalizedText_Get(0x7a));
        if (FlashTextField* text = m_transLibrary->FindTextField("warptext2"))
            text->SetText(LocalizedText_Get(0x7b));
        // "trans1-1" / "trans1-2", "trans2-1" ... until neither is found;
        // one missing half takes the other's clip.
        char name[32];
        for (int i = 1;; ++i) {
            snprintf(name, sizeof(name), "trans%i-1", i);
            FlashLibraryInstance* in = m_transLibrary->FindMovieClip(name);
            snprintf(name, sizeof(name), "trans%i-2", i);
            FlashLibraryInstance* out = m_transLibrary->FindMovieClip(name);
            if (!in && !out)
                break;
            Transition t;
            t.in = in ? in : out;
            t.out = out ? out : in;
            m_transitions.push_back(t);
        }
    }
    // The animals: their clips come from /Animals/<animationpackage>.
    m_animals = new SMBAnimals;   // 0x004d4f50
    block = nullptr;
    m_file->FindBlock(&block, "animals");
    if (block) {
        const char* package = Value(block, "animationpackage");
        std::string path = PlatformPath((std::string("/Animals/") + (package ? package : "")).c_str());   // 0x00453d80
        m_animals->LoadClips(path.c_str());   // 0x004d5cc0
    }
    block = nullptr;
    m_file->FindBlock(&block, "Pickup");
    if (block) {
        m_pickupLibrary = new FlashLibrary((m_folder + Value(block, "animationpackage")).c_str());
        int count = 1;
        if (const char* n = Value(block, "numpickups"))
            if (*n)
                count = atoi(n);
        for (int i = 0; i < count; ++i)
            m_pickups.push_back(m_pickupLibrary->CreateInstance(i));   // 0x00501760
        m_pickupLibrary2 = new FlashLibrary((m_folder + "drfetuspickup2.am").c_str());
        m_pickups2.push_back(m_pickupLibrary2->CreateInstance(0));
    }
    // TODO: the device callbacks (0x004f3570 with 0x00488410, 0x004f3610
    // with 0x00489c40).
    Log::Unindent(g_engineLog);
}

// 0x00481010 (the parts rebuilt)
SMBPalette::~SMBPalette()
{
    FreeLasers();
    FreeEmitters();
    FreeShooters();
    delete m_smokeSprite;
    if (this == SMBPalette_Current()) {   // not one that was made ahead of time and never used
        if (g_audio)
            g_audio->StopSounds(1);   // 0x004fb090: the level's positioned sounds
        Flash_SetSoundPosition(nullptr);   // 0x00502d70(0)
        ClipEvents_Clear();   // 0x00502d80
    }
    for (FlashLibraryInstance* clip : m_pickups)
        delete clip;
    for (FlashLibraryInstance* clip : m_pickups2)
        delete clip;
    delete m_animals;
    delete m_pickupLibrary2;
    delete m_pickupLibrary;
    for (Transition& t : m_transitions) {
        if (t.out != t.in)
            delete t.out;
        delete t.in;
    }
    delete m_transLibrary;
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
#if defined(SMB_TILE_BATCHES)
    if (m_batchStream)
        delete m_batchStream->streams[0];
    delete m_batchStream;
#endif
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
    if ((TileWord(tile, 0) & 0xff) == 0)
        return;
    g_graphics->Draw(SetUpTile(tile, pos), nullptr);
    m_lastTile = *tile;
}

VertexStream* SMBPalette::SetUpTile(const LevelTile* tile, const float* pos)
{
    const uint16_t words[2] = { TileWord(tile, 0), TileWord(tile, 1) };
    int8_t index = (int8_t)(words[0] & 0xff);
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
    return shape;
}

#if defined(SMB_TILE_BATCHES)
const SMBPalette::TileShape& SMBPalette::ShapeOf(LevelTile of)
{
    const LevelTile* tile = &of;
    if (m_tileShapes.empty())
        m_tileShapes.resize(KNOWN_TILES);
    TileShape& shape = m_tileShapes[(*tile * 2654435761u) >> 24];
    if (shape.tile != *tile || shape.numVertices == 0) {
        // The same as SetUpTile has the vertex shader do.
        const uint16_t words[2] = { TileWord(tile, 0), TileWord(tile, 1) };
        static const float kFull[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 1, 0 }, { -1, -1, 0, 1 }, { 1, -1, 1, 1 } };
        static const float kHalf[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 1, 0 }, { -1, 0, 0, 0.5f }, { 1, 0, 1, 0.5f } };
        static const float kTriangle[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 1, 0 }, { -1, -1, 0, 1 }, {} };
        static const float kSmall[4][4] = { { -1, 1, 0, 0 }, { 0, 1, 0.5f, 0 }, { -1, 0, 0, 0.5f }, {} };
        static const float (*const kShapes[4])[4] = { kFull, kHalf, kTriangle, kSmall };
        const int kind = (words[1] >> 2) & 3;
        const float (*corners)[4] = kShapes[kind];
        const float textureTurn = QuarterTurns(words[1]), turn = QuarterTurns(words[0] >> 12);
        const int flip = words[0] >> 14;
        const float scale[2] = { kTileSize * (flip & 1 ? -1.0f : 1.0f) * 0.5f, kTileSize * (flip & 2 ? -1.0f : 1.0f) * 0.5f };
        Matrix44 place;
        place.SetScaleRotateTranslate(scale, &turn, nullptr);
        float uv[8];
        for (int i = 0; i < 4; ++i) {
            uv[i * 2] = corners[i][2];
            uv[i * 2 + 1] = corners[i][3];
        }
        m_tiles->MapCoords((int8_t)(words[0] & 0xff), &textureTurn, uv);
        static const int kOrder[6] = { 0, 1, 2, 2, 1, 3 };
        shape.tile = *tile;
        shape.numVertices = kind < 2 ? 6 : 3;
        for (int i = 0; i < shape.numVertices; ++i) {
            float* v = &shape.vertices[i * 4];
            place.Transform2(v, corners[kOrder[i]], false);
            v[2] = uv[kOrder[i] * 2];
            v[3] = uv[kOrder[i] * 2 + 1];
        }
        shape.solid = false;
#if defined(SMB_HIDE_COVERED)
        shape.solid = kind == 0 && ::Platform::Gfx_IsOpaque(m_tiles->GetTexture()->m_d3d->texture,
                                                            std::min({ uv[0], uv[2], uv[4], uv[6] }), std::min({ uv[1], uv[3], uv[5], uv[7] }),
                                                            std::max({ uv[0], uv[2], uv[4], uv[6] }), std::max({ uv[1], uv[3], uv[5], uv[7] }));
#endif
    }
    return shape;
}

#if defined(SMB_HIDE_COVERED)
bool SMBPalette::IsSolid(const LevelTile* tile)
{
    return (TileWord(tile, 0) & 0xff) != 0 && ShapeOf(*tile).solid;
}

void SMBPalette::AddHiddenTile(const LevelTile* tile, const float* pos)
{
    if ((TileWord(tile, 0) & 0xff) == 0)
        return;
    m_batchLast = *tile;
    m_batchLastPos[0] = pos[0];
    m_batchLastPos[1] = pos[1];
}
#endif

void SMBPalette::AddTile(const LevelTile* tile, const float* pos)
{
    if ((TileWord(tile, 0) & 0xff) == 0)
        return;
    const TileShape& shape = ShapeOf(*tile);
    for (int i = 0; i < shape.numVertices; ++i) {
        const float* v = &shape.vertices[i * 4];
        const float moved[4] = { v[0] + pos[0], v[1] + pos[1], v[2], v[3] };
        m_batch.insert(m_batch.end(), moved, moved + 4);
    }
    m_batchLast = *tile;
    m_batchLastPos[0] = pos[0];
    m_batchLastPos[1] = pos[1];
    if (m_batch.size() + TILE_FLOATS > BATCH_TILES * TILE_FLOATS)
        DrawBatch();
}

void SMBPalette::DrawBatch()
{
    if (m_batch.empty())
        return;
    if (!m_batchStream) {
        VertexBufferDesc desc = {};
        desc.size = BATCH_TILES * TILE_FLOATS * 4;
        desc.stride = 0x10;
        desc.usage = 5;
        desc.frequency = 1;
        VertexBuffer* vb = VertexBuffer_Create(desc);
        m_batchStream = VertexStream_Create(1, 1, 3, PRIM_TRIANGLELIST, &vb, g_declPos2Tex2);
    }
    VertexBuffer* vb = m_batchStream->streams[0];
    if (void* to = VertexBuffer_Lock(vb))
        memcpy(to, m_batch.data(), m_batch.size() * 4);
    VertexBuffer_Unlock(vb);
    m_batchStream->vertexCount = (uint32_t)(m_batch.size() / 4);
    m_batchStream->primitiveCount = m_batchStream->vertexCount / 3;
    m_batch.clear();

    g_graphics->ClearTexGens();
    m_tileSlot = g_graphics->SetTexture(0xff, m_tiles->GetTexture());
    g_graphics->SetMatrix(0, nullptr);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(SourceTexture(m_tileSlot), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->Desired().dirty |= DIRTY_STREAMS;   // its size is another each time
    g_graphics->Draw(m_batchStream, nullptr);
}

void SMBPalette::FlushTiles()
{
    if (m_batchLast == 0)
        return;
    DrawBatch();
    // What comes next finds everything as the last tile alone leaves it.
    m_lastTile = 0xffffffff;
    SetUpTile(&m_batchLast, m_batchLastPos);
    m_lastTile = m_batchLast;
    m_batchLast = 0;
}
#endif

// ---------------------------------------------------------------------------
// Objects

#if defined(SMB_SKIP_UNSEEN)
// Some levels stack 25 parallax strips, which fill the screen as many times
// over. The lower part of their pictures, and the one colour below that, is
// opaque or nearly so: behind COVERS of the latter less than half a step of a
// colour's 255 is left of what was drawn before.
void SMBPalette::FindCovers(const LevelRenderLayer* layer)
{
    m_covers.clear();
    m_nextCover = 0;
    g_d3dGraphics->SetHiddenBelow(D3DGraphics::SHOWN_ALL);
    if (!layer || m_parallax.empty() || g_game->m_state == 2 || g_detailLevel == DETAIL_LOW ||
        g_detailLevel == DETAIL_ULTRALOW || !g_d3dGraphics->DepthIsClear())
        return;
    // Up to the first layer with tiles: from there on there is something in
    // the depth buffer, which may keep a strip from being drawn.
    for (const RenderLayer* next = layer; next; next = next->m_nextLayer) {
        if (next->m_enabled != 1)
            continue;
        const LevelRenderLayer* of = dynamic_cast<const LevelRenderLayer*>(next);
        if (!of || of->m_level != layer->m_level || dynamic_cast<const TileLevelLayer*>(next))
            break;
        for (const RenderLayerObject* obj = of->m_first; obj; obj = obj->m_next) {
            const TileLevelSetPiece* piece = dynamic_cast<const TileLevelSetPiece*>(obj);
            if (piece && (piece->m_id & 0x300) == 0x100)
                m_covers.push_back(CoverOf(piece));
        }
    }
    enum { COVERS = 4 };
    float highest[COVERS];   // of the strips from this one on, in order
    std::fill(highest, highest + COVERS, D3DGraphics::SHOWN_ALL);
    for (size_t i = m_covers.size(); i-- > 0;) {
        for (int n = m_covers[i].opaque ? COVERS : 1; n > 0; --n) {
            float below = m_covers[i].below;
            for (float& other : highest)
                if (below > other)
                    std::swap(below, other);
        }
        m_covers[i].below = highest[COVERS - 1];
    }
    if (!m_covers.empty())
        g_d3dGraphics->SetHiddenBelow(m_covers[0].below);
}

// Below what height of the viewport a parallax strip is solid, by the numbers
// DrawParallax uses; SHOWN_ALL if nowhere.
SMBPalette::Cover SMBPalette::CoverOf(const TileLevelSetPiece* obj) const
{
    Cover cover = { obj, D3DGraphics::SHOWN_ALL, false };
    const Texture* texture = m_parallax[std::min<size_t>(obj->m_id & 0xff, m_parallax.size() - 1)]->GetTexture();
    float flip[2];
    ObjectFlip(obj->m_id, &flip[0], &flip[1]);
    const float texW = (float)(uint16_t)texture->m_width, texH = (float)(uint16_t)texture->m_height;
    const float width = fabsf(obj->m_scale[0] * 100.0f * 1000.0f);
    const float height = texH / texW * obj->m_scale[1] * 1000.0f;
    const float from = ::Platform::Gfx_SolidFrom(texture->m_d3d->texture, &cover.opaque) + 2.0f / texH;
    if (obj->m_rotation != 0.0f || flip[1] != 1.0f || !(height > 0.0f) || from >= 1.0f)
        return cover;
    Matrix44 m;
    Matrix44::Multiply(m, GameCamera().m_view, GameCamera().m_projection);
    float at[4][2];
    for (int corner = 0; corner < 4; ++corner) {
        const float x = obj->m_position[0] + (corner & 1 ? width : -width);
        const float y = obj->m_position[1] - height * (corner & 2 ? from * 2.0f - 1.0f : 201.0f);
        const float* p = m.m;
        const float z = obj->m_position[2];
        const float w = p[12] * x + p[13] * y + p[14] * z + p[15];
        const float depth = p[8] * x + p[9] * y + p[10] * z + p[11];
        if (!(w > 0.0f) || !(depth > w * 0.001f) || !(depth < w * 0.9999f))
            return cover;   // not all of it is between the camera and the end
        for (int i = 0; i < 2; ++i)
            at[corner][i] = (p[i * 4] * x + p[i * 4 + 1] * y + p[i * 4 + 2] * z + p[i * 4 + 3]) / w;
    }
    if (at[0][0] > -1.01f || at[2][0] > -1.01f || at[1][0] < 1.01f || at[3][0] < 1.01f || at[0][1] > -1.01f || at[1][1] > -1.01f)
        return cover;
    cover.below = std::min(at[2][1], at[3][1]) - 0.01f;
    return cover;
}
#endif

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
    else if (id & 0x100) {
#if defined(SMB_SKIP_UNSEEN)
        if (m_nextCover < m_covers.size() && m_covers[m_nextCover].object == obj) {
            ++m_nextCover;
            const float below = m_nextCover < m_covers.size() ? m_covers[m_nextCover].below : D3DGraphics::SHOWN_ALL;
            g_d3dGraphics->SetHiddenBelow(below);
            if (below > -1.0f) {
                const ::Platform::GfxArea area = g_d3dGraphics->AreaInSight();
                ::Platform::Gfx_SetScissor(&area);
                DrawParallax(obj);
                ::Platform::Gfx_SetScissor(nullptr);
                return;
            }
        }
#endif
        DrawParallax(obj);
    } else if (id & 0x1000) {
        if (BandageCollected(id & 0xff))
            return;   // collected on an earlier play: not drawn
        DrawClip(obj);
    } else {
        DrawSetPiece(obj);
    }
}

// Part of 0x00490b70 and 0x0048e550: the level's bandage once the save has
// it is neither drawn nor touched (outside dev mode and saved replays,
// 0x004c25b0).
bool SMBPalette::BandageCollected(int clip) const
{
    if (clip != m_bandaidClip || g_game->m_devMode != 0 || (g_menu && g_menu->m_unk1038 != 0))
        return false;
    const LevelRecord* record = g_chapterData->Record(-1, 0xb);   // 0x00479040
    return record && (record->flags & LEVEL_BANDAGE) != 0;
}

// 0x0048ba60. (The original multiplies by the scale here, and its callers
// do so again.)
void SMBPalette::GetExtents(const TileLevelSetPiece* piece, float* half)
{
    half[0] = half[1] = 0.0f;
    int index = piece->m_id & 0xff;
    if (piece->m_id & 0x200)
        return;
    if (piece->m_id & 0x100) {
        if (index >= (int)m_parallax.size())
            return;
        Texture* texture = m_parallax[index]->GetTexture();
        half[0] = 100.0f * 1000.0f;
        half[1] = (float)(uint16_t)texture->m_height / (float)(uint16_t)texture->m_width * 1000.0f;
    } else if (piece->m_id & 0x1000) {
        FlashLibraryInstance* clip = piece->m_id & 0x2000 ? m_obstacle : m_animation;
        if (!clip || index >= clip->m_library->NumClips())
            return;
        clip->m_scale[0] = clip->m_scale[1] = 1.0f;
        clip->m_skew[0] = clip->m_skew[1] = 0.0f;
        clip->m_entry = index;
        clip->m_time = piece->m_time;
        float centre[2];
        clip->GetExtents(&half[0], &half[1], centre);
    } else if (m_setPieces && index < m_numSetPieces) {
        m_setPieces->SpriteSize(index, &half[0], &half[1]);
    }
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
    if (!layer)   // what the editor is about to place: the layer being edited
        layer = g_game->m_level->Layer(g_editor->Layer());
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

    if ((obj->m_id & 0x2000) && index == m_levelEndClip && m_levelEnded == 1 && m_pickup) {
        // Reached: Dr. Fetus taking her away.
        m_pickup->Render();
        return;
    }
    if ((obj->m_id & 0x2000) && index == m_levelEndClip && g_chapter->m_side < 2 && g_chapter->m_chapter != 9) {
        // Bandage Girl, from levelends.am (levelend2 in chapter 7). In a
        // warp zone (side 2 on) and in chapter 9 she is drawn as any other
        // obstacle instead, with the palette's own "levelend1" clip
        // (0x00491470 on). TODO: the glitch (+0x5a).
        FlashLibraryInstance* end = g_chapter->LevelChapter() == 7 ? m_levelEnd2 : m_levelEnd1;   // 0x0048b5e0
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
    if (obj->m_id & 0x2000) {
        for (const LaserClips& clips : m_laserClips) {
            if (index == clips.on || index == clips.off || index == clips.wait) {
                DrawLaser(obj);
                index = obj->m_id & 0xff;   // it may have turned on
                break;
            }
        }
    }
    if ((obj->m_id & 0x2000) && g_game->m_state != GAMESTATE_EDITOR) {
        // The editor's markers: the boss's positions (0x0048ceb0), the
        // butthole killer and the effects' emitters.
        for (int bossPos : m_bossPosClips)
            if (bossPos != -1 && bossPos == index)
                return;
        if (index == m_buttholeKillerClip || index == m_particleClip || index == m_smokeClip ||
            index == m_quakeClip)
            return;
    }
    // TODO: the entities' clips are drawn by the entities, not here; the
    // crumbling blocks' cracks (+0x2fbc ...) draw extra triangles; the
    // emitters' effects (particle, smoke, quake).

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
    // obj->m_time.
    if ((obj->m_id & 0x2000) && !ObstacleOnScreen(obj, instance)) {
        // An obstacle out of the camera's view is not drawn: its clip
        // only moves on, so its sounds (a saw shooter's shot) are not
        // played where nobody hears them, which would also keep the
        // same sound of an obstacle on screen, at the same point of the
        // same clip, from playing.
        if (g_engine->Ticked())
            instance->m_time = (float)(g_engine->TimeStep() * obj->m_speed + instance->m_time);   // 0x004f9950
    } else {
        Flash_SetSoundPosition(obj->m_position);   // 0x00502d70: its sounds play where it is
        instance->Render();
    }
    if (!g_engine->Ticked() || g_game->m_state == 2)
        obj->m_time = time;
    else
        obj->m_time = instance->m_time - obj->m_timeOffset;
    g_graphics->SetRenderState(RS_CULLMODE, 1);
}

// The visibility test of 0x00490b70: the clip's box (0x0048ba60, vtable
// +0x1c: 0x005014b0's half size, which 0x00490b70 halves again, not
// turned, centred on the object plus the box's turned centre) against the
// camera's view box (+0x144, 0x005197d0).
bool SMBPalette::ObstacleOnScreen(TileLevelSetPiece* obj, FlashLibraryInstance* instance) const
{
    // 0x0048ba60 measures the clip as placed, at the object's own time and
    // scale (not flipped).
    const float scale[2] = { instance->m_scale[0], instance->m_scale[1] };
    const float time = instance->m_time;
    instance->m_scale[0] = obj->m_scale[0];
    instance->m_scale[1] = obj->m_scale[1];
    instance->m_time = obj->m_time;
    float half[2] = { 0.0f, 0.0f };
    float centre[2] = { 0.0f, 0.0f };
    instance->GetExtents(&half[0], &half[1], centre);   // 0x005014b0
    instance->m_scale[0] = scale[0];
    instance->m_scale[1] = scale[1];
    instance->m_time = time;
    float at[2] = { obj->m_position[0] + centre[0], obj->m_position[1] + centre[1] };   // 0x004553c0
    half[0] *= 0.5f;   // 0x00455480
    half[1] *= 0.5f;
    Bounds2D box;
    box.SetBox(at, 0.0f, half);   // 0x00517c80
    const Camera& camera = GameCamera();
    float eye[2] = { camera.m_eye[0], camera.m_eye[1] };
    Bounds2D view;
    view.SetBox(eye, 0.0f, camera.m_viewHalfSize);   // +0x144 (0x00518370)
    bool seen = BoundsIntersect(view, box);   // 0x005197d0
    return seen;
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
    if (slot < 0)
        return;
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(SourceTexture(slot), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    g_graphics->ClearPixelStages();
}


// ---------------------------------------------------------------------------
// Collision

static int TileShapeOf(const LevelTile* tile)
{
    return (TileWord(tile, 1) >> 2) & 3;
}

// A tile's own turn and flip (bits 12-15 of its first word) as a matrix
// around `centre`.
static void TileTransform(Matrix44* m, const LevelTile* tile, const float* centre)
{
    uint16_t word = TileWord(tile, 0);
    float angle = QuarterTurns(word >> 12);
    float scale[2] = { 1.0f, 1.0f };
    switch (word >> 14) {
    case 1: scale[0] = -1.0f; break;
    case 2: scale[1] = -1.0f; break;
    case 3: scale[0] = -1.0f; scale[1] = -1.0f; break;
    }
    m->SetScaleRotateTranslate(scale, &angle, centre);
}

// 0x0048bba0
int SlopeCorner(const LevelTile* tile, const float* centre)
{
    if (TileShapeOf(tile) != TILESHAPE_SLOPE)
        return 5;
    Matrix44 m;
    TileTransform(&m, tile, centre);
    float corner[2] = { -kTileSize * 0.5f, kTileSize * 0.5f };
    float out[2];
    m.Transform2(out, corner, true);
    if (out[1] < centre[1])
        return centre[0] < out[0] ? 1 : 0;
    return out[0] <= centre[0] ? 2 : 3;
}

// 0x0048b650
int HalfTileSide(const LevelTile* tile, const float* centre)
{
    if (TileShapeOf(tile) != TILESHAPE_HALF)
        return 5;
    Matrix44 m;
    TileTransform(&m, tile, centre);
    float middle[2] = { 0.0f, kTileSize * 0.25f };
    float out[2];
    m.Transform2(out, middle, true);
    if (out[1] == centre[1])
        return (centre[0] < out[0] ? 1 : 0) + 2;
    if (centre[1] < out[1])
        return 0;
    return 1;
}

// The tile next to `centre` at `offset`, with its centre.
static LevelTile Neighbour(const float* centre, float dx, float dy, float* neighbourCentre)
{
    TileLevel* level = g_game->m_level;
    float at[2] = { centre[0] + dx, centre[1] + dy };
    int column, row;
    level->TileAt(at, neighbourCentre, &column, &row);
    return *level->TileAtCell(column, row);
}

static bool IsOpen(LevelTile tile)
{
    return (tile & 0xff) == 0 || ((tile >> 16) & 0xc) == 0xc;
}

// 0x0048b1e0
uint32_t TileFaces(const LevelTile* tile, const float* centre)
{
    uint32_t faces = 0;
    SlopeCorner(tile, centre);
    int half = HalfTileSide(tile, centre);
    float c[2];
    LevelTile above = Neighbour(centre, 0.0f, kTileSize, c);
    int aboveHalf = HalfTileSide(&above, c);
    if (IsOpen(above))
        faces = 2;
    LevelTile below = Neighbour(centre, 0.0f, -kTileSize, c);
    int belowHalf = HalfTileSide(&below, c);
    if (IsOpen(below))
        faces |= 1;
    LevelTile left = Neighbour(centre, -kTileSize, 0.0f, c);
    int leftHalf = HalfTileSide(&left, c);
    if (IsOpen(left))
        faces |= 8;
    LevelTile right = Neighbour(centre, kTileSize, 0.0f, c);
    int rightHalf = HalfTileSide(&right, c);
    if (IsOpen(right))
        faces |= 4;

    int shape = TileShapeOf(tile);
    auto shapeOf = [](LevelTile t) { return (int)((t >> 18) & 3); };
    if (shape == TILESHAPE_SLOPE && shapeOf(above) == TILESHAPE_SLOPE) {
        if (faces & 8)
            faces |= 0x20;
        if (faces & 4)
            faces |= 0x10;
    }
    if (shape == TILESHAPE_HALF) {
        // A half tile beside another half tile on the same side has that
        // face open too.
        if (shapeOf(above) == TILESHAPE_HALF && aboveHalf == 0 && half == 1)
            faces |= 2;
        if (shapeOf(below) == TILESHAPE_HALF && belowHalf == 1 && half == 0)
            faces |= 1;
        if (shapeOf(left) == TILESHAPE_HALF && leftHalf == 2 && half == 3)
            faces |= 8;
        if (shapeOf(right) == TILESHAPE_HALF && rightHalf == 3 && half == 2)
            faces |= 4;
        if (shapeOf(right) == TILESHAPE_HALF && half != rightHalf)
            faces |= 4;
        if (shapeOf(left) == TILESHAPE_HALF && half != leftHalf)
            faces |= 8;
    }
    if (shape == TILESHAPE_FULL) {
        if (shapeOf(right) == TILESHAPE_HALF && (rightHalf == 1 || rightHalf == 0))
            faces |= 4;
        if (shapeOf(left) == TILESHAPE_HALF && (leftHalf == 1 || leftHalf == 0))
            faces |= 8;
        if (shapeOf(below) == TILESHAPE_HALF && (belowHalf == 2 || belowHalf == 3))
            faces |= 1;
        if (shapeOf(above) == TILESHAPE_HALF && (aboveHalf == 2 || aboveHalf == 3))
            faces |= 2;
    }
    return faces;
}

// Pushes the velocity out along `n`: what moves into the face is taken
// away (and bounced back by the restitution). `along` is the velocity's
// component on the normal's axis.
static void Bounce(float* velocity, float nx, float ny, float restitution)
{
    float along[2] = { nx != 0.0f ? velocity[0] : 0.0f, ny != 0.0f ? velocity[1] : 0.0f };
    float into = along[0] * nx + along[1] * ny;   // 0x004551e0
    float j = -(into * (restitution + 1.0f));
    if (0.0f < j) {
        velocity[0] += nx * j;
        velocity[1] += ny * j;
    }
}

static float Clamp(float v, float lo, float hi)
{
    if (v > hi)
        return hi;
    if (v < lo)
        return lo;
    return v;
}

// The slope shape: a right triangle filling the half of the tile at its
// marked corner (local (-10, 10), turned and flipped with the tile). The
// floor or ceiling along the diagonal is at 45 degrees.
static int CollideSlope(const LevelTile* tile, float* pos, const float* prevPos, float* velocity,
                        const float* c, int side, float hw, float hh, float rest)
{
    const float T = kTileSize * 0.5f;
    const float E = T - 0.01f;
    Matrix44 m;
    TileTransform(&m, tile, c);
    float local[2] = { -T, T };
    float corner[2];
    m.Transform2(corner, local, true);

    switch (side) {
    case 8:
        if (corner[0] < c[0] && prevPos[0] + hw < c[0] - T) {
            // The vertical side faces the character: a wall.
            pos[0] = ((c[0] - T) - hw) - 0.01f;
            Bounce(velocity, -1.0f, 0.0f, rest);
            return 1;
        }
        if (corner[0] < c[0])
            return 0;
        if (corner[1] <= c[1]) {
            // A floor rising to the right: walk up it.
            bool low = corner[1] <= (pos[1] - hh) + E;
            float d[2] = { pos[0] + hw - c[0], pos[1] - hh - c[1] };
            if (d[0] < d[1] || !low) {
                if (low)
                    return 0;
                pos[0] = ((c[0] - T) - hw) - 0.01f;
                Bounce(velocity, -1.0f, 0.0f, rest);
                return 1;
            }
            pos[1] = Clamp(d[0], -T, T) + c[1] + hh + 0.01f;
            Bounce(velocity, 0.0f, 1.0f, rest);
            return 1;
        }
        {
            // A ceiling sloping down to the right.
            float d[2] = { pos[0] + hw - c[0], pos[1] + hh - c[1] };
            if (d[1] < -d[0])
                return 0;
            pos[0] = ((Clamp(-d[1], -T, T) + c[0]) - hw) - 0.01f;
            Bounce(velocity, -1.0f, 0.0f, rest);
            return 1;
        }

    case 4:
        if (c[0] < corner[0] && c[0] + T < prevPos[0] - hw) {
            pos[0] = c[0] + T + hw + 0.01f;
            Bounce(velocity, 1.0f, 0.0f, rest);
            return 1;
        }
        if (c[0] < corner[0])
            return 0;
        if (corner[1] <= c[1]) {
            // A floor rising to the left.
            bool low = corner[1] <= (pos[1] - hh) + E;
            float d[2] = { pos[0] - hw - c[0], pos[1] - hh - c[1] };
            if (d[1] <= -d[0] && low) {
                pos[1] = (c[1] - Clamp(d[0], -T, T)) + hh + 0.01f;
                Bounce(velocity, 0.0f, 1.0f, rest);
                return 1;
            }
            if (low)
                return 0;
            pos[0] = c[0] + T + hw + 0.01f;
            Bounce(velocity, 1.0f, 0.0f, rest);
            return 1;
        }
        {
            // A ceiling sloping down to the left. The original pushes along
            // (-1, 0) here, so the velocity is left alone.
            float d[2] = { pos[0] - hw - c[0], pos[1] + hh - c[1] };
            if (!(d[0] < d[1]))
                return 0;
            pos[0] = Clamp(d[1], -T, T) + c[0] + hw + 0.01f;
            Bounce(velocity, -1.0f, 0.0f, rest);
            return 1;
        }

    case 2:
        if (c[1] < corner[1] && c[1] + T <= prevPos[1]) {
            // Landing on the flat top.
            pos[1] = c[1] + T + hh + 0.01f;
            Bounce(velocity, 0.0f, 1.0f, rest);
            return 1;
        }
        if (!(corner[1] < c[1]))
            return 0;
        if (corner[0] <= c[0]) {
            float d[2] = { pos[0] - hw - c[0], pos[1] - hh - c[1] };
            float v = -d[0];
            if (!(d[1] <= v))
                return 0;
            pos[1] = Clamp(v, -T, T) + c[1] + hh + 0.01f;
        } else {
            float d[2] = { pos[0] + hw - c[0], pos[1] - hh - c[1] };
            if (!(d[1] <= d[0]))
                return 0;
            pos[1] = Clamp(d[0], -T, T) + c[1] + hh + 0.01f;
        }
        Bounce(velocity, 0.0f, 1.0f, rest);
        return 1;

    case 1:
        if (corner[1] < c[1]) {
            // The flat underside.
            pos[1] = ((c[1] - T) - hh) - 0.01f;
            Bounce(velocity, 0.0f, -1.0f, rest);
            return 1;
        }
        if (c[0] <= corner[0]) {
            float d[2] = { pos[0] + hw - c[0], pos[1] + hh - c[1] };
            float v = -d[0];
            if (!(v < d[1]))
                return 0;
            pos[1] = ((Clamp(v, -T, T) + c[1]) - hh) - 0.01f;
        } else {
            float d[2] = { pos[0] - hw - c[0], pos[1] + hh - c[1] };
            if (!(d[0] < d[1]))
                return 0;
            pos[1] = ((Clamp(d[0], -T, T) + c[1]) - hh) - 0.01f;
        }
        Bounce(velocity, 0.0f, -1.0f, rest);
        return 1;
    }
    return 0;
}

// The half tile: the half of the tile on the side of local (0, 5).
static int CollideHalf(const LevelTile* tile, float* pos, const float* prevPos, float* velocity,
                       const float* c, int side, float hw, float hh, float rest)
{
    const float T = kTileSize * 0.5f;
    const float Q = kTileSize * 0.25f;
    Matrix44 m;
    TileTransform(&m, tile, c);
    float local[2] = { 0.0f, Q };
    float h[2];
    m.Transform2(h, local, true);

    switch (side) {
    case 2:
        if (h[1] != c[1]) {
            float top = Q + h[1];
            if (!(pos[1] - hh <= top))
                return 0;
            pos[1] = top + hh + 0.01f;
        } else {
            if ((h[0] < c[0] || hw + pos[0] <= h[0] - Q) && (c[0] < h[0] || h[0] + Q <= pos[0] - hw))
                return 0;
            pos[1] = c[1] + T + hh + 0.01f;
        }
        Bounce(velocity, 0.0f, 1.0f, rest);
        return 1;
    case 1:
        if (h[1] == c[1]) {
            if (!((c[0] <= h[0] && h[0] - Q < hw + pos[0]) || (h[0] <= c[0] && pos[0] - hw < Q + h[0])))
                return 0;
            pos[1] = ((c[1] - T) - hh) - 0.01f;
        } else {
            float bottom = h[1] - Q;
            if (!(bottom <= hh + pos[1]))
                return 0;
            pos[1] = (bottom - hh) - 0.01f;
        }
        Bounce(velocity, 0.0f, -1.0f, rest);
        return 1;
    case 4:
        if (h[0] == c[0]) {
            if (!((c[1] <= h[1] && h[1] - Q < prevPos[1] + hh) || (h[1] <= c[1] && prevPos[1] - hh < Q + h[1])))
                return 0;
            pos[0] = c[0] + T + hw + 0.01f;
        } else {
            float right = Q + h[0];
            if (!(pos[0] - hw <= right))
                return 0;
            pos[0] = right + hw + 0.01f;
        }
        Bounce(velocity, 1.0f, 0.0f, rest);
        return 1;
    case 8:
        if (h[0] == c[0]) {
            if (!((c[1] <= h[1] && h[1] - Q < prevPos[1] + hh) || (h[1] <= c[1] && prevPos[1] - hh < Q + h[1])))
                return 0;
            pos[0] = ((c[0] - T) - hw) - 0.01f;
        } else {
            float left = h[0] - Q;
            if (!(left <= hw + pos[0]))
                return 0;
            pos[0] = (left - hw) - 0.01f;
        }
        Bounce(velocity, -1.0f, 0.0f, rest);
        return 1;
    }
    return 0;
}

// 0x0048e3b0: stores a tile's open faces in bits 6-13 of its second word
// and its slope corner or half side in bits 14-15. TODO: the tiles of the
// special group's obstacle clips (DAT_0070a3b4 +0x04, +0x0c, +0x28, +0x50)
// take the group +0x2eb0 in bits 8-11 of the first word; the rest have it
// cleared.
static void PrepareTile(TileLevel* level, LevelTile* tile, int column, int row)
{
    uint16_t& w0 = TileWord(tile, 0);
    uint16_t& w1 = TileWord(tile, 1);
    if ((w0 & 0xff) == 0) {
        w1 &= 0x3f;
        return;
    }
    float centre[2] = { level->m_origin[0] + (float)column * kTileSize + kTileSize * 0.5f,   // 0x0050c6a0
                        level->m_origin[1] + (float)row * kTileSize + kTileSize * 0.5f };
    uint32_t faces = TileFaces(tile, centre);
    w1 = (uint16_t)((w1 & 0x3f) | (faces << 6));
    int shape = (w1 & 0xc) >> 2;
    if (shape == TILESHAPE_SLOPE || shape == TILESHAPE_SMALLSLOPE)
        w1 |= (uint16_t)(SlopeCorner(tile, centre) << 14);
    else if (shape == TILESHAPE_HALF)
        w1 |= (uint16_t)(HalfTileSide(tile, centre) << 14);
}

// 0x0048e000: the palette's pass over a level just made current (`build`
// 1) or reset (0). TODO: the tile groups for the replay's ghosts.
void SMBPalette::PrepareLevel(TileLevel* level, int build)
{
    if (build == 1) {
        m_specialTiles.clear();
        m_conveyors.clear();
    }
    for (int column = 0; column < level->m_width; ++column) {
        for (int row = 0; row < level->m_height; ++row) {
            LevelTile* tile = level->TileAtCell(column, row);
            PrepareTile(level, tile, column, row);   // 0x0048e3b0
            int id = *tile & 0xff;
            if (build == 1 && IsSpecialTile(id)) {
                SpecialTile special;
                special.tile = tile;
                special.position[0] = level->m_origin[0] + (float)column * kTileSize + kTileSize * 0.5f;   // 0x0050c6a0
                special.position[1] = level->m_origin[1] + (float)row * kTileSize + kTileSize * 0.5f;
                special.id = id;
                special.column = column;
                special.row = row;
                m_specialTiles.push_back(special);
            } else if (build == 1 && id == m_conveyorTile) {
                ConveyorBelt conveyor;
                conveyor.tile = tile;
                m_conveyors.push_back(conveyor);
            }
        }
    }
}

// 0x0048cee0
bool SMBPalette::IsSpecialTile(int id) const
{
    return id == m_crumbleTile || id == m_lockTile || id == m_onOffTile || id == m_missileTile;
}

// 0x00489d20
SMBPalette::SpecialTile* SMBPalette::FindSpecialTile(const LevelTile* tile)
{
    for (SpecialTile& special : m_specialTiles)
        if (special.tile == tile)
            return &special;
    return nullptr;
}

// 0x0048cd40. The original tells the special tiles by a group number
// PrepareTile writes into the tile (+0x2eb0); this version by their tile
// number, or by being in the list once taken out. (The replay's ghost
// copies, +0xda8, are TODO.)
bool SMBPalette::BlocksLight(const LevelTile* tile)
{
    int id = *tile & 0xff;
    if (id == 0)
        return false;
    if (!IsSpecialTile(id))
        return true;
    SpecialTile* special = FindSpecialTile(tile);
    if (!special)
        return false;
    return special->state == SPECIALTILE_WHOLE || special->state == SPECIALTILE_TOUCHED;
}

// 0x0048ded0
void SMBPalette::RemoveTile(SpecialTile& special)
{
    uint16_t& w0 = TileWord(special.tile, 0);
    uint16_t& w1 = TileWord(special.tile, 1);
    w1 &= 0x3f;
    w0 &= 0xff00;
    m_tilesChanged = 1;
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    // DAT_00681530: right, up, left, down.
    static const int kNeighbours[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    for (const auto& n : kNeighbours) {
        int column = special.column + n[0], row = special.row + n[1];
        PrepareTile(level, level->TileAtCell(column, row), column, row);
    }
}

// 0x00495760: the special tiles' part. A touched crumbling block breaks
// after half a second, a missile's block at once. TODO: the locks (the
// key's timers at +0x2374, with a camera shake) and the on/off blocks
// (+0x23a8). Once a tile has gone or come back (+0x58) the lights'
// shadows are rebuilt (0x0046f080).
void SMBPalette::Update()
{
    float step = g_engine ? (float)g_engine->TimeStep() : 0.0f;   // 0x004f9950
    UpdateSwitches(step);
    for (SpecialTile& special : m_specialTiles) {
        if (special.id != m_crumbleTile && special.id != m_missileTile) {
            // A lock tile (or another kind the queue spreads to) whose
            // turn has come breaks, with a small shake for a lock.
            for (LockBreak& entry : m_lockBreaks) {
                if (entry.tile != special.tile)
                    continue;
                entry.timer -= step;
                if (entry.timer > 0.0f)
                    continue;
                if (entry.type == m_lockTile)
                    LevelCamera().Shake(0.75f, 0.1f);   // 0x00462980
                special.state = SPECIALTILE_BREAKING;
                special.clipTime = 0.0f;
                RemoveTile(special);   // 0x0048ded0
                break;
            }
            // An on/off block that has gone comes back when its turn comes.
            for (LockBreak& entry : m_appearQueue) {
                if (entry.tile != special.tile || special.state != SPECIALTILE_GONE)
                    continue;
                entry.timer -= step;
                if (entry.timer > 0.0f)
                    continue;
                special.state = SPECIALTILE_RETURNING;
                special.clipTime = 0.0f;
                break;
            }
            continue;
        }
        if (special.state != SPECIALTILE_TOUCHED)
            continue;
        special.timer -= step;
        if (special.timer > 0.0f && special.id != m_missileTile)
            continue;
        special.state = SPECIALTILE_BREAKING;
        RemoveTile(special);
    }
    UpdateLocks();
    UpdateAppear();
    if (m_tilesChanged == 1) {
        if (g_game->m_lighting)
            g_game->m_lighting->MarkDirty();
        m_tilesChanged = 0;
    }
    UpdateShooters(step);
    UpdateLasers(step);
    UpdateKeys(step);
    UpdatePortals();
    UpdateEmitters();
}

// The rest of the locks' part of 0x00495760: each queued tile that has
// gone queues its neighbours (right, left, below, above) that have the
// same tile number and are still there, with the same interval; then the
// tiles that have gone leave the queue (0x00490770).
void SMBPalette::UpdateLocks()
{
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    auto present = [](const LevelTile* tile) { return (TileWord(tile, 1) & 0xffc0) != 0; };
    size_t count = m_lockBreaks.size();
    for (size_t i = 0; i < count; ++i) {
        LockBreak entry = m_lockBreaks[i];
        if (present(entry.tile))
            continue;
        int column = 0, row = 0;
        level->CellOf(entry.tile, &column, &row);   // 0x0050c4e0
        LevelTile* neighbours[4] = {
            level->TileAtCell(column + 1, row, 0), level->TileAtCell(column - 1, row, 0),
            level->TileAtCell(column, row - 1, 0), level->TileAtCell(column, row + 1, 0),
        };
        for (LevelTile* n : neighbours) {
            if (n == entry.tile || !present(n) || (int)(*n & 0xff) != entry.type)
                continue;
            bool queued = false;
            for (const LockBreak& other : m_lockBreaks)
                if (other.tile == n)
                    queued = true;
            if (queued)
                continue;
            LockBreak next;
            next.tile = n;
            next.timer = entry.interval;
            next.interval = entry.interval;
            next.type = entry.type;
            m_lockBreaks.push_back(next);
        }
    }
    for (size_t i = 0; i < m_lockBreaks.size();) {
        if (!present(m_lockBreaks[i].tile))
            m_lockBreaks.erase(m_lockBreaks.begin() + i);
        else
            ++i;
    }
}

static void SetClip(TileLevelSetPiece* obj, int clip);

// The switches' part of 0x00495760: idle -> in (when pressed, or after
// its wait unless its start is -1 or less) -> on -> out (unless held)
// -> idle. Each clip starts from its beginning.
void SMBPalette::UpdateSwitches(float step)
{
    for (Switch& sw : m_switches) {
        TileLevelSetPiece* obj = sw.obj;
        if (sw.timer <= 0.0f || sw.pressed == 1) {
            int clip = obj->m_id & 0xff;
            if (clip == m_switchClips.idle) {
                if (sw.start > -1.0f || sw.pressed == 1) {
                    sw.timer = m_switchClips.inTime;
                    SetClip(obj, m_switchClips.in);
                    obj->m_time = 0.0f;
                    StartLockBreak(obj, m_onOffTile);   // 0x00483bb0
                    sw.pressed = 0;
                }
            } else if (clip == m_switchClips.on && sw.held == 0) {
                sw.timer = m_switchClips.outTime;
                SetClip(obj, m_switchClips.out);
                obj->m_time = 0.0f;
                StartAppear(obj, m_onOffTile);   // 0x00483ac0
            } else if (clip == m_switchClips.in) {
                sw.timer = sw.onTime;
                SetClip(obj, m_switchClips.on);
                obj->m_time = 0.0f;
            } else if (clip == m_switchClips.out) {
                sw.timer = sw.offTime;
                SetClip(obj, m_switchClips.idle);
                obj->m_time = 0.0f;
            }
        }
        sw.timer -= step;
    }
}

// The on/off blocks' part of 0x00495760 after the locks': each queued
// block that has gone queues the special tiles beside it (right, left,
// below, above) not queued yet, with the same interval; then the blocks
// back in place leave the queue, one search from the start each.
void SMBPalette::UpdateAppear()
{
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    auto present = [](const LevelTile* tile) { return (TileWord(tile, 1) & 0xffc0) != 0; };
    size_t count = m_appearQueue.size();
    for (size_t i = 0; i < count; ++i) {
        LockBreak entry = m_appearQueue[i];
        if (present(entry.tile))
            continue;
        int column = 0, row = 0;
        level->CellOf(entry.tile, &column, &row);   // 0x0050c4e0
        LevelTile* neighbours[4] = {
            level->TileAtCell(column + 1, row, 0), level->TileAtCell(column - 1, row, 0),
            level->TileAtCell(column, row + 1, 0), level->TileAtCell(column, row - 1, 0),
        };
        for (LevelTile* n : neighbours) {
            if (n == entry.tile || !FindSpecialTile(n))   // 0x0048d3f0
                continue;
            bool queued = false;   // 0x004850e0
            for (const LockBreak& other : m_appearQueue)
                if (other.tile == n)
                    queued = true;
            if (queued)
                continue;
            LockBreak next;
            next.tile = n;
            next.timer = entry.interval;
            next.interval = entry.interval;
            next.type = entry.type;
            m_appearQueue.push_back(next);
        }
    }
    for (;;) {
        size_t i = 0;
        while (i < m_appearQueue.size() && (int)(*m_appearQueue[i].tile & 0xff) != m_onOffTile)
            ++i;
        if (i == m_appearQueue.size())
            break;
        m_appearQueue.erase(m_appearQueue.begin() + i);   // 0x00490770
        m_tilesChanged = 1;
    }
}

// 0x00484600: the first dead shot leaves the shooter 20 units out along
// its aim. `type` is the kind of shot (FIRE_*), not the shooter's type:
// the update passes 0 for both shooters, 2 for a cannon and 3 for a
// turret. A turret fires every way it faces, one shot after another while
// it has dead ones: five in all, the last the way the first went.
void SMBPalette::Fire(Shooter& shooter, int type)
{
    enum { FIRE_STRAIGHT = 0, FIRE_CANNON = 2, FIRE_TURRET = 3, FIRE_BUTTHOLE = 4, FIRE_LAUNCHER2 = 5 };
    const float kHalfPi = 1.5707964f;
    for (int turn = 0;; ++turn) {
        Shot* shot = nullptr;
        for (Shot& s : shooter.shots) {
            if (s.state == SHOT_DEAD) {
                shot = &s;
                break;
            }
        }
        if (!shot)
            return;
        if (shot->trail)
            shot->trail->Restart();   // vtable +0x0c
        if (shot->sparks)
            shot->sparks->Reset();
        shot->state = SHOT_FLYING;
        TileLevelSetPiece* obj = shooter.obj;
        float angle = obj->m_rotation;
        if (type == FIRE_CANNON || type == FIRE_LAUNCHER2)
            angle += kHalfPi;
        else if (type == FIRE_TURRET)
            angle += (float)turn * kHalfPi;
        float dir[2] = { cosf(angle), sinf(angle) };   // 0x005d0500 / 0x005d06c0
        if (type == FIRE_TURRET) {
            shot->m_dirty = 1;
            shot->rotation = angle - kHalfPi;
        }
        float pos[2] = { obj->m_position[0] + dir[0] * 20.0f, obj->m_position[1] + dir[1] * 20.0f };
        float speed = 360.0f;
        if (type == FIRE_CANNON)
            speed = 400.0f;
        else if (type == FIRE_BUTTHOLE)
            speed = (float)obj->m_shotSpeed + 400.0f;
        else if (type == FIRE_LAUNCHER2)
            speed = 200.0f;
        shot->m_dirty = 1;
        shot->m_position[0] = pos[0];
        shot->m_position[1] = pos[1];
        shot->m_velocity[0] = dir[0] * speed;
        shot->m_velocity[1] = dir[1] * speed;
        shot->m_drag = 0.0f;   // +0x78 (and +0x74)
        shot->clipTime = 0.0f;
        shot->type = type;
        if (type != FIRE_TURRET || turn >= 4)
            return;
    }
}

static void SetClip(TileLevelSetPiece* obj, int clip)
{
    obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (clip & 0xff));
}

// 0x00455260 then 0x00455550: `v` made one long (left alone when 0).
static void Normalize(float* v)
{
    float length = sqrtf(v[0] * v[0] + v[1] * v[1]);
    if (0.0f < length) {
        float inverse = 1.0f / length;
        v[0] *= inverse;
        v[1] *= inverse;
    }
}

// The part of 0x00495760 before a shot moves: the "buttholekiller" clip
// is placed at each such object and tested against a circle of radius 10
// at the shot (0x00502120).
bool SMBPalette::InButtholeKiller(const Shot& shot)
{
    FlashLibraryInstance* clip = m_obstacle;
    if (!clip)
        return false;
    Bounds2D circle;
    circle.SetCircle(shot.m_position, 10.0f);
    for (TileLevelSetPiece* killer : m_buttholeKillers) {
        clip->m_position[0] = killer->m_position[0];
        clip->m_position[1] = killer->m_position[1];
        clip->m_position[2] = killer->m_position[2];
        clip->m_unk30 = killer->m_position[3];
        clip->m_scale[0] = killer->m_scale[0];
        clip->m_scale[1] = killer->m_scale[1];
        clip->m_skew[0] = clip->m_skew[1] = killer->m_rotation;
        clip->m_entry = m_buttholeKillerClip;
        clip->m_time = 0.0f;
        clip->m_speed = 1.0f;
        if (clip->HitTest(circle))
            return true;
    }
    return false;
}

// The shooters' part of 0x00495760. Once a shooter's start delay has run
// out its shots move each step:
//  - shooter1, shooter2 and turret shots fly straight and break on the
//    first tile they hit;
//  - a butthole's shots fall (550 a second, from the step after they
//    leave), bounce off tiles and platforms at half speed and spin, and
//    only go when they leave the level or reach a "buttholekiller";
//  - the launchers' missiles steer to the player (harder the further they
//    face from it) and break on a tile with a shake, a launcher2's into
//    six little demons. They touch tiles as the player does, so they
//    crumble the crumbling and missile blocks.
// A shot over a "buttholekiller" or off the level is gone.
// The shooter goes idle -> shoot (the shot leaves when the clip ends) ->
// reload -> idle, waiting its interval (one second when 0) between shots.
// A shooter2 or launcher only shoots when it has seen the player on two
// checks in a row, and turns to it while it has a shot to spare; a turret
// turns an eighth of a round while it reloads.
// A missile's trail gets a point each step, also while it breaks; a
// straight shot bursts into ten sparks where it breaks.
// A butthole's shot goes through the portals, like Meat Boy (0x0048e550
// with the check mask 0x40, which leaves only them).
void SMBPalette::UpdateShooters(float step)
{
    const float kHalfPi = 1.5707964f;
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    MeatBoyCharactor* player = g_game->m_player;   // 0x0046b3a0
    for (Shooter& shooter : m_shooters) {
        TileLevelSetPiece* obj = shooter.obj;
        const ShooterClips& clips = m_shooterClips[shooter.type];
        shooter.delay -= step;
        if (shooter.delay > 0.0f)
            continue;
        for (Shot& shot : shooter.shots) {
            if (shot.trail) {
                if (shot.state != SHOT_DEAD)
                    shot.trail->AddPoint(shot.m_position);   // 0x0051c330
                shot.trail->Build();                         // vtable +0x08
            }
            if (shot.sparks) {
                shot.sparks->m_level = level;
                shot.sparks->Update();
            }
            if (shot.state != SHOT_FLYING) {
                if ((shooter.type == SHOOTER_LAUNCHER || shooter.type == SHOOTER_LAUNCHER2 ||
                     shooter.type == SHOOTER_SHOOTER2) && shooter.canSee == 1 && player) {
                    float toPlayer[2] = { player->m_position[0] - obj->m_position[0],
                                          player->m_position[1] - obj->m_position[1] };
                    Normalize(toPlayer);
                    float aim = (float)atan2((double)toPlayer[1], (double)toPlayer[0]);   // 0x005cffca
                    obj->m_rotation = shooter.type == SHOOTER_SHOOTER2 ? aim : aim - kHalfPi;
                }
                continue;
            }
            if (!level->Contains(shot.m_position)) {   // 0x0050c9d0
                shot.state = SHOT_DEAD;
                continue;
            }
            if (InButtholeKiller(shot)) {
                shot.state = SHOT_DEAD;
                continue;
            }
            TileContacts contacts;
            contacts.skipWallTiles = 1;
            switch (shooter.type) {
            case SHOOTER_SHOOTER1:
            case SHOOTER_SHOOTER2:
            case SHOOTER_TURRET:
                shot.Integrate(step);   // 0x005177b0
                level->Collide(&shot, &contacts);   // 0x0050e230
                if (contacts.ySide != 0 || contacts.xSide != 0) {
                    shot.state = SHOT_BREAKING;
                    if (shot.sparks) {
                        shot.sparks->m_enabled = 1;
                        shot.sparks->Reset();
                        shot.sparks->SetPosition(shot.m_position);
                    }
                    shot.clipTime = 0.0f;
                }
                break;
            case SHOOTER_BUTTHOLE: {
                shot.Integrate(step);
                shot.m_acceleration[1] = -550.0f;
                shot.m_restitution = 0.5f;
                shot.m_halfSize[0] = clips.ammoSize * obj->m_scale[0];   // 0x004554b0
                shot.m_halfSize[1] = clips.ammoSize * obj->m_scale[1];
                shot.m_dirty = 1;
                level->Collide(&shot, &contacts);
                TileContacts none;
                none.skipWallTiles = 1;
                CollidePlatforms(&shot, &contacts, &none);   // 0x0048f000
                uint32_t mask = m_checkMask;
                m_checkMask = PALCHECK_REPLAY;
                Bounds2D box;
                box.SetBox(shot.m_position, 0.0f, shot.m_halfSize);
                CheckHazards(&shot, box);   // 0x0048e550
                m_checkMask = mask;
                shot.m_dirty = 1;
                shot.rotation += shot.m_velocity[0] <= 0.0f ? 0.05f : -0.05f;
                break;
            }
            case SHOOTER_LAUNCHER:
            case SHOOTER_LAUNCHER2: {
                if (!player)
                    break;
                float toPlayer[2] = { player->m_position[0] - shot.m_position[0],
                                      player->m_position[1] - shot.m_position[1] };
                Normalize(toPlayer);
                shot.m_drag = 0.0f;   // +0x78 (and +0x74)
                float heading[2] = { shot.m_velocity[0], shot.m_velocity[1] };
                Normalize(heading);
                float facing = heading[0] * toPlayer[0] + heading[1] * toPlayer[1];   // 0x004551e0
                float push = (float)fabs((double)facing - 1.0) + 1.0f;
                float pull[2] = { toPlayer[0] * 750.0f, toPlayer[1] * 750.0f };   // 0x00455450
                shot.m_acceleration[0] = pull[0] * push;
                shot.m_acceleration[1] = pull[1] * push;
                shot.m_dirty = 1;
                shot.rotation = (float)atan2((double)heading[1], (double)heading[0]) - kHalfPi;
                shot.Integrate(step);
                m_checkMask |= 0x81;
                level->Collide(&shot, &contacts);
                m_checkMask &= ~0x80u;
                if (contacts.ySide == 0 && contacts.xSide == 0)
                    break;
                shot.state = SHOT_BREAKING;
                shot.clipTime = 0.0f;
                shot.m_dirty = 1;
                shot.rotation = (float)RandomInt(0, 314) / 100.0f;   // 0x00452f00
                LevelCamera().Shake(5.0f, 0.2f);   // 0x00462980
                if (shooter.type == SHOOTER_LAUNCHER2)
                    SpawnFragments(shot.m_position, contacts, obj);
                break;
            }
            }
        }

        shooter.timer -= step;
        if (shooter.state == SHOOTER_IDLE) {
            if (shooter.timer > 0.0f)
                continue;
            int sawBefore = shooter.canSee;
            if (shooter.type == SHOOTER_SHOOTER1 || shooter.type == SHOOTER_BUTTHOLE ||
                shooter.type == SHOOTER_TURRET) {
                sawBefore = 1;
                shooter.canSee = 1;
            } else {
                float blocked[2];
                shooter.canSee = player ? level->LineOfSight(obj->m_position, player->m_position, blocked) : 0;   // 0x0050eb00
            }
            if (shooter.canSee == 1 && sawBefore == 1) {
                shooter.state = SHOOTER_SHOOTING;
                SetClip(obj, clips.shoot);
            }
            // Looked again after the cannon's shoot length (+0x2f78),
            // whatever the type and whether or not it shot.
            obj->m_time = 0.0f;
            shooter.timer = m_shooterClips[SHOOTER_LAUNCHER].shootTime;
        } else if (shooter.state == SHOOTER_SHOOTING) {
            if (clips.shootTime <= obj->m_time) {
                shooter.state = SHOOTER_RELOADING;
                obj->m_time = 0.0f;
                SetClip(obj, clips.reload);
                // The kind of shot by shooter type (0x00498e1c on).
                static const int kFireKind[6] = { 0, 0, 3, 2, 4, 5 };
                Fire(shooter, kFireKind[shooter.type]);
            }
        } else if (shooter.state == SHOOTER_RELOADING) {
            if (shooter.type == SHOOTER_TURRET)
                obj->m_rotation += 0.7853982f / (clips.reloadTime / (step * obj->m_speed));
            if (obj->m_time < clips.reloadTime)
                continue;
            SetClip(obj, clips.idle);
            if (shooter.type == SHOOTER_TURRET) {
                obj->m_rotation = shooter.unk0c;
                shooter.unk0c += 0.7853982f;
            }
            shooter.timer = obj->m_interval == 0.0f ? 1.0f : obj->m_interval;
            shooter.state = SHOOTER_IDLE;
        }
    }
    UpdateFragments(step);
}

// ---------------------------------------------------------------------------
// The lasers

void SMBPalette::FreeLasers()
{
    for (Laser& laser : m_lasers) {
        if (!laser.beam)
            continue;
        delete laser.beam->streams[0];
        delete laser.beam;   // 0x00508e30
    }
    m_lasers.clear();
}

// Where the beam of a laser starts and stops: from the laser, along its
// turn (backwards when flipped across), as far as the level's diagonal,
// cut short by the first solid tile (0x0050eb00).
static void AimBeam(TileLevelSetPiece* obj, float* start, float* end, TileLevel* level)
{
    const float tile = 20.0f;   // DAT_006f94c4
    float w = (float)level->Width() * tile, h = (float)level->Height() * tile;
    float length = (float)sqrt((double)(w * w + h * h));
    unsigned bits = (obj->m_id >> 10) & 3;
    if (bits == 1 || bits == 3)
        length *= -1.0f;
    float c = cosf(obj->m_rotation), s = sinf(obj->m_rotation);   // 0x00451a40 / 0x00452520
    start[0] = obj->m_position[0];
    start[1] = obj->m_position[1];
    float target[2] = { length * c + start[0], length * s + start[1] };   // 0x004553c0
    level->LineOfSight(start, target, end);
}

// The lasers' part of 0x00495760. A homing laser turns a share of the way
// to the player each frame (1 / obj->m_shotSpeed, or a tenth), the way
// whose cosine (rounded up to thousandths) matches the player's.
void SMBPalette::UpdateLasers(float step)
{
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    MeatBoyCharactor* player = g_game->m_player;   // 0x0046b3a0
    for (Laser& laser : m_lasers) {
        TileLevelSetPiece* obj = laser.obj;
        laser.timer += step;
        if (laser.type == 1 && player) {
            float rot = obj->m_rotation;
            float toPlayer[2] = { player->m_position[0] - obj->m_position[0],
                                  player->m_position[1] - obj->m_position[1] };
            Normalize(toPlayer);
            float facing[2] = { cosf(rot), sinf(rot) };
            float dot = toPlayer[0] * facing[0] + toPlayer[1] * facing[1];
            float angle = (float)acos((double)dot);   // 0x005cffe0
            float plus = (float)(ceil((double)((float)cos((double)(angle + rot)) * 1000.0f)) / 1000.0);   // 0x005d06c0, 0x005cfdf0
            float minus = (float)(ceil((double)((float)cos((double)(rot - angle)) * 1000.0f)) / 1000.0);
            float aim = (float)atan2((double)toPlayer[1], (double)toPlayer[0]);   // 0x005cffca
            float want = (float)(ceil((double)((float)cos((double)aim) * 1000.0f)) / 1000.0);
            float share = 0.1f;
            if (obj->m_shotSpeed != 0)
                share = 1.0f / (float)obj->m_shotSpeed;
            if (plus == want)
                obj->m_rotation = share * angle + obj->m_rotation;
            else if (minus == want)
                obj->m_rotation = obj->m_rotation - share * angle;
        }
        const LaserClips& clips = m_laserClips[laser.type];
        if (laser.state == LASER_OFF) {
            if (laser.timer > obj->m_interval) {
                laser.state = LASER_WAIT;
                laser.timer = 0.0f;
                obj->m_time = 0.0f;
                SetClip(obj, clips.wait);
            }
            if (laser.type == 1)
                AimBeam(obj, laser.start, laser.end, level);
        } else if (laser.state == LASER_ON || laser.state == LASER_WAIT) {
            AimBeam(obj, laser.start, laser.end, level);
            if (laser.state == LASER_ON && laser.timer > obj->m_unk40) {
                laser.state = LASER_OFF;
                laser.timer = 0.0f;
                SetClip(obj, clips.off);
            }
        }
    }
}

// A colour as the beam's D3DCOLOR (each channel * 255, truncated; 0x0046bfd0).
static uint32_t PackBeamColour(float r, float g, float b, float a)
{
    uint32_t ir = (uint32_t)(int)(r * 255.0f), ig = (uint32_t)(int)(g * 255.0f);
    uint32_t ib = (uint32_t)(int)(b * 255.0f), ia = (uint32_t)(int)(a * 255.0f);
    return (ia & 0xff) << 24 | (ir & 0xff) << 16 | (ig & 0xff) << 8 | (ib & 0xff);
}

// The lasers' part of 0x00490b70. A beam that is on is 2.5 units wide
// (1.5 homing) plus up to one more at random, 225/255 opaque at its
// middle; warming up (or a homing laser off) it is 1 wide and 100/255.
// Its colour takes turns: red and pink for a laser, red, yellow and white
// for a homing laser.
void SMBPalette::DrawLaser(TileLevelSetPiece* obj)
{
    Laser* found = nullptr;
    for (Laser& laser : m_lasers) {
        if (laser.obj == obj) {
            found = &laser;
            break;
        }
    }
    if (!found)
        return;
    Laser& laser = *found;
    if (laser.state == LASER_WAIT && m_laserWaitTime * obj->m_speed <= obj->m_time) {
        laser.state = LASER_ON;
        obj->m_time = 0.0f;
        laser.timer = 0.0f;
        SetClip(obj, m_laserClips[laser.type].on);
    }
    if (!(laser.state == LASER_ON || laser.state == LASER_WAIT || laser.type == 1) || !laser.beam)
        return;
    VertexBuffer* buffer = laser.beam->streams[0];
    float* v = (float*)VertexBuffer_Lock(buffer);   // 0x00515e60
    if (!v)
        return;
    float dir[2] = { laser.end[0] - laser.start[0], laser.end[1] - laser.start[1] };
    float length = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
    if (length > 0.0f) {
        dir[0] *= 1.0f / length;
        dir[1] *= 1.0f / length;
    }
    float width = laser.type == 1 ? 1.5f : 2.5f;
    uint8_t alpha = 0xe1;
    if (laser.state == LASER_ON) {
        width = (float)RandomInt(0, 100) / 100.0f + width;   // 0x00452f00
    } else {
        width = 1.0f;
        alpha = 100;
    }
    float across[2] = { -(dir[1] * width), dir[0] * width };
    uint32_t edge = PackBeamColour(1.0f, 1.0f, 1.0f, 0.0f);
    uint32_t middle = PackBeamColour(1.0f, 1.0f, 1.0f, (float)alpha / 255.0f);
    const float points[6][2] = {
        { laser.start[0] + across[0], laser.start[1] + across[1] },
        { laser.end[0] + across[0], laser.end[1] + across[1] },
        { laser.start[0], laser.start[1] },
        { laser.end[0], laser.end[1] },
        { laser.start[0] - across[0], laser.start[1] - across[1] },
        { laser.end[0] - across[0], laser.end[1] - across[1] },
    };
    for (int i = 0; i < 6; ++i) {
        v[i * 3 + 0] = points[i][0];
        v[i * 3 + 1] = points[i][1];
        uint32_t colour = (i == 2 || i == 3) ? middle : edge;
        memcpy(&v[i * 3 + 2], &colour, 4);
    }
    VertexBuffer_Unlock(buffer);   // 0x00515f50
    g_graphics->EditMatrix(0).SetIdentity();   // 0x004f2690, 0x00450920
    g_graphics->ClearPixelStages();
    g_graphics->SetPixelStage(4, 0, 1, 0, 3, 3);
    static const float kRed[4] = { 1.0f, 0.0f, 0.0f, 1.0f };      // DAT_006f6bec
    static const float kYellow[4] = { 1.0f, 1.0f, 0.0f, 1.0f };   // DAT_006f6bdc
    static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };    // DAT_006f6bac
    static const float kPink[4] = { 1.0f, 0.2f, 0.2f, 1.0f };
    if (laser.type == 0) {
        if (laser.colourStep == 0)
            g_graphics->SetPixelConstant(0, kPink);
        else if (laser.colourStep == 1)
            g_graphics->SetPixelConstant(0, kRed);
        if (++laser.colourStep > 1)
            laser.colourStep = 0;
    } else {
        if (laser.colourStep == 0)
            g_graphics->SetPixelConstant(0, kRed);
        else if (laser.colourStep == 1)
            g_graphics->SetPixelConstant(0, kYellow);
        else if (laser.colourStep == 2)
            g_graphics->SetPixelConstant(0, kWhite);
        uint32_t next = laser.colourStep + 1;
        laser.colourStep = next > 2 ? 0 : next;
    }
    g_graphics->Draw(laser.beam, nullptr);   // 0x004f2390
}

// 0x004942b0: away from the side the missile hit (up off a floor, down
// off a ceiling, sideways off a wall), the six fanned over half a round.
void SMBPalette::SpawnFragments(const float* pos, const TileContacts& contacts, TileLevelSetPiece* owner)
{
    float angle = 0.0f;
    if (contacts.ySide == 1)
        angle = 3.1415927f;
    if (contacts.xSide == 4)
        angle = -1.5707964f;
    else if (contacts.xSide == 8)
        angle = 1.5707964f;
    for (int i = 0; i < 6; ++i) {
        Fragment fragment;
        fragment.owner = owner;
        fragment.m_dirty = 1;
        fragment.m_position[0] = pos[0];
        fragment.m_position[1] = pos[1];
        fragment.m_velocity[0] = (float)cos((double)angle) * 300.0f;   // 0x005d0500
        fragment.m_velocity[1] = (float)sin((double)angle) * 300.0f;   // 0x005d06c0
        fragment.rotation = angle;
        m_fragments.push_back(fragment);
        angle += 0.62831855f;
    }
}

// 0x0049a970: each little demon flies on; one that touches a tile goes.
// The original keeps one contacts record for the whole list, so once one
// has hit, every one after it goes too, and after taking one out it goes
// on from the second (the first when it took out the first), moving those
// again. Both are kept.
void SMBPalette::UpdateFragments(float step)
{
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    TileContacts contacts;
    contacts.skipWallTiles = 1;
    for (int i = 0; i < (int)m_fragments.size(); ++i) {
        Fragment& fragment = m_fragments[i];
        fragment.Integrate(step);
        level->Collide(&fragment, &contacts);
        if (contacts.xSide != 0 || contacts.ySide != 0) {
            m_fragments.erase(m_fragments.begin() + i);   // 0x00490840
            i = i - 1 < 0 ? i - 1 : 0;
        }
    }
}

// 0x00490970: each little demon of a launcher on `layer`, at scale 1,
// turned the way it flies.
void SMBPalette::DrawFragments(LevelRenderLayer* layer)
{
    FlashLibraryInstance* clip = m_obstacle;
    if (!clip)
        return;
    for (Fragment& fragment : m_fragments) {
        if ((LevelRenderLayer*)fragment.owner->m_layer != layer)
            continue;
        clip->m_position[0] = fragment.m_position[0];
        clip->m_position[1] = fragment.m_position[1];
        clip->m_scale[0] = clip->m_scale[1] = 1.0f;
        clip->m_skew[0] = clip->m_skew[1] = fragment.rotation;
        clip->m_entry = m_littleDemonClip;
        clip->m_time = fragment.clipTime;
        clip->Render();
        fragment.clipTime = clip->m_time;
    }
}

// The shooters' part of 0x00494500, on every layer: each shot of the
// shooters placed on `layer`, flying (turned as it flies) or breaking
// (its break clip once, then it is dead), then the little demons.
void SMBPalette::DrawShots(LevelRenderLayer* layer)
{
    for (Shooter& shooter : m_shooters) {
        TileLevelSetPiece* obj = shooter.obj;
        if ((LevelRenderLayer*)obj->m_layer != layer)
            continue;
        int flyClip = m_shooterClips[shooter.type].ammo;
        int breakClip = m_shooterClips[shooter.type].ammoBreak;
        for (Shot& shot : shooter.shots) {
            if (shot.state == SHOT_DEAD)
                continue;
            FlashLibraryInstance* clip = m_obstacle;
            clip->m_position[0] = shot.m_position[0];
            clip->m_position[1] = shot.m_position[1];
            clip->m_scale[0] = obj->m_scale[0];
            clip->m_scale[1] = obj->m_scale[1];
            if (shot.state == SHOT_FLYING) {
                clip->m_skew[0] = clip->m_skew[1] = shot.rotation;
                clip->m_entry = flyClip;
            } else {
                // A straight shot breaks upright.
                float turn = (shooter.type == SHOOTER_SHOOTER1 || shooter.type == SHOOTER_SHOOTER2 ||
                              shooter.type == SHOOTER_TURRET) ? 0.0f : shot.rotation;
                clip->m_skew[0] = clip->m_skew[1] = turn;
                clip->m_entry = breakClip;
            }
            clip->m_time = shot.clipTime;
            clip->m_speed = 1.0f;   // left as the last draw set it in the original
            g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
            g_graphics->SetRenderState(RS_ZFUNC, 7);
            g_graphics->SetRenderState(RS_CULLMODE, 0);
            if (shot.trail)
                shot.trail->Draw();
            if (shot.sparks && shot.state == SHOT_BREAKING)
                shot.sparks->Draw();
            shot.soundPosition[0] = shot.m_position[0];
            shot.soundPosition[1] = shot.m_position[1];
            Flash_SetSoundPosition(shot.soundPosition);   // 0x00502d70
            clip->Render();
            shot.clipTime = clip->m_time;
            if (shot.state == SHOT_BREAKING && !clip->IsPlaying()) {   // 0x005028e0
                shot.state = SHOT_DEAD;
                if (shot.sparks)
                    shot.sparks->m_enabled = 0;
            }
        }
    }
    DrawFragments(layer);
}

// Part of 0x00494500: the belt clip over each conveyor tile in the camera's
// view, turned with the tile; every belt's time moves on, on screen or not.
void SMBPalette::DrawConveyors()
{
    TileLevel* level = g_game->m_level;
    if (!level || m_conveyors.empty())
        return;
    const Camera& camera = GameCamera();
    float corner[4] = {};
    const float lowNdc[2] = { -1.0f, -1.0f };
    const float highNdc[2] = { 1.0f, 1.0f };
    int lowColumn, lowRow, highColumn, highRow;
    camera.ScreenToWorld(corner, lowNdc, 0.0f);   // 0x005046c0
    level->TileAt(corner, &lowColumn, &lowRow);   // 0x0050c560
    camera.ScreenToWorld(corner, highNdc, 0.0f);
    level->TileAt(corner, &highColumn, &highRow);
    // The original compares them as 16-bit numbers, the screen's corners in
    // either order of rows as the camera has them.
    FlashLibraryInstance* clip = m_obstacle;
    for (ConveyorBelt& conveyor : m_conveyors) {
        int column, row;
        level->CellOf(conveyor.tile, &column, &row);   // 0x0050c4e0
        if (lowColumn <= column && column <= highColumn && highRow <= row && row <= lowRow) {
            clip->m_position[0] = level->m_origin[0] + (float)column * kTileSize + kTileSize * 0.5f;   // 0x0050c6a0
            clip->m_position[1] = level->m_origin[1] + (float)row * kTileSize + kTileSize * 0.5f;
            clip->m_scale[0] = clip->m_scale[1] = 1.0f;
            float turn = QuarterTurns(TileWord(conveyor.tile, 0) >> 12);
            clip->m_skew[0] = clip->m_skew[1] = turn;
            clip->m_entry = m_conveyorClip;
            clip->m_time = conveyor.time;
            clip->Render();
        }
        conveyor.time = (float)(g_engine->TimeStep() + conveyor.time);   // 0x004f9950
    }
}

// 0x00494500: the special tiles' part, on layer 0 outside the editor. A
// whole tile is drawn again over the layer; a breaking one plays its
// type's break clip, then is gone; a returning one plays the appear clip
// and is back. TODO: the editor's overlay of the special tiles (+0xda8).
void SMBPalette::DrawLayerExtras(int layerIndex)
{
    if (!m_obstacle)
        return;
    if (TileLevel* level = g_game->m_level)
        DrawShots(level->Layer(layerIndex));   // 0x0050fb80
    // TODO: 0x00490970.
    if (TileLevel* level = g_game->m_level)
        DrawEmitters(level->Layer(layerIndex));
    if (layerIndex != 0 || g_game->m_state == GAMESTATE_EDITOR)
        return;
    DrawConveyors();
    BeginTiles();
    for (SpecialTile& special : m_specialTiles) {
        if (special.state == SPECIALTILE_WHOLE || special.state == SPECIALTILE_TOUCHED) {
            g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
            g_graphics->SetRenderState(RS_ZFUNC, 7);
            g_graphics->SetRenderState(RS_CULLMODE, 0);
            m_lastTile = 0xffffffff;
            DrawTile(special.tile, special.position);
            continue;
        }
        if (special.state != SPECIALTILE_BREAKING && special.state != SPECIALTILE_RETURNING)
            continue;
        FlashLibraryInstance* clip = m_obstacle;
        clip->m_position[0] = special.position[0];
        clip->m_position[1] = special.position[1];
        clip->m_position[2] = special.position[2];
        clip->m_unk30 = special.position[3];
        clip->m_scale[0] = clip->m_scale[1] = 1.0f;
        clip->m_skew[0] = clip->m_skew[1] = 0.0f;
        if (special.state == SPECIALTILE_BREAKING) {
            if (special.id == m_crumbleTile)
                clip->m_entry = m_crumbleBreakClip;
            else if (special.id == m_lockTile)
                clip->m_entry = m_lockBreakClip;
            else if (special.id == m_onOffTile)
                clip->m_entry = m_onOffDisappearClip;
            else
                clip->m_entry = m_missileBlockClip;
        } else {
            clip->m_entry = m_onOffAppearClip;
        }
        clip->m_time = special.clipTime;
        clip->m_speed = 1.0f;
        g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
        g_graphics->SetRenderState(RS_ZFUNC, 7);
        g_graphics->SetRenderState(RS_CULLMODE, 0);
        // Its sounds (the crumble, the block going or coming back) play
        // where the tile is, not where the shared clip was last drawn.
        Flash_SetSoundPosition(special.position);   // 0x00502d70
        clip->Render();
        special.clipTime = clip->m_time;
        if (clip->IsPlaying())   // 0x005028e0
            continue;
        if (special.state == SPECIALTILE_BREAKING) {
            special.state = SPECIALTILE_GONE;
        } else {
            // An on/off block back in place.
            special.state = SPECIALTILE_WHOLE;
            uint16_t& w0 = TileWord(special.tile, 0);
            uint16_t& w1 = TileWord(special.tile, 1);
            w0 = (uint16_t)((w0 & 0xff00) | (m_onOffTile & 0xff));
            w1 = (uint16_t)((special.faces << 6) | (w1 & 0x3f));
            m_tilesChanged = 1;
        }
    }
    EndTiles();
}

// 0x00486160, and inside 0x004864e0: `tile` is touched, by a side or by
// holding on to it. A crumbling block starts to break; a missile's block
// only when a missile touches it (check 0x80), together with the ones
// above, below, left and right of it.
void SMBPalette::TouchTile(LevelTile* tile)
{
    if (!(m_checkMask & 1))
        return;
    SpecialTile* special = FindSpecialTile(tile);
    if (!special || special->state != SPECIALTILE_WHOLE)
        return;
    if (special->id == m_crumbleTile) {
        special->state = SPECIALTILE_TOUCHED;
        return;
    }
    TileLevel* level = g_game->m_level;
    if (special->id != m_missileTile || !(m_checkMask & 0x80) || !level)
        return;
    special->state = SPECIALTILE_TOUCHED;
    int column, row;
    level->TileAt(special->position, &column, &row);
    static const int kNext[4][2] = { { 0, 1 }, { 0, -1 }, { -1, 0 }, { 1, 0 } };
    for (const int* next : kNext) {
        LevelTile* other = level->TileAtCell(column + next[0], row + next[1]);
        if (!other || (int)(*other & 0xff) != m_missileTile)
            continue;
        SpecialTile* neighbour = FindSpecialTile(other);
        if (neighbour && neighbour->state == SPECIALTILE_WHOLE)
            neighbour->state = SPECIALTILE_TOUCHED;
    }
}

// 0x004864e0 (on the TilePalette part, palette + 8). A special tile that
// is breaking or gone is passed through; a crumbling block (or a
// missile's block) hit on a side starts to break. TODO: the tile groups
// of the replay's ghosts (+0xda8 / +0xdac, each ghost with its own
// special tiles) and the switch blocks' group (+0x2eb0).
int SMBPalette::CollideTile(LevelTile* tile, float* pos, const float* prevPos, float* velocity,
                            SceneObject2D* obj, const float* centre, int side, int useTileMask)
{
    if ((*tile & 0xff) == 0 || (*tile & 0xc0000) == 0xc0000)
        return 0;
    uint32_t faces = TileFaces(tile, centre);
    if (useTileMask == 1)
        faces = TileWord(tile, 1) >> 6;
    if (((uint32_t)side & faces) == 0)
        return 0;
    const float* half = obj->HalfSize();
    float hw = half[0], hh = half[1];
    float rest = obj->m_restitution;
    float T = kTileSize * 0.5f;

    // A slope or half tile is treated as a box on a side its neighbours
    // close.
    bool asBox = ((faces & 0x20) && side == 8) || ((faces & 0x10) && side == 4) ||
                 ((faces & 0x40) && side == 1) || ((faces & 0x80) && side == 2);
    int shape = TileShapeOf(tile);
    if (shape == TILESHAPE_HALF && !asBox)
        return CollideHalf(tile, pos, prevPos, velocity, centre, side, hw, hh, rest);
    if (shape == TILESHAPE_SLOPE && !asBox)
        return CollideSlope(tile, pos, prevPos, velocity, centre, side, hw, hh, rest);
    if (shape == TILESHAPE_SMALLSLOPE && !asBox)
        return 0;

    SpecialTile* special = FindSpecialTile(tile);
    if (special && (special->state == SPECIALTILE_BREAKING || special->state == SPECIALTILE_GONE))
        return 0;
    if (side == 1 || side == 2 || side == 4 || side == 8)
        TouchTile(tile);

    switch (side) {
    case 8:
        pos[0] = ((centre[0] - T) - hw) - 0.01f;
        Bounce(velocity, -1.0f, 0.0f, rest);
        return 1;
    case 4:
        pos[0] = centre[0] + T + hw + 0.01f;
        Bounce(velocity, 1.0f, 0.0f, rest);
        return 1;
    case 1:
        pos[1] = ((centre[1] - T) - hh) - 0.01f;
        Bounce(velocity, 0.0f, -1.0f, rest);
        return 1;
    case 2:
        pos[1] = centre[1] + T + hh + 0.01f;
        Bounce(velocity, 0.0f, 1.0f, rest);
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// The current palette

static SMBPalette* g_palette = nullptr;   // DAT_0070a22c

// 0x00469430
SMBPalette* SMBPalette_Load(const char* name)
{
    if (g_palette && g_palette->Name() == name)
        return g_palette;
    SMBPalette* next = PalettePreload_Take(name);
    if (!next)
        PalettePreload_Drop();
    delete g_palette;
    g_palette = nullptr;
    g_palette = next ? next : new SMBPalette(name);
    return g_palette;
}

SMBPalette* SMBPalette_Current()
{
    return g_palette;
}

SMBAnimals* Animals_Current()
{
    return g_palette ? g_palette->Animals() : nullptr;
}

// ---------------------------------------------------------------------------
// The level's end

// 0x00466670: Dr. Fetus has taken Bandage Girl away.
static void OnPickupDone(FlashLibraryInstance*, void*)
{
    g_game->PickupDone();
}

// 0x00482b10: Bandage Girl is reached (`girl` is her object; the original
// takes its index, -1 for the last one hit). Dr. Fetus takes her away in
// her place, at her position and facing.
void SMBPalette::ReachGoal(TileLevelSetPiece* girl)
{
    if (!girl)
        girl = m_goal;
    if (!girl)
        return;
    m_goal = girl;
    float flip[2];
    ObjectFlip(girl->m_id, &flip[0], &flip[1]);
    std::vector<FlashLibraryInstance*>& pickups = g_chapter->LevelChapter() == 7 ? m_pickups2 : m_pickups;   // 0x0048b5e0
    if (!pickups.empty()) {
        m_pickup = pickups[RandomInt(0, (int)pickups.size() - 1)];
        m_pickup->m_position[0] = girl->m_position[0];
        m_pickup->m_position[1] = girl->m_position[1];
        m_pickup->m_position[2] = girl->m_position[2];
        m_pickup->m_unk30 = girl->m_position[3];
        m_pickup->m_scale[0] = girl->m_scale[0] * flip[0];
        m_pickup->m_scale[1] = girl->m_scale[1] * flip[1];
        m_pickup->m_skew[0] = girl->m_rotation;
        m_pickup->m_skew[1] = girl->m_rotation;
        m_pickup->Restart();   // 0x00503900
        ClipEvent event;
        event.callback = OnPickupDone;
        event.clip = m_pickup;
        ClipEvents_Add(event);   // 0x004fffa0
    }
    m_levelEnded = 1;
    if (g_game->m_devMode == 1)
        g_hud->StopTimer(1);   // 0x004609f0
    g_game->LevelComplete(0);   // 0x00466250
}

// 0x00493270 (part)
void SMBPalette::ResetLevel()
{
    m_levelEnded = 0;
    if (LevelPaths* paths = LevelPaths::Current())
        paths->Reset();   // 0x00514f40
    m_glitchWarp = g_chapterData->RollGlitchWarp() ? 1 : 0;   // 0x004787e0
    // The obstacles' clips start over, their sounds stopped, turned as
    // placed; a goal, bandage, warp or key that was taken is back.
    for (size_t i = 0; i < m_obstacles.size(); ++i) {
        TileLevelSetPiece* obj = m_obstacles[i];
        if (!obj)
            continue;
        // TODO: 0x00502f70 drops the clip events that point at obj->m_time.
        if (g_audio)
            g_audio->StopAtPosition(obj->m_position);   // 0x004fc590
        obj->m_time = 0.0f;
        obj->m_rotation = m_obstacleRotations[i];
        int clip = obj->m_id & 0xff;
        for (const ObstacleType& type : m_obstacleTypes) {
            if ((clip == type.next || clip == type.clip) && (type.flags & OBSTACLE_SOLID)) {
                obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (type.clip & 0xff));
                break;
            }
        }
    }
    // The special tiles back as they were.
    for (SpecialTile& special : m_specialTiles) {
        special.state = SPECIALTILE_WHOLE;
        TileWord(special.tile, 0) = (uint16_t)((TileWord(special.tile, 0) & 0xff00) | (special.id & 0xff));
        special.timer = 0.5f;
        special.clipTime = 0.0f;
    }
    // The shooters idle and their shots gone, no little demons; a turret
    // turns next an eighth of a round on from where it is.
    m_fragments.clear();
    for (Shooter& shooter : m_shooters) {
        shooter.state = SHOOTER_IDLE;
        TileLevelSetPiece* obj = shooter.obj;
        SetClip(obj, m_shooterClips[shooter.type].idle);
        if (shooter.type == SHOOTER_TURRET)
            shooter.unk0c = obj->m_rotation + 0.7853982f;
        shooter.timer = obj->m_interval == 0.0f ? 1.0f : obj->m_interval;
        shooter.delay = (float)obj->m_delay / 1000.0f;
        for (Shot& shot : shooter.shots) {
            if (g_audio)
                g_audio->StopAtPosition(shot.soundPosition);   // 0x004fc590
            shot.state = SHOT_DEAD;
            shot.clipTime = 0.0f;
        }
    }
    // The lasers off, their clips too.
    for (Laser& laser : m_lasers) {
        laser.state = LASER_OFF;
        laser.timer = 0.0f;
        SetClip(laser.obj, m_laserClips[laser.type].off);
    }
    // The portals idle.
    for (PortalPair& pair : m_portals) {
        for (int i = 0; i < 2; ++i) {
            pair.state[i] = 0;
            SetClip(pair.obj[i], m_portalIdleClip);
        }
    }
    // The switches idle again, waiting their start time; no blocks coming
    // back.
    m_appearQueue.clear();
    for (Switch& sw : m_switches) {
        sw.timer = sw.start;
        sw.pressed = 0;
        SetClip(sw.obj, m_switchClips.idle);
    }
    // The keys back where they were; no lock breaking.
    for (KeySlot& key : m_keys) {
        if (!key.obj)
            continue;
        key.obj->m_id = (uint16_t)((key.obj->m_id & 0xff00) | (m_keyClip & 0xff));
        ResetKey(key);
    }
    m_lockBreaks.clear();
    if (TileLevel* level = g_game->m_level)
        PrepareLevel(level, 0);   // 0x0048e000(0)
    for (SpecialTile& special : m_specialTiles)
        special.faces = TileWord(special.tile, 1) >> 6;
    if (g_game->m_lighting)
        g_game->m_lighting->MarkDirty();   // 0x0046f080
}

// 0x0048b760
const SMBPalette::Transition* SMBPalette::StartTransition()
{
    if (m_transitions.empty())
        return nullptr;
    m_transition = &m_transitions[RandomInt(0, (int)m_transitions.size() - 1)];
    return m_transition;
}

// 0x0048b9c0
const SMBPalette::Transition* SMBPalette::CurrentTransition()
{
    if (!m_transition && !m_transitions.empty())
        m_transition = &m_transitions[RandomInt(0, (int)m_transitions.size() - 1)];
    return m_transition;
}

} // namespace SMB_1
