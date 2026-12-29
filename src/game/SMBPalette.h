// SMBPalette (SuperMeatBoy\Src\SMBPalette.cpp): a level palette, the
// LevelPalettes/<name>.lp file and everything it loads: the tile sheet,
// the backgrounds and parallax strips, the set piece atlas, and the
// animation and obstacle clip libraries. 0x3010 bytes in the original.
//
// Only what drawing a level needs is rebuilt so far; the obstacle clip
// table the entities use (+0x1d84 onwards: saws, missiles, switches ...),
// the transition, animal and pickup libraries are TODO.
#pragma once

#include "engine/LevelBase.h"
#include "engine/SceneObject2D.h"
#include "engine/Bounds.h"
#include "engine/PropertiesFile.h"
#include "engine/Texture.h"
#include "engine/VertexBuffer.h"

#include <string>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class SMBAnimals;
class FlashLibraryInstance;
class ParticleEmitter;
class RibbonEmitter;
class Sprite;

// One row of the palette's obstacle table (0x28 bytes at +0xde4; count
// +0x1d84): what touching an obstacle clip does.
struct ObstacleType
{
    int      clip = -1;       // +0x00 the clip touched
    int      next = -1;       // +0x04 the clip it turns into (or the next "alt" clip)
    int      base = -1;       // +0x08 the clip an "alt" clip belongs to
    uint32_t flags = 0;       // +0x24 OBSTACLE_*
};

enum ObstacleFlag
{
    OBSTACLE_DEADLY   = 0x001,
    OBSTACLE_GOAL     = 0x002,   // Bandage Girl
    OBSTACLE_SOLID    = 0x004,   // not a hazard (the level end, pickups, warps)
    OBSTACLE_BANDAGE  = 0x008,   // collected: turns into `next`
    OBSTACLE_WARP     = 0x010,
    OBSTACLE_ALT      = 0x020,   // an "<name>alt<i>" frame of a hazard
    OBSTACLE_KEY      = 0x040,
    OBSTACLE_SWITCH   = 0x080,
    OBSTACLE_ALT2     = 0x100,
};

// The palette's check mask (+0xdb4), set by the character each step
// (0x00489d10(0x3f)).
enum PaletteCheck
{
    PALCHECK_GOAL     = 0x02,
    PALCHECK_HAZARDS  = 0x04,
    PALCHECK_WARPS    = 0x08,
    PALCHECK_PICKUPS  = 0x10,   // bandages and keys
    PALCHECK_PORTALS  = 0x20,
    PALCHECK_REPLAY   = 0x40,
};

class SMBPalette : public TilePalette
{
public:
    // 0x0047dc00: logs "P1: Loading Palette: %s".
    explicit SMBPalette(const char* name);
    // 0x00482a30 -> 0x00481010
    ~SMBPalette() override;

    const std::string& Name() const { return m_name; }

    // TilePalette
    void BeginTiles() override;                                        // 0x0051c0f0
    void EndTiles() override;                                          // 0x0051c0d0
    void DrawTile(const LevelTile* tile, const float* pos) override;   // 0x00491e60
#if defined(SMB_TILE_BATCHES)
    void AddTile(const LevelTile* tile, const float* pos) override;
    void FlushTiles() override;
#endif
#if defined(SMB_HIDE_COVERED)
    void AddHiddenTile(const LevelTile* tile, const float* pos) override;
    bool IsSolid(const LevelTile* tile) override;
#endif
#if defined(SMB_SKIP_UNSEEN)
    void FindCovers(const LevelRenderLayer* layer) override;
#endif
    void DrawObject(TileLevelSetPiece* object, int unused) override;   // 0x00490b70
    // 0x0048e000: works out the tiles' open faces; with `build` (a new
    // level) also lists its special tiles.
    void PrepareLevel(TileLevel* level, int build = 1);
    // 0x00494500 (vtable +0x18): on layer 0, the special tiles' break and
    // appear clips. TODO: the entities drawn on each layer.
    void DrawLayerExtras(int layerIndex) override;
    // 0x00495760: the palette's step, before the player's. Only the
    // special tiles' part is rebuilt (TODO: the obstacle types' timers,
    // the entities, the switch blocks and the portals).
    void Update();
    // 0x0048d540: an object on a path turns with it, except a cannon
    // (which keeps aiming).
    int  TurnsOnPath(const TileLevelSetPiece* object) const override;
    int  CollideTile(LevelTile* tile, float* pos, const float* prevPos, float* velocity,
                     SceneObject2D* obj, const float* centre, int side, int useTileMask) override;   // 0x004864e0

