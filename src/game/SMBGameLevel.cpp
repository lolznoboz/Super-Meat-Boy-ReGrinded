// Loading and showing a level (SuperMeatBoy\Src\SuperMeatBoy.cpp and
// SMBChapter.cpp).
#include "PalettePreload.h"
#include "RaceMode.h"
#include "SuperMeatBoy.h"
#include "CutSceneManager.h"
#include "platform/PlatformGraphics.h"
#include "engine/Joystick.h"
#include "MeatBoyCharactor.h"
#include "MeatHUD.h"
#include "ReplayRecorder.h"
#include "SMBChapter.h"
#include "SMBGameCamera.h"
#include "SMBLeaderBoard.h"
#include "SMBMenu.h"
#include "SMBPalette.h"
#include "SMBPortal.h"
#include "SMBChapterData.h"
#include "SMBAnimal.h"
#include "SMBBoss.h"
#include "SMBEditor.h"
#include "SMBInstructions.h"
#include "TehInternets.h"
#include "engine/GameLocalizedText.h"
#include "Lighting2D.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Keyboard.h"
#include "engine/LevelBase.h"
#include "engine/Loader.h"
#include "engine/Log.h"
#include "engine/Audio.h"
#include "engine/PopupMessage.h"
#include "engine/Win32/File.h"
#include "platform/PlatformFile.h"

#include <stdlib.h>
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
    Lighting2D* lighting = g_game->m_lighting;
    if (lighting)
        lighting->Reset();   // 0x0046f0e0
    SMBGameCamera& camera = LevelCamera();
    camera.ResetPoints(level->m_start);   // 0x00462a20
    for (int i = 0; i < numLights; ++i) {
        // Position (x, y, z), colour, radius, (from version 3) rotation
        // and type; the colour defaults to white (DAT_006f6b38).
        Light2D light;
        for (int k = 0; k < 3; ++k)
            file.ReadF32LE(light.position[k]);
        for (int k = 0; k < 4; ++k)
            file.ReadF32LE(light.colour[k]);
        file.ReadF32LE(light.radius);
        if (version != 2)
            file.ReadF32LE(light.rotation);
        uint32_t type = 0;
        file.ReadU32LE(type);
        light.type = (int)type;
        if (lighting)
            lighting->AddLight(light);   // 0x0046c380
    }
    if (version >= 4) {
        uint8_t numPoints = 0;
        file.Read(&numPoints, 1);
        for (int i = 0; i < numPoints; ++i) {
            if (i == 0) {
                // The first point is the one ResetPoints made.
                for (int k = 0; k < 3; ++k)
                    file.ReadF32LE(camera.m_first->position[k]);
                file.ReadF32LE(camera.m_first->time);
            } else {
                CameraPoint point;
                point.position[2] = -500.0f;
                for (int k = 0; k < 3; ++k)
                    file.ReadF32LE(point.position[k]);
                file.ReadF32LE(point.time);
                camera.AddPoint(point);   // 0x00462680
            }
        }
    }
    SMBAnimals* animals = Animals_Current();
    if (animals)
        animals->Clear();   // 0x004d6400
    if (version > 4) {
        // The animals: type and position, and (from version 6) the pull
        // and the starting velocity.
        uint32_t numAnimals = 0;
        file.ReadU32LE(numAnimals);
        for (uint32_t i = 0; i < numAnimals; ++i) {
            AnimalRecord record;
            file.ReadU32LE(record.type);
            file.ReadF32LE(record.position[0]);
            file.ReadF32LE(record.position[1]);
            if (version > 5) {
                file.ReadF32LE(record.gravity[0]);
                file.ReadF32LE(record.gravity[1]);
                file.ReadF32LE(record.velocity[0]);
                file.ReadF32LE(record.velocity[1]);
            }
            if (animals)
                animals->Add(record);   // 0x004d56a0
        }
    }
    if (version >= 7)
        level->m_paths.Load(file, level);   // 0x00514490 on DAT_0070c248
}

