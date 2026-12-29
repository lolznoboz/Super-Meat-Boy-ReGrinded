// SuperMeatBoy\Src\SMBEditor.cpp: the level editor's start, its layers and
// modes, and its step. See SMBEditor.h for the rest of it.
#include "SMBEditor.h"
#include "Lighting2D.h"
#include "SMBAnimal.h"
#include "SMBBoss.h"
#include "SMBEditorForms.h"
#include "SMBGameCamera.h"
#include "MeatBoyCharactor.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Keyboard.h"
#include "engine/LevelBase.h"
#include "engine/Mouse.h"
#include "engine/PopupMessage.h"
#include "engine/RenderLayer.h"
#include "engine/TexturePackage.h"
#include "engine/UILabel.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"
#include "engine/UITextField.h"

#include <math.h>
#include <string.h>

namespace SMB_1 {

SMBEditor*    g_editor = nullptr;          // DAT_0070a46c
FlashLibrary* g_editorLibrary = nullptr;   // DAT_0070a494

// Key codes (engine/Keyboard.cpp).
enum EditorKey
{
    EDITKEY_1 = 1,   // .. 8
    EDITKEY_A = 0x0a, EDITKEY_B = 0x12, EDITKEY_C = 0x15, EDITKEY_D = 0x1b, EDITKEY_DELETE = 0x1d,
    EDITKEY_E = 0x20, EDITKEY_F = 0x24, EDITKEY_F1 = 0x25, EDITKEY_F2 = 0x26, EDITKEY_F5 = 0x29,
    EDITKEY_F6 = 0x2a, EDITKEY_F8 = 0x2c, EDITKEY_F9 = 0x2d, EDITKEY_F10 = 0x2e, EDITKEY_G = 0x34,
    EDITKEY_BACKQUOTE = 0x35, EDITKEY_H = 0x36, EDITKEY_L = 0x3e, EDITKEY_M = 0x45, EDITKEY_N = 0x4d,
    EDITKEY_Q = 0x68, EDITKEY_R = 0x69, EDITKEY_S = 0x71, EDITKEY_SPACE = 0x76, EDITKEY_T = 0x7a,
    EDITKEY_TAB = 0x7b, EDITKEY_V = 0x80, EDITKEY_W = 0x83, EDITKEY_X = 0x8c, EDITKEY_Y = 0x8d,
    EDITKEY_Z = 0x8f,
};

// What the layers' buttons "1" .. "8" pick.
static const struct { int layer; const char* name; } kLayers[8] = {
    { 6, "Fore General 2" },   { 1, "Fore Tile" },  { 7, "Fore Tile General" }, { 0, "Active Tile" },
    { 3, "Back Tile General" }, { 2, "Back Tile" }, { 4, "Back General 2" },    { 5, "Back General 3" },
};

static const float kHighlightTime = 0.25f;

// Its layer comes after all others, so what it draws is over the level.
class SMBEditorRenderLayer : public RenderLayer
{
public:
    void Render() override
    {
        RenderLayer::Render();
        g_editor->Draw();   // 0x004aec60
    }
};

void Editor_Notice(const wchar_t* title, const wchar_t* text)
{
    PopupMessageDesc desc;   // 0x00454930
    desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A;
    desc.title = title;
    desc.text = text;
    desc.okText = LocalizedText_Get(4);
    desc.onAccept = PopupMessage_Close;   // 0x00454e50
    PopupMessage_Show(desc);              // 0x00454a20
}

// 0x004a2d30
SMBEditor::SMBEditor()
{
    g_editor = this;
    m_renderLayer = new SMBEditorRenderLayer;
    m_depth[EDITMODE_PARALLAX] = 250.0f;
    m_size[EDITMODE_PARALLAX] = 1.0f;
    m_size[EDITMODE_PROPS] = 100.0f;
    m_size[EDITMODE_ANIPROPS] = 1.0f;
    m_size[EDITMODE_OBJECTS] = 1.0f;
    CreateDeviceResources();
    std::string path = PlatformPath("/Menus/editor.am");
    g_editorLibrary = new FlashLibrary(path.c_str());
    m_startPoint = g_editorLibrary->FindMovieClip("startpoint");
    m_page = g_editorLibrary->FindMovieClip("editor");
    m_f1Clip = g_editorLibrary->FindMovieClip("f1");
    BindToolbar();
    CreateForms();
}

static VertexStream* CreateLines(const float (*points)[2], int count, uint32_t usage)
{
    VertexBufferDesc desc = {};
    desc.size = count * 2 * sizeof(float);
    desc.stride = 2 * sizeof(float);
    desc.usage = usage;
    desc.data = points;
    desc.frequency = 1;
    VertexBuffer* buffer = VertexBuffer_Create(desc);   // 0x00515d70
    return VertexStream_Create(1, count / 2, count, PRIM_LINELIST, &buffer, g_declPos2);   // 0x00515fb0
}

// 0x004a74d0
void SMBEditor::CreateDeviceResources()
{
    static const float kSquare[8][2] = { { -0.5f, 0.5f },  { -0.5f, -0.5f }, { -0.5f, -0.5f }, { 0.5f, -0.5f },
                                         { 0.5f, -0.5f },  { 0.5f, 0.5f },   { 0.5f, 0.5f },   { -0.5f, 0.5f } };
    static const float kCross[4][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f } };
    m_square = CreateLines(kSquare, 8, 0);
    m_cross = CreateLines(kCross, 4, 0);
    m_lines = CreateLines(nullptr, 200, 1);
    TexturePackage icons("resources/Textures/editoricons.tp");   // 0x0051b770
    m_icons[0] = icons.CreateTexture(0);   // +0x98
    m_icons[2] = icons.CreateTexture(2);   // +0xa0
    m_icons[1] = icons.CreateTexture(1);   // +0x9c
    m_icons[3] = icons.CreateTexture(3);   // +0xa4
}

