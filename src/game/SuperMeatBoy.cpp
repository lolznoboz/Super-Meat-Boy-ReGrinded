// SuperMeatBoy\Src\SuperMeatBoy.cpp
#include "SuperMeatBoy.h"
#include "RaceMode.h"
#include "ConsoleCharacters.h"
#include "engine/Joystick.h"
#include "SMBAnimal.h"
#include "SMBBoss.h"
#include "CutSceneManager.h"
#include "MeatBoyCharactor.h"
#include "MeatHUD.h"
#include "SMBEditor.h"
#include "Lighting2D.h"
#include "SMBInstructions.h"
#include "Achievements.h"
#include "SMBMenu.h"
#include "SMBPortal.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "SMBPalette.h"
#include "TehInternets.h"
#include "ReplayRecorder.h"
#include "engine/LevelBase.h"
#include "engine/Audio.h"
#include "engine/RenderLayer.h"
#include "engine/Camera.h"
#include "engine/D3DGraphics.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/Loader.h"
#include "engine/Log.h"
#include "engine/PropertiesFile.h"
#include "engine/Registry.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"
#include "engine/Win32/File.h"
#include "engine/Win32/UserProfile.h"
#include "platform/PlatformWindow.h"

#include <stdlib.h>
#include <string.h>
namespace SMB_1 {

static void OnMuteKey(KeyState* key, void*);   // 0x00468110
static void OnEditorKey(KeyState* key, void*);
static bool g_bossMode = false;   // DAT_0070a208 "-boss"

int g_keyJump = 118;
int g_keySpecial = 67;
int g_keyLeft = 65;
int g_keyRight = 109;
int g_keyUp = 127;
int g_keyDown = 31;
int g_padJump = 0;
int g_padSpecial = 2;
int g_padUseAnalog = 1;

int g_musicVolume = 100;
int g_soundVolume = 100;
int g_oldSaveFound = 0;

// 0x00455fe0: logs "ERROR: <msg>" and shows it, without exiting.
static void ShowError(const char* msg)
{
    Log_Printf(g_engineLog, "ERROR: %s", msg);
    Platform::Window_ShowError(g_window ? g_window->Handle() : nullptr, "Error", msg);
}

// 0x00466900
static int PadButton(const PropertiesValue* v)
{
    int button = atoi(v->value) - 1;
    if (button < 1)
        button = 0;
    if (button > 11)
        button = 11;
    return button;
}

// 0x00467a60
void LoadButtonMap()
{
    if (!File::Exists("buttonmap.cfg", 0))
        return;

    PropertiesFile config;
    config.Load("buttonmap.cfg", 0);
    bool invalid = false;

    const PropertiesBlock* pad = nullptr;
    config.FindBlock(&pad, "gamepad");
    if (pad) {
        const PropertiesValue* jump = PropertiesFile::FindValue(pad, "jump");
        const PropertiesValue* special = PropertiesFile::FindValue(pad, "special");
        const PropertiesValue* analog = PropertiesFile::FindValue(pad, "useanalog");
        if (!jump || !special || !analog)
            invalid = true;
        if (jump)
            g_padJump = PadButton(jump);
        if (special)
            g_padSpecial = PadButton(special);
        if (analog)
            g_padUseAnalog = strcmp(analog->value, "true") == 0;
    }

    const PropertiesBlock* keys = nullptr;
    config.FindBlock(&keys, "keyboard");
    if (keys) {
        const PropertiesValue* up = PropertiesFile::FindValue(keys, "up");
        const PropertiesValue* down = PropertiesFile::FindValue(keys, "down");
        const PropertiesValue* right = PropertiesFile::FindValue(keys, "right");
        const PropertiesValue* left = PropertiesFile::FindValue(keys, "left");
        const PropertiesValue* jump = PropertiesFile::FindValue(keys, "jump");
        const PropertiesValue* special = PropertiesFile::FindValue(keys, "special");
        if (!jump || !special || !up || !down || !right || !left || invalid) {
            g_keyUp = 127;
            g_keyDown = 31;
            g_keyRight = 109;
            g_keyLeft = 65;
            g_keySpecial = 67;
            g_keyJump = 118;
            g_padJump = 0;
            g_padSpecial = 1;
            ShowError("The Button Config File is Invalid\n"
                      "Copy buttonmap.cfg.bak in the install directory and rename it to buttonmap.cfg\n"
                      "Controls are now being set to Defaults");
        } else {
            g_keyUp = Keyboard_KeyFromName(up->value);
            g_keyDown = Keyboard_KeyFromName(down->value);
            g_keyRight = Keyboard_KeyFromName(right->value);
            g_keyLeft = Keyboard_KeyFromName(left->value);
            g_keyJump = Keyboard_KeyFromName(jump->value);
            g_keySpecial = Keyboard_KeyFromName(special->value);
        }
    }
    // Note: a file with no "keyboard" block never reports a bad gamepad block.
}

GSuperMeatBoy* g_game = nullptr;   // DAT_0070a1a0

// LastLayer
class LastLayer : public RenderLayer
{
public:
    // 0x00468590: the screen fade. TODO: the hazard shapes drawn for
    // debugging (DAT_0070b6c0 +0x574 == 2).
    void Render() override { g_screenFade.Draw(); }
};

class ResolutionLayer : public RenderLayer
{
public:
    void Render() override {}   // 0x00468a70
};

ScreenFade g_screenFade;

// 0x004693f0
void ScreenFade::Start(float holdTime, float fadeLength, const float* fadeColour)
{
    hold = holdTime;
    length = fadeLength;
    colour[0] = fadeColour[0];
    colour[1] = fadeColour[1];
    colour[2] = fadeColour[2];
    colour[3] = 0.0f;
    clearing = 1;
}

// 0x004693c0
void ScreenFade::Cover(float fadeLength, const float* fadeColour)
{
    length = fadeLength;
    colour[0] = fadeColour[0];
    colour[1] = fadeColour[1];
    colour[2] = fadeColour[2];
    colour[3] = 0.0f;
    clearing = 0;
}

// 0x00468a80
bool ScreenFade::Draw()
{
    float step = (float)g_engine->TimeStep();   // 0x004f9950
    if (clearing == 1) {
        if (hold <= 0.0f) {
            colour[3] -= step / length;
            if (colour[3] <= 0.0f)
                return false;
        } else {
            colour[3] = 1.0f;
            hold -= step;
        }
        g_graphics->ClearTexGens();
        g_graphics->ClearPixelStages();
    } else {
        g_graphics->ClearTexGens();
        g_graphics->ClearPixelStages();
        if (1.0f <= colour[3])
            return false;
        colour[3] += step / length;
    }
    Camera& camera = GameCamera();
    camera.SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);   // 0x005047e0
    camera.Apply(2);                                          // 0x00504750
    g_graphics->EditMatrix(0).SetIdentity();
    g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->SetPixelConstant(0, colour);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    return true;
}

