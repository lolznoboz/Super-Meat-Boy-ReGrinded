// SMBEditor (SuperMeatBoy\Src\SMBEditor.cpp): the level editor, 0xcc
// bytes, created at startup. It works on the level being played: F1 in the
// developer mode ("-devmode") goes from the game to the editor and back, so
// a level can be tried at once.
//
// The original keeps most of its state in globals; they are members here,
// with their addresses. The files: SMBEditor.cpp (starting, the layers and
// modes, a step), SMBEditorDraw.cpp (what is drawn over the level),
// SMBEditorTools.cpp (what the mouse does) and SMBEditorForms.cpp (the
// boxes with text fields).
#pragma once

#include "EditorButton.h"
#include "engine/LevelBase.h"
#include "engine/Keyboard.h"
#include "engine/Texture.h"
#include "engine/VertexBuffer.h"

#include <string>
#include <vector>

namespace SMB_1 {

class CharacterForm;
class EditorForm;
class FlashLibrary;
class FlashLibraryInstance;
class NewLevelForm;
class SMBAnimal;
class SMBPalette;
class UILabel;
struct CameraPoint;
struct Light2D;

// What the mouse works on (+0x88).
enum EditorMode
{
    EDITMODE_TILES = 0,
    EDITMODE_PARALLAX = 1,
    EDITMODE_PROPS = 2,          // set pieces
    EDITMODE_CAMERA = 3,
    EDITMODE_ANIPROPS = 4,       // animated set pieces
    EDITMODE_OBJECTS = 5,        // obstacles and the rest of what does something
    EDITMODE_LIGHTS = 6,
    EDITMODE_ANIMALS = 7,
    NUM_EDITMODES = 8,
};

class SMBEditor
{
public:
    // 0x004a2d30
    SMBEditor();

    // 0x004a74d0 (also the device-created callback): the editor's vertex
    // buffers and the four icon textures.
    void CreateDeviceResources();

    // 0x00469970: from the game to the editor, or back.
    void Toggle();
    // 0x004b2800: one step, instead of the game's.
    void Update();
    // 0x004ad620: over the level, last of all the layers.
    void Draw();

    // 0x004ab470: an empty level of `width` x `height` with palette
    // `palette` ("forest.lp") becomes the current one.
    void NewLevel(int width, int height, const char* palette);
    // The end of 0x004ab470 and 0x004aab80: the current level is another
    // (from SetLevel, in the developer mode).
    void OnLevelChanged();
    // 0x004af5c0: writes Levels/<name>.smbl.
    void Save(const char* name, bool quiet);
    // 0x004af3e0: more room around the level.
    void Resize(int width, int height);

    // The layer being edited (+0x90).
    int Layer() const { return m_layer; }
    bool FormOpen() const { return m_form != nullptr; }   // 0x004aa910

    Texture* m_icons[4] = {};   // +0x98 flip, turn, depth, size
    std::string m_levelName;    // +0xac the level last loaded (LoadSMBLevel), named in saved replays
    int      m_unkC8 = 0;       // +0xc8 set by Init (dev mode and DAT_0070a208)

private:
    friend class EditorForm;

    void Enter();   // 0x004a5a80
    void Leave();   // 0x004a7800
    void BindToolbar();
    void BindKeys();

    // The pointer is over the level: no popup, form or button takes the
    // mouse (0x004aa850).
    bool PointerFree() const;
    void PointerAt(float z, float* world) const;
    static bool Shift();
    static bool Ctrl();

    // 0x004b0960 and its likes: `key` 0..7 is the number row's 1..8.
    void SelectLayer(int key);
    void ShowLayer(int layer, const char* name);
    // 0x004a6130: the layer flashes white for a moment.
    void Highlight(int layer);
    void EndHighlight();
    // 0x004b10c0 .. 0x004b1c10
    void SetMode(int mode);
    void BindMouse();
    void ModeKeys();   // 0x004b2160

    void UpdateButtons();
    void UpdateCamera();
    void UpdateTiles();
    void UpdatePieces();   // 0x004a8190
    void UpdateLight();
    void UpdateAnimal();