    // 0x00489e10: collects the level's obstacle clips. TODO: the entities
    // it builds from the other objects (saws on rails, shooters, ...).
    void BuildObstacles(TileLevel* level);
    void AddBossMarker(TileLevelSetPiece* obj, int index);
    // 0x00486160: a crumbling block that is touched starts to break.
    void TouchTile(LevelTile* tile);
    // 0x00489d10
    void AddChecks(uint32_t mask) { m_checkMask |= mask; }
    // 0x00489cf0
    void ClearChecks(uint32_t mask) { m_checkMask &= ~mask; }
    // 0x0048e550: whether `mover`'s hazard box `box` is touching
    // something deadly. Reaching Bandage Girl ends the level from here.
    bool CheckHazards(SceneObject2D* mover, const Bounds2D& box);
    // 0x0048f000: the moving platforms push `mover` out (the way its own
    // move and their move say) and carry it. `in` is what the level's
    // tiles did this step; the platforms' hits go to `out`. 1 when one
    // carries it.
    int  CollidePlatforms(SceneObject2D* mover, TileContacts* out, const TileContacts* in);
    // 0x0048fc00: 1 when `point` is in one of the platforms' tiles, whose
    // centre goes to `centre`.
    int  PlatformAt(const float* point, float* centre);
    // +0xdb8: Bandage Girl was reached.
    bool LevelEnded() const { return m_levelEnded != 0; }
    // +0x2e48: the level's animals and their clips.
    SMBAnimals* Animals() const { return m_animals; }
    // 0x00482b10: Bandage Girl is reached (NULL: the one reached last, as
    // the replay's winning ghost does).
    void ReachGoal(TileLevelSetPiece* girl);
    // The part of 0x00493270 rebuilt: the level as it started (Bandage
    // Girl and the special tiles back), after a death and for the replay.
    // TODO: the obstacles' types, the bandages and the entities.
    void ResetLevel();
    // The editor's part: how many there are of each thing it places.
    int  NumTiles() const { return m_numTiles; }
    int  NumSetPieces() const { return m_numSetPieces; }
    int  NumParallax() const { return (int)m_parallax.size(); }
    int  NumAnimations() const { return m_numAnimations; }
    int  NumObstacles() const { return m_numObstacles; }
    FlashLibrary* ObstacleLibrary() const { return m_obstacleLibrary; }
    // 0x0048ba60 (vtable +0x1c): half the size of what `piece` shows, at
    // scale 1.
    void GetExtents(const TileLevelSetPiece* piece, float* half);
    // 0x0048cd40: whether `tile` stops light (any tile but the special
    // ones that have broken or are out).
    bool BlocksLight(const LevelTile* tile);
    // Whether `clip` is the level's bandage and the save already has it.
    bool BandageCollected(int clip) const;

    // A special tile (0x28 bytes; the list at +0x2be4, count +0x2bfc,
    // data +0x2c0c): one of the tile sheet's last cells, which breaks.
    struct SpecialTile
    {
        int        state = 0;           // +0x00 SPECIALTILE_*
        float      timer = 0.5f;        // +0x04 seconds left once touched
        LevelTile* tile = nullptr;      // +0x08
        float      position[4] = {};    // +0x0c its centre
        float      clipTime = 0.0f;     // +0x1c of the break / appear clip
        int        id = 0;              // +0x20 its tile index
        uint32_t   faces = 0;           // +0x24 its open faces, kept for its return
        int        column = 0, row = 0; // (the original finds them from the tile, 0x0050c4e0)
    };
    enum
    {
        SPECIALTILE_WHOLE = 0,
        SPECIALTILE_TOUCHED = 1,    // breaks when its timer runs out
        SPECIALTILE_BREAKING = 2,   // its break clip plays; the tile is gone
        SPECIALTILE_RETURNING = 3,  // its appear clip plays (the on/off blocks)
        SPECIALTILE_GONE = 4,
    };

    enum
    {
        SHOT_FLYING = 0,
        SHOT_BREAKING = 1,   // its break clip plays where it hit
        SHOT_DEAD = 2,
    };
    enum
    {
        SHOOTER_IDLE = 0,
        SHOOTER_SHOOTING = 1,   // the shoot clip plays; the shot leaves at its end
        SHOOTER_RELOADING = 2,
    };
    enum
    {
        SHOOTER_SHOOTER1 = 0,   // "shooter1": straight shots
        SHOOTER_SHOOTER2 = 1,   // "shooter2": turns to the player it sees, straight shots
        SHOOTER_TURRET = 2,     // "turret1"
        SHOOTER_LAUNCHER = 3,   // "cannon": homing missiles, every way it faces
        SHOOTER_BUTTHOLE = 4,   // shots that fall and bounce
        SHOOTER_LAUNCHER2 = 5,  // "launcher2": homing missiles that burst into little demons
    };