// The part of 0x004a2d30 and 0x004b04b0 that fills the toolbar.
void SMBEditor::BindToolbar()
{
    static const char* const kText[][2] = {
        { "f1text", "Press F1 For The Editor" }, { "chapter", "Create CH." },
        { "layer1", "1" }, { "layer2", "2" }, { "layer3", "3" }, { "layer4", "4" }, { "layer5", "5" },
        { "layer6", "6" }, { "layer7", "7" }, { "layer8", "8" }, { "layer9", "9" }, { "layer10", "10" },
        { "layer11", "11" }, { "layer12", "12" }, { "layer13", "13" }, { "layer14", "14" },
        { "layer", "Layer" }, { "newlevel", "New" }, { "loadlevel", "Load" }, { "save", "Save" },
        { "props", "Props" }, { "properties", "Properties" }, { "paralax", "Paralax" }, { "tiles", "Tiles" },
        { "upload", "Upload" }, { "objects", "Objects" }, { "lights", "Lights" }, { "layercolor", "Layer Color" },
        { "waypoints", "Waypoints" }, { "camera", "Camera" }, { "aniprops", "Ani.Props" },
        { "animals", "Animals" }, { "question", "?" },
    };
    for (const auto& text : kText)
        g_editorLibrary->SetText(text[0], "%s", text[1]);

    static const struct { const char* name; EditorButton::Callback click; const char* hotkey; } kButtons[] = {
        { "new", [](void*) { ((EditorForm*)g_editor->m_newForm)->Open(); }, "Hotkey: \nCTRL + N" },   // 0x004a91d0
        { "save", [](void*) { g_editor->m_saveForm->Open(); }, "Hotkey: \nCTRL + S" },
        { "load", [](void*) { g_editor->m_loadForm->Open(); }, "Hotkey: \nCTRL + L" },
        { "upload", [](void*) { g_editor->NeedsSteam(); }, nullptr },    // 0x004a9860
        { "chapter", [](void*) { g_editor->NeedsSteam(); }, nullptr },
        { "charicon1", [](void*) { ((EditorForm*)g_editor->m_characterForm)->Open(); }, nullptr },   // 0x004a8d60
        { "layercolor", [](void*) { g_editor->OpenLayerForm(); }, "Hotkey: F2" },
        { "?", [](void*) { g_editor->ShowHelp(); }, nullptr },
        { "waypoints", [](void*) { g_editor->ToggleWaypoints(); }, "Hotkey: G" },
        { "properties",                                                  // 0x004a95f0
          [](void*) {
              if (g_editor->m_mode == EDITMODE_LIGHTS)
                  g_editor->OpenLightForm();
              else if (g_editor->m_mode == EDITMODE_CAMERA)
                  g_editor->OpenCameraForm();
              else
                  g_editor->OpenPropertiesForm();
          },
          "Hotkey: F8" },
    };
    auto showHotkey = [](void* text) { g_editorLibrary->SetText("hotkey", "%s", (const char*)text); };   // 0x004a8ab0
    auto add = [&](const char* name, EditorButton::Callback click, void* arg, const char* hotkey) {
        EditorButton* button = new EditorButton;
        button->Bind(g_editorLibrary, m_page, name);
        button->OnClick(click, arg);
        if (hotkey)
            button->OnHover(showHotkey, (void*)hotkey);
        m_buttons.push_back(button);
        return button;
    };
    for (const auto& def : kButtons) {
        EditorButton* button = add(def.name, def.click, nullptr, def.hotkey);
        if (strcmp(def.name, "waypoints") == 0)
            m_waypointsButton = button;
        else if (strcmp(def.name, "properties") == 0)
            m_propertiesButton = button;
    }
    static const struct { const char* name; const char* hotkey; } kModes[NUM_EDITMODES] = {
        { "tiles", "Hotkey: T" },    { "paralax", "Hotkey: X" }, { "props", "Hotkey: Z" },  { "camera", "Hotkey: C" },
        { "aniprops", "Hotkey: Y" }, { "objects", "Hotkey: H" }, { "lights", "Hotkey: L" }, { "animals", "Hotkey: N" },
    };
    for (int i = 0; i < NUM_EDITMODES; ++i)
        m_modeButtons[i] =
            add(kModes[i].name, [](void* mode) { g_editor->SetMode((int)(intptr_t)mode); }, (void*)(intptr_t)i,
                kModes[i].hotkey);
    static const char* const kLayerNames[8][2] = {
        { "1", "Hotkey: 1" }, { "2", "Hotkey: 2" }, { "3", "Hotkey: 3" }, { "4", "Hotkey: 4" },
        { "5", "Hotkey: 5" }, { "6", "Hotkey: 6" }, { "7", "Hotkey: 7" }, { "8", "Hotkey: 8" },
    };
    for (int i = 0; i < 8; ++i)
        m_layerButtons[i] =
            add(kLayerNames[i][0], [](void* key) { g_editor->SelectLayer((int)(intptr_t)key); }, (void*)(intptr_t)i,
                kLayerNames[i][1]);

    // The four lines at the window's lower right.
    static const wchar_t* const kInfo[4] = { L"Grid: (0, 0)", L"Pos: (0.00, 0.00, 0.00)", L"Scale: (0.00, 0.00)",
                                             L"Rot: 0.00 deg" };
    for (int i = 0; i < 4; ++i) {
        m_info[i] = new UILabel(&g_defaultLabelStyle);
        m_info[i]->SetAlignment(2);
        m_info[i]->SetText(kInfo[i]);
        m_info[i]->Show();
    }
}