// The game layer: a plain render layer (0x004f46f0, which tints its
// objects towards the layer colour; the game copies layer 0's colour and
// amount into it) holding the game object (vtable 0x0067f9c4, its render
// 0x00468540 at +0x10), which draws the characters and their meat.
class CharacterLayer : public RenderLayer
{
public:
    void Render() override
    {
        // 0x004f46f0: the layer's tint.
        g_graphics->SetFogStage(SRC_OUTCOLOR, 0, SRC_CONSTANT2, 0, OP_LERP_X);
        g_graphics->SetShaderParams(m_shaderParam, 0.0f, 0.0f, 0.0f);
        g_graphics->SetPixelConstant(1, m_color);
        RenderGameObject();
        g_graphics->DisableFog();
    }

private:
    // 0x00468540
    static void RenderGameObject()
    {
        if (g_game->m_state == 2)
            return;
        g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
        g_graphics->SetRenderState(RS_SRCBLEND, 4);
        g_graphics->SetRenderState(RS_DESTBLEND, 5);
        RenderCharacters();   // 0x004e9fc0
    }
};

// AnimalLayer (0x004683e0): the level's animals, tinted like the game
// layer, alpha blended without depth writes.
class AnimalLayer : public RenderLayer
{
public:
    void Render() override
    {
        g_graphics->SetFogStage(SRC_OUTCOLOR, 0, SRC_CONSTANT2, 0, OP_LERP_X);   // 0x004f2bc0
        g_graphics->SetShaderParams(m_shaderParam, 0.0f, 0.0f, 0.0f);   // 0x004f2d20
        g_graphics->SetPixelConstant(1, m_color);   // 0x004f2d00
        g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
        g_graphics->SetRenderState(RS_SRCBLEND, 4);
        g_graphics->SetRenderState(RS_DESTBLEND, 5);
        g_graphics->SetRenderState(RS_CULLMODE, 0);
        g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
        g_graphics->SetRenderState(RS_ZFUNC, 7);
        GameCamera().Apply(1);   // 0x00504750
        if (SMBAnimals* animals = Animals_Current())
            animals->DrawAll();   // 0x004d6700
        g_graphics->DisableFog();   // 0x004f2320
    }
};