    // A shooter's shot (0xf8 bytes, constructor 0x00480640): a mover with
    // a box of 1 x 1.
    struct Shot : public SceneObject2D
    {
        Shot() { m_halfSize[0] = m_halfSize[1] = 1.0f; }
        float rotation = 0.0f;          // +0xbc drawn turned by this
        int   state = SHOT_DEAD;        // +0xd8 SHOT_*
        float clipTime = 0.0f;          // +0xdc of the ammo or break clip
        int   type = 0;                 // +0xf0 the shooter's type
        float soundPosition[4] = {};    // +0xe0 (x, y, 0, 0) where its clip's sounds play
        // +0xf4 (one pointer): a missile's smoke trail, or the sparks a
        // straight shot breaks into. Made at medium and high detail, freed
        // by FreeShooters; a butthole's shots have neither.
        RibbonEmitter*   trail = nullptr;
        ParticleEmitter* sparks = nullptr;
    };
    // A key (0xec bytes; six at +0x1dd4): it falls and bounces until it
    // is picked up.
    struct KeySlot
    {
        TileLevelSetPiece* obj = nullptr;   // +0x00 NULL: a free slot
        int   lockColumn = 0;           // +0x04 obj->m_delay: the cell its locks start from
        int   lockRow = 0;              // +0x08 obj->m_shotSpeed
        SceneObject2D body;             // +0x0c
        float start[2] = {};            // +0xe4 where the level put it
    };
    // A tile of a lock waiting to break (0x14 bytes; the list at +0x2374,
    // data +0x2384). Once it has gone, its neighbours of the same tile
    // number follow, `interval` seconds apart.
    struct LockBreak
    {
        LevelTile* tile = nullptr;      // +0x00
        float timer = 0.0f;             // +0x08
        float interval = 0.0f;          // +0x0c
        int   type = 0;                 // +0x10 the tile number that spreads
    };

    // An object that fires (0x9d4 bytes, 0x004805e0; the list at +0x2c18,
    // count +0x2c30, data +0x2c40).
    struct Shooter
    {
        TileLevelSetPiece* obj = nullptr;   // +0x00
        float timer = 1.0f;             // +0x04 until the next shot
        float delay = 0.0f;             // +0x08 until it starts (obj->m_delay)
        float unk0c = 0.0f;             // +0x0c a turret's next angle
        int   state = SHOOTER_IDLE;     // +0x10 SHOOTER_*
        int   type = SHOOTER_SHOOTER1;  // +0x14
        int   canSee = 0;               // +0x18 the player is in its sight
        float unk20 = 1.0f;             // +0x20
        Shot  shots[10];                // +0x24
    };

    // A level-to-level transition: the clip that covers the screen and
    // the one that uncovers it ("trans<n>-1" / "trans<n>-2").
    struct Transition
    {
        FlashLibraryInstance* in = nullptr;
        FlashLibraryInstance* out = nullptr;
    };
    // 0x0048b760: picks one of the transitions at random.
    const Transition* StartTransition();
    // 0x0048b9c0: the transition picked (one at random if none was).
    const Transition* CurrentTransition();
    // +0xe8: the transition library (the warp zones' lives, game over
    // and outro clips are in it too).
    FlashLibrary* TransitionLibrary() const { return m_transLibrary; }