// ---------------------------------------------------------------------------
// In and out

// 0x00469970
void SMBEditor::Toggle()
{
    if (!g_game->m_level || PopupMessage_IsOpen())
        return;
    static int soundVolume = kSoundVolumeDefault;
    if (g_game->m_state == GAMESTATE_EDITOR) {
        if (FormOpen())
            return;
        g_game->m_state = GAMESTATE_GAME;
        if (SMBPalette* palette = SMBPalette_Current())
            palette->BuildObstacles(g_game->m_level);   // 0x00489e10
        Leave();
        g_soundVolume = soundVolume;   // (the original goes back to the default)
    } else if (g_game->m_state == GAMESTATE_GAME && g_gameShown) {
        g_game->m_state = GAMESTATE_EDITOR;
        Enter();
        soundVolume = g_soundVolume;
        g_soundVolume = 0;
    }
}

// 0x004a5a80
void SMBEditor::Enter()
{
    g_editorLibrary->SetText("f1text", "%s", "Press F1 to Play");
    g_game->m_level->m_renderMode = 0;
    LevelCamera().m_following = 0;
    if (SMBPalette* palette = SMBPalette_Current())
        palette->ResetLevel();   // 0x00493270
    // The game's keys are put aside (the original leaves them, and with
    // them the pause menu and the player's).
    if (g_keyboard) {
        auto toggle = g_keyboard->m_callbacks[EDITKEY_F1];
        auto mute = g_keyboard->m_callbacks[EDITKEY_M];
        g_keyboard->SaveCallbacks(&m_gameKeys);
        g_keyboard->SetCallback(EDITKEY_F1, toggle.fn, toggle.arg);
        g_keyboard->SetCallback(EDITKEY_M, mute.fn, mute.arg);
    }
    ClearTileSelection();
    m_selected.clear();
    m_hovered.clear();
    m_animal = nullptr;
    SetMode(EDITMODE_TILES);   // 0x004b1c10
    ShowLayer(m_layer, nullptr);
    RenderLayer_Remove(m_renderLayer);
    RenderLayer_Add(m_renderLayer);
    if (SMBAnimals* animals = Animals_Current())
        animals->ResetAll();   // 0x004d69b0
    Boss_Reset();              // 0x004f1a70
    BindKeys();
    if (!m_noticeShown) {
        m_noticeShown = true;
        Editor_Notice(L"SMB Editor Beta",
                      L"The Super Meat Boy Editor is\na beta and will be probably forever \n"
                      L"For usage help, hit the \"?\" button below");
    }
}