    // Forms (SMBEditorForms.cpp).
    void CreateForms();
    void OpenLayerForm();        // 0x004a8fb0
    void OpenLightForm();        // 0x004b1e40
    void OpenCameraForm();       // 0x004b20c0
    void OpenPropertiesForm();   // 0x004b1f20
    void OpenResizeForm();       // F10
    void ApplyLayerForm(bool all);   // 0x004a8db0
    void ApplyProperties();      // 0x004a9280
    // 0x004b3c90: what needs Steam says so.
    void NeedsSteam();
    void ShowHelp();

    // Tools (SMBEditorTools.cpp).
    bool CellUnder(const float* world, int* column, int* row) const;
    bool TilePicked(int column, int row) const;
    void ClearTileSelection();                     // 0x004af0e0
    void ForSelectedTiles(void (SMBEditor::*fn)(int column, int row));   // 0x004af4e0
    void FillTile(int column, int row);            // 0x004a9c30
    void ReplaceTile(int column, int row);         // 0x004a72e0
    void EraseTile(int column, int row);           // 0x004a7e10
    void PickTile();                               // 0x004aa3b0
    void CopyTiles();                              // 0x004a7350
    void PasteTiles();                             // 0x004abca0
    void TileButton(KeyState* button);             // 0x004afcf0
    void TileErase(KeyState* button);              // 0x004a7a80
    TilePalette* Palette() const;
    bool InMode(const TileLevelSetPiece& piece) const;
    bool Selected(const TileLevelSetPiece* piece) const;
    void Select(TileLevelSetPiece* piece);
    void Deselect(TileLevelSetPiece* piece);
    void PieceButton(KeyState* button);            // 0x004ac430
    void PastePieces();                            // 0x004aba30
    void DeletePieces();                           // 0x004ad390
    void MovePieces();                             // 0x004ab600
    void OrderPieces();                            // 0x004a6760
    PathNode* PickNode(LevelPath* path);           // 0x00513fc0
    void ToggleWaypoints();
    void StartPaste(void (*left)(KeyState*, void*));
    void CameraButton(KeyState* button);           // 0x004ac120
    void PickCameraPoint();                        // 0x004af920
    void PlaceLight();                             // 0x004ac370
    void PickLight();                              // 0x004afa20
    void NewBrushLight();
    void DropBrushLight();
    void PickAnimal();                             // 0x004af830
    void PlaceAnimal();                            // 0x004ac080
    void SetObstacleTable(const char* palette);    // 0x004a9970
    int  NextObstacle(int id, int by) const;       // 0x004aa0f0 / 0x004aa250
    static void ArrowKeys(float step, float* move);

    static void OnMouse(KeyState* button, void* arg);
    static void OnDeleteKey(KeyState* key, void*);

    // Drawing (SMBEditorDraw.cpp).
    void DrawShape(VertexStream* shape, const float* colour, const float* scale, float angle, const float* at);
    void DrawTiles();
    void DrawPieceBrush();   // 0x004aec70
    void DrawPieceBox(const TileLevelSetPiece* piece, const float* position, const float* scale, float rotation,
                      const float* colour);
    void DrawCameraPoints();
    void DrawLights();
    void DrawInfo();

    // The brush: the next tile, and the next object (+0x04).
    LevelTile         m_tile = 1;
    TileLevelSetPiece m_piece;
    float m_depth[NUM_EDITMODES] = {};    // DAT_006f6e54, DAT_0070a4a8 / 4ac / 4b0
    float m_size[NUM_EDITMODES] = {};     // DAT_006f6ef4 / ef8 / efc / f00
    int   m_brushId[NUM_EDITMODES] = {};  // of the templates DAT_0070a7b8, 870, 8c0, 710

    int   m_mode = EDITMODE_TILES;        // +0x88
    int   m_layer = 0;                    // +0x90
    int   m_icon = -1;                    // +0x94 what the wheel changes now
    bool  m_snap = false;                 // +0xa8 "`" is held
    float m_snapped[2] = {};