void WriteLevelTrailer(File& file, TileLevel* level)
{
    Lighting2D* lighting = g_game->m_lighting;
    file.WriteU8(lighting ? (uint8_t)lighting->Count() : 0);   // 0x0046f1a0
    for (int i = 0; lighting && i < Lighting2D::MAX_LIGHTS; ++i) {
        const Light2D& light = lighting->Light(i);
        if (light.type == LIGHT_OFF)
            continue;
        for (int k = 0; k < 3; ++k)
            file.WriteF32LE(light.position[k]);
        for (float c : light.colour)
            file.WriteF32LE(c);
        file.WriteF32LE(light.radius);
        file.WriteF32LE(light.rotation);
        file.WriteU32LE((uint32_t)light.type);
    }
    uint8_t points = 0;
    for (const CameraPoint* point = LevelCamera().m_first; point; point = point->next)
        ++points;
    file.WriteU8(points);
    for (const CameraPoint* point = LevelCamera().m_first; point; point = point->next) {
        for (int k = 0; k < 3; ++k)
            file.WriteF32LE(point->position[k]);
        file.WriteF32LE(point->time);
    }
    SMBAnimals* animals = Animals_Current();
    const uint32_t count = animals ? (uint32_t)animals->Count() : 0;
    file.WriteU32LE(count);
    for (uint32_t i = 0; i < count; ++i) {
        SMBAnimal* animal = animals->At((int)i);
        file.WriteU32LE((uint32_t)animal->Type());
        for (const float* pair : { animal->Spawn(), (const float*)animal->SpawnGravity(),
                                   (const float*)animal->SpawnVelocity() }) {
            file.WriteF32LE(pair[0]);
            file.WriteF32LE(pair[1]);
        }
    }
    level->m_paths.Save(file, level);   // 0x00515150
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
// DAT_006f66fc: 1 from a level's start until its time is recorded.
static int g_recordPending = 1;
// DAT_0070a1e0: 1 while the game moves on to the next level (or the replay
// cannot start).
static int g_levelLeaving = 0;

static int g_ninjaNotice = 0;   // DAT_0070a1b4 Meat Ninja was loaded: his notice is due
int g_levelUncovered = 0;       // DAT_0070a1dc the level is in view

static void BindPadInstructions(KeyCallback fn);
static void OnInstructionsKey(KeyState* key, void*);

// 0x00467db0
void GSuperMeatBoy::LoadPlayer(int keepPosition)
{
    // TODO: the lock DAT_0070b66c.
    if (m_player) {
        RemoveCharacter(m_player);   // 0x004e9cd0
        m_player = nullptr;
    }
    m_player = LoadCharacterSlot(m_character, 0, 0);
    Loader_WaitAll();   // 0x00511180
    if (keepPosition != 1) {
        if (m_character == CHAR_MEATNINJA)
            g_ninjaNotice = 1;
        // TODO: with a level: 0x004d69b0, 0x0050da60, 0x00493270 (with a palette).
        Boss_Reset();   // 0x004f1a70
        if (m_level) {
            m_bloodyTiles.Setup();   // 0x0046bea0
            m_player->Reset();   // vtable +0x30
            if (g_replayRecorder)
                g_replayRecorder->Clear();   // 0x004bb590
        }
    }
    m_characterChanged = 0;
}

// The GAMESTATE_GAME part of 0x0046ab30. TODO: the warp zone check
// (DAT_0070a1e4 -> 0x00466870); the
// pause key with a pad (0x29 -> 0x004699e0).
void GSuperMeatBoy::UpdateLevel()
{
    if (g_menuStartsLevel == 0 && g_ninjaNotice == 1 && g_levelUncovered == 1) {
        // "Leaderboards Blocked": Meat Ninja's times do not count.
        PopupMessageDesc desc;   // 0x00454930
        desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A;
        desc.title = LocalizedText_Get(0x7d);
        desc.text = LocalizedText_Get(0x7c);
        desc.okText = LocalizedText_Get(4);
        desc.onAccept = PopupMessage_Close;   // 0x00454e50
        PopupMessage_Show(desc);              // 0x00454a20
        g_ninjaNotice = 0;
    }
    if (g_menu)
        g_menu->Update();   // 0x004cdd00
    if (m_characterChanged == 1) {
        const bool padHelp = PlayerPad()->m_buttonCallbacks[PADBUTTON_Y].fn == OnInstructionsKey;
        LoadPlayer(0);
        if (m_player)
            m_player->Appear();   // vtable +0x34
        if (padHelp)
            BindPadInstructions(OnInstructionsKey);   // the new player's keys took it off
    }
    // A level's intro card (a warp zone's lives) is still up: the level
    // waits behind it, so nothing moves and the player cannot start until
    // it ends. (The original holds the level here in practice; where in
    // its code is not found yet.)
    if (m_levelStarting == 1 && g_cutSceneManager && g_cutSceneManager->IsActive()) {
        // The player's step (which moves the listener) waits too: after a
        // death the listener is still where he died, so it is put where he
        // starts again, or the 8-bit appear sound is out of earshot.
        if (m_player && g_audio)
            g_audio->SetListener(m_player->CameraTarget());   // 0x004fc8e0
        g_hud->Update();
        return;
    }
    if (Race_CountingDown()) {
        // The racers wait at the start.
        if (m_player && g_audio)
            g_audio->SetListener(m_player->CameraTarget());
        g_hud->Update();
        return;
    }
    if (SMBPalette* palette = SMBPalette_Current())
        palette->Update();   // 0x00495760
    if (LevelPaths* paths = LevelPaths::Current())
        paths->Update(g_engine ? g_engine->TimeStepF() : 0.0f);   // 0x00515500
    if (m_player)
        m_player->Update();   // vtable +0x1c
    if (SMBAnimals* animals = Animals_Current())
        animals->UpdateAll();   // 0x004d8b00
    Boss_Update();              // 0x004f1aa0
    g_hud->Update();   // 0x00461cd0
    ++g_levelFrames;
}

// 0x00466600. TODO: the palette's release (0x00508e30(0) on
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
    Boss_Delete();   // 0x004f19c0
    m_characterChanged = 1;
}

// The keys the level's end binds (0x00466250, 0x00469600, 0x0046a770).
static const int kLevelEndKeys[] = { 0x76, 0x6c, 0x6f, 0x43, 0x1b, 10, 0x71, 0x83, 0x23 };

static void UnbindLevelEndKeys()
{
    Joystick* pad = PlayerPad();
    for (int button : { PADBUTTON_A, PADBUTTON_Y, PADBUTTON_X, PADBUTTON_B })
        pad->SetButtonCallback(button, nullptr, nullptr);
    if (!g_keyboard)
        return;
    for (int k : kLevelEndKeys)
        g_keyboard->SetCallback(k, nullptr, nullptr);
}

// 0x004665a0 / 0x00467040: left and right in the replay: the level's "fun"
// rating, which only Super Meat World shows and uses.
static void OnRateDownKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED && g_portal)
        g_portal->ChangeRating(-1);   // 0x0049d780
}
static void OnRateUpKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED && g_portal)
        g_portal->ChangeRating(1);    // 0x0049ee60
}
static void BindRatingKeys(bool on)
{
    PlayerPad()->SetPovCallback(PADPOV_LEFT, on ? OnRateDownKey : nullptr, nullptr);
    PlayerPad()->SetPovCallback(PADPOV_RIGHT, on ? OnRateUpKey : nullptr, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x41, on ? OnRateDownKey : nullptr, nullptr);
        g_keyboard->SetCallback(0x6d, on ? OnRateUpKey : nullptr, nullptr);
    }
}

// 0x004666c0: the screen is covered: back to the title.
static void OnSavedReplayCovered(void*, int, int)
{
    g_levelLeaving = 0;
    g_game->UnloadLevel();                    // 0x00466600
    g_menu->ShowTitleBack();                  // the state change and 0x004cd2a0
}

// 0x004661a0: leaves a saved replay, covered by the level's transition.
static void LeaveSavedReplay()
{
    if (g_levelLeaving == 1)
        return;   // not in the original, which would start the cover again
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    SMBPalette* palette = SMBPalette_Current();
    const SMBPalette::Transition* t = palette ? palette->StartTransition() : nullptr;   // 0x0048b760
    desc.clip = t ? t->in : nullptr;
    desc.onFinished = OnSavedReplayCovered;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_levelLeaving = 1;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    g_hud->ShowTransition();         // 0x00460c00
    PlayerPad()->SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
}

static void OnLeaveSavedReplayKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        LeaveSavedReplay();
}

// 0x00469ee0: back to the chapter map.
void OnLevelQuitKey(KeyState* key, void*)
{
    if (key && (key->state != KEYSTATE_PRESSED || g_game->m_devMode != 0))
        return;
    if (g_game->m_state == GAMESTATE_CHAPTERMAP || g_game->m_levelStarting != 0)
        return;
    // Backspace in a saved replay: there is no chapter map to go back to.
    if (g_menu->m_unk1038 != 0) {
        LeaveSavedReplay();
        return;
    }
    UnbindLevelEndKeys();
    g_game->ReturnToChapterMap();   // 0x004cd040
}

// 0x0046b1e0
static void OnWatchReplayKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_game->StartReplay(0);   // 0x00469600
}

// 0x0046a770 (as a key)
static void OnNextLevelKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_game->NextLevel();
}

// 0x00468c10: W plays the level again, as the next level after this
// one's place.
static void OnReplayLevelKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_levelIndex = g_levelIndex - 1 > 0 ? g_levelIndex - 1 : 0;   // 0x00477160
    g_game->m_chapter.m_replayLevel = 1;
    g_game->NextLevel();                                        // 0x0046a770
    g_game->m_chapter.m_replayLevel = 0;                        // 0x004707b0
}

static void ShowReplayPopup(int title, int text)
{
    PopupMessageDesc desc;   // 0x00454930
    desc.flags = 0x0e;
    desc.title = LocalizedText_Get(title);
    desc.text = LocalizedText_Get(text);
    desc.okText = LocalizedText_Get(4);
    desc.onAccept = PopupMessage_Close;   // 0x00454e50
    PopupMessage_Show(desc);              // 0x00454a20
}

// 0x0046a250: the replay has been saved already.
static void OnReplaySavedKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        ShowReplayPopup(0xc2, 0xc3);
}

// 0x0046a2c0: shift saves the replay. The storage is always ready on the
// PC, and the demo (0x004539c0) is not rebuilt. TODO: the failed save's
// close callback (0x0046a2b0).
static void OnSaveReplayKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_cutSceneManager->ShowLoading();   // 0x00464730: the saving icon
    bool saved = g_replayRecorder->Save(g_editor ? g_editor->m_levelName.c_str() : "",
                                        g_game->m_player ? g_game->m_player->Type() : 0);   // 0x004bb660
    g_cutSceneManager->HideLoading();   // the end of the writer (0x004bb8c0)
    if (!saved) {
        ShowReplayPopup(0xd4, 0xda);
        return;
    }
    // As in the original, W (not shift) is the key that then says so; on
    // the pad X.
    PlayerPad()->SetButtonCallback(PADBUTTON_X, OnReplaySavedKey, nullptr);
    if (g_keyboard)
        g_keyboard->SetCallback(0x83, OnReplaySavedKey, nullptr);
}

// 0x00466250 (`warp` 1: the glitch level instead of the level's end).
// TODO: the last layer's +0x388 = 2.0; the
// level's leaderboard upload (0x00465260 / 0x0046b200).
void GSuperMeatBoy::LevelComplete(int warp)
{
    if (m_devMode == 1 || g_levelLeaving == 1)
        return;
    // +0x376 = 1, +0x374 = 1
    m_state = 8;
    g_instructions->Hide();   // 0x004d4720
    g_hud->StopTimer(1);   // 0x004609f0
    if (Race_Active()) {
        // No level end and no replay: on to the next level.
        if (m_player)
            m_player->UnbindKeys();   // 0x004e1be0
        LevelResult result;
        result.time = g_hud->m_time;
        result.flags = (g_levelPickups & 1) ? LEVEL_BANDAGE : 0;
        result.character = m_character;
        g_chapterData->RecordLevel(&result);   // 0x0047b340
        if (g_replayRecorder->Recording())
            NextLevel();   // 0x0046a770
        return;
    }
    if (warp == 0 && m_player && g_replayRecorder->Recording()) {
        // Played (not the replay's winning ghost): the keys for the replay.
        m_player->UnbindKeys();   // 0x004e1be0
        if (g_keyboard) {
            for (int k : { 0x76, 0x6c, 0x6f, 0x43, 0x1b })
                g_keyboard->SetCallback(k, OnWatchReplayKey, nullptr);
            g_keyboard->SetCallback(10, OnNextLevelKey, nullptr);
            g_keyboard->SetCallback(0x71, OnLevelQuitKey, nullptr);
        }
        // TODO: A goes to the next level instead when game +0x240 is
        // above 1.
        Joystick* pad = PlayerPad();
        pad->SetButtonCallback(PADBUTTON_A, OnWatchReplayKey, nullptr);
        pad->SetButtonCallback(PADBUTTON_Y, nullptr, nullptr);
        pad->SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
    }
    if (warp == 1) {
        if (g_replayRecorder->Recording())
            LeaderBoard_SubmitLevel(g_hud->m_time, m_character);   // 0x0046b200
        g_chapter->ActivateWarp(nullptr, 1);   // 0x0046fc70: the glitch level
        return;
    }
    if (!g_replayRecorder->Recording()) {
        // The replay's winning ghost took Bandage Girl: no level end, the
        // replay starts again when her pickup clip ends (PickupDone).
        g_recordPending = 0;   // DAT_006f66fc
        return;
    }
    g_hud->ShowLevelComplete();   // 0x00461b40
    LevelCamera().ZoomIn();       // 0x00462760
    if (m_player)
        m_player->ShowLevelEnd();   // 0x004e17c0
    if (g_portal && m_player)
        g_portal->SetDeaths(m_player->Deaths());   // 0x004a0d30
    if (g_recordPending == 1) {
        g_recordPending = 0;
        LevelResult result;   // DAT_006f6abc
        result.time = g_hud->m_time;
        result.flags = (g_levelPickups & 1) ? LEVEL_BANDAGE : 0;
        result.character = m_character;
        if (m_chapter.m_chapter != 9)
            LeaderBoard_SubmitLevel(result.time, result.character);   // 0x0046b200
        g_chapterData->RecordLevel(&result);   // 0x0047b340
    }
}