// 0x004a7800
void SMBEditor::Leave()
{
    g_editorLibrary->SetText("f1text", "%s", "Press F1 to Devmode");
    EndHighlight();
    DropBrushLight();
    m_light = nullptr;
    m_waypoints = false;
    m_node = nullptr;
    LevelCamera().m_following = 1;
    LevelCamera().Snap();   // 0x00462830
    if (SMBAnimals* animals = Animals_Current())
        animals->ResetAll();   // 0x004d69b0
    Boss_Reset();              // 0x004f1a70
    if (SMBPalette* palette = SMBPalette_Current())
        palette->PrepareLevel(g_game->m_level);   // 0x0048e000(1)
    g_game->m_level->m_paths.Reset();
    if (g_game->m_lighting)
        g_game->m_lighting->MarkDirty();   // 0x0046f080
    g_game->m_bloodyTiles.Setup();         // 0x0046bea0
    if (g_keyboard)
        g_keyboard->RestoreCallbacks(&m_gameKeys);
    if (g_mouse) {
        g_mouse->SetCallback(MOUSE_LEFT, nullptr, nullptr);
        g_mouse->SetCallback(MOUSE_RIGHT, nullptr, nullptr);
    }
    g_game->TryLevel();
}

#define EDITOR_KEY(code)                                                                                              \
    [](KeyState* key, void* arg) {                                                                                    \
        (void)arg;                                                                                                    \
        if (key->state == KEYSTATE_PRESSED) {                                                                         \
            code;                                                                                                     \
        }                                                                                                             \
    }

void SMBEditor::BindKeys()
{
    if (!g_keyboard)
        return;
    for (int i = 0; i < 8; ++i)
        g_keyboard->SetCallback(EDITKEY_1 + i, EDITOR_KEY(g_editor->SelectLayer((int)(intptr_t)arg)),
                                (void*)(intptr_t)i);
    g_keyboard->SetCallback(EDITKEY_F2, EDITOR_KEY(g_editor->OpenLayerForm()), nullptr);
    g_keyboard->SetCallback(EDITKEY_F5, EDITOR_KEY(g_editor->OpenCameraForm()), nullptr);
    g_keyboard->SetCallback(EDITKEY_F6, EDITOR_KEY(g_editor->OpenLightForm()), nullptr);
    g_keyboard->SetCallback(EDITKEY_F8, EDITOR_KEY(g_editor->OpenPropertiesForm()), nullptr);
    g_keyboard->SetCallback(EDITKEY_F9,   // 0x004acd90
                            EDITOR_KEY(if (g_editor->m_levelName.empty()) g_editor->m_saveForm->Open();
                                       else g_editor->Save(g_editor->m_levelName.c_str(), true)),
                            nullptr);
    g_keyboard->SetCallback(EDITKEY_F10, EDITOR_KEY(g_editor->OpenResizeForm()), nullptr);
}

// 0x004ab470
void SMBEditor::NewLevel(int width, int height, const char* palette)
{
    if (width < 1 || height < 1)
        return;
    SMBPalette_Load(palette);   // 0x00469430
    if (SMBAnimals* animals = Animals_Current())
        animals->Clear();
    TileLevel* level = TileLevel::New(width, height);   // 0x0050b6d0
    static const float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    memcpy(level->Layer(5)->m_color, kBlack, sizeof(kBlack));
    level->Layer(5)->m_shaderParam = 0.45f;
    memcpy(level->Layer(2)->m_color, kBlack, sizeof(kBlack));
    level->Layer(2)->m_shaderParam = 0.6f;
    m_levelName.clear();
    if (g_game->m_lighting)
        g_game->m_lighting->Reset();             // 0x0046f0e0
    LevelCamera().ResetPoints(level->m_start);   // 0x00462a20
    g_game->SetLevel(level);                     // 0x00469070
}

void SMBEditor::OnLevelChanged()
{
    TileLevel* level = g_game->m_level;
    m_highlight = -1;
    m_tilesSelected.assign(level->m_width * level->m_height, 0);
    m_tilesHovered = m_tilesSelected;
    m_selected.clear();
    m_hovered.clear();
    m_animal = nullptr;
    m_light = nullptr;
    m_brushLight = nullptr;
    m_cameraPoint = nullptr;
    m_waypoints = false;
    m_node = nullptr;
    if (SMBPalette* palette = SMBPalette_Current())
        SetObstacleTable(palette->Name().c_str());   // 0x004a9970
    RenderLayer_Remove(m_renderLayer);
    RenderLayer_Add(m_renderLayer);
    if (g_game->m_state != GAMESTATE_EDITOR)
        return;
    level->m_renderMode = 0;
    LevelCamera().m_following = 0;
    if (m_mode == EDITMODE_LIGHTS)
        NewBrushLight();
}