// BossLayer (0x004684d0): the current boss, not tinted.
class BossLayer : public RenderLayer
{
public:
    void Render() override
    {
        g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
        g_graphics->SetRenderState(RS_SRCBLEND, 4);
        g_graphics->SetRenderState(RS_DESTBLEND, 5);
        g_graphics->SetRenderState(RS_CULLMODE, 0);
        g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
        g_graphics->SetRenderState(RS_ZFUNC, 7);
        GameCamera().Apply(1);   // 0x00504750
        Boss_Render();           // 0x004f19e0
    }
};

// RenderSetupLayer (vtable slot 1 0x004687b0): first in the list. Clears
// the screen and, while a level is played, moves the camera.
class RenderSetupLayer : public RenderLayer
{
public:
    void Render() override;
};

// 0x00468610: the light target added over everything drawn so far.
class LightLayer : public RenderLayer
{
public:
    void Render() override
    {
        if (g_game->m_state == 2 || g_lightsOn == 0 || !g_game->m_lighting)
            return;
        Graphics* g = g_graphics;
        int slot = g->SetTexture(0xff, g_game->m_lighting->Target());   // 0x004f2e50
        g->DisableFog();
        g->ClearPixelStages();
        g->ClearTexGens();
        g->SetPixelStage(SourceTexture(slot), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
        g->SetSamplerState(slot, SS_MINFILTER, 2);   // linear
        g->SetSamplerState(slot, SS_MAGFILTER, 2);
        g->SetRenderState(RS_ZFUNC, 7);
        g->SetRenderState(RS_ZWRITEENABLE, 0);
        g->SetMatrixMode(0);
        g->EditMatrix(3).SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);   // 0x00452780
        g->SetRenderState(RS_SRCBLEND, 1);    // one
        g->SetRenderState(RS_DESTBLEND, 1);   // one
        g->EditMatrix(0).SetIdentity();
        g->SetRenderState(RS_CULLMODE, 0);
        g->Draw(g_fullscreenQuad, nullptr);
        g->SetTexture(slot, nullptr);
        g->SetRenderState(RS_SRCBLEND, 4);
        g->SetRenderState(RS_DESTBLEND, 5);
    }
};

static RenderLayer* g_renderSetupLayer = nullptr;   // DAT_0070a1ec
static RenderLayer* g_lightLayer = nullptr;         // DAT_0070a1f0 LightLayer (0x00468610)
static RenderLayer* g_bossLayer = nullptr;          // DAT_0070a1f4 BossLayer (0x004684d0)
static RenderLayer* g_animalLayer = nullptr;        // DAT_0070a1f8 AnimalLayer (0x004683e0)
static RenderLayer* g_resolutionLayer = nullptr;    // DAT_0070a1fc ResolutionLayer (0x00468a70, draws nothing)
static RenderLayer* g_lastLayer = nullptr;          // DAT_0070a1e8 LastLayer (0x00468590)