    // 0x0048cee0: whether a tile index is one of the special tiles.
    bool IsSpecialTile(int id) const;
    // The conveyor belt tile's number (+0x2eb4).
    int ConveyorTile() const { return m_conveyorTile; }

private:
    // 0x00488410: the vertex streams, tile sheet, backgrounds, parallax
    // strips and set pieces (again after a device reset in the original).
    void CreateGraphics();

#if defined(SMB_SKIP_UNSEEN)
    // The parallax strips from the layer that is drawn on, in their order,
    // and below what height of the viewport it and the later ones hide all.
    struct Cover { const TileLevelSetPiece* object; float below; bool opaque; };
    std::vector<Cover> m_covers;
    size_t             m_nextCover = 0;
    Cover CoverOf(const TileLevelSetPiece* object) const;
#endif
    // DrawTile up to the draw; returns the tile's shape.
    VertexStream* SetUpTile(const LevelTile* tile, const float* pos);
#if defined(SMB_TILE_BATCHES)
    void DrawBatch();
    // 7.5 KB of vertices, which a PS3 takes along with its commands.
    enum { BATCH_TILES = 80, TILE_FLOATS = 6 * 4, KNOWN_TILES = 256 };
    // The vertices of a tile around its centre, by its number.
    struct TileShape { LevelTile tile; int numVertices; bool solid; float vertices[TILE_FLOATS]; };
    const TileShape& ShapeOf(LevelTile tile);
    std::vector<TileShape> m_tileShapes;
    std::vector<float>     m_batch;
    VertexStream*          m_batchStream = nullptr;
    LevelTile              m_batchLast = 0;
    float                  m_batchLastPos[2] = {};
#endif

    void DrawBackground(TileLevelSetPiece* obj);
    void DrawParallax(TileLevelSetPiece* obj);
    void DrawClip(TileLevelSetPiece* obj);
    void DrawSetPiece(TileLevelSetPiece* obj);
    // The obstacle table part of 0x0047dc00.
    void LoadObstacleTypes();
    void AddObstacleType(int clip, int next, int base, uint32_t flags);

    std::string    m_name;
    uint32_t       m_lastTile = 0xffffffff;      // +0x24 the tile bound last
    TileSheet*     m_tiles = nullptr;            // +0x2c
    std::vector<Sprite*> m_parallax;             // +0x30 (count +0x44)
    std::vector<Sprite*> m_backgrounds;          // +0x34 (count +0x40)
    int            m_numTiles = 0;               // +0x38 "numtiles"
    int            m_numSetPieces = 0;           // +0x3c
    int            m_numAnimations = 0;          // +0x48
    int            m_numObstacles = 0;           // +0x4c
    int            m_tileSlot = 0;               // +0x54 texture slot of the tile sheet
    TextureAtlas*  m_setPieces = nullptr;        // +0x5c
    FlashLibrary*  m_animationLibrary = nullptr; // +0x60 "animation"
    FlashLibraryInstance* m_animation = nullptr; // +0x64
    FlashLibrary*  m_obstacleLibrary = nullptr;  // +0x68 "obstacles"
    FlashLibraryInstance* m_obstacle = nullptr;  // +0x6c
    FlashLibraryInstance* m_obstacle2 = nullptr; // +0x70
    FlashLibrary*  m_pickupLibrary = nullptr;    // +0x74 "Pickup" animationpackage (then drfetuspickup2.am)
    std::vector<FlashLibraryInstance*> m_pickups;   // +0x90 Dr. Fetus taking Bandage Girl, one per "numpickups"
    std::vector<FlashLibraryInstance*> m_pickups2;  // +0xc4 the same in chapter 7 (drfetuspickup2.am)
    FlashLibrary*  m_pickupLibrary2 = nullptr;   // the original reuses +0x74 and never frees the first
    SMBAnimals*    m_animals = nullptr;          // +0x2e48 "animals" (0x004d4f50)
    FlashLibraryInstance* m_pickup = nullptr;    // +0xe0 the one playing
    TileLevelSetPiece* m_goal = nullptr;         // the Bandage Girl last reached (the original keeps her index)
    FlashLibraryInstance* m_glitch = nullptr;    // +0xe4 "glitch" (levelends.am)
    FlashLibrary*  m_transLibrary = nullptr;     // +0xe8 "transition" animationpackage
    std::vector<Transition> m_transitions;       // +0xec (count +0x104, data +0x114)
    const Transition* m_transition = nullptr;    // +0x120
    PropertiesFile* m_file = nullptr;            // +0xda4
    std::string    m_folder;                     // +0xdbc "<pc>/LevelPalettes/"
    VertexStream*  m_halfTile = nullptr;         // +0xdd4 top half
    VertexStream*  m_fullTile = nullptr;         // +0xdd8 g_fullscreenQuad
    VertexStream*  m_triangle = nullptr;         // +0xddc
    VertexStream*  m_smallTriangle = nullptr;    // +0xde0
    FlashLibrary*  m_levelEndLibrary = nullptr;  // +0x2e4c levelends.am
    FlashLibraryInstance* m_levelEnd1 = nullptr; // +0x2e50 Bandage Girl
    FlashLibraryInstance* m_levelEnd2 = nullptr; // +0x2e54 (in chapter 7)
    int            m_levelEndClip = -1;          // +0x2e94 "levelend1" in the obstacles (DAT_0070a3b4 points here)
    int            m_bandaidClip = -1;           // +0x2eec "bandaid"
    int            m_bandaidPickupClip = -1;     // +0x2ef0 "bandaidpickup"
    int            m_warpClip = -1;              // +0x2efc
    int            m_warpCloseClip = -1;         // +0x2f00 "warp close"
    int            m_keyClip = -1;               // +0x2ea8
    int            m_keyPickupClip = -1;         // +0x2eac "keypickup"
    int            m_portalIdleClip = -1;        // +0x2fe4 "portalidle"
    int            m_bossPosClips[10] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };         // +0x2d50 "bosspos0".. (-1 past the last)
    int            m_buttholeKillerClip = -1;    // +0x2ef8 "buttholekiller"
    int            m_particleClip = -1;          // +0x3000 "particle": an effect's marker
    int            m_smokeClip = -1;             // +0x3004 "smoke"
    int            m_quakeClip = -1;             // +0x3008 "quake"
    int            m_portalEnterClip = -1;       // +0x2fe8 "portalenter"
    int            m_portalExitClip = -1;        // +0x2fec "portalexit"
    float          m_portalEnterTime = 0.0f;     // +0x2ff0 the enter clip's length
    float          m_portalExitTime = 0.0f;      // +0x2ff4 the exit clip's length
    // Two portals that lead to each other (0x10 bytes; the list at
    // +0x2de0, count +0x2df8, data +0x2e08), paired in the level's order.
    // Each plays its enter or exit clip once (state 1 / 2) then idles.
    struct PortalPair
    {
        TileLevelSetPiece* obj[2] = {};   // +0x00, +0x04
        int state[2] = {};                // +0x08, +0x0c
    };
    std::vector<PortalPair> m_portals;
    // 0x0048fe40: `mover` touched portal `obj`: it comes out of the other
    // one. Returns false when `obj` is in no pair.
    bool EnterPortal(SceneObject2D* mover, TileLevelSetPiece* obj);