// 0x004af3e0
void SMBEditor::Resize(int width, int height)
{
    TileLevel* level = g_game->m_level;
    if (width < level->m_width)
        width = level->m_width;
    if (height < level->m_height)
        height = level->m_height;
    if (g_game->m_player)
        g_game->m_player->LevelGoes();
    level->Resize(width, height);
    m_tilesSelected.assign(level->m_width * level->m_height, 0);
    m_tilesHovered = m_tilesSelected;
    if (g_game->m_lighting)
        g_game->m_lighting->SetLevel(level);   // the shadows of more tiles
    g_game->m_bloodyTiles.Setup();
    if (SMBPalette* palette = SMBPalette_Current())
        palette->PrepareLevel(level);
}

// ---------------------------------------------------------------------------
// The keys and the pointer

static bool Held(int key) { return g_keyboard && g_keyboard->State(key) == KEYSTATE_HELD; }
static bool Pressed(int key) { return g_keyboard && g_keyboard->State(key) == KEYSTATE_PRESSED; }

bool SMBEditor::Shift() { return Held(0x43) || Held(0x6f); }
bool SMBEditor::Ctrl() { return Held(0x40) || Held(0x6b); }

// 0x004aa850
bool SMBEditor::PointerFree() const
{
    if (PopupMessage_IsOpen() || FormOpen())
        return false;
    for (const EditorButton* button : m_buttons) {
        if (button->Hit())
            return false;
    }
    return true;
}

void SMBEditor::PointerAt(float z, float* world) const
{
    float ndc[2] = { g_mouse ? g_mouse->m_x : 0.0f, g_mouse ? g_mouse->m_y : 0.0f };
    GameCamera().ScreenToWorld(world, ndc, z);   // 0x005046c0
}

// 0x004b0960, 0x004b0a00, 0x004b0aa0, 0x004b0b40, 0x004b0be0, 0x004b0c80,
// 0x004b0d20, 0x004b0dc0
void SMBEditor::SelectLayer(int key)
{
    if (PopupMessage_IsOpen())   // 0x004ba660
        return;
    ShowLayer(kLayers[key].layer, kLayers[key].name);
    Highlight(m_layer);
}

void SMBEditor::ShowLayer(int layer, const char* name)
{
    m_layer = layer;
    if (!name) {
        for (const auto& entry : kLayers)
            name = entry.layer == layer ? entry.name : name;
    }
    g_editorLibrary->SetText("currentlayer", "%s", name);
}

// 0x004a6130
void SMBEditor::Highlight(int index)
{
    EndHighlight();
    LevelRenderLayer* layer = g_game->m_level->Layer(index);
    memcpy(m_highlightColour, layer->m_color, sizeof(m_highlightColour));
    m_highlightParam = layer->m_shaderParam;
    m_highlight = index;
    m_highlightTime = 0.0f;
}

void SMBEditor::EndHighlight()
{
    if (m_highlight < 0)
        return;
    LevelRenderLayer* layer = g_game->m_level->Layer(m_highlight);
    memcpy(layer->m_color, m_highlightColour, sizeof(m_highlightColour));
    layer->m_shaderParam = m_highlightParam;
    m_highlight = -1;
}

