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

#include <string>
#include <vector>

struct VertexStream;

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class PropertiesFile;
class Sprite;
class TextureAtlas;
class TileSheet;
class SceneObject2D;
struct Bounds2D;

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
    void DrawObject(TileLevelSetPiece* object, int unused) override;   // 0x00490b70
    // 0x0048e000: works out the tiles' open faces for a new level.
    void PrepareLevel(TileLevel* level);
    int  CollideTile(LevelTile* tile, float* pos, const float* prevPos, float* velocity,
                     SceneObject2D* obj, const float* centre, int side, int useTileMask) override;   // 0x004864e0

    // 0x00489e10: collects the level's obstacle clips. TODO: the entities
    // it builds from the other objects (saws on rails, shooters, ...).
    void BuildObstacles(TileLevel* level);
    // 0x00489d10
    void AddChecks(uint32_t mask) { m_checkMask |= mask; }
    // 0x0048e550: whether `mover`'s hazard box `box` is touching
    // something deadly. Reaching Bandage Girl ends the level from here.
    bool CheckHazards(SceneObject2D* mover, const Bounds2D& box);
    // +0xdb8: Bandage Girl was reached.
    bool LevelEnded() const { return m_levelEnded != 0; }
    // 0x00482b10: Bandage Girl is reached (NULL: the one reached last, as
    // the replay's winning ghost does).
    void ReachGoal(TileLevelSetPiece* girl);
    // The part of 0x00493270 rebuilt: the level as it started (Bandage
    // Girl back) for the replay. TODO: the bandages, the crumbling blocks
    // and the rest of the objects.
    void ResetLevel();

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

private:
    // 0x00488410: the vertex streams, tile sheet, backgrounds, parallax
    // strips and set pieces (again after a device reset in the original).
    void CreateGraphics();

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
    int            m_portalEnterClip = -1;       // +0x2fe8 "portalenter"
    int            m_portalExitClip = -1;        // +0x2fec "portalexit"

    int            m_lastHit = 0;                // +0x50 what the last check hit: 2 an obstacle, 4 a portal, 8 a tile
    std::vector<TileLevelSetPiece*> m_obstacles; // +0x124 (obstacle, rotation) pairs, at most 399
    uint32_t       m_checkMask = 0;              // +0xdb4 PALCHECK_*
    int            m_levelEnded = 0;             // +0xdb8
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