public:

    // A fan (0x24 bytes, list +0x2cb4): its axis, its two edges' ends
    // either side of it and the way it blows, all turned with the object.
    // The object's +0x3c is its power, +0x40 how far it blows.
    struct Fan
    {
        TileLevelSetPiece* obj = nullptr;   // +0x00
        float axis[2] = {};                 // +0x04 (1, 0) turned
        float left[2] = {};                 // +0x0c (-half width, 0) turned
        float right[2] = {};                // +0x14 (half width, 0) turned
        float blow[2] = {};                 // +0x1c (0, 1) turned
    };
    // 0x004852e0: the fans' and the orbs' pushes on `character` this step
    // (added to its acceleration); true when one pushed.
    bool ApplyForces(SceneObject2D* character);
    // 0x00485160: an orb (gravity vortex) pulls towards its centre: its
    // +0x3c (outer force) between its radii +0x48 and +0x44, its +0x40
    // (inner force) inside the inner one, both fading to nothing at the
    // edge.
    static bool OrbForce(SceneObject2D* character, const TileLevelSetPiece* orb);
    // 0x00485820: a conveyor belt tile carries a character touching it.
    // Its quarter turn picks the way: 0 sets this step's push to 200 to
    // the right, 2 to the left; 1 adds 1200 up to its acceleration, 3
    // 1200 down. True when `tile` is a belt.
    bool PushFromConveyor(const LevelTile* tile, SceneObject2D* character) const;
    std::vector<Fan> m_fans;                       // +0x2cb4
    std::vector<TileLevelSetPiece*> m_orbs;        // +0x2e14