// DAT_0070a23c: the colour the screen is cleared to (TODO: where it is
// set; zero, black, until then).
static const Color kClearColor = { 0.0f, 0.0f, 0.0f, 0.0f };

// 0x004687b0
void RenderSetupLayer::Render()
{
    g_graphics->DisableFog();   // 0x004f2320
    g_graphics->SetViewportMode(0);
    g_d3dGraphics->ResetViewport(0);   // thunk 0x00628530
    g_graphics->Clear(kClearColor, 3);
    g_graphics->SetViewportMode(1);
    g_d3dGraphics->ResetViewport(1);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    int state = g_game->m_state;
    if ((state == GAMESTATE_GAME || state == 8) && g_game->m_level) {
        if (g_detailLevel == DETAIL_LOW || g_detailLevel == DETAIL_ULTRALOW)
            g_lightsOn = 0;
        // The original draws tile layers 2, 0 and 1 from their cached
        // buffers here (render mode 1) with depth writes and an alpha test,
        // to fill the depth buffer, then clears the colour again; this
        // version draws them one tile at a time in their own layers
        // (render mode 0), so the camera is all that is left.
        g_game->m_level->m_renderMode = 0;
        LevelCamera().m_following = 1;
        GameCamera().Apply(1);   // 0x00504750
        LevelCamera().Update();  // 0x00462a90
        if (g_lightsOn == 1 && g_game->m_lighting)
            g_game->m_lighting->Render();   // 0x0046cdf0
    }
    if (state == GAMESTATE_EDITOR && g_game->m_level) {
        // The editor moves the camera itself.
        g_game->m_level->m_renderMode = 0;
        LevelCamera().m_following = 0;
        GameCamera().Apply(1);
        if (g_lightsOn == 1 && g_game->m_lighting)
            g_game->m_lighting->Render();   // 0x0046cdf0
    }
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 3);
    g_graphics->SetRenderState(RS_ALPHAFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
    g_graphics->RestoreBackBuffer();   // 0x004f29d0
    g_graphics->Clear(kClearColor, 1);
}

// 0x00465480: TODO (only the shell exists so the engine can start; of the
// command line only "-devmode" is read so far).
GSuperMeatBoy::GSuperMeatBoy(const char* commandLine)
{
    if (commandLine && strstr(commandLine, "-devmode"))
        m_devMode = 1;
    if (commandLine && strstr(commandLine, "-boss"))
        g_bossMode = true;
    // Not in the original, where nothing turns the demo on.
    if (commandLine && strstr(commandLine, "-demo"))
        g_isDemo = 1;
    // Nor this, the race mode's start (0x004ccba0 has no caller).
    Race_ParseOptions(commandLine);
    g_game = this;
}