// 0x00462760
void SMBGameCamera::ZoomIn()
{
    if (g_chapter->m_side < 2)   // DAT_0070a1a0 +0x240
        m_mode = 3;
}

// 0x00466670: Dr. Fetus's clip has ended: the replay (or, in a warp zone,
// the next level). TODO: the level editor's test play (+0x370:
// 0x004acd30).
void GSuperMeatBoy::PickupDone()
{
    if (m_devMode != 0)
        return;
    if (m_chapter.m_side >= 2)
        NextLevel();
    else
        StartReplay(0);
}

// 0x00469600: the replay of every attempt, played again each time the
// winning ghost reaches Bandage Girl. TODO: the rest of the level reset
// (0x0050da60, 0x004d69b0); rich presence (0x00456f40).
void GSuperMeatBoy::StartReplay(int force)
{
    if (force == 0 && (m_devMode == 1 || g_levelLeaving == 1))
        return;
    g_levelLeaving = 0;
    UnbindLevelEndKeys();
    if (m_player)
        m_player->Reset();   // vtable +0x30: the last attempt is closed
    if (SMBPalette* palette = SMBPalette_Current())
        palette->ResetLevel();   // 0x00493270
    m_bloodyTiles.Setup();       // 0x0046bea0: no blood
    LevelCamera().Snap();        // 0x00462830: no longer zoomed in
    if (SMBAnimals* animals = Animals_Current())
        animals->ResetAll();     // 0x004d69b0
    m_state = GAMESTATE_GAME;
    if (m_player)
        m_player->StartGhosts();   // 0x004e2e00
    g_hud->ShowReplayHud();   // 0x00461c20
    Pads_SetButtonCallback(PADBUTTON_Y, nullptr, nullptr);
    if (g_menu && g_menu->m_unk1038 != 0) {
        // A saved replay: from the start again, or back to the title.
        Pads_SetButtonCallback(PADBUTTON_B, OnLeaveSavedReplayKey, nullptr);
        Pads_SetButtonCallback(PADBUTTON_A, OnWatchReplayKey, nullptr);   // 0x00468cc0, the same
        if (g_keyboard) {
            g_keyboard->SetCallback(0x23, OnLeaveSavedReplayKey, nullptr);
            g_keyboard->SetCallback(0x76, OnWatchReplayKey, nullptr);
            g_keyboard->SetCallback(0x6c, OnWatchReplayKey, nullptr);
        }
        return;
    }
    Joystick* pad = PlayerPad();
    pad->SetButtonCallback(PADBUTTON_A, OnNextLevelKey, nullptr);
    pad->SetButtonCallback(PADBUTTON_B, OnLevelQuitKey, nullptr);
    if (!IsSuperMeatWorld(m_chapter.m_chapter))
        pad->SetButtonCallback(PADBUTTON_X, OnSaveReplayKey, nullptr);
    pad->SetButtonCallback(PADBUTTON_Y, OnReplayLevelKey, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnNextLevelKey, nullptr);
        g_keyboard->SetCallback(0x6c, OnNextLevelKey, nullptr);
        g_keyboard->SetCallback(0x23, OnLevelQuitKey, nullptr);
        // Shift saves the replay (game +0x375 is never set on the PC, so
        // never "saved already" here); W plays the level again.
        if (!IsSuperMeatWorld(m_chapter.m_chapter)) {
            g_keyboard->SetCallback(0x43, OnSaveReplayKey, nullptr);
            g_keyboard->SetCallback(0x6f, OnSaveReplayKey, nullptr);
        }
        g_keyboard->SetCallback(0x83, OnReplayLevelKey, nullptr);
    }
    BindRatingKeys(true);
}

// The key and the button that bring the controls help back: on the pad Y,
// where the original has B, which jumps here. (B still puts the help away,
// as its picture says.)
static void BindPadInstructions(KeyCallback fn)
{
    if (g_padJump != PADBUTTON_Y && g_padSpecial != PADBUTTON_Y)
        PlayerPad()->SetButtonCallback(PADBUTTON_Y, fn, nullptr);
}

static void BindInstructions(KeyCallback fn)
{
    for (int key : kInstructionsKeys)
        if (g_keyboard)
            g_keyboard->SetCallback(key, fn, nullptr);
    BindPadInstructions(fn);
}

// 0x00469e40: D, B or the pad's Y shows it again.
static void OnInstructionsKey(KeyState* key, void*)
{
    if (key && key->state != KEYSTATE_PRESSED)
        return;
    g_instructions->Show();   // 0x004d4af0
    BindInstructions(nullptr);
}

// 0x00468d50: the level is uncovered. Chapter 1's first levels show the
// controls until the level has been beaten.
void OnLevelUncovered(void*, int, int)
{
    KeyCallback padHelp = nullptr;
    if (!Race_Active() && g_levelIndex <= g_instructions->m_lastPage && g_levelIndex < 4 && g_chapter->m_side == 0 &&
        (g_chapter->m_chapter == 1 || g_chapter->m_chapter == 8) &&
        !(g_menu && g_menu->m_unk1038 != 0)) {   // 0x004c25b0: not in a saved replay
        g_instructions->LoadPage(g_levelIndex);   // 0x004d4a20
        BindInstructions(OnInstructionsKey);
        padHelp = OnInstructionsKey;
        if ((g_chapterData->Record(-1, 0)->flags & LEVEL_BEATEN) == 0) {   // 0x00479040
            g_instructions->Show();
            BindInstructions(nullptr);
            padHelp = nullptr;
        }
    }
    if (g_game->m_player)
        g_game->m_player->BindKeys();   // 0x004e28e0
    if (padHelp)
        BindPadInstructions(padHelp);   // BindKeys took it off
    if (Race_Active())
        BindPauseKeys();
    g_levelUncovered = 1;
}

// 0x00468e50
static void UncoverNextLevel(void*, int, int)
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    SMBPalette* palette = SMBPalette_Current();
    const SMBPalette::Transition* t = palette ? palette->CurrentTransition() : nullptr;   // 0x0048b9c0
    desc.clip = t ? t->out : nullptr;
    desc.onFinished = OnLevelUncovered;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    g_game->m_state = GAMESTATE_GAME;
    g_hud->ShowLevelName();   // 0x00461bb0
    g_levelUncovered = 0;
}

