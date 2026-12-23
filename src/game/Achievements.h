// The achievements: the original's table at 0x006f64b8 and the call that
// gives one (0x00456c70). Steam kept them, showed the message and listed
// them; here Platform::Achievement_* keeps them, and the message and the
// list below stand in for Steam's.
#pragma once

struct KeyState;

namespace SMB_1 {

enum Achievement
{
    ACH_IRONMAN_FOREST = 0x00,       // .. 0x06: chapters 1 to 7, light world
    ACH_IRONMAN_DARKFOREST = 0x07,   // .. 0x0d: dark world
    ACH_WARP_1 = 0x0e,
    ACH_WARP_5 = 0x0f,
    ACH_WARP_10 = 0x10,
    ACH_WARP_20 = 0x11,
    ACH_THEEND = 0x12,
    ACH_THEREALEND = 0x13,
    ACH_100PERCENT = 0x14,
    ACH_CH7LIGHT = 0x15,
    ACH_CH7DARK = 0x16,
    ACH_CHAR_HEADCRAB = 0x17,
    ACH_CHAR_MACH = 0x18,
    ACH_CHAR_NAIJA = 0x19,
    ACH_CHAR_MINECRAFT = 0x1a,
    ACH_CHAR_RUNMAN = 0x1b,
    ACH_CHAR_V = 0x1c,
    ACH_CHAR_CV = 0x1d,
    ACH_CHAR_JILL = 0x1e,
    ACH_CHAR_OGMO = 0x1f,
    ACH_CHAR_FLY = 0x20,
    ACH_CHAR_KID = 0x21,
    ACH_GLITCH_1 = 0x22,             // .. 0x27: chapters 1 to 6
    ACH_CHAR_TOFU = 0x28,            // the character select's code (not rebuilt yet)
    ACH_TIME_1 = 0x29,               // .. 0x2d: chapters 1 to 5 (ACH_RARE .. ACH_WELLDONE)
    ACH_KID_GIFT_1 = 0x2e,           // Super Meat World (not rebuilt)
    ACH_KID_GIFT_2 = 0x2f,
    ACH_COUNT = 0x30,
};

// 0x00456c70: gives achievement `id`, once, and says so on the screen. Not
// while the menu started the level (DAT_0070aca8).
void Achievements_Unlock(int id);

// Between the two, what is given is only counted, and one message says how
// many there were: a save loaded for the first time gives many at once.
void Achievements_BeginBatch();
void Achievements_EndBatch();

// The messages go in the UI layer, over everything.
void Achievements_Init();

// The list, over the statistics popup.
void AchievementList_Open();
bool AchievementList_IsOpen();
// The line under the statistics that says how to get to the list.
void AchievementList_DrawHint();

} // namespace SMB_1