// Part of 0x00467060: the settings kept in the registry.
static void LoadSettings()
{
    g_musicVolume = kMusicVolumeDefault;
    g_soundVolume = kSoundVolumeDefault;
    // TODO: DAT_0070a238 = profile setting 0; 0x00465380 fills a 250-entry
    // identity table (DAT_007099b8); 0x00458b90 / 0x00458bb0 store two
    // table pointers; Steam overlay and callback setup (0x00456c20); a
    // second Registry(1) (DAT_0070a228).

    Registry::Entry* entry = nullptr;
    if (g_registry->Get("PROFILESETTING1", &entry))
        g_soundVolume = entry->value.i;
    else
        entry->value.i = kSoundVolumeDefault;
    if (g_registry->Get("PROFILESETTING0", &entry))
        g_musicVolume = entry->value.i;
    else
        entry->value.i = kMusicVolumeDefault;
    if (g_registry->Get("oldost", &entry)) {
        g_oldSaveFound = entry->value.i;
    } else {
        bool exists = File::Exists("UserData/savegame.dat", 0);
        entry->value.i = exists ? 1 : 0;
        entry->type = Registry::TYPE_INT;
        g_oldSaveFound = exists ? 1 : 0;
        g_registry->Save();
    }
    // The X / O setting (not in the original).
    if (g_registry->Get("padacceptwitho", &entry)) {
        g_padAcceptWithO = entry->value.i == 1 ? 1 : 0;
    } else {
        entry->value.i = 0;
        entry->type = Registry::TYPE_INT;
    }
    // The Characters setting (not in the original; see ConsoleCharacters.h).
    if (g_registry->Get("characterset", &entry)) {
        g_characterSet = entry->value.i >= 0 && entry->value.i < CHARSET_COUNT ? entry->value.i : CHARSET_BOTH;
    } else {
        entry->value.i = CHARSET_BOTH;
        entry->type = Registry::TYPE_INT;
    }
    // The Online Worlds setting (not in the original; see TehInternets.h).
    if (g_registry->Get("onlineworlds", &entry)) {
        g_onlineWorldSet =
            entry->value.i >= 0 && entry->value.i < ONLINEWORLDS_COUNT ? entry->value.i : ONLINEWORLDS_BOTH;
    } else {
        entry->value.i = ONLINEWORLDS_BOTH;
        entry->type = Registry::TYPE_INT;
    }
}

// 0x00467060
void GSuperMeatBoy::Init()
{
    if (SMB_PLAYER == 0)
        for (int i = 0; i < 4; ++i)
            new UserProfile(i);   // 0x00456b10: DAT_00711e10[0..3]
    LoadButtonMap();
    g_graphics->SetViewportMode(1);
    if (SMB_PLAYER == 0)
        LoadSettings();   // the second player's are copied from there

    g_cutSceneManager = new GSMBCutSceneManager(1);

    // TODO: key callbacks (0x004f6a60 x3) and the character list
    // (0x004e8e10, DAT_0070b298).
    g_replayRecorder = new ReplayRecorder;   // 0x004babd0

    // Every character, for both players.
    for (int type = 0; type < NUM_CHARACTER_SLOTS; ++type) {
        LoadCharacterSlot(type, 0, 1);
        LoadCharacterSlot(type, 1, 1);
    }

    m_lighting = new Lighting2D;   // 0x0046c110
    // TODO: in dev mode the first player's character.

    m_gameLayer = new CharacterLayer;   // the game itself (0x004f4010 adds it as a layer)
    g_renderSetupLayer = new RenderSetupLayer;
    g_lightLayer = new LightLayer;
    g_bossLayer = new BossLayer;
    g_animalLayer = new AnimalLayer;
    g_resolutionLayer = new ResolutionLayer;
    RenderLayer_Add(g_renderSetupLayer);
    RenderLayer_Add(m_gameLayer);
    LevelCamera();   // 0x00462360 (0xd08 bytes, +0x20)
    // TODO: DAT_0070a268 = (0, 0, -800, 0).

    new SMBEditor();
    g_editor->m_unkC8 = m_devMode == 1 && g_bossMode ? 1 : 0;
    g_beforeIntro = m_devMode == 0 ? 1 : 0;
    new GMeatHUD();
    new GSMBMenu();
    if (SMB_PLAYER == 0)
        Achievements_Init();
    new SMBInstructions();
    g_lastLayer = new LastLayer;   // colour DAT_006f6778, alpha 1
    if (m_devMode == 1) {
        // The first player's character, and an empty level to start from.
        SetCharacter(CHAR_MEATBOY);
        g_editor->NewLevel(50, 50, "forest.lp");   // 0x004ab470
    }
    g_graphics->SetViewportMode(m_devMode == 1 ? 0 : 1);
    if (SMB_PLAYER == 0)
        new SMBPortal();
    // TODO: device callback 0x00468c70.
    if (g_keyboard && SMB_PLAYER == 0)
        g_keyboard->SetCallback(0x45, OnMuteKey, nullptr);   // M

    if (SMB_PLAYER == 1) {
        // The second player's game waits for a race, as if on the title
        // with nothing shown.
        m_state = GAMESTATE_MAINMENU;
        Loader_WaitAll();
        return;
    }

    // The first state: the intro player (the level, in dev mode).
    RenderLayer_Remove(g_cutSceneManager);
    RenderLayer_Remove(g_resolutionLayer);
    m_prevState = m_state;
    if (m_state == GAMESTATE_GAME)
        HideGame();
    if (m_devMode == 0) {
        ShowIntroPlayer();
        RenderLayer_Add(g_cutSceneManager);
        RenderLayer_Add(g_resolutionLayer);
        m_state = GAMESTATE_INTRO;
    } else {
        ShowGame();   // 0x00469a30
        RenderLayer_Add(g_cutSceneManager);
        RenderLayer_Add(g_resolutionLayer);
        m_state = GAMESTATE_GAME;
        g_levelUncovered = 1;
        // The developer's keys. (F3, F4 and F5 open unfinished screens that
        // are not rebuilt.)
        if (g_keyboard)
            g_keyboard->SetCallback(0x25, OnEditorKey, nullptr);   // F1
    }
    // TODO: 0x00512bd0(DAT_0070a20c); outside dev mode
    // 0x00462120 and 0x00453cf0; DAT_0070a1d8 = 1.
    if (m_devMode == 0) {
        Loader_WaitAll();   // 0x00511180
        g_engine->StopLoadingThread();   // 0x004f8470
    }
}