// 0x004b1c10 (tiles), 0x004b1890 (parallax), 0x004b1a80 (props), 0x004b13d0
// (camera), 0x004b1240 (animated props), 0x004b1700 (objects), 0x004b1520
// (lights) and 0x004b10c0 (animals)
void SMBEditor::SetMode(int mode)
{
    if (FormOpen() || (mode == EDITMODE_LIGHTS && m_mode == EDITMODE_LIGHTS))
        return;
    if (mode != m_mode) {
        m_selected.clear();   // 0x00492260
        m_hovered.clear();
    }
    m_mode = mode;
    DropBrushLight();
    m_light = nullptr;
    m_waypoints = false;
    m_node = nullptr;
    m_waypointsButton->SetEnabled(mode == EDITMODE_PROPS || mode == EDITMODE_ANIPROPS || mode == EDITMODE_OBJECTS);
    m_propertiesButton->SetEnabled(mode == EDITMODE_CAMERA || mode >= EDITMODE_OBJECTS);
    // The keys whose meaning goes with the mode.
    if (g_keyboard) {
        KeyCallback replace = nullptr, fill = nullptr, pick = nullptr, erase = OnDeleteKey;
        if (mode == EDITMODE_TILES) {
            replace = EDITOR_KEY(if (g_editor->PointerFree()) g_editor->ForSelectedTiles(&SMBEditor::ReplaceTile));
            fill = EDITOR_KEY(if (g_editor->PointerFree()) g_editor->ForSelectedTiles(&SMBEditor::FillTile));
            pick = EDITOR_KEY(g_editor->PickTile());
        } else if (mode == EDITMODE_CAMERA) {   // 0x004ace00
            replace = EDITOR_KEY(g_editor->m_cameraPoint = nullptr;
                                 LevelCamera().ResetPoints(g_game->m_level->m_start));
        } else if (mode == EDITMODE_PROPS || mode == EDITMODE_ANIPROPS || mode == EDITMODE_OBJECTS) {
            pick = EDITOR_KEY(g_editor->ToggleWaypoints());
        }
        g_keyboard->SetCallback(EDITKEY_R, replace, nullptr);
        g_keyboard->SetCallback(EDITKEY_F, fill, nullptr);
        g_keyboard->SetCallback(EDITKEY_DELETE, erase, nullptr);
        g_keyboard->SetCallback(EDITKEY_G, pick, nullptr);
    }
    if (mode == EDITMODE_PARALLAX || mode == EDITMODE_PROPS || mode == EDITMODE_ANIPROPS || mode == EDITMODE_OBJECTS) {
        static const uint16_t kBits[NUM_EDITMODES] = { 0, 0x100, 0, 0, 0x1000, 0x3000, 0, 0 };
        TileLevelSetPiece fresh;
        m_piece.CopyFrom(fresh);
        if (mode == EDITMODE_OBJECTS && m_brushId[mode] == 0 && !m_obstacles.empty())
            m_brushId[mode] = m_obstacles[0];
        m_piece.m_id = (uint16_t)(kBits[mode] | m_brushId[mode]);
    }
    if (mode == EDITMODE_PARALLAX && m_layer != 3 && m_layer != 4 && m_layer != 5) {
        ShowLayer(3, nullptr);
        Highlight(m_layer);
    } else if (mode == EDITMODE_TILES && m_layer > 2) {
        ShowLayer(0, nullptr);
        Highlight(m_layer);
    }
    if (mode == EDITMODE_LIGHTS)
        NewBrushLight();
    m_pasting = false;   // (the original keeps the last mode's)
    BindMouse();
}

void SMBEditor::BindMouse()
{
    if (!g_mouse)
        return;
    g_mouse->SetCallback(MOUSE_LEFT, OnMouse, (void*)(intptr_t)MOUSE_LEFT);
    g_mouse->SetCallback(MOUSE_RIGHT, OnMouse, (void*)(intptr_t)MOUSE_RIGHT);
}

