// What the two copies of the game share during a two-player race. (On the
// Switch, where Race Mode comes from, the whole game is in the program
// twice, engine and all, and the copies post each other messages:
// 0x71000ce568.)
#pragma once

#include <stdint.h>

// Which copy a source file is compiled for: 0 the first player's, the game
// itself; 1 the second player's (Source.cpp.in).
#ifndef SMB_PLAYER
#define SMB_PLAYER 0
#endif

// How far a player is.
struct Racer
{
    int current = 0;    // the level being played, from 0, in the race's list
    int count = 0;      // how many there are
    int chapter = 1;    // its name on the screen: "1-4x"
    int number = 1;
    int dark = 0;
    int bandages = 0;
};

struct RaceLink
{
    bool     on = false;         // the two players race: two pictures

    // The race, as in RaceMode; both make the same list of levels from it.
    int      chapter = 1;
    int      worlds = 0;
    uint32_t flags = 0;
    int      picked[8] = {};
    int      randomCount = 0;
    uint32_t seed = 0;
    // Settings of the first player's copy.
    int      characterSet = 0;
    int      oldSoundtrack = 0;
    int      aspectMode = 0;     // the pictures' shape (engine/Animation.h)
    float    aspectExtra = 0.5f;

    float    clock = 0.0f;       // the first player's; both race against it
    Racer    racers[2];
    int      winner = 0;         // 1 or 2 once one is through
    bool     askQuit = false;    // the second player wants to leave: the first is asked
    bool     leaving = false;    // on the way back to the title
};

extern RaceLink g_raceLink;