// 0x00467ff0
void GSuperMeatBoy::ShowGameLayers()
{
    if (g_bossLayer) g_bossLayer->m_enabled = 1;
    if (g_hud) g_hud->m_enabled = 1;
    if (g_menu) g_menu->m_enabled = 1;
    if (g_animalLayer) g_animalLayer->m_enabled = 1;
    if (m_level) {
        for (int i = 0; i < TileLevel::NUM_LAYERS; ++i)
            m_level->Layer(i)->m_enabled = 1;
    }
}

// 0x00467ed0
void GSuperMeatBoy::HideGameLayers()
{
    if (g_bossLayer) g_bossLayer->m_enabled = 0;
    if (g_hud) g_hud->m_enabled = 0;
    if (g_menu) g_menu->m_enabled = 0;
    if (g_animalLayer) g_animalLayer->m_enabled = 0;
    if (m_level) {
        for (int i = 0; i < TileLevel::NUM_LAYERS; ++i)
            m_level->Layer(i)->m_enabled = 0;
    }
}

void SetGameLayersVisible(bool visible)
{
    if (!g_game)
        return;
    if (visible)
        g_game->ShowGameLayers();
    else
        g_game->HideGameLayers();
}

// Part of 0x00469070 (and of showing a level again): the lights go over
// tile layer 1, under layer 6 (the level's front).
void GSuperMeatBoy::InsertLightLayer()
{
    if (m_level)
        RenderLayer_InsertAfter(g_lightLayer, m_level->Layer(1));   // 0x004f4100 / 0x0050fb80
}

void GSuperMeatBoy::InsertBossLayer()
{
    if (!m_level)
        return;
    if (g_boss && g_boss->DrawnBehindLevel())
        RenderLayer_InsertBefore(g_bossLayer, m_level->Layer(0));   // 0x004f41e0
    else
        RenderLayer_InsertAfter(g_bossLayer, g_lightLayer);         // 0x004f4100
}

void GSuperMeatBoy::InsertTopLayers()
{
    RenderLayer_Remove(g_hud);
    RenderLayer_Remove(g_lastLayer);
    if (m_state == GAMESTATE_GAME && m_devMode == 0 && RenderLayer_IsAdded(g_cutSceneManager)) {   // 0x004f4420
        RenderLayer_InsertBefore(g_hud, g_cutSceneManager);
        RenderLayer_InsertBefore(g_lastLayer, g_cutSceneManager);
    } else {
        RenderLayer_Add(g_hud);
        RenderLayer_Add(g_lastLayer);
    }
}

