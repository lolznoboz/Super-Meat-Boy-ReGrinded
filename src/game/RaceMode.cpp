// The race mode (see RaceMode.h). In the original this is spread over
// SMBMenu.cpp, SMBChapter.cpp and the game object.
#include "RaceMode.h"

#include "MeatBoyCharactor.h"
#include "MeatHUD.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Audio.h"
#include "engine/Engine.h"
#include "engine/Joystick.h"
#include "engine/Log.h"

#include <stdlib.h>
#include <string.h>
#include <string>
#include <utility>

namespace SMB_1 {

RaceMode g_race;

static const float kCountdown = 5.0f;
static const int kSkipPrice = 2;   // bandages

static AudioCue* g_punchTick = nullptr;   // DAT_0070a1b8
static AudioCue* g_punchGo = nullptr;     // DAT_0070a1bc
static int g_characterBefore = 0;         // the player's own, given back after the race

bool Race_Active()
{
    return g_menuStartsLevel != 0;
}

bool Race_CountingDown()
{
    return Race_Active() && g_race.clock < 0.0f;
}

const RaceLevel* Race_CurrentLevel()
{
    if (!Race_Active() || g_race.current < 0 || g_race.current >= (int)g_race.levels.size())
        return nullptr;
    return &g_race.levels[g_race.current];
}

void Race_ParseOptions(const char* commandLine)
{
    const char* at = commandLine ? strstr(commandLine, "-race") : nullptr;
    if (!at)
        return;
    g_race = RaceMode();
    g_race.offered = true;
    at += strlen("-race");
    bool anyPicked = false;
    for (;;) {
        while (*at == ' ')
            ++at;
        if (*at == 0 || *at == '-')
            break;
        std::string word;
        while (*at != 0 && *at != ' ')
            word += *at++;
        if (word == "all") {
            g_race.chapter = RACE_ALL_CHAPTERS;
        } else if (word == "light") {
            g_race.worlds = RACE_LIGHT;
        } else if (word == "dark") {
            g_race.worlds = RACE_DARK;
        } else if (word == "both") {
            g_race.worlds = RACE_BOTH;
        } else if (word == "shuffle") {
            g_race.flags |= RACE_SHUFFLE;
        } else if (word == "random") {
            g_race.flags |= RACE_RANDOM;
        } else if (word.compare(0, 7, "levels=") == 0) {
            int count = atoi(word.c_str() + 7);
            g_race.randomCount = count < 1 ? 1 : count > 200 ? 200 : count;
        } else if (word.size() == 1 && word[0] >= '1' && word[0] <= '7') {
            g_race.chapter = word[0] - '0';
            g_race.picked[g_race.chapter] = 1;
            anyPicked = true;
        }
    }
    if (g_race.flags & RACE_RANDOM) {
        g_race.chapter = RACE_ALL_CHAPTERS;
        if (!anyPicked)
            for (int c = 1; c <= 7; ++c)
                g_race.picked[c] = 1;
    }
}

uint32_t Race_NextRandom(uint32_t value)
{
    return (value * 0x2c9277b5u + 0x2c564b05u) & 0x7fffffffu;
}

void Race_Shuffle(std::vector<RaceLevel>& levels, uint32_t seed)
{
    const int count = (int)levels.size();
    for (int i = 1; i < count; ++i) {
        seed = Race_NextRandom(seed);
        std::swap(levels[i - 1], levels[i + (int)(seed % (uint32_t)(count - i))]);
    }
}

void Race_Prepare()
{
    // The save is read before the race hides the achievements it shows.
    if (g_chapterData->m_loaded == 0)
        g_chapterData->Load(1);
    // (The original mixes timeGetTime() the same way.)
    g_race.seed = (uint32_t)RandomInt(0, 0x7fffffff) * 0x2c9277b5u + 0x2c564b05u;
    g_race.clockRunning = false;
    g_race.clock = 0.0f;
    g_menuStartsLevel = 1;
    Pads_Reset();   // 0x00504db0 on the four pads
}

void Race_Start()
{
    Log_Printf(g_engineLog, "Starting a race");
    g_race.levels.clear();
    g_race.current = 0;
    g_race.next = 0;
    g_race.musicAt = 0;
    g_race.skipped = 0;
    g_race.track = nullptr;
    g_characterBefore = g_game->m_character;
    g_chapter->Load(g_race.chapter);   // 0x004710c0
    if (g_race.levels.empty()) {
        Race_Stop();
        g_menu->ShowTitleBack();
        return;
    }
    g_race.bandages = ((int)g_race.levels.size() * 3 / 20) * 2;   // 0x00478c30
    g_game->SetCharacter(CHAR_MEATBOY);                           // 0x004665c0
    g_race.clockRunning = true;                                   // DAT_0070acb4 = 2
    g_game->m_bossLevel = 0;
    g_game->m_startingLevel = 0;
    g_game->ChangeState(GAMESTATE_GAME);                          // 0x0046a5d0
    g_game->m_levelStarting = 0;
    g_chapter->StopMusic();                                       // 0x00477180
}

void Race_Stop()
{
    g_race.clockRunning = false;
    g_race.clock = 0.0f;
    if (!Race_Active())
        return;
    g_menuStartsLevel = 0;
    // The normal game goes on as it was (the original leaves the race's
    // character and place in the lists).
    g_game->SetCharacter(g_characterBefore);
    g_race.levels.clear();
    g_race.tracks.clear();
    g_race.track = nullptr;
    g_levelIndex = 0;
    g_chapterData->SetCurrentLevel(0);
    g_chapter->SetSide(0);
    g_menu->SelectLevel(0, 1);
}

static AudioCue* LoadPunch(const char* path)
{
    AudioCueDesc desc;
    desc.flags = 2;
    desc.path = path;
    return AudioCue::Create(desc);   // 0x004fab20
}

void Race_StartCountdown()
{
    g_game->m_player->UnbindKeys();   // 0x004e1be0
    g_race.clock = -kCountdown;
    if (!g_punchTick)
        g_punchTick = LoadPunch("audio/sfx/punch1.wav");
    if (!g_punchGo)
        g_punchGo = LoadPunch("audio/sfx/punch2.wav");
}

void Race_Update()
{
    const int state = g_game->m_state;
    if (!Race_Active() || (state != GAMESTATE_GAME && state != 8 && state != GAMESTATE_PAUSED &&
                           state != GAMESTATE_DEVICELOST))
        return;
    if (!g_race.clockRunning) {
        g_race.clock = 0.0f;
        return;
    }
    const float step = (float)g_engine->TimeStep();
    if (g_race.clock >= 0.0f) {
        g_race.clock += step;
        return;
    }
    const int before = (int)-g_race.clock;
    g_race.clock += step;
    const int now = (int)-g_race.clock;   // whole seconds left
    if (g_race.clock <= 0.0f) {
        if (now < 3 && now != before && g_punchTick)
            g_punchTick->Play(2, g_soundVolume, 1, nullptr);   // 0x004fbd00
    } else {
        g_race.clock = 0.0f;
        if (g_punchGo)
            g_punchGo->Play(2, g_soundVolume, 1, nullptr);
        g_game->m_player->BindKeys();   // 0x004e28e0
        BindPauseKeys();
        g_chapter->PlayLevelMusic();    // 0x00475d30
        if (g_audio)
            g_audio->SetAttenuation(1);   // 0x004fb240
    }
    if (now == 1 && before != 1)
        g_hud->ShowLevelName();   // 0x00461bb0
}

bool Race_CanSkip()
{
    return g_race.bandages >= kSkipPrice;
}

void Race_PayForSkip()
{
    g_race.skipped = 1;
    g_race.bandages -= kSkipPrice;
}

} // namespace SMB_1