private:
    // 0x0049a8c0 for each pair.
    void UpdatePortals();

    // The effects the particle, smoke and quake markers make (the list at
    // +0x2e5c, count +0x2e74, data +0x2e84): each with the marker it
    // follows. Sparks and smoke are only made at high and medium detail.
    struct EmitterEntry
    {
        ParticleEmitter*   emitter = nullptr;   // +0x00
        TileLevelSetPiece* obj = nullptr;       // +0x04
    };
    std::vector<EmitterEntry> m_emitters;
    FlashLibraryInstance* m_smokeSprite = nullptr;   // +0x2e58 the obstacles' "smoke" clip
    void FreeEmitters();
    // The end of 0x00495760: each follows its marker and steps (not at
    // low detail).
    void UpdateEmitters();
    // Part of 0x00494500: the effects whose marker is on `layer`.
    void DrawEmitters(LevelRenderLayer* layer);

    // The special tiles: the tile sheet's last five cells (0x0047dc00).
    int            m_crumbleTile = -1;           // +0x2e98 numtiles: breaks half a second after a touch
    int            m_crumbleBreakClip = -1;      // +0x2e9c "breakblock1break"
    int            m_lockTile = -1;              // +0x2ea0 numtiles - 1: a key's lock
    int            m_lockBreakClip = -1;         // +0x2ea4 "lockbreak"
    int            m_conveyorTile = -1;          // +0x2eb4 numtiles - 2: a conveyor belt
    int            m_onOffTile = -1;             // +0x2ebc numtiles - 3
    int            m_onOffDisappearClip = -1;    // +0x2ec0 "onoffdisappear"
    int            m_onOffAppearClip = -1;       // +0x2ec4 "onoffappear"
    int            m_missileTile = -1;           // +0x2ee4 numtiles - 4: breaks when a missile hits it
    int            m_missileBlockClip = -1;      // +0x2ee8 "missileblock"
    std::vector<SpecialTile> m_specialTiles;     // +0x2be4
    // A conveyor belt tile and the time of its belt clip (8 bytes, the list
    // at +0x2d90): 0x00494500 plays "convayer" over each one on screen.
    struct ConveyorBelt
    {
        LevelTile* tile = nullptr;      // +0x00
        float      time = 0.0f;         // +0x04
    };
    std::vector<ConveyorBelt> m_conveyors;       // +0x2d90
    int            m_conveyorClip = -1;          // +0x2eb8 "convayer"
    int            m_tilesChanged = 0;           // +0x58 a special tile went or came back

    // One shooter type's clips (0x0047dc00 finds them): idle, shoot and
    // reload, its shot flying and breaking, the lengths of the shoot and
    // reload clips and the shot's size at scale 1 (not kept for the two
    // launchers). Indexed by SHOOTER_*: shooter1 at +0x2f04, shooter2
    // +0x2f24, turret1 +0x2f44, the cannon +0x2f64, the butthole +0x2f9c
    // (eight fields each), launcher2 +0x2f80 (seven).
    struct ShooterClips
    {
        int   idle = -1;
        int   shoot = -1;
        int   reload = -1;
        int   ammo = -1;
        int   ammoBreak = -1;
        float shootTime = 0.0f;
        float reloadTime = 0.0f;
        float ammoSize = 0.0f;
    };
    ShooterClips   m_shooterClips[6];
    int            m_littleDemonClip = -1;       // +0x300c "littledemon"
    std::vector<TileLevelSetPiece*> m_buttholeKillers;   // +0x2c64 the "buttholekiller" objects
    // A little demon (0xe0 bytes; the list at +0x2c98, data +0x2ca8): one
    // of the six a launcher2 missile bursts into. It flies straight until
    // it touches a tile. Every field the original does not set is zero,
    // its box too.
    struct Fragment : public SceneObject2D
    {
        Fragment() { m_halfSize[0] = m_halfSize[1] = 0.0f; }
        float rotation = 0.0f;              // +0xbc
        float clipTime = 0.0f;              // +0xd8
        TileLevelSetPiece* owner = nullptr; // +0xdc the launcher (its layer draws it)
    };
    std::vector<Fragment> m_fragments;
    int            m_platformClip = -1;          // +0x2ffc "platform"
    int            m_fanClip = -1;               // +0x2fbc "fan"
    float          m_fanHalfWidth = 0.0f;        // +0x2fc0 the fan clip's half width
    int            m_orbClip = -1;               // +0x2ff8 "orb"
    std::vector<Shooter> m_shooters;             // +0x2c18
    // 0x00489e10 (0x0051c8e0, 0x0051c130): the ten shots' trails or sparks.
    void CreateShotEffects(Shooter& shooter);
    void FreeShooters();

    // 0x00484600: the shooter's first dead shot leaves from it.
    void Fire(Shooter& shooter, int type);
    // The shooters' part of 0x00495760.
    void UpdateShooters(float step);
    // The shooters' part of 0x00494500: the shots of the shooters on
    // layer `layer`.
    void DrawShots(LevelRenderLayer* layer);
    // The shooters' part of 0x0048e550: whether a flying shot touches `box`.
    bool ShotHits(const Bounds2D& box);
    // The part of 0x00495760 before a shot moves: whether it is over a
    // "buttholekiller" object.
    bool InButtholeKiller(const Shot& shot);
    // 0x004942b0: six little demons fly out from `pos`, away from the tile
    // the missile hit.
    void SpawnFragments(const float* pos, const TileContacts& contacts, TileLevelSetPiece* owner);
    // 0x0049a970
    void UpdateFragments(float step);
    // 0x00490970: the little demons of the launchers on `layer`.
    void DrawFragments(LevelRenderLayer* layer);
    // 0x00489050: whether a little demon touches `box`.
    bool FragmentHits(const Bounds2D& box);

    // A laser (0x24 bytes; the list at +0x2d00, data +0x2d10) and its beam
    // (six vertices, a strip of four triangles: the list at +0x2d34). It
    // is off for obj->m_interval seconds, warms up for its wait clip, then
    // is on for obj->m_unk40 seconds. A homing laser always shows its beam
    // and turns towards the player.
    enum LaserState { LASER_OFF = 0, LASER_ON = 1, LASER_WAIT = 2 };
    struct Laser
    {
        TileLevelSetPiece* obj = nullptr;   // +0x00
        float    timer = 0.0f;              // +0x04
        int      state = LASER_OFF;         // +0x08
        int      type = 0;                  // +0x0c 0 laser, 1 homing laser
        uint32_t colourStep = 0;            // +0x10 the beam's colour, turn by turn
        float    start[2] = {};             // +0x14 the laser
        float    end[2] = {};               // +0x1c where the beam stops
        VertexStream* beam = nullptr;       // +0x2d34 list
    };
    struct LaserClips
    {
        int on = -1;     // +0x2fc4 "lazeron" / +0x2fd4 "hominglazeron"
        int off = -1;    // +0x2fc8 "lazeroff" / +0x2fd8 "hominglazeroff"
        int wait = -1;   // +0x2fcc "lazerwait" / +0x2fdc "hominglazerwait"
    };
    LaserClips     m_laserClips[2];
    float          m_laserWaitTime = 0.0f;       // +0x2fd0 (the homing wait clip's when both are found)
    std::vector<Laser> m_lasers;
    // The lasers' part of 0x00495760.
    void UpdateLasers(float step);
    // The lasers' part of 0x00490b70: a laser warmed up turns on; its beam
    // is drawn under it.
    void DrawLaser(TileLevelSetPiece* obj);
    // 0x0048cf40: whether `mover` (its box `box`) crosses the beam.
    static bool LaserHits(const SceneObject2D* mover, const Bounds2D& box, const Laser& laser);
    void FreeLasers();

    // 0x00483bb0: the lock at the key's cell starts to break, one tile
    // every key->m_interval seconds (0.1 when 0).
    void StartLockBreak(TileLevelSetPiece* key, int type);
    // The keys' part of 0x00495760: they fall (550 units/s²) and bounce.
    void UpdateKeys(float step);
    // 0x004858e0: `mover` against one platform tile at `centre` (the
    // platform moving at `platformVelocity`); 1 on a hit, with the hit in
    // `out`; with `apply`, the mover's position and velocity are set.
    int  CollidePlatformTile(LevelTile* tile, SceneObject2D* mover, TileContacts* out, const float* centre,
                             const float* platformVelocity, const TileContacts* in, int apply);
    // 0x0048f550: 1 when a platform pushes `mover` (its hazard box `box`)
    // into a tile.
    int  CrushedByPlatform(SceneObject2D* mover, const Bounds2D& box);
    void ResetKey(KeySlot& key);
    // The locks' part of 0x00495760 after the special tiles' timers: the
    // tiles that have gone pass the break on to their neighbours.
    void UpdateLocks();
    KeySlot        m_keys[6];                    // +0x1dd4
    std::vector<LockBreak> m_lockBreaks;         // +0x2374
    // The on/off blocks coming back (the list at +0x23a8, data +0x23b8),
    // spreading to every special tile next to one that has.
    std::vector<LockBreak> m_appearQueue;

    // A switch (0x1c bytes, the list at +0x1db8, data +0x1dc8). Pressed (or
    // on its own after `start` seconds, unless that is -1 or less) it plays
    // its "in" clip and the on/off blocks at its cell (obj->m_delay,
    // obj->m_shotSpeed) go one by one; after `onTime` seconds on, unless
    // it is still being touched, it plays its "out" clip, the blocks come
    // back, and it rests `offTime` seconds.
    struct Switch
    {
        TileLevelSetPiece* obj = nullptr;   // +0x00
        float timer = 0.0f;                 // +0x04
        float offTime = 0.0f;               // +0x08 obj->m_speed (+0x34)
        float onTime = 0.0f;                // +0x0c obj->m_unk40
        float start = 0.0f;                 // +0x10 obj->m_timeOffset (+0x38)
        int   pressed = 0;                  // +0x14
        int   held = 0;                     // +0x18 touched this check
    };
    std::vector<Switch> m_switches;
    struct SwitchClips
    {
        int idle = -1;     // +0x2ec8 "switchidle"
        int in = -1;       // +0x2ecc "switchin"
        int out = -1;      // +0x2ed0 "switchout"
        int onTick = -1;   // +0x2ed4 "switchontick"
        int on = -1;       // +0x2ed8 "switchon"
        float inTime = 0.0f;    // +0x2edc
        float outTime = 0.0f;   // +0x2ee0
    };
    SwitchClips    m_switchClips;
    // Part of 0x00490b70: whether an obstacle's clip touches the camera's
    // view.
    // Part of 0x00494500: the conveyor belts' clip.
    void DrawConveyors();
    bool ObstacleOnScreen(TileLevelSetPiece* obj, FlashLibraryInstance* instance) const;
    // 0x0048d4f0
    bool IsSwitchClip(int clip) const;
    // The switches' part of 0x00495760.
    void UpdateSwitches(float step);
    // 0x00483ac0: the on/off blocks at the switch's cell start to come back.
    void StartAppear(TileLevelSetPiece* sw, int type);
    // The on/off blocks' part of 0x00495760 after the locks': the queue
    // spreads, and the blocks back in place leave it (0x00490770).
    void UpdateAppear();
    // A moving platform (0x14 bytes, 0x00480520; the list at +0x2dac,
    // count +0x2dc4, data +0x2dd4): three tiles of its own, in a row or a
    // column, that collide on their open sides.
    struct Platform
    {
        TileLevelSetPiece* obj = nullptr;   // +0x00
        LevelTile tiles[3] = {};        // +0x04 the middle, the one after, the one before
        int   upright = 0;              // +0x10 1: turned a quarter, the tiles in a column; 0: in a row
    };
    std::vector<Platform> m_platforms;

    // 0x00489d20: the special tile at `tile`, or NULL.
    SpecialTile* FindSpecialTile(const LevelTile* tile);
    // 0x0048ded0: takes the tile out of the level; its neighbours' faces
    // open up.
    void RemoveTile(SpecialTile& special);

    int            m_lastHit = 0;                // +0x50 what the last check hit: 2 an obstacle, 4 a portal, 8 a tile
    std::vector<TileLevelSetPiece*> m_obstacles; // +0x124 (obstacle, rotation) pairs, at most 399
    std::vector<float> m_obstacleRotations;      // +0x128 the rotation each was placed with
    uint32_t       m_checkMask = 0;              // +0xdb4 PALCHECK_*
    int            m_levelEnded = 0;             // +0xdb8
    // +0x5a: this go at the level ends in the glitch level (0x004787e0,
    // asked each time the level starts over).
    int            m_glitchWarp = 0;
    std::vector<ObstacleType> m_obstacleTypes;   // +0xde4, count +0x1d84 (at most 100)
};