void GSuperMeatBoy::InsertAnimalLayer()
{
    if (!m_level || !g_animalLayer)
        return;
    RenderLayer_Remove(g_animalLayer);   // 0x004f4550
    RenderLayer_InsertAfter(g_animalLayer, m_level->Layer(1));
}

void SetAnimalLayerColour(const float* colour, float shaderParam)
{
    if (!g_animalLayer)
        return;
    for (int i = 0; i < 4; ++i)
        g_animalLayer->m_color[i] = colour[i];
    g_animalLayer->m_shaderParam = shaderParam;
}

// 0x00468110: the M key turns every sound off, or back on (DAT_0070a278).
static int g_soundMuted = 0;
// F1 in the developer mode
static void OnEditorKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_editor->Toggle();   // 0x00469970
}

static void OnMuteKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    if (g_soundMuted == 0)
        Audio_MuteAll();     // 0x00530a40
    else
        Audio_UnmuteAll();   // 0x00530db0
    g_soundMuted = g_soundMuted == 0;
}

// 0x00468160. With `quiet` 0 the original also logs "Pausing....",
// hides the state's screens and later shows them again (0x0046a5d0);
// nothing in this build calls it that way, so only the quiet form is here.
void GSuperMeatBoy::OnDeviceLost(int lost, int quiet)
{
    if (quiet != 1)
        return;
    if (lost == 1 && m_state != GAMESTATE_DEVICELOST) {
        m_prevState = m_state;
        m_state = GAMESTATE_DEVICELOST;
        Audio_MuteAll();     // 0x00530a40
        return;
    }
    if (m_state == GAMESTATE_DEVICELOST && lost == 0) {
        m_state = m_prevState;
        m_prevState = GAMESTATE_DEVICELOST;
        Audio_UnmuteAll();   // 0x00530db0
    }
}

// 0x00466d40
void GSuperMeatBoy::HideGame()
{
    Log_Printf(g_engineLog, "Hiding The game");
    Log::Indent(g_engineLog);
    RenderLayer_Remove(m_gameLayer);
    RenderLayer_Remove(g_lightLayer);
    RenderLayer_Remove(g_lastLayer);
    RenderLayer_Remove(g_bossLayer);
    RenderLayer_Remove(g_animalLayer);
    RenderLayer_Remove(g_hud);
    if (m_level)
        m_level->RemoveLayers();   // 0x0050d4a0
    if (m_player)
        m_player->UnbindKeys();   // 0x004e1be0
    if (g_keyboard) {
        g_keyboard->SetCallback(0x13, nullptr, nullptr);
        g_keyboard->SetCallback(0x61, nullptr, nullptr);
        g_keyboard->SetCallback(0x23, nullptr, nullptr);
    }
    Pads_SetButtonCallback(PADBUTTON_START, nullptr, nullptr);
    // TODO: 0x00458390 (rich presence).
    // Not in the original: after a boss's intro (0x004c8bb0) the state is
    // entered a second time, which started the boss's music over. It plays
    // on instead.
    bool bossIntroDone = m_startingLevel == 1 && m_chapter.m_side == 10;
    if (g_menuStartsLevel == 0 && !bossIntroDone)
        m_chapter.StopLevelMusic();   // 0x004771b0
    if (g_audio)
        g_audio->SetAttenuation(0);   // 0x004fb230
    g_gameShown = 0;   // DAT_0070a1c8
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Hiding Game");
}

// 0x00469e90
void GSuperMeatBoy::ShowIntroPlayer()
{
    Log_Printf(g_engineLog, "Showing Intro Player");
    Log::Indent(g_engineLog);
    g_hud->ShowIntro();
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Showing Introplayer");
}

// 0x00466ed0 (0x00460c10, the HUD's part, is empty)
void GSuperMeatBoy::HideIntroPlayer()
{
    Log_Printf(g_engineLog, "Hiding Intro Player");
    Log::Indent(g_engineLog);
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Hiding Intro Player");
}