// 0x004667e0: the screen is covered: the next level.
static void OnNextLevelCovered(void*, int, int)
{
    g_levelLeaving = 0;
    if (!g_game->LoadNextLevel())   // 0x00474c90
        return;
    int side = g_chapter->m_side;
    if (side < 2 || side == 3) {
        g_hud->AfterUnlocks(UncoverNextLevel);   // 0x004614a0
        return;
    }
    // A warp zone's level: the lives left instead of an uncovering clip.
    g_chapter->ShowWarpLives(g_game->m_player ? g_game->m_player->Deaths() : 0);   // 0x00477060
    g_game->m_state = GAMESTATE_GAME;
    g_hud->ShowLevelName();
    if (g_game->m_player)
        g_game->m_player->BindKeys();
}

// 0x0046a770. TODO: the short at chapter +0x18.
void GSuperMeatBoy::NextLevel()
{
    UnbindLevelEndKeys();
    if (g_keyboard)
        g_keyboard->SetCallback(0x23, Race_Active() ? nullptr : OnPauseKey, nullptr);
    g_recordPending = 1;
    if (Race_Active()) {
        // Always covered: what comes after the last level is found out then.
        PlayerPad()->SetButtonCallback(PADBUTTON_START, nullptr, nullptr);
        if (g_keyboard)
            g_keyboard->SetCallback(0x61, nullptr, nullptr);
        CoverForNextLevel();
        return;
    }
    if (IsSuperMeatWorld(m_chapter.m_chapter) && g_portal && !g_portalChapter) {
        // Super Meat World's single level: back to the browser.
        g_portal->FinishLevel(g_chapterData->CurrentLevel());   // 0x004a1140
        g_menu->SelectLevel(0, 1);
        g_chapterData->SetCurrentLevel(0);
        g_levelLeaving = 0;
        OnLevelQuitKey(nullptr, nullptr);
        return;
    }
    if (!m_chapter.HasNextLevel() && m_chapter.m_side < 2) {
        // The chapter's last level (or a dark one still locked).
        if (IsSuperMeatWorld(m_chapter.m_chapter) && g_portal)   // the original forgets the twentieth
            g_portal->FinishLevel(g_chapterData->CurrentLevel());
        g_levelLeaving = 0;
        if (g_isDemo == 1 && m_chapter.NumLevelsOnSide() <= g_chapterData->CurrentLevel() + 1)
            g_menu->m_demoEnded = true;   // 0x004c65f0
        OnLevelQuitKey(nullptr, nullptr);   // 0x00469ee0
        return;
    }
    if (m_chapter.m_replayLevel == 0 && g_chapterData->CurrentLevel() + 1 >= m_chapter.NumLevelsOnSide()) {
        if (m_chapter.m_side < 2) {
            OnLevelQuitKey(nullptr, nullptr);
            g_levelLeaving = 0;
            return;
        }
        // A warp zone's end: its record, then its outro.
        g_chapterData->FinishWarpZone();   // 0x0047b710
        g_chapter->FinishWarp();           // 0x00476100
        g_levelLeaving = 0;
        return;
    }
    CoverForNextLevel();
    if (IsSuperMeatWorld(m_chapter.m_chapter) && g_portal)
        g_portal->FinishLevel(g_chapterData->CurrentLevel());   // 0x004a1140
}

// Part of 0x0046a770: the palette's transition covers the level.
void GSuperMeatBoy::CoverForNextLevel()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    SMBPalette* palette = SMBPalette_Current();
    const SMBPalette::Transition* t = palette ? palette->StartTransition() : nullptr;   // 0x0048b760
    desc.clip = t ? t->in : nullptr;
    desc.onFinished = OnNextLevelCovered;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    g_hud->ShowTransition();   // 0x00460c00
    g_levelLeaving = 1;
}

// The keys that pause: start, "p" and escape.
void BindPauseKeys()
{
    PlayerPad()->SetButtonCallback(PADBUTTON_START, OnPauseKey, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x61, OnPauseKey, nullptr);
        g_keyboard->SetCallback(0x23, OnPauseKey, nullptr);
    }
}

// 0x00469a30
void GSuperMeatBoy::ShowGame()
{
    Log_Printf(g_engineLog, "Showing Game");
    Log::Indent(g_engineLog);
    g_gameShown = 1;   // DAT_0070a1c8
    RenderLayer_Add(m_gameLayer);
    // 0x004c25b0: a saved replay's level and character (0x004c18c0).
    const ReplayListEntry* saved =
        g_menu && g_menu->m_unk1038 == 1 ? g_menu->m_replays.Selected() : nullptr;
    if (saved) {
        SetCharacter(saved->icon);
        LoadSMBLevel(saved->name);
    } else if (!m_level) {
        if (!m_bossLevel)
            LoadNextLevel();
    } else {
        // A level is already loaded: its layers go back around the game
        // layer.
        m_level->InsertLayers(m_gameLayer);   // 0x0050b3c0
        InsertLightLayer();
        InsertAnimalLayer();
        InsertTopLayers();
        InsertBossLayer();   // 0x00468360
    }
    if (m_characterChanged == 1)
        LoadPlayer(0);
    if (Race_Active() && m_player) {
        Race_StartCountdown();   // the keys come when it ends
    } else {
        if (m_player)
            m_player->BindKeys();   // 0x004e28e0
        // The game's keys: backspace back to the map, "p" and escape pause.
        // Start pauses on the pad.
        BindPauseKeys();
        if (g_keyboard)
            g_keyboard->SetCallback(0x13, OnLevelQuitKey, nullptr);
    }
    if (g_menuStartsLevel == 0) {
        g_hud->ShowLevelName();   // 0x00461bb0
        m_chapter.PlayLevelMusic();   // 0x00475d30
        if (g_audio)
            g_audio->SetAttenuation(1);   // 0x004fb240
    }
    if (!m_bossLevel && m_level)
        m_level->m_renderMode = 1;   // cached buffers (this version uses 0, see the render setup)
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Showing Game");
}

