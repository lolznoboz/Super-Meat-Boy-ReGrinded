// The race mode: a whole chapter (or a mix of them) against the clock.
// In the original it is finished but nothing starts it: 0x004ccba0, which
// sets a race up, has no caller. Two players, side by side or online, were
// to run the same list of levels. Here it runs alone, from the command line
// (see Race_ParseOptions), and the title menu's first item starts it.
//
// A race: five seconds' wait, the last three each with a punch and a harder
// one to go, then one clock over every level. Reaching Bandage Girl goes straight on
// to the next level. Bandages pay for skips (two each) from the pause menu.
// Nothing is saved: the levels' records are a table of the race's own.
//
// Left out: the other racer, Super Meat World's races (their list came from
// the site) and the picture squeezed to two thirds to leave room for the
// other racer (DAT_0070acb4 = 2, DAT_006f79bc).
#pragma once

#include <stdint.h>
#include <vector>

namespace SMB_1 {

class AudioCue;

enum RaceWorlds   // DAT_0070acbc
{
    RACE_LIGHT = 0,
    RACE_DARK = 1,
    RACE_BOTH = 2,
};

enum RaceFlags : uint32_t   // DAT_0070acc0
{
    RACE_SHUFFLE = 1,   // the levels in a random order
    RACE_RANDOM = 2,    // some levels of each chapter in m_picked
};

static const int RACE_ALL_CHAPTERS = 8;   // DAT_0070acb8's value for a mix

// A level of the race (0x10 bytes; +0x08 a random number nothing reads).
struct RaceLevel
{
    int index = 0;     // +0x00 in the chapter object's list
    int side = 0;      // +0x04 0 light, 1 dark
    int chapter = 0;   // +0x0c 1..7
};

struct RaceMode
{
    // What to race through
    bool     offered = false;         // the command line asked for it
    int      chapter = 1;             // DAT_0070acb8 1..7 or RACE_ALL_CHAPTERS
    int      worlds = RACE_LIGHT;     // DAT_0070acbc
    uint32_t flags = 0;               // DAT_0070acc0
    int      picked[8] = {};          // DAT_0070acc8 1: the random race takes from it
    int      randomCount = 20;        // DAT_006f79c4 the random race's length
    uint32_t seed = 123456789;        // DAT_006f79c0

    // The race being run
    std::vector<RaceLevel> levels;    // chapter +0x1d0
    int      current = 0;             // chapter +0x04 the level being played
    int      next = 0;                // DAT_0070a2e0
    int      musicAt = 0;             // DAT_0070a2e8 the last level whose music was started
    bool     clockRunning = false;    // DAT_0070acb4 != 0
    float    clock = 0.0f;            // DAT_0070acf0 seconds; under 0 the countdown
    int      bandages = 0;            // +0x3946 what skips are paid with
    int      skipped = 0;             // DAT_0070acf4 1: the level was skipped, its bandage does not count
    std::vector<AudioCue*> tracks;    // DAT_0070a2f8 a mix's music, changing every five levels
    AudioCue* track = nullptr;        // the one started last
};

extern RaceMode g_race;

// A race is on (DAT_0070aca8).
bool Race_Active();
// Its countdown runs: the level waits, and its clips are silent.
bool Race_CountingDown();
// The level being played, or NULL.
const RaceLevel* Race_CurrentLevel();

// "-race [1..7 | all] [light | dark | both] [shuffle]" or
// "-race random [chapters] [light | dark | both] [levels=20]".
void Race_ParseOptions(const char* commandLine);
// 0x004ccba0 and the race's part of 0x004cc9c0: picks the seed and turns the
// race on (the menu then leaves the title).
void Race_Prepare();
// The race's part of 0x004cc9c0 and 0x00476bf0: the title is gone: the
// chapter is loaded and the first level shown.
void Race_Start();
// Back to the normal game (0x004cd230, 0x004c9a90).
void Race_Stop();
// The race's part of 0x0046ab30: the countdown and the clock.
void Race_Update();
// 0x00469a30's part: five seconds to go.
void Race_StartCountdown();

// Whether a level can be skipped, and the skip (the pause menu).
bool Race_CanSkip();
void Race_PayForSkip();   // 0x00477f40

// The random numbers of the original's lists.
uint32_t Race_NextRandom(uint32_t value);
// Shuffles `levels` with `seed` (0x004710c0, 0x004724c0).
void Race_Shuffle(std::vector<RaceLevel>& levels, uint32_t seed);

} // namespace SMB_1
