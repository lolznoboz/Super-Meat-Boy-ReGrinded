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

private:
    // 0x00488410: the vertex streams, tile sheet, backgrounds, parallax
    // strips and set pieces (again after a device reset in the original).
    void CreateGraphics();

    void DrawBackground(TileLevelSetPiece* obj);
    void DrawParallax(TileLevelSetPiece* obj);
    void DrawClip(TileLevelSetPiece* obj);
    void DrawSetPiece(TileLevelSetPiece* obj);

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
    FlashLibraryInstance* m_glitch = nullptr;    // +0xe4 "glitch" (levelends.am)
    PropertiesFile* m_file = nullptr;            // +0xda4
    std::string    m_folder;                     // +0xdbc "<pc>/LevelPalettes/"
    VertexStream*  m_halfTile = nullptr;         // +0xdd4 top half
    VertexStream*  m_fullTile = nullptr;         // +0xdd8 g_fullscreenQuad
    VertexStream*  m_triangle = nullptr;         // +0xddc
    VertexStream*  m_smallTriangle = nullptr;    // +0xde0
    FlashLibrary*  m_levelEndLibrary = nullptr;  // +0x2e4c levelends.am
    FlashLibraryInstance* m_levelEnd1 = nullptr; // +0x2e50 Bandage Girl
    FlashLibraryInstance* m_levelEnd2 = nullptr; // +0x2e54 (with character 7)
    int            m_levelEndClip = -1;          // +0x2e94 "levelend1" in the obstacles (DAT_0070a3b4 points here)
    int            m_bandaidClip = -1;           // +0x2eec "bandaid"
};

// 0x00469430: the palette `name`, loading it (and dropping the old one)
// when it is not the current one. The original loads it on a thread
// through the palette preloader at +0x378 of the game.
SMBPalette* SMBPalette_Load(const char* name);
SMBPalette* SMBPalette_Current();

} // namespace SMB_1
