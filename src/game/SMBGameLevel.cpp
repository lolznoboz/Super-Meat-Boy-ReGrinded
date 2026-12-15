// Loading and showing a level (SuperMeatBoy\Src\SuperMeatBoy.cpp and
// SMBChapter.cpp).
#include "SuperMeatBoy.h"
#include "MeatBoyCharactor.h"
#include "SMBChapter.h"
#include "SMBGameCamera.h"
#include "SMBMenu.h"
#include "SMBPalette.h"
#include "SMBChapterData.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Keyboard.h"
#include "engine/LevelBase.h"
#include "engine/Log.h"
#include "engine/Win32/File.h"

#include <string>

namespace SMB_1 {

// 0x0047bbd0 (DAT_0070c190): what an .smbl file has after its objects:
// the lights, the camera points and the animals.
static void ReadLevelTrailer(File& file, TileLevel* level, int version)
{
    if (version < 2)
        return;
    uint8_t numLights = 0;
    file.Read(&numLights, 1);
    // TODO: 0x0046f0e0 clears the lights.
    SMBGameCamera& camera = LevelCamera();
    camera.ResetPoints(level->m_start);   // 0x00462a20
    for (int i = 0; i < numLights; ++i) {
        // TODO: the lights (0x0046c380): position, colour (default
        // DAT_006f6b38), radius, intensity and (from version 3) one more.
        float position[3], colour[4], radius, unk, unk2;
        file.Read(position, sizeof(position));
        file.Read(colour, sizeof(colour));
        file.Read(&radius, 4);
        if (version != 2)
            file.Read(&unk, 4);
        file.Read(&unk2, 4);
    }
    if (version >= 4) {
        uint8_t numPoints = 0;
        file.Read(&numPoints, 1);
        for (int i = 0; i < numPoints; ++i) {
            if (i == 0) {
                // The first point is the one ResetPoints made.
                file.Read(camera.m_first->position, 12);
                file.Read(&camera.m_first->time, 4);
            } else {
                CameraPoint point;
                point.position[2] = -500.0f;
                file.Read(point.position, 12);
                file.Read(&point.time, 4);
                camera.AddPoint(point);   // 0x00462680
            }
        }
    }
    // TODO: 0x004d6400 clears the animals.
    if (version > 4) {
        int numAnimals = 0;
        file.Read(&numAnimals, 4);
        for (int i = 0; i < numAnimals; ++i) {
            // TODO: the animals (0x004d56a0): type, position and (from
            // version 6) two more pairs.
            uint32_t type;
            float position[2], unk[2], unk2[2];
            file.Read(&type, 4);
            file.Read(position, 8);
            if (version > 5) {
                file.Read(unk, 8);
                file.Read(unk2, 8);
            }
        }
    }
    // TODO: version 7 and up: 0x00514490 (the level's sound regions?).
}

// 0x004665c0
void GSuperMeatBoy::SetCharacter(int character)
{
    if (m_character != character || !m_player /* || DAT_006f6820 == 1 */) {
        m_character = character;
        m_characterChanged = 1;
    }
}

// DAT_0070a1c0: steps of the level played.
static int g_levelFrames = 0;
extern uint32_t g_levelPickups;   // DAT_006f6ac0 (SMBPaletteObstacles.cpp)

// 0x00467db0
void GSuperMeatBoy::LoadPlayer(int keepPosition)
{
    // TODO: the lock DAT_0070b66c.
    if (m_player) {
        RemoveCharacter(m_player);   // 0x004e9cd0
        m_player = nullptr;
    }
    m_player = LoadCharacterSlot(m_character, 0, 0);
    // TODO: 0x00511180.
    if (keepPosition != 1) {
        // TODO: character 7 sets DAT_0070a1b4; 0x004f1a70; with a level:
        // 0x004d69b0, 0x0050da60, 0x00493270 (with a palette), 0x0046bea0
        // and the recorder (0x004bb590).
        if (m_level)
            m_player->Reset();   // vtable +0x30
    }
    m_characterChanged = 0;
}

// The GAMESTATE_GAME part of 0x0046ab30. TODO: the warp zone check
// (DAT_0070a1e4 -> 0x00466870); character 7's unlock message
// (DAT_0070a1b4 / DAT_0070a1dc); the race countdown (DAT_0070aca8 /
// DAT_0070acf0); the palette's update (0x00495760); 0x00515500; the
// entities (0x004d8b00, 0x004f1aa0); the HUD (0x00461cd0); the pause key
// with a pad (0x29 -> 0x004699e0).
void GSuperMeatBoy::UpdateLevel()
{
    if (g_menu)
        g_menu->Update();   // 0x004cdd00
    if (m_characterChanged == 1) {
        LoadPlayer(0);
        if (m_player)
            m_player->Appear();   // vtable +0x34
    }
    if (m_player)
        m_player->Update();   // vtable +0x1c
    // TODO: the HUD keeps this timer (0x00461cd0), stopped while the
    // character appears or after the level ends.
    if (m_state == GAMESTATE_GAME && m_player && m_player->Anim() != ANIM_APPEAR)
        m_levelTime += g_engine ? (float)g_engine->TimeStep() : 0.0f;   // 0x004f9950
    ++g_levelFrames;
}

// 0x00466600. TODO: 0x004f19c0, the palette's release (0x00508e30(0) on
// DAT_0070a22c, kept loaded here), 0x0048e530 and 0x0046cb00.
void GSuperMeatBoy::UnloadLevel()
{
    if (m_level) {
        m_level->RemoveLayers();
        delete m_level;   // 0x0050abe0
        m_level = nullptr;
    }
    if (m_player)
        RemoveCharacter(m_player);   // 0x004e9cd0
    m_player = nullptr;
    m_characterChanged = 1;
}

// 0x00469ee0 (with 0x004cd040): any key after the level: back to the
// chapter map.
static void OnLevelDoneKey(KeyState* key, void*)
{
    if (key && key->state != KEYSTATE_PRESSED)
        return;
    if (g_game->m_levelStarting != 0)
        return;
    if (g_keyboard) {
        static const int kKeys[8] = { 0x76, 0x6c, 0x6f, 0x43, 0x1b, 10, 0x71, 0x23 };
        for (int k : kKeys)
            g_keyboard->SetCallback(k, nullptr, nullptr);
    }
    g_game->ReturnToChapterMap();
}

// 0x00466250. TODO: the warp zone's end (`warp` 1: 0x00465260 /
// 0x0046b200, 0x0046fc70(0, 1)); the race mode (DAT_0070aca8); the
// options it binds (space / enter watch the replay, 0x0046b1e0 ->
// 0x00469600; S quits, 0x00469ee0), the pads; the HUD's "level complete"
// (0x00461b40, state 7) with the time and the best time, 0x00462760,
// 0x004e17c0, the recorder's death count (0x004a0d30); the level's
// leaderboard upload (0x00465260 / 0x0046b200). Here every key goes back
// to the chapter map.
void GSuperMeatBoy::LevelComplete(int warp)
{
    if (m_devMode == 1)
        return;
    // +0x376 = 1, the HUD's +0x388 = 2.0, +0x374 = 1
    m_state = 8;
    // TODO: 0x004d4720, 0x00463c40, 0x004609f0(1)
    if (warp == 1)
        return;
    LevelResult result;   // DAT_006f6abc
    result.time = m_levelTime;
    result.flags = (g_levelPickups & 1) ? LEVEL_BANDAGE : 0;
    result.character = m_character;
    g_chapterData->RecordLevel(&result);   // 0x0047b340
    if (g_keyboard) {
        static const int kKeys[8] = { 0x76, 0x6c, 0x6f, 0x43, 0x1b, 10, 0x71, 0x23 };
        for (int k : kKeys)
            g_keyboard->SetCallback(k, OnLevelDoneKey, nullptr);
    }
}


// 0x00469a30
void GSuperMeatBoy::ShowGame()
{
    Log_Printf(g_engineLog, "Showing Game");
    Log::Indent(g_engineLog);
    // TODO: DAT_0070a1c8 = 1; the online chapter (0x004c25b0) loads its
    // own level.
    RenderLayer_Add(m_gameLayer);
    if (!m_level) {
        if (!m_bossLevel)
            LoadNextLevel();
    } else {
        // A level is already loaded: its layers go back around the game
        // layer. TODO: the light, boss, animal and last layers.
        m_level->InsertLayers(m_gameLayer);   // 0x0050b3c0
        // TODO: 0x00468360
    }
    if (m_characterChanged == 1)
        LoadPlayer(0);
    if (m_player)
        m_player->BindKeys();   // 0x004e28e0 (TODO: race mode, DAT_0070aca8)
    // TODO: the game's keys and pad bindings
    // (0x13, 0x61, 0x23; pad 7 -> 0x0046a0d0), 0x00461bb0, 0x00475d30 and
    // 0x004fb240; the race mode's sounds (DAT_0070aca8).
    if (!m_bossLevel && m_level)
        m_level->m_renderMode = 1;   // cached buffers (this version uses 0, see the render setup)
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Showing Game");
}

// 0x00474c90 (the chapter's own levels; the race mode, the online
// chapter and the warp zones are TODO).
void GSuperMeatBoy::LoadNextLevel()
{
    if (g_levelIndex == 99)
        return;   // the boss (TODO)
    const ChapterLevel* level = m_chapter.Level(g_levelIndex, 0xb);
    if (!level) {
        // TODO: past the chapter's last level: 0x0047b710 / 0x00476100
        // for a warp zone, otherwise back to the menu (0x00469ee0).
        return;
    }
    // TODO: rich presence (0x00456f50 / 0x00456f40), 0x0047b8d0.
    g_chapterData->SetCurrentLevel(g_levelIndex);   // 0x0047b8d0
    if (g_menu)
        g_menu->SelectLevel(g_levelIndex, 1);   // 0x004cace0
    LoadSMBLevel(level->file);
    // TODO: 0x004a01e0
    ++g_levelIndex;
}

// 0x004aab80
void GSuperMeatBoy::LoadSMBLevel(const char* name)
{
    Log_Printf(g_engineLog, "Loading SMB Level: %s", name);
    Log::Indent(g_engineLog);
    // TODO: in the editor (state 1) 0x004f1600.
    std::string path = std::string("Levels/") + name + ".smbl";
    // TODO: 0x0046f0e0 clears the lights.
    std::string palette = TileLevel::ReadPaletteName(path.c_str());   // 0x0050c700
    if (!palette.empty())
        SMBPalette_Load(palette.c_str());   // 0x00469430
    // TODO: outside dev mode and the online chapter, 0x00476440(0, 1).
    TileLevel* level = TileLevel::Load(path.c_str(), ReadLevelTrailer);   // 0x0050caa0
    // TODO: in dev mode the popups "Level Loaded" / "Level Failed to Load"
    // (0x005061e0); 0x004a9970 (the editor's palette); the editor's size
    // (0x004b0e60).
    if (level)
        SetLevel(level);
    // TODO: in the editor its layers are re-added (0x004f4550 / 0x004f3f50).
    Log::Unindent(g_engineLog);
}

// 0x00469070
void GSuperMeatBoy::SetLevel(TileLevel* level)
{
    if (m_level) {
        // TODO: 0x004f3bf0 (the device callback) and 0x00502d80.
        m_level->RemoveLayers();
        delete m_level;   // 0x0050abe0
    }
    m_level = level;
    if (!level)
        return;
    level->m_palette = SMBPalette_Current();
    level->m_camera = &GameCamera();
    if (SMBPalette* palette = SMBPalette_Current()) {
        palette->BuildObstacles(level);   // 0x00489e10
        palette->PrepareLevel(level);     // 0x0048e000(1)
    }
    m_levelTime = 0.0f;
    g_levelPickups = 0;
    // TODO: 0x0050b460, 0x0050b450, 0x0046f080, 0x00489e10 (the entities
    // from the objects, partly), outside dev mode 0x00493270, the
    // character (0x00467db0), 0x00461560; the light, boss, animal and last
    // layers.
    level->InsertLayers(m_gameLayer);   // 0x0050b3c0
    // TODO: Meat Boy's object (+0x2c) goes in front of layer 0's first
    // object (0x004f4370); the light and animal layers after layer 1.
    // TODO: 0x0046cd90, the HUD's level (+0x21c), 0x00462830, the camera's
    // vtable slots 0x30 / 0x34 (put it on Meat Boy), 0x004d69b0,
    // 0x004f1a70, 0x0046bea0.
    LevelCamera().Snap();
    // The game and animal layers take layer 0's colour.
    RenderLayer* layer0 = level->Layer(0);
    for (int i = 0; i < 4; ++i)
        m_gameLayer->m_color[i] = layer0->m_color[i];
    m_gameLayer->m_shaderParam = layer0->m_shaderParam;
    // TODO: the animal layer (DAT_0070a1f8) too; the device callback
    // (0x004f3570); outside the online chapter 0x004e2d70 and 0x004e2870;
    // DAT_006f66fc = 1.
}

} // namespace SMB_1
