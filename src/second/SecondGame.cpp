// The second player's game (see SecondGame.h). This file is only compiled
// inside `namespace Player2`: every class and variable of the game in it is
// the second player's own.
#include "second/SecondGame.h"
#include "second/RaceLink.h"

#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Log.h"
#include "engine/PopupMessage.h"
#include "engine/RenderLayer.h"
#include "game/ConsoleCharacters.h"
#include "game/CutSceneManager.h"
#include "game/MeatHUD.h"
#include "game/RaceMode.h"
#include "game/SMBMenu.h"
#include "game/SuperMeatBoy.h"

static bool s_running = false;
static bool s_held = false;

// The sounds started in here are the second player's.
struct SecondAudioScope
{
    SecondAudioScope()  { if (SMB_1::g_audio) SMB_1::g_audio->SetPlayer(1); }
    ~SecondAudioScope() { if (SMB_1::g_audio) SMB_1::g_audio->SetPlayer(0); }
};

// The first player's settings hold for both.
static void CopySettings()
{
    SMB_1::g_musicVolume = ::SMB_1::g_musicVolume;
    SMB_1::g_soundVolume = ::SMB_1::g_soundVolume;
    SMB_1::g_characterSet = g_raceLink.characterSet;
    SMB_1::g_oldSaveFound = g_raceLink.oldSoundtrack;
    SMB_1::g_aspectMode = g_raceLink.aspectMode;
    SMB_1::g_aspectExtra = g_raceLink.aspectExtra;
    SMB_1::RaceMode& race = SMB_1::g_race;
    race.twoPlayers = true;
    race.chapter = g_raceLink.chapter;
    race.worlds = g_raceLink.worlds;
    race.flags = g_raceLink.flags;
    for (int c = 0; c < 8; ++c)
        race.picked[c] = g_raceLink.picked[c];
    race.randomCount = g_raceLink.randomCount;
    race.seed = g_raceLink.seed;
}

static void Create()
{
    if (SMB_1::g_game)
        return;
    Log_Printf(g_engineLog, "Creating the second player's game");
    Log::Indent(g_engineLog);
    Devices_Create();
    SMB_1::UIBase_Init();
    (new SMB_1::GSuperMeatBoy(nullptr))->Init();
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished creating the second player's game");
}

void SecondGame_Start()
{
    SecondAudioScope audio;
    CopySettings();
    Create();
    CopySettings();   // Init has its own ideas
    Pads_Reset();
    SMB_1::Flash_SetPaused(0);
    SMB_1::Race_Join();
    s_running = true;
    s_held = false;
}

void SecondGame_Update(bool held)
{
    if (!s_running)
        return;
    SecondAudioScope audio;
    if (held != s_held) {
        s_held = held;
        SMB_1::Flash_SetPaused(held || SMB_1::g_game->m_state == SMB_1::GAMESTATE_PAUSED ? 1 : 0);
    }
    if (held)
        return;
    // As Engine::Update.
    Devices_Read();
    SMB_1::ClipEvents_Run();
    SMB_1::PopupMessage_Update();
    if (SMB_1::PopupMessage_UpdatesGame())
        SMB_1::g_game->Update();
    SMB_1::PopupMessage_ShowPending();
}

void SecondGame_Render()
{
    if (!s_running)
        return;
    SecondAudioScope audio;
    if (SMB_1::PopupMessage_DrawsLayers())
        SMB_1::RenderLayer_RenderAll();
    SMB_1::PopupMessage_Render();
}

void SecondGame_Stop()
{
    if (!s_running)
        return;
    s_running = false;
    SecondAudioScope audio;
    SMB_1::Race_Leave();
    if (SMB_1::g_audio)
        SMB_1::g_audio->StopSounds(0);
}
