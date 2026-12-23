// Platform services: achievements and leaderboards, the part the original
// game left to Steam (ISteamUserStats, 0x00456c70, 0x004583a0 and
// 0x00458570). The game decides when something is earned or sent; a backend
// keeps it. The only backend is local/PlatformServices_Local.cpp, which
// keeps everything in UserData/ on this computer and never goes online.
// An online one can be added behind the same calls.
#pragma once

#include <stdint.h>
#include <vector>

namespace Platform {

// The player's name on the boards (at most 31 characters, ASCII).
const char* User_Name();   // win32/PlatformUser_Win32.cpp

// ---- Achievements, known by their Steam names ("ACH_WARP_1") ----

bool Achievement_IsUnlocked(const char* name);
// Keeps it with today's date; false when it already was unlocked.
bool Achievement_Unlock(const char* name);

// ---- Leaderboards ----

enum { LEADERBOARD_MAX_DETAILS = 4 };

struct LeaderboardScore
{
    int  board = 0;             // the number in Steam's "SMBLB_V2_%i"
    int  score = 0;             // what the board is sorted by
    int  details[LEADERBOARD_MAX_DETAILS] = {};
    int  numDetails = 0;
    bool descending = false;    // the highest score first; else the lowest
    bool replace = false;       // the player has one row, always the newest
    bool dated = true;          // false: set at some earlier, unknown time
    bool personalBest = false;  // the only ones Steam was sent (a backend
                                // that keeps one row a player needs only these)
};

struct LeaderboardRow
{
    char    name[32] = {};
    int     rank = 0;           // from 1
    int     score = 0;
    int     details[LEADERBOARD_MAX_DETAILS] = {};
    int64_t when = 0;           // seconds since 1970, 0 unknown
};

void Leaderboard_Submit(const LeaderboardScore& score);
// Board `board`, best first.
std::vector<LeaderboardRow> Leaderboard_Rows(int board);

} // namespace Platform