// 0x00476440
void GSuperMeatBoy::PreloadPalette(int first, int async)
{
    if (m_chapter.m_chapter == 9)
        return;   // (the original loads the first downloaded level's)
    int index = first == 1 ? 0 : g_levelIndex + 1;
    if (index >= m_chapter.NumLevelsOnSide())   // 0x00470bb0
        index = 0;
    int side = 0xb;
    if (Race_Active()) {
        if (g_race.current + 1 >= (int)g_race.levels.size())
            return;
        index = g_race.levels[g_race.current + 1].index;
        side = g_race.levels[g_race.current + 1].side;
    }
    const ChapterLevel* level = m_chapter.Level(index, side);
    if (!level)
        return;
    const std::string palette = TileLevel::ReadPaletteName((std::string("Levels/") + level->file + ".smbl").c_str());
    if (!palette.empty())
        PalettePreload_Start(palette.c_str(), async);   // 0x0048d580
}

// Part of 0x00474c90: the site had no such level (or it is broken).
static void ShowInvalidLevel()
{
    PopupMessageDesc desc;   // 0x00454930
    desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A | POPUP_BUTTON_B;
    desc.title = L"Invalid Level";
    desc.text = L"Level Data could not be verified.\nDefaulting to 1-1";
    desc.okText = LocalizedText_Get(4);
    desc.cancelText = LocalizedText_Get(5);
    desc.onAccept = PopupMessage_Close;
    desc.onCancel = PopupMessage_Close;
    PopupMessage_Show(desc);   // 0x00454a20
}

// The chapter 9 part of 0x00474c90.
bool GSuperMeatBoy::LoadNextPortalLevel()
{
    if (!g_portalChapter) {
        // A single level: the next one is picked in the browser again.
        g_chapterData->SetCurrentLevel(0);
        std::string data;
        if (g_portal->FetchLevel(&data)) {   // 0x004a00a0
            LoadPortalLevel(data, g_portal->LevelName().c_str());
        } else {
            g_portal->SetLevelName("Hello World");
            LoadSMBLevel("1-1");
            ShowInvalidLevel();
        }
        return true;
    }
    const PortalLevel* level = g_portalChapter->Level(g_levelIndex);   // 0x004c1950
    if (!level) {
        OnLevelQuitKey(nullptr, nullptr);   // 0x00469ee0
        return false;
    }
    SetCharacter(level->character);                // 0x004665c0
    g_portal->SetLevelName(level->level.name);     // 0x004a0db0
    g_chapterData->SetCurrentLevel(g_levelIndex);
    if (g_menu)
        g_menu->SelectLevel(g_levelIndex, 1);
    LoadPortalLevel(level->data, level->level.name);
    ++g_levelIndex;
    return true;
}

void GSuperMeatBoy::WinRace()
{
    if (g_raceLink.winner == 0)
        g_raceLink.winner = 1;
    m_chapter.StopLevelMusic();   // 0x004771b0
    g_menu->LoadChapterEnd();     // 0x004c26e0(0)
    g_race.clockRunning = false;
    Race_EndSplit();
    g_menu->ShowChapterEnd();     // 0x004cb480
}

// Whatever the first player was doing stops where it is.
void GSuperMeatBoy::LoseRace()
{
    g_menu->DropPopup();
    g_cutSceneManager->Release();   // 0x00463c40
    if (m_state == GAMESTATE_PAUSED)
        ClosePauseMenu();
    if (m_player)
        m_player->UnbindKeys();   // 0x004e1be0
    PlayerPad()->SetButtonCallback(PADBUTTON_START, nullptr, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x61, nullptr, nullptr);
        g_keyboard->SetCallback(0x23, nullptr, nullptr);
    }
    g_hud->StopTimer(1);   // 0x004609f0
    g_levelLeaving = 0;
    m_state = 8;
    WinRace();
}

// The race's part of 0x00474c90: false after its last level, when the end
// screen comes. (The original turns to the next level's world as soon as a
// level is loaded, which mixes up the records at the change of worlds.)
bool GSuperMeatBoy::LoadNextRaceLevel()
{
    if (g_race.next >= (int)g_race.levels.size()) {
        if (SMB_PLAYER == 1) {
            // The second player is through: the first one's game ends the
            // race (LoseRace).
            g_raceLink.winner = 2;
            return false;
        }
        WinRace();
        return false;
    }
    g_race.current = g_race.next++;
    const RaceLevel& entry = g_race.levels[g_race.current];
    m_chapter.SetSide(entry.side);
    const ChapterLevel* level = m_chapter.Level(entry.index, entry.side);
    if (!level)
        return LoadNextRaceLevel();
    g_chapterData->SetCurrentLevel(entry.index);
    if (g_menu)
        g_menu->SelectLevel(entry.index, 1);
    Race_Report(level->file, entry.side);
    if (g_race.musicAt < Race_MusicLevel()) {
        g_race.musicAt = Race_MusicLevel();
        m_chapter.PlayLevelMusic();
    }
    // The Cotton Alley's and the end's levels have a character of their
    // own; the racer's comes back after them.
    static int s_racer = CHAR_MEATBOY;   // DAT_006f690c
    static bool s_forced = false;        // 0x1e: none kept
    if (g_race.current == 0)
        s_forced = false;
    int character = CHAR_MEATBOY;
    if (m_chapter.CharacterForLevel(&character) == 0) {
        if (!s_forced)
            s_racer = m_character;
        s_forced = true;
        SetCharacter(character);
    } else if (s_forced) {
        s_forced = false;
        SetCharacter(s_racer);
    }
    LoadSMBLevel(level->file);
    g_levelIndex = entry.index + 1;   // the level after the one being played, as in a normal game
    g_race.skipped = 0;               // DAT_0070acf4
#if defined(SMB_ARCHIVES_ON_DISK)
    // The next level's file was looked into just now, and the one after it
    // will be when the next is loaded. The other player shouldn't wait for it.
    if (g_race.current + 2 < (int)g_race.levels.size()) {
        const RaceLevel& later = g_race.levels[g_race.current + 2];
        if (const ChapterLevel* l = m_chapter.Level(later.index, later.side))
            File::ReadLevelAhead((std::string("Levels/") + l->file + ".smbl").c_str());
    }
#endif
    return true;
}

