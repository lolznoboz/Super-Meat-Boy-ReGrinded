// Teh Internets, the Xbox 360 game's online world: chapters of 20 levels
// that Team Meat put on Xbox LIVE after the release. The PC game has Super
// Meat World in its place (both are chapter 9) and kept only the chapter
// list's code and art (SMBInternetChapterSel.h).
//
// Not in the original PC game: the chapters are read from the folder
// Levels/TehInternets next to the game, or in new_gamedata.dat or a mod,
// instead of from a server, and a setting picks which of the two worlds the
// map shows. A chapter is two files, as the 360 downloaded them:
//   Butcher_Boy.chapter       text, like the game's own Levels/*.chapter
//   Butcher_Boy.chapter.dat   its .smbl files, an archive like gamedata.dat
// See docs/TEH_INTERNETS.md.
#pragma once

#include <string>
#include <vector>

namespace SMB_1 {

// The two worlds of chapter 9.
enum OnlineWorld
{
    WORLD_SUPERMEATWORLD = 0,
    WORLD_TEHINTERNETS = 1,
};
// The one chapter 9 was last loaded for (SMBChapter::Load). The world map
// has its own, GSMBMenu::m_worldOnline.
extern int g_onlineWorld;

// The Online Worlds setting ("onlineworlds" in the registry).
enum OnlineWorldSet
{
    ONLINEWORLDS_BOTH = 0,
    ONLINEWORLDS_SUPERMEATWORLD = 1,   // the original
    ONLINEWORLDS_TEHINTERNETS = 2,
    ONLINEWORLDS_COUNT
};
extern int g_onlineWorldSet;

// The bandages that open Teh Internets, of every chapter together, as on
// the 360 (0x82160270).
enum { TEHINTERNETS_BANDAGES = 20 };

// Whether the world map has `world`. Teh Internets needs its bandages and,
// with both picked, at least one chapter in its folder.
bool OnlineWorldOffered(int world);

// Whether chapter number `chapter`, as loaded, is that world.
inline bool IsSuperMeatWorld(int chapter) { return chapter == 9 && g_onlineWorld == WORLD_SUPERMEATWORLD; }
inline bool IsTehInternets(int chapter) { return chapter == 9 && g_onlineWorld == WORLD_TEHINTERNETS; }

// The part of the save the game keeps for online levels: no level of the
// game's own chapters is in it.
enum { INTERNET_FIRST_ID = 350, INTERNET_LAST_ID = 589 };

struct InternetChapter
{
    std::string      path;    // "Levels/TehInternets/Butcher_Boy.chapter"
    std::string      title;   // "Butcher Boy", from the file's name (0x004bc730)
    std::vector<int> ids;     // the levels' records in the save
};

// The chapters in the folder, in the order their levels have in the save
// (the order they came out in). Scan looks at the folder again.
void TehInternets_Scan();
const std::vector<InternetChapter>& TehInternets_Chapters();

// The levels of chapter `index` that were beaten, or of all with -1; the
// second gives how many there are.
int TehInternets_Beaten(int index);
int TehInternets_Count(int index);
// The same as a percentage, for the world map and the level select.
float TehInternets_Percent(int index);

// Picks the chapter that SMBChapter::Load(9) loads; false when its files
// can't be read.
bool TehInternets_Pick(int index);
int  TehInternets_Picked();   // -1: none
// The picked chapter's file.
const std::string& TehInternets_Text();

// Level `file` ("i1-1") of the picked chapter, or else of any other;
// false if there is none that can be loaded.
bool TehInternets_ReadLevel(const char* file, std::string* data);

// The PC character type for one of the 360's ("overridechar" - 1).
int TehInternets_Character(int consoleType);

} // namespace SMB_1