// 0x004b2160
void SMBEditor::ModeKeys()
{
    static const struct { int key; int mode; } kKeys[] = {
        { EDITKEY_C, EDITMODE_CAMERA },   { EDITKEY_T, EDITMODE_TILES },   { EDITKEY_X, EDITMODE_PARALLAX },
        { EDITKEY_Z, EDITMODE_PROPS },    { EDITKEY_Y, EDITMODE_ANIPROPS }, { EDITKEY_H, EDITMODE_OBJECTS },
        { EDITKEY_L, EDITMODE_LIGHTS },   { EDITKEY_N, EDITMODE_ANIMALS },
    };
    // (The original only looks at control for "c", so that control and "n"
    // or "l" change the mode too.)
    if (Ctrl())
        return;
    for (const auto& entry : kKeys) {
        if (Pressed(entry.key)) {
            SetMode(entry.mode);
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// The step

// 0x004b3470, 0x004b34d0
void SMBEditor::UpdateButtons()
{
    bool any = false;
    if (!FormOpen()) {
        for (EditorButton* button : m_buttons) {
            any = any || button->Hit();
            button->Update();
        }
    }
    if (!any)
        g_editorLibrary->SetText("hotkey", "%s", "");
    for (int i = 0; i < 8; ++i)
        m_layerButtons[i]->SetLatched(kLayers[i].layer == m_layer);
    for (int i = 0; i < NUM_EDITMODES; ++i)
        m_modeButtons[i]->SetLatched(i == m_mode);
    m_waypointsButton->SetLatched(m_waypoints);
}

// The part of 0x004b2800 that moves the view: w, a, s and d, and q and e
// for nearer and farther.
void SMBEditor::UpdateCamera()
{
    Camera& camera = GameCamera();
    if (!FormOpen() && !Ctrl()) {
        if (Held(EDITKEY_W)) camera.m_eye[1] += 10.0f;
        if (Held(EDITKEY_S)) camera.m_eye[1] -= 10.0f;
        if (Held(EDITKEY_A)) camera.m_eye[0] -= 10.0f;
        if (Held(EDITKEY_D)) camera.m_eye[0] += 10.0f;
        if (Held(EDITKEY_E)) camera.m_eye[2] += 10.0f;
        if (Held(EDITKEY_Q)) camera.m_eye[2] -= 10.0f;
    }
    // (The original stops at 0, where nothing can be seen any more.)
    camera.m_eye[2] = fminf(camera.m_eye[2], -10.0f);
    camera.m_at[0] = camera.m_eye[0];
    camera.m_at[1] = camera.m_eye[1];
    camera.m_at[2] = camera.m_at[3] = 0.0f;
    camera.m_dirty = 1;
    LevelCamera().Update();   // 0x00462a90
}

static int WheelTurn()
{
    float wheel = g_mouse ? g_mouse->m_wheel : 0.0f;
    return wheel > 0.0f ? 1 : (wheel < 0.0f ? -1 : 0);
}

static int Wrap(int value, int count) { return value < 0 ? count - 1 : (value >= count ? 0 : value); }

// Mode 0 of 0x004b2800
void SMBEditor::UpdateTiles()
{
    m_icon = -1;
    int turn = WheelTurn();
    if (m_pasting) {
        if (turn != 0 && !Shift()) {
            if (Ctrl())
                m_pasteFlip = Wrap(m_pasteFlip + turn, 4);
            else
                m_pasteTurn = Wrap(m_pasteTurn + turn, 4);
        }
    } else if (turn != 0) {
        auto change = [&](int shift) {
            uint32_t bits = (m_tile >> shift) + (uint32_t)turn;
            m_tile = (m_tile & ~(3u << shift)) | (bits & 3) << shift;
        };
        if (Shift()) {
            change(18);   // the shape
        } else if (Ctrl()) {
            change(12);   // turned
        } else if (Held(EDITKEY_TAB)) {
            change(16);   // the texture turned
        } else if (Held(EDITKEY_SPACE)) {
            change(14);   // flipped
        } else if (SMBPalette* palette = SMBPalette_Current()) {
            m_tile = (m_tile & ~0xffu) | (uint32_t)Wrap((int)(m_tile & 0xff) + turn, palette->NumTiles() + 1);
        }
    }
    if (Ctrl() && Pressed(EDITKEY_C))
        CopyTiles();
    if (Ctrl() && Pressed(EDITKEY_V) && !m_copiedTiles.empty())
        m_pasting = true;
}

// 0x004a8190
void SMBEditor::UpdatePieces()
{
    m_icon = -1;
    int turn = WheelTurn();
    SMBPalette* palette = SMBPalette_Current();
    int count = palette->NumSetPieces();
    if (m_mode == EDITMODE_PARALLAX)
        count = palette->NumParallax();
    else if (m_mode == EDITMODE_ANIPROPS)
        count = palette->NumAnimations();
    else if (m_mode == EDITMODE_OBJECTS)
        count = palette->NumObstacles();
    if (Shift()) {
        m_icon = 2;
        m_depth[m_mode] += turn * 50.0f;
    } else if (Ctrl()) {
        m_icon = 3;
        m_size[m_mode] += turn * (m_mode == EDITMODE_PROPS ? 5.0f : 0.1f);
    } else if (Held(EDITKEY_SPACE)) {
        m_icon = 1;
        m_piece.m_rotation += turn * 0.15707964f;
    } else if (Held(EDITKEY_TAB)) {
        m_icon = 0;
        unsigned flip = ((m_piece.m_id >> 10) + turn) & 3;
        m_piece.m_id = (uint16_t)((m_piece.m_id & ~0xc00) | flip << 10);
    } else if (m_waypoints) {
        if (m_node)
            m_node->time += turn * 0.1f;
    } else if (turn != 0 && count > 0) {
        if (m_selected.empty()) {
            int id = m_piece.m_id & 0xff;
            id = m_mode == EDITMODE_OBJECTS ? NextObstacle(id, turn) : Wrap(id + turn, count);
            m_brushId[m_mode] = id;
            m_piece.m_id = (uint16_t)((m_piece.m_id & ~0xff) | id);
            m_piece.m_time = 0.0f;
        } else {
            for (TileLevelSetPiece* piece : m_selected) {
                piece->m_id = (uint16_t)((piece->m_id & ~0xff) | Wrap((piece->m_id & 0xff) + turn, count));
                piece->m_time = 0.0f;
            }
        }
    }
    if (Ctrl() && Pressed(EDITKEY_C)) {
        m_copiedPieces.clear();
        for (const TileLevelSetPiece* piece : m_selected) {
            m_copiedPieces.push_back(TileLevelSetPiece());
            m_copiedPieces.back().CopyFrom(*piece);
        }
    }
    if (Ctrl() && Pressed(EDITKEY_V) && !m_copiedPieces.empty()) {
        m_pasting = true;
        m_copiedCentre[0] = m_copiedCentre[1] = 0.0f;
        for (const TileLevelSetPiece& piece : m_copiedPieces) {
            m_copiedCentre[0] += piece.m_position[0] / (float)m_copiedPieces.size();
            m_copiedCentre[1] += piece.m_position[1] / (float)m_copiedPieces.size();
        }
    }
    if (!m_selected.empty()) {
        MovePieces();
        OrderPieces();
    }
}

// Mode 6 of 0x004b2800
void SMBEditor::UpdateLight()
{
    Light2D* light = m_light ? m_light : m_brushLight;
    if (!light)
        return;
    if (light == m_light) {
        float move[2];
        ArrowKeys(Shift() ? 10.0f : 1.0f, move);
        light->position[0] += move[0];
        light->position[1] += move[1];
    } else {
        PointerAt(0.0f, light->position);
    }
    int turn = WheelTurn();
    if (Held(EDITKEY_SPACE))
        light->rotation += turn * (Ctrl() ? 0.08726646f : 0.017453292f);
    else
        light->radius = fmaxf(1.0f, light->radius + turn * (Ctrl() ? 10.0f : 1.0f));
}

// Mode 7 of 0x004b2800
void SMBEditor::UpdateAnimal()
{
    int turn = WheelTurn();
    SMBAnimals* animals = Animals_Current();
    if (!animals)
        return;
    for (int i = 0; i < NUM_ANIMAL_TYPES && (turn != 0 || !animals->HasType(m_animalType)); ++i) {
        m_animalType = Wrap(m_animalType + (turn != 0 ? turn : 1), NUM_ANIMAL_TYPES);
        if (animals->HasType(m_animalType))
            break;
    }
}

// 0x004b2800
void SMBEditor::Update()
{
    TileLevel* level = g_game->m_level;
    if (!g_keyboard || !level)
        return;
    if (m_form)
        m_form->Update();
    level = g_game->m_level;   // a form may have loaded another
    if (g_game->m_lighting)
        g_game->m_lighting->MarkDirty();   // 0x0046f080
    UpdateButtons();
    if (m_highlight >= 0) {   // 0x004b36f0
        LevelRenderLayer* layer = level->Layer(m_highlight);
        m_highlightTime += g_engine->TimeStepF();
        if (m_highlightTime >= kHighlightTime) {
            EndHighlight();
        } else {
            float t = sinf(m_highlightTime / kHighlightTime * 1.5707964f);
            for (int i = 0; i < 4; ++i)
                layer->m_color[i] = 1.0f + (m_highlightColour[i] - 1.0f) * t;
            layer->m_shaderParam = 1.0f + (m_highlightParam - 1.0f) * t;
        }
    }
    g_editorLibrary->SetText("objectinfo", "Objects: %i / 400", level->m_numObjects);
    level->m_paths.MoveFirstNodes();   // 0x00513f30
    m_snap = Held(EDITKEY_BACKQUOTE);
    if (Held(EDITKEY_B) && !FormOpen()) {
        // The start of the level (and of the camera).
        float world[4] = {};
        PointerAt(0.0f, world);
        level->SnapPoint(world, 1.0f);
        level->m_start[0] = world[0];
        level->m_start[1] = world[1];
        LevelCamera().m_first->position[0] = world[0];
        LevelCamera().m_first->position[1] = world[1];
    }
    if (!PopupMessage_IsOpen())
        UpdateCamera();
    if (FormOpen())
        return;   // (the original goes on, and the keys typed change things)
    switch (m_mode) {
    case EDITMODE_TILES: UpdateTiles(); break;
    case EDITMODE_CAMERA: break;
    case EDITMODE_LIGHTS: UpdateLight(); break;
    case EDITMODE_ANIMALS: UpdateAnimal(); break;
    default: UpdatePieces(); break;
    }
    if (Ctrl() && Pressed(EDITKEY_S))
        m_saveForm->Open();
    else if (Ctrl() && Pressed(EDITKEY_L))
        m_loadForm->Open();
    else if (Ctrl() && Pressed(EDITKEY_N))
        ((EditorForm*)m_newForm)->Open();
    else
        ModeKeys();
}

} // namespace SMB_1