// 0x0046a5d0. Only the intro, title and main menu states are rebuilt.
void GSuperMeatBoy::ChangeState(int state)
{
    RenderLayer_Remove(g_cutSceneManager);
    RenderLayer_Remove(g_resolutionLayer);
    m_prevState = m_state;
    if (((state == GAMESTATE_CHAPTERMAP || state == GAMESTATE_MAINMENU) &&
         (m_state == GAMESTATE_GAME || m_state == 8 || m_state == 0xf)) ||
        state == GAMESTATE_WORLDMAP)
        UnloadLevel();   // 0x00466600
    switch (m_state) {
    case GAMESTATE_GAME:
    case 8:
        HideGame();
        break;
    case GAMESTATE_INTRO:
        HideIntroPlayer();
        break;
    case GAMESTATE_MAINMENU:
        g_menu->HideMainMenu();
        break;
    case GAMESTATE_WORLDMAP:
        // 0x00466ff0
        Log_Printf(g_engineLog, "Hiding World Map");
        g_menu->HideWorldMap();
        Log_Printf(g_engineLog, "Finished Hiding World Map");
        break;
    case GAMESTATE_TITLE:
        g_menu->HideTitle();
        break;
    case GAMESTATE_CHAPTERMAP:
        // 0x00466cf0 (its last line does say "World Map")
        Log_Printf(g_engineLog, "Hiding Chapter Map");
        g_menu->HideLevelMenu();
        Log_Printf(g_engineLog, "Finished Hiding World Map");
        break;
    default:
        break;
    }
    switch (state) {
    case GAMESTATE_INTRO:
        ShowIntroPlayer();
        break;
    case GAMESTATE_MAINMENU:
        // TODO: 0x00502ae0(0)
        g_menu->ShowMainMenu(0);
        break;
    case GAMESTATE_TITLE:
        // TODO: DAT_0070a1a4 = 0
        g_menu->ShowTitle(0);
        break;
    case GAMESTATE_WORLDMAP:
        // 0x0046a570
        Log_Printf(g_engineLog, "Showing World Map");
        g_menu->ShowWorldMap(0);
        Log_Printf(g_engineLog, "Finished Showing World Map");
        break;
    case GAMESTATE_CHAPTERMAP:
        // 0x004695b0
        Log_Printf(g_engineLog, "Showing Chapter Map");
        g_menu->ShowLevelMenu(0);
        Log_Printf(g_engineLog, "Finished Showing Chapter Map");
        break;
    case GAMESTATE_GAME:
        ShowGame();
        break;
    default:
        // TODO: 1 (the editor), 8, ...
        break;
    }
    RenderLayer_Add(g_cutSceneManager);
    RenderLayer_Add(g_resolutionLayer);
    m_state = state;
}

// 0x0046ab30
void GSuperMeatBoy::Update()
{
    // TODO: the loading check (0x004f8d70), the "return to title" request
    // (DAT_0070a1a4), the profile sign-in checks and the level timer.
    Race_Update();   // (the original runs it after the cutscenes)
    g_cutSceneManager->Update();   // 0x00464780
    switch (m_state) {
    case GAMESTATE_MAINMENU:
    case GAMESTATE_TITLE:
    case GAMESTATE_WORLDMAP:
    case 9:
        if (g_menu)
            g_menu->Update();
        g_hud->Update();   // 0x00461cd0
        break;
    case GAMESTATE_GAME:
        UpdateLevel();
        break;
    case 8:   // the level's end
        if (g_menu)
            g_menu->Update();   // 0x004cdd00
        g_hud->Update();        // 0x00461cd0
        break;
    case GAMESTATE_PAUSED:
        // Only the pause menu runs (and the camera is left as it is).
        g_menu->Update();   // 0x004cdd00
        return;
    case GAMESTATE_EDITOR:
        g_editor->Update();   // 0x004b2800
        break;
    default:
        // TODO: the other states.
        break;
    }
    GameCamera().Apply(1);   // 0x00504750(1)
}

} // namespace SMB_1