    // The cells picked, and those in the rectangle being dragged
    // (DAT_0070a45c / 460), one byte a cell here.
    std::vector<uint8_t> m_tilesSelected;
    std::vector<uint8_t> m_tilesHovered;
    float m_dragFrom[2] = {};             // DAT_006f73dc
    float m_dragTo[2] = {};               // DAT_006f73e4
    // The objects picked (+0x54), and those in the rectangle (DAT_0070a628).
    std::vector<TileLevelSetPiece*> m_selected;
    std::vector<TileLevelSetPiece*> m_hovered;

    struct CopiedTile { LevelTile tile; float position[2]; };
    std::vector<CopiedTile> m_copiedTiles;            // DAT_0070a588
    std::vector<TileLevelSetPiece> m_copiedPieces;    // DAT_0070a83c
    float m_copiedCentre[2] = {};         // DAT_0070a964
    bool  m_pasting = false;              // DAT_0070a468
    int   m_pasteTurn = 0;                // DAT_0070a488
    int   m_pasteFlip = 0;                // DAT_0070a48c

    bool      m_waypoints = false;        // DAT_0070a478
    PathNode* m_node = nullptr;           // DAT_0070a47c
    Light2D*  m_light = nullptr;          // DAT_0070a4a4 the light picked
    Light2D*  m_brushLight = nullptr;     // +0x8c the light that follows the pointer
    SMBAnimal*   m_animal = nullptr;      // DAT_0070a4bc
    int          m_animalType = 0;        // DAT_0070a480
    CameraPoint* m_cameraPoint = nullptr; // +0xc4
    std::vector<int> m_obstacles;         // DAT_0070a4b4 the palette's obstacle clips, in the order shown

    int   m_highlight = -1;               // the layer that flashes
    float m_highlightTime = 0.0f;
    float m_highlightColour[4] = {};
    float m_highlightParam = 0.0f;

    // The toolbar.
    FlashLibraryInstance* m_startPoint = nullptr;   // DAT_0070a49c
    FlashLibraryInstance* m_page = nullptr;         // DAT_0070a498
    FlashLibraryInstance* m_f1Clip = nullptr;       // DAT_0070a4a0
    std::vector<EditorButton*> m_buttons;           // DAT_0070a698
    EditorButton* m_modeButtons[NUM_EDITMODES] = {};   // DAT_0070a4f8
    EditorButton* m_layerButtons[8] = {};           // DAT_0070a4cc ..
    EditorButton* m_waypointsButton = nullptr;      // DAT_0070a4f4
    EditorButton* m_propertiesButton = nullptr;     // DAT_0070a4f0
    UILabel* m_info[4] = {};                        // DAT_0070a530, 524, 528, 52c
    void*    m_gameKeys = nullptr;                  // the game's keys, while the editor has them
    bool     m_noticeShown = false;                 // DAT_006f75d0
    RenderLayer* m_renderLayer = nullptr;           // DAT_0070a51c

    VertexStream* m_square = nullptr;               // DAT_0070a4c0
    VertexStream* m_cross = nullptr;                // DAT_0070a4c8
    VertexStream* m_lines = nullptr;                // DAT_0070a4c4

    EditorForm*    m_form = nullptr;                // DAT_0070a484 the one open
    EditorForm*    m_loadForm = nullptr;            // DAT_0070a430
    EditorForm*    m_saveForm = nullptr;            // DAT_0070a434
    NewLevelForm*  m_newForm = nullptr;             // DAT_0070a438
    EditorForm*    m_layerForm = nullptr;           // DAT_0070a43c
    EditorForm*    m_objectForm = nullptr;          // DAT_0070a440
    EditorForm*    m_animalForm = nullptr;          // DAT_0070a444
    EditorForm*    m_lightForm = nullptr;           // DAT_0070a448
    EditorForm*    m_cameraForm = nullptr;          // DAT_0070a44c
    EditorForm*    m_resizeForm = nullptr;          // DAT_0070abc4
    CharacterForm* m_characterForm = nullptr;       // DAT_0070a454
};

// 0x005061e0: a line of text and an OK button.
void Editor_Notice(const wchar_t* title, const wchar_t* text);

extern SMBEditor*    g_editor;          // DAT_0070a46c
extern FlashLibrary* g_editorLibrary;   // DAT_0070a494

} // namespace SMB_1