// 0x00474c90 (the chapter's own levels; the warp zones are TODO).
bool GSuperMeatBoy::LoadNextLevel()
{
    if (g_levelIndex == 99)
        return false;   // the boss (SMBChapter::StartBossLevel)
    if (Race_Active())
        return LoadNextRaceLevel();
    if (IsSuperMeatWorld(m_chapter.m_chapter) && g_portal)
        return LoadNextPortalLevel();
    const ChapterLevel* level = m_chapter.Level(g_levelIndex, 0xb);
    if (!level) {
        // TODO: past the chapter's last level: 0x0047b710 / 0x00476100
        // for a warp zone, otherwise back to the menu (0x00469ee0).
        return false;
    }
    // TODO: rich presence (0x00456f50 / 0x00456f40), 0x0047b8d0.
    g_chapterData->SetCurrentLevel(g_levelIndex);   // 0x0047b8d0
    if (g_menu)
        g_menu->SelectLevel(g_levelIndex, 1);   // 0x004cace0
    LoadSMBLevel(level->file);
    ++g_levelIndex;
    return true;
}

// 0x004aab80
void GSuperMeatBoy::LoadSMBLevel(const char* name)
{
    Log_Printf(g_engineLog, "Loading SMB Level: %s", name);
    Platform::Gfx_NameFrames(name);
    Log::Indent(g_engineLog);
    std::string path = std::string("Levels/") + name + ".smbl";
    // Teh Internets' levels: played, or in a saved replay. (Some have an
    // unused twin in gamedata.dat.)
    bool savedReplay = g_menu && g_menu->m_unk1038 == 1;
    std::string data;
    if (((IsTehInternets(m_chapter.m_chapter) && !savedReplay) || !File::Exists(path.c_str(), 0)) &&
        TehInternets_ReadLevel(name, &data)) {
        LoadPortalLevel(data, name);
        if (g_editor)
            g_editor->m_levelName = name;
        Log::Unindent(g_engineLog);
        return;
    }
    // In the developer mode a level saved from the editor comes before the
    // one of the same name in gamedata.dat. (The original always opens the
    // game's own, so that what was saved cannot be loaded again.)
    FileDesc desc;
    desc.path = path.c_str();
    if (m_devMode == 1) {
        if (Platform::ReadFile* loose = Platform::File_OpenRead(path.c_str())) {
            desc.noPackage = 1;
            Platform::File_Close(loose);
        }
    }
    // (A name typed in the editor may be of no level at all.)
    const bool found = desc.noPackage == 1 || m_state != GAMESTATE_EDITOR || File::Exists(path.c_str(), 0);
    std::string palette;
    if (found) {
        File file(desc);
        palette = TileLevel::ReadPaletteName(file);   // 0x0050c700
    }
    if (!palette.empty())
        SMBPalette_Load(palette.c_str());   // 0x00469430
    if (m_devMode != 1 && m_chapter.m_chapter != 9 && !(g_menu && g_menu->m_unk1038 == 1))   // 0x004c25b0
        PreloadPalette(0, 1);   // 0x00476440
    TileLevel* level = nullptr;
    if (found) {
        File file(desc);
        level = TileLevel::Load(file, ReadLevelTrailer);   // 0x0050caa0
    }
    if (level)
        SetLevel(level);
    if (m_state == GAMESTATE_EDITOR)   // 0x005061e0
        Editor_Notice(L"Load Level", level ? L"Level Loaded" : L"Level Failed to Load");
    // (In the editor the original takes the name of a missing level too.)
    if (g_editor && (level || m_state != GAMESTATE_EDITOR))
        g_editor->m_levelName = name;   // +0xac
    Log::Unindent(g_engineLog);
}

// 0x004aab80 for a level in memory.
void GSuperMeatBoy::LoadPortalLevel(const std::string& data, const char* name)
{
    Log_Printf(g_engineLog, "Loading SMB Level: %s", name);
    Platform::Gfx_NameFrames(name);
    Log::Indent(g_engineLog);
    FileDesc desc;
    desc.path = "portal level";
    desc.flags = FILE_MEMORY;
    desc.memory = data.data();
    desc.memorySize = (uint32_t)data.size();
    std::string palette;
    {
        File file(desc);
        palette = TileLevel::ReadPaletteName(file);
    }
    SMBPalette_Load(palette.c_str());   // 0x00469430
    File file(desc);
    if (TileLevel* level = TileLevel::Load(file, ReadLevelTrailer))   // 0x0050caa0
        SetLevel(level);
    Log::Unindent(g_engineLog);
}