// DAT_006f6ac0: what the level's pickups gave (1 the bandage).
extern uint32_t g_levelPickups;

// Tile shapes (bits 2-3 of a tile's second word).
enum TileShape
{
    TILESHAPE_FULL = 0,
    TILESHAPE_HALF = 1,        // half a tile
    TILESHAPE_SLOPE = 2,       // a triangle filling half the tile
    TILESHAPE_SMALLSLOPE = 3,  // a quarter triangle: never collides
};

// 0x0048b1e0: the faces of `tile` (centre `centre`) a mover can hit: 2 its
// top (the tile above is open), 1 its bottom, 8 its left, 4 its right,
// and for slopes 0x10 / 0x20 their sides.
uint32_t TileFaces(const LevelTile* tile, const float* centre);
// 0x0048bba0: which corner a slope fills (0-3; 5 for another shape).
int SlopeCorner(const LevelTile* tile, const float* centre);
// 0x0048b650: which side a half tile fills (0 top, 1 bottom, 2 / 3 the
// sides; 5 for another shape).
int HalfTileSide(const LevelTile* tile, const float* centre);

// 0x00469430: the palette `name`, loading it (and dropping the old one)
// when it is not the current one. The original loads it on a thread
// through the palette preloader at +0x378 of the game.
SMBPalette* SMBPalette_Load(const char* name);
SMBPalette* SMBPalette_Current();

} // namespace SMB_1