// 0x00469070
void GSuperMeatBoy::SetLevel(TileLevel* level)
{
    if (m_level) {
        // TODO: 0x004f3bf0 (the device callback).
        ClipEvents_Clear();   // 0x00502d80
        m_level->RemoveLayers();
        if (m_player)
            m_player->LevelGoes();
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
        // Outside dev mode the level starts as after a death: among the
        // rest, the special tiles keep their open faces (+0x24) for an
        // on/off block to have them back when it returns, and the
        // switches wait their start time.
        if (m_devMode == 0)
            palette->ResetLevel();        // 0x00493270
    }
    g_levelPickups = 0;
    if (m_lighting)
        m_lighting->MarkDirty();   // 0x0046f080
    // TODO: 0x0050b460, 0x0050b450, 0x00489e10 (the entities from the
    // objects, partly).
    if (m_characterChanged == 1)
        LoadPlayer(0);   // 0x00467db0
    g_hud->ResetTime();   // 0x00461560
    level->InsertLayers(m_gameLayer);   // 0x0050b3c0
    InsertTopLayers();   // the HUD and the screen fade
    // The blood goes under layer 0's objects.
    {
        RenderLayer* layer0 = level->Layer(0);   // 0x0050fb80
        layer0->InsertObject(&m_bloodyTiles, layer0->m_first);   // 0x004f4370
    }
    InsertLightLayer();
    if (m_lighting)
        m_lighting->SetLevel(level);   // 0x0046cd90
    InsertAnimalLayer();   // after layer 1, before the lights
    InsertBossLayer();
    // TODO: the lighting's +0x21c (the camera, unused here).
    m_bloodyTiles.Setup();   // 0x0046bea0
    if (m_player) {
        m_player->Reset();    // vtable +0x30
        m_player->Appear();   // vtable +0x34: the timer waits for it
    }
    if (SMBAnimals* animals = Animals_Current())
        animals->ResetAll();   // 0x004d69b0
    Boss_Reset();   // 0x004f1a70
    LevelCamera().Snap();
    // The game and animal layers take layer 0's colour.
    RenderLayer* layer0 = level->Layer(0);
    for (int i = 0; i < 4; ++i)
        m_gameLayer->m_color[i] = layer0->m_color[i];
    m_gameLayer->m_shaderParam = layer0->m_shaderParam;
    SetAnimalLayerColour(layer0->m_color, layer0->m_shaderParam);
    // TODO: the device callback (0x004f3570); not in the online chapter.
    // 0x004e2d70: a new recording.
    g_replayRecorder->Clear();           // 0x004bb590
    g_replayRecorder->SetRecording(1);   // 0x004bb5e0
    g_replayRecorder->ClearAttempt();    // 0x004bb610
    // 0x004e2870: the player's deaths start over (a warp zone's three
    // lives are each level's).
    if (m_player)
        m_player->ResetDeaths();
    if (g_portal)
        g_portal->ResetRating();   // 0x004a0740, from 0x004e2870
    // TODO: the palette's +0xdb0 = 0 (0x00494030).
    g_recordPending = 1;
    if (m_devMode && g_editor)
        g_editor->OnLevelChanged();
}

void GSuperMeatBoy::TryLevel()
{
    if (m_characterChanged == 1)
        LoadPlayer(0);   // 0x00467db0
    g_levelPickups = 0;
    g_hud->ResetTime();   // 0x00461560
    RenderLayer* layer0 = m_level->Layer(0);
    for (int i = 0; i < 4; ++i)
        m_gameLayer->m_color[i] = layer0->m_color[i];
    m_gameLayer->m_shaderParam = layer0->m_shaderParam;
    SetAnimalLayerColour(layer0->m_color, layer0->m_shaderParam);
    g_replayRecorder->Clear();           // 0x004bb590
    g_replayRecorder->SetRecording(1);   // 0x004bb5e0
    g_replayRecorder->ClearAttempt();    // 0x004bb610
    g_recordPending = 1;
    if (m_player) {
        m_player->Reset();    // vtable +0x30
        m_player->Appear();   // vtable +0x34
        m_player->ResetDeaths();
        m_player->BindKeys();   // 0x004e28e0
    }
}

// ---------------------------------------------------------------------------
// The pause menu

int g_gameShown = 0;                // DAT_0070a1c8
static void* g_padButtons = nullptr;  // DAT_0070a218 the pad's, while paused
static void* g_padPovs = nullptr;     // DAT_0070a21c
static void* g_gameKeys = nullptr;  // DAT_0070a220 the game's keys while paused
static int g_pausedState = 0;       // DAT_0070a224 the game's state under the pause

// 0x0046a0d0
void OnPauseKey(KeyState* key, void*)
{
    if (!g_cutSceneManager || Race_CountingDown())
        return;
    if (g_cutSceneManager->IsActive() && !PopupMessage_IsOpen())   // 0x00463d60
        return;
    int state = key ? key->state : KEYSTATE_PRESSED;
    if (g_gameShown != 1 || state != KEYSTATE_PRESSED)
        return;
    if (g_game->m_state == GAMESTATE_PAUSED) {
        g_game->ClosePauseMenu();
        return;
    }
    if (g_game->m_state != GAMESTATE_GAME)
        return;
    // Let go of jump on the character being played (the replay's
    // winning ghost while the replay runs).
    MeatBoyCharactor* player = g_game->m_player;
    if (player && !g_replayRecorder->Recording())
        player = player->Clone(g_replayRecorder->LastAttempt());
    if (player) {
        KeyState release;
        release.state = KEYSTATE_RELEASED;
        player->OnJumpKey(&release);   // vtable +0x3c
    }
    g_game->OpenPauseMenu();
}

// 0x0046a010. The music of a race stays as loud.
void GSuperMeatBoy::OpenPauseMenu()
{
    PlayerPad()->SaveCallbacks(&g_padButtons, &g_padPovs);   // 0x00504d00
    if (g_keyboard)
        g_keyboard->SaveCallbacks(&g_gameKeys);   // 0x004f6aa0
    g_menu->OpenPause(0);   // 0x004cbdd0
    g_pausedState = m_state;
    m_state = GAMESTATE_PAUSED;
    Flash_SetPaused(1);   // 0x00502ae0
    if (!Race_Active())
        Audio_SetMusicVolume(g_musicVolume / 3);   // 0x004fc910
}

// 0x00466f20
void GSuperMeatBoy::ClosePauseMenu()
{
    g_menu->ClosePause();   // 0x004c1e20
    PlayerPad()->RestoreCallbacks(&g_padButtons, &g_padPovs);   // 0x00504e10
    if (g_keyboard)
        g_keyboard->RestoreCallbacks(&g_gameKeys);   // 0x004f6bf0
    m_state = g_pausedState;
    Flash_SetPaused(0);
    Audio_SetMusicVolume(g_musicVolume);
}

// 0x0046a460 with no key
void GSuperMeatBoy::QuitToTitle()
{
    if (m_state == GAMESTATE_CHAPTERMAP || (m_levelStarting != 0 && !Race_Active()))
        return;
    if (g_keyboard) {
        static const int kKeys[6] = { 0x76, 0x6f, 0x43, 0x1b, 10, 0x71 };
        for (int k : kKeys)
            g_keyboard->SetCallback(k, nullptr, nullptr);
    }
    Joystick* pad = PlayerPad();
    for (int button : { PADBUTTON_A, PADBUTTON_Y, PADBUTTON_B })
        pad->SetButtonCallback(button, nullptr, nullptr);
    if (g_race.twoPlayers)
        g_levelLeaving = 0;   // the second player may leave while the first changes levels
    g_menu->LeaveForTitle();   // 0x004cd5a0
}

} // namespace SMB_1
