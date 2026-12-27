#include "SMBChapterData.h"
#include "RaceMode.h"
#include "SMBPortal.h"
#include "Achievements.h"
#include "SMBChapter.h"
#include "CutSceneManager.h"
#include "MeatHUD.h"
#include "SMBLeaderBoard.h"
#include "SMBMenu.h"
#include "ConsoleCharacters.h"
#include "TehInternets.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Log.h"
#include "engine/Win32/File.h"
#include "engine/Win32/UserProfile.h"
#include "platform/PlatformFile.h"
#include "platform/PlatformThread.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <string>

namespace SMB_1 {

SMBChapterData* g_chapterData = nullptr;

static const char* const kSaveName = "savegame.dat";   // PTR_s_savegame_dat_006f6ac8
static const uint32_t kSaveMagic = 0x53463031;          // "10FS" in the file: the new format
static const float kNotBeaten = 1e8f;                   // 0x4cbebc20

// 0x00477940
SMBChapterData::SMBChapterData()
{
    for (LevelRecord& r : m_levels)
        r = { kNotBeaten, 0, 0 };
    for (LevelRecord& r : m_levels2)
        r = { kNotBeaten, 0, 0 };
    memset(m_chapters, 0, sizeof(m_chapters));
    m_chapterUnlocks = 0x101;
    m_flags = 1;
    // TODO: the level's resizable array (+0x18 .. +0x34), +0x38b4 / +0x38b8
    // = -1, and DAT_0070a378 = 1 (read by CheckBandageUnlocks).
    g_chapterData = this;
}

// 0x0047ae20
void SMBChapterData::Reset()
{
    // TODO: frees a loaded resource (DAT_0070a37c) first.
    for (LevelRecord& r : m_levels) {
        r.time = kNotBeaten;
        r.flags = 0;
    }
    m_currentChapter = 0;
    m_loaded = 0;
    m_unk38a0 = 0;
    m_flags = 0;
    m_chapterUnlocks = 0;
    m_deaths = 0;
    m_runLength = 0;
    // TODO: +0x38c0, +0x38c4, +0x38b0 = 0; +0x38b4, +0x38b8 = -1.
}

bool SMBChapterData::IsChapterUnlocked(int chapter) const
{
    if (chapter == 0 || chapter == 10)
        return false;
    return (m_chapterUnlocks & (1u << (chapter - 1))) != 0;
}

// 0x004787e0
bool SMBChapterData::RollGlitchWarp() const
{
    if (g_isDemo == 1)   // 0x004539c0
        return false;
    if (g_menu && g_menu->m_unk1038 == 1)   // 0x004c25b0
        return false;
    if (g_menuStartsLevel != 0 || (m_side != 0 && m_side != 1))
        return false;
    int chapter = m_currentChapter;
    if ((m_chapters[chapter].flags & 1) != 0 || chapter == 9 || chapter == 7)
        return false;
    if (!IsBossBeaten())   // 0x00479820
        return false;
    int percent = (int)ChapterPercent(chapter);   // 0x00479290
    if (percent == 100)
        return RandomInt(0, 10) == 5;   // 0x00452f00
    return RandomInt(0, 2000) < percent;
}

// 0x00479290
float SMBChapterData::ChapterPercent(int chapter) const
{
    if (chapter == 0)
        chapter = m_currentChapter;
    int levels = 40, warpLevels = 12, bandages = 20, boss = 1;
    if (chapter == 7) {
        warpLevels = 0;
        bandages = 0;
        boss = 0;
    } else if (chapter == 9) {
        levels = 20;   // warpLevels stays 12 in the original
        bandages = 0;
        boss = 0;
    } else if (chapter == 6) {
        bandages = 0;
        levels = 10;
        warpLevels = 0;
        boss = 2;
    }
    const ChapterRecord& rec = m_chapters[chapter];
    float done = (float)rec.lightBeaten + (float)rec.darkBeaten + (float)rec.bandages +
                 (float)rec.warpLevels;
    if (rec.flags & 4)
        done += 1.0f;
    if (chapter == 6 && (m_chapters[6].flags & 8))
        done += 1.0f;
    return done / (float)(bandages + boss + warpLevels + levels) * 100.0f;
}

// 0x004795b0
int SMBChapterData::TotalPercent(int bonus) const
{
    int done = 0;
    int extra = 0;
    for (int c = 1; c < 8; ++c) {
        const ChapterRecord& rec = m_chapters[c];
        done += rec.lightBeaten + rec.warpLevels + rec.bandages + rec.darkBeaten;
        if (rec.flags & 4)
            ++done;
        if (c == 6 && (m_chapters[6].flags & 8))
            ++done;
        if (rec.flags & 0x20)
            ++extra;
    }
    int percent = (int)ceil((double)((float)done / 417.0f * 100.0f));   // 0x005cfdf0
    return bonus == 1 ? percent + extra : percent;
}

// 0x00478760
void SMBChapterData::DeleteSave()
{
    if (!File::Exists("UserData/savegame.dat", 0))   // 0x004544e0
        return;
    Platform::File_Delete("UserData/savegame.dat");
    ReadSave();   // 0x0047a080
}

// 0x004793a0
int SMBChapterData::LightPercent() const
{
    int beaten = 0;
    for (int c = 0; c < 8; ++c)
        beaten += m_chapters[c].lightBeaten;
    if (beaten == 0)
        return 0;
    return (int)ceil((double)((float)beaten / 125.0f * 100.0f));   // 0x005cfdf0
}

// 0x004791d0
int SMBChapterData::DarkPercent() const
{
    int beaten = 0;
    for (int c = 0; c < 8; ++c)
        beaten += m_chapters[c].darkBeaten;
    if (beaten == 0)
        return 0;
    return (int)ceil((double)((float)beaten / 125.0f * 100.0f));
}

// 0x00477f60
void SMBChapterData::CheckBandageUnlocks(int quiet)
{
    // quiet == 0: the unlock messages (0x00460900) are shown.
    if (g_menuStartsLevel == 1)
        return;
    int total = 0;
    for (const ChapterRecord& rec : m_chapters)
        total += rec.bandages;
    struct Step { int bandages; uint32_t flags; UnlockMessage message; int achievement; };
    static const Step kSteps[] = {
        { 10,  0x800000,  UNLOCK_HEADCRAB, ACH_CHAR_HEADCRAB },
        { 30,  0x200000 | 0x8000000, UNLOCK_MACHINARIUM, ACH_CHAR_MACH }, // the second flag when DAT_0070a378 is 1 (always)
        { 40,  0x2,       UNLOCK_8BIT, -1 },
        { 50,  0x400,     UNLOCK_NAIJA, ACH_CHAR_NAIJA },
        { 60,  0x8,       UNLOCK_4BIT, -1 },
        { 70,  0x1000,    UNLOCK_RUNMAN, ACH_CHAR_RUNMAN },
        { 80,  0x4,       UNLOCK_4COLOR, -1 },
        { 90,  0x80000,   UNLOCK_VVVVVV, ACH_CHAR_V },
        { 100, 0x4000,    UNLOCK_MRMINECRAFT, ACH_CHAR_MINECRAFT },
    };
    // Not in the original: the console character a step also unlocks
    // (it unlocks with its PC counterpart), and its message.
    struct ConsoleStep { UnlockMessage pc, console; };
    static const ConsoleStep kConsoleSteps[] = {
        { UNLOCK_HEADCRAB, UNLOCK_GISH },          { UNLOCK_NAIJA, UNLOCK_TIM },
        { UNLOCK_RUNMAN, UNLOCK_SPELUNKY },        { UNLOCK_VVVVVV, UNLOCK_PINKKNIGHT },
        { UNLOCK_MRMINECRAFT, UNLOCK_THENINJA },
    };
    for (const Step& step : kSteps) {
        if (step.bandages != total)
            continue;
        m_flags |= step.flags;
        Achievements_Unlock(step.achievement);
        if (quiet != 0)
            continue;
        // The Characters setting picks which messages show.
        int console = -1;
        for (const ConsoleStep& c : kConsoleSteps)
            if (c.pc == step.message)
                console = c.console;
        if (console == -1 || g_characterSet != CHARSET_CONSOLE)
            g_hud->QueueUnlock(step.message);   // 0x00460900
        if (console != -1 && g_characterSet != CHARSET_PC)
            g_hud->QueueUnlock((UnlockMessage)console);
    }
    if (total == TEHINTERNETS_BANDAGES && quiet == 0 && OnlineWorldOffered(WORLD_TEHINTERNETS))
        g_hud->QueueUnlock(UNLOCK_TEHINTERNETS);
    // (The original sets this flag before it looks whether it was set, so
    // "You Unlocked Super Meat World!" never shows.)
    if (total == 20)
        m_chapterUnlocks |= 0x100;
    CheckCompletion(nullptr);
}

// 0x00478370
void SMBChapterData::CheckCompletion(const LevelRecord* finished)
{
    CheckTime(m_currentChapter);
    if (m_currentChapter == 7 && finished) {
        if (m_chapters[7].lightBeaten == 20)
            Achievements_Unlock(ACH_CH7LIGHT);
        if (m_chapters[7].darkBeaten == 20)
            Achievements_Unlock(ACH_CH7DARK);
    }
    if (TotalPercent(0) == 100) {
        Achievements_Unlock(ACH_100PERCENT);
        if (g_menuStartsLevel != 0 || (m_flags & 0x80) == 0) {
            m_flags |= 0x80;
            if (g_hud)   // not while an old save is converted
                g_hud->QueueUnlock(UNLOCK_MEATNINJA);
        }
    }
    int warpLevels = 0;
    for (const ChapterRecord& rec : m_chapters)
        warpLevels += rec.warpLevels;
    if (warpLevels == 15)
        Achievements_Unlock(ACH_WARP_5);
    else if (warpLevels == 30)
        Achievements_Unlock(ACH_WARP_10);
    else if (warpLevels > 59)
        Achievements_Unlock(ACH_WARP_20);
    if (!finished)
        return;

    // The run without dying: every level of one chapter's world.
    if ((m_side != 0 && m_side != 1) || m_runLength > 39)
        return;
    if (m_runLength != 0 && (m_runChapter != m_currentChapter || m_runSide != m_side))
        m_runLength = 0;
    m_runChapter = m_currentChapter;
    m_runSide = m_side;
    for (int i = 0; i < m_runLength; ++i)
        if (m_runLevels[i] == finished)
            return;
    m_runLevels[m_runLength++] = finished;
    if (m_runLength != 20 && !(m_runLength == 5 && m_currentChapter == 6))
        return;
    if (m_currentChapter >= 1 && m_currentChapter <= 7)
        Achievements_Unlock((m_side == 0 ? ACH_IRONMAN_FOREST : ACH_IRONMAN_DARKFOREST) +
                            m_currentChapter - 1);
}

// 0x00478680, table 0x006f6ad0. The original leaves out the last level of
// each chapter.
void SMBChapterData::CheckTime(int chapter)
{
    struct TimeGoal { int chapter, first, last; float seconds; int achievement; };
    static const TimeGoal kGoals[5] = {
        { 1, 0, 39, 245.0f, ACH_TIME_1 },         { 2, 52, 91, 425.0f, ACH_TIME_1 + 1 },
        { 3, 105, 143, 495.0f, ACH_TIME_1 + 2 },  { 4, 156, 195, 478.0f, ACH_TIME_1 + 3 },
        { 5, 208, 247, 660.0f, ACH_TIME_1 + 4 },
    };
    for (const TimeGoal& goal : kGoals) {
        if (goal.chapter != chapter)
            continue;
        float total = 0.0f;
        for (int i = goal.first; i < goal.last; ++i)
            total += m_levels[i].time;
        if (total < goal.seconds)
            Achievements_Unlock(goal.achievement);
    }
}

// The original gives most achievements at the moment they are earned, when
// Steam already had those of an older save. This gives what the save can
// show; it cannot tell the runs without dying.
void SMBChapterData::GrantFromSave()
{
    struct Bandages { int count, achievement; };
    static const Bandages kBandages[] = {
        { 10, ACH_CHAR_HEADCRAB }, { 30, ACH_CHAR_MACH }, { 50, ACH_CHAR_NAIJA },
        { 70, ACH_CHAR_RUNMAN },   { 90, ACH_CHAR_V },    { 100, ACH_CHAR_MINECRAFT },
    };
    for (const Bandages& step : kBandages)
        if (TotalBandages() >= step.count)
            Achievements_Unlock(step.achievement);
    int warpLevels = 0, warps = 0;
    for (const ChapterRecord& rec : m_chapters) {
        warpLevels += rec.warpLevels;
        warps += rec.warps;
    }
    if (warps > 0 || warpLevels > 0)
        Achievements_Unlock(ACH_WARP_1);
    if (warpLevels >= 15)
        Achievements_Unlock(ACH_WARP_5);
    if (warpLevels >= 30)
        Achievements_Unlock(ACH_WARP_10);
    for (int c = 1; c <= 6; ++c)
        if (m_chapters[c].flags & 0x20)
            Achievements_Unlock(ACH_GLITCH_1 + c - 1);
    if (m_chapters[6].flags & 4)
        Achievements_Unlock(ACH_THEEND);
    if (m_chapters[6].flags & 8)
        Achievements_Unlock(ACH_THEREALEND);
    if (m_chapters[7].lightBeaten == 20)
        Achievements_Unlock(ACH_CH7LIGHT);
    if (m_chapters[7].darkBeaten == 20)
        Achievements_Unlock(ACH_CH7DARK);
}

// 0x004799a0
void SMBChapterData::Load(int chapter)
{
    m_currentChapter = chapter;
    if (m_loaded != 0) {
        if (Race_Active()) {
            // 0x00478c30: a race starts with nothing beaten.
            for (LevelRecord& r : m_levels2)
                r = { kNotBeaten, 0, 0 };
            return;
        }
        // 0x004788a0: the chapter's bandage count, from its levels'
        // records.
        if (g_chapter && chapter >= 0 && chapter < kNumChapters && !IsTehInternets(chapter)) {
            int bandages = 0;
            for (int side = 0; side < 2; ++side)
                for (int i = 0; const ChapterLevel* level = g_chapter->Level(i, side); ++i)
                    if (level->id >= 0 && level->id < kNumLevelRecords)
                        bandages += m_levels[level->id].flags & LEVEL_BANDAGE;
            for (int w = 0; const WarpZone* warp = g_chapter->Warp(w); ++w)
                for (const ChapterLevel& level : warp->levels)
                    if (level.id >= 0 && level.id < kNumLevelRecords)
                        bandages += m_levels[level.id].flags & LEVEL_BANDAGE;
            m_chapters[chapter].bandages = (uint8_t)bandages;
        }
        return;
    }
    // TODO: the resizable array at +0x18 is cleared first.
    UserProfile* profile = CurrentProfile();
    if (profile->IsSignedIn() && g_isDemo == 0) {
        ReadSave();
        m_noSave = 0;
        m_loaded = 1;
        return;
    }
    m_noSave = 1;
    m_chapterUnlocks |= g_isDemo == 1 ? 0x80 : 0x101;
    m_flags |= 1;
    memset(m_chapters, 0, sizeof(m_chapters));
    m_unk38a0 = 0;
    m_loaded = 1;
}

void SMBChapterData::SetDefaults()
{
    for (LevelRecord& r : m_levels) {
        r.time = kNotBeaten;
        r.flags = 0;
    }
    m_flags = 0;
    m_chapterUnlocks = 0;
    memset(m_chapters, 0, sizeof(m_chapters));
    m_chapterUnlocks |= g_isDemo == 1 ? 0x80 : 0x101;
    m_flags |= 1;
}

// 0x0047a080
void SMBChapterData::ReadSave()
{
    m_deaths = 0;
    m_unk38a0 = 0;
    UserProfile* profile = CurrentProfile();
    if (!(profile->IsSignedIn() && profile->m_ready == 1 && profile->FileExists(kSaveName) &&
          g_isDemo == 0)) {
        if (g_isDemo == 0)
            SetDefaults();
        return;
    }

    // Keep a copy as savegame.dat.bak if there is none yet.
    std::string path = std::string("UserData/") + kSaveName;
    std::string backup = path + ".bak";
    if (SMB_PLAYER == 0 && !File::Exists(backup.c_str(), 0) && profile->FileExists(kSaveName)) {
        FileDesc in;
        in.path = path.c_str();
        File* src = new File(in);
        uint32_t size = src->Size();
        void* data = malloc(size);
        src->Read(data, size);
        delete src;
        FileDesc out;
        out.path = backup.c_str();
        out.mode = "wb";
        File* dst = new File(out);
        dst->Write(data, size);
        delete dst;
        free(data);
    }

    File* file = profile->OpenFile(kSaveName, 0);
    uint32_t magic = 0;
    profile->ReadValue(file, magic);
    bool oldFormat = magic != kSaveMagic;
    if (oldFormat)
        file->Rewind();   // the old format has no magic
    profile->ReadValue(file, m_flags);
    profile->ReadValue(file, m_chapterUnlocks);
    profile->ReadValue(file, m_deaths);
    profile->ReadValue(file, m_unk38a0);
    for (ChapterRecord& rec : m_chapters) {
        profile->ReadValue(file, rec.lightBeaten);
        profile->ReadValue(file, rec.darkBeaten);
        profile->ReadValue(file, rec.bandages);
        profile->ReadValue(file, rec.warpLevels);
        profile->ReadValue(file, rec.flags);
        profile->ReadValue(file, rec.warps);
        profile->ReadValue(file, rec.unk07);
        profile->ReadValue(file, rec.unk08);
    }
    for (LevelRecord& r : m_levels) {
        profile->ReadValue(file, r.time);
        profile->ReadValue(file, r.flags);
        profile->ReadValue(file, r.unk08);
    }
    profile->Close(file);

    Achievements_BeginBatch();
    if (oldFormat)
        ConvertOldSave();

    for (int chapter : { 1, 2, 3, 4, 5, 7 })
        CheckTime(chapter);
    if (TotalPercent(0) > 99)
        m_flags |= 0x80;
    CheckCompletion(nullptr);
    if (m_flags & 0x800)
        Achievements_Unlock(ACH_CHAR_CV);
    if (m_flags & 0x1000000)
        Achievements_Unlock(ACH_CHAR_OGMO);
    if (m_flags & 0x10000)
        Achievements_Unlock(ACH_CHAR_FLY);
    if (m_flags & 0x40000)
        Achievements_Unlock(ACH_CHAR_JILL);
    if (m_flags & 0x400000)
        Achievements_Unlock(ACH_CHAR_KID);
    GrantFromSave();
    Achievements_EndBatch();
}

// The second half of 0x0047a080: an old save keeps only the levels'
// results, so the chapter totals and the unlocks are worked out again
// from them.
void SMBChapterData::ConvertOldSave()
{
    m_flags |= 1;
    m_chapterUnlocks |= 0x101;
    // A beaten boss opens the next chapter.
    for (int c = 1; c < 10; ++c) {
        ChapterRecord& rec = m_chapters[c];
        rec.lightBeaten = rec.darkBeaten = rec.bandages = rec.warpLevels = 0;
        if (c < 9 && (rec.flags & 4))
            m_chapterUnlocks |= 1u << c;
    }

    int level = 0;
    for (int c = 1; c < 10; ++c) {
        int count = 40, half = 20, warpZones = 4;
        bool countsBandages = true;
        if (c == 9) {
            count = 20;
            warpZones = 0;
            countsBandages = false;
        } else if (c == 6) {
            count = 10;
            half = 5;
            warpZones = 0;
            countsBandages = false;
        } else if (c == 7 || c == 8) {
            warpZones = 0;
            countsBandages = c == 8;
        }
        ChapterRecord& rec = m_chapters[c];
        rec.lightBeaten = rec.darkBeaten = rec.bandages = rec.warpLevels = 0;

        for (int i = 0; i < count; ++i) {
            LevelRecord& r = m_levels[level + i];
            bool beaten = false;
            bool bandage = false;
            if (r.time == 0.0f) {
                if (r.flags & LEVEL_BANDAGE) {
                    r.time = 60.0f;
                    bandage = true;
                    r.flags |= LEVEL_BEATEN;
                    beaten = true;
                } else {
                    r.time = kNotBeaten;
                    if ((r.flags & LEVEL_FLAG8) == 0)
                        r.flags = 0;
                }
            } else if (r.time < kNotBeaten && r.time > 0.0f) {
                bandage = (r.flags & LEVEL_BANDAGE) != 0;
                r.flags |= LEVEL_BEATEN;
                beaten = true;
            }
            if (r.flags & LEVEL_FLAG8)
                Achievements_Unlock(ACH_WARP_1);
            if (beaten) {
                if (i < half)
                    rec.lightBeaten = (uint8_t)(rec.lightBeaten + 1 > half ? half : rec.lightBeaten + 1);
                else
                    rec.darkBeaten = (uint8_t)(rec.darkBeaten + 1 > half ? half : rec.darkBeaten + 1);
            }
            if (bandage && countsBandages) {
                rec.bandages = (uint8_t)(rec.bandages + 1 > 20 ? 20 : rec.bandages + 1);
                CheckBandageUnlocks(1);
            }
        }
        level += count;

        // Warp zones: three levels each, after the chapter's levels.
        for (int w = 0; w < warpZones; ++w) {
            LevelRecord* zone = &m_levels[level];
            // Chapter 5's second zone is kept at levels 310 to 312.
            bool moved = c == 5 && w == 1;
            LevelRecord* checked = moved ? &m_levels[310] : zone;
            int beaten = 0;
            int bandages = 0;
            for (int j = 0; j < 3; ++j) {
                LevelRecord& r = checked[j];
                bool counted = false;
                bool bandage = false;
                if (r.time == 0.0f) {
                    if ((r.flags & LEVEL_BANDAGE) == 0) {
                        r.flags = 0;
                        r.time = kNotBeaten;
                    } else {
                        r.time = 60.0f;
                        bandage = true;
                        r.flags |= LEVEL_BEATEN;
                        counted = true;
                    }
                }
                if (r.flags & LEVEL_BANDAGE) {
                    bandage = true;
                    counted = true;
                    r.flags |= LEVEL_BEATEN;
                }
                if (r.time <= 0.0f || r.time >= kNotBeaten) {
                    if (counted)
                        ++beaten;
                } else {
                    r.flags |= LEVEL_BEATEN;
                    ++beaten;
                }
                if (bandage)
                    ++bandages;
            }
            if (beaten == 3 || bandages > 0) {
                if (bandages > 2)
                    bandages = 2;
                for (int b = 0; b < bandages; ++b) {
                    rec.bandages = (uint8_t)(rec.bandages + 1 > 20 ? 20 : rec.bandages + 1);
                    CheckBandageUnlocks(1);
                }
                rec.warpLevels += 3;
                if (moved) {
                    for (int j = 0; j < 3; ++j) {
                        m_levels[310 + j].flags |= LEVEL_BEATEN;
                        m_levels[310 + j].time = 5.0f;
                    }
                    m_flags |= 0x400000;
                } else {
                    for (int j = 0; j < 3; ++j) {
                        zone[j].time = 5.0f;
                        zone[j].flags |= LEVEL_BEATEN;
                    }
                    if (w == 1) {
                        // The second zone of a chapter unlocks a character.
                        switch (c) {
                        case 1: m_flags |= 0x800; break;
                        case 2:
                            m_flags |= 0x40000;
                            if ((m_levels[173].flags & LEVEL_FLAG8) && IsFlagSet(0x12)) {
                                m_flags |= 0x10000;
                                for (int j = 0; j < 3; ++j) {
                                    m_levels[199 + j].flags |= LEVEL_BEATEN;
                                    m_levels[199 + j].time = 5.0f;
                                }
                            }
                            break;
                        case 3: m_flags |= 0x1000000; break;
                        case 4: m_flags |= 0x10000; break;
                        default: break;
                        }
                    }
                }
            }
            level += 3;
        }
    }
}

// 0x004798d0
bool SMBChapterData::IsFlagSet(int bit) const
{
    if (g_menuStartsLevel == 0)
        return (m_flags & (1u << bit)) != 0;
    return bit != 7;
}

// 0x00479040
LevelRecord* SMBChapterData::Record(int index, int side)
{
    static LevelRecord s_none = { kNotBeaten, 0, 0 };
    if (index == -1)
        index = m_currentLevel;
    if (IsSuperMeatWorld(m_currentChapter) && g_portalChapter) {
        // Super Meat World's go with its levels.
        PortalLevel* level = g_portalChapter->Level(index);
        return level ? &level->record : &s_none;
    }
    if (side == 0xb)
        side = m_side;
    if (side >= 2 && index > 2)
        index = 2;
    const ChapterLevel* level = g_chapter ? g_chapter->Level(index, side) : nullptr;
    if (!level || level->id < 0 || level->id >= kNumLevelRecords)
        return &s_none;
    return Race_Active() ? &m_levels2[level->id] : &m_levels[level->id];
}

// 0x00479440
int SMBChapterData::MaxBandages(int chapter) const
{
    if (chapter == 0)
        chapter = m_currentChapter;
    if (chapter == 6 || chapter == 9 || chapter == 7)
        return 0;
    return chapter == 8 ? 13 : 20;
}

// 0x004794f0 / 0x004794b0
int SMBChapterData::MaxLevels(int chapter) const
{
    if (chapter == 0)
        chapter = m_currentChapter;
    return chapter == 6 ? 5 : 20;
}

// 0x00479520
int SMBChapterData::MaxWarps(int chapter)
{
    return chapter == 6 || chapter == 9 || chapter == 7 ? 0 : 4;
}

// 0x00479fe0
void SMBChapterData::SetBossBeaten(int chapter)
{
    g_bossPadBeaten = 1;   // 0x004cb460
    m_chapters[chapter].flags |= 4;
}

// 0x00479860
bool SMBChapterData::IsBossUnlocked() const
{
    int chapter = m_currentChapter;
    if (chapter == 9 || chapter == 7)
        return false;
    if (chapter == 6)
        return m_chapters[6].lightBeaten > 4;
    return m_chapters[chapter].lightBeaten > 16;
}

// 0x00479790: every dark level of chapters 0..8 but 5 beaten (more than
// 84), and the light boss beaten.
bool SMBChapterData::IsDarkBossUnlocked() const
{
    if (m_currentChapter != 6)
        return false;
    int dark = 0;
    for (int c = 0; c < 9; ++c)
        dark += m_chapters[c].darkBeaten;
    return dark > 0x54 && (m_chapters[6].flags & 4) != 0;
}

// 0x00478ea0
void SMBChapterData::BossProgress(int* beaten, int* needed, int dark) const
{
    int need;
    if (dark == 1) {
        int sum = 0;
        for (int c = 0; c < 9; ++c)
            sum += m_chapters[c].darkBeaten;
        *beaten = sum;
        need = 0;
        if (m_currentChapter == 6)
            need = 0x55;
    } else {
        *beaten = m_chapters[m_currentChapter].lightBeaten;
        need = m_currentChapter == 6 ? 5 : 0x11;
    }
    *needed = need;
}

// What 0x0047b250 copies for the writer (0x1ca8 bytes).
struct SaveSnapshot
{
    uint32_t      flags;                      // +0x00 m_flags
    uint32_t      chapterUnlocks;             // +0x04
    int           deaths;                     // +0x08
    int           numLevels;                  // +0x0c 600 (read back into m_unk38a0)
    ChapterRecord chapters[kNumChapters];     // +0x10
    LevelRecord   levels[kNumLevelRecords];   // +0x88
};

static Platform::ThreadHandle* g_saveThread = nullptr;   // DAT_0070a37c

// 0x0047af60: writes the copy and frees it.
static void WriteSave(void* param)
{
    SaveSnapshot* save = static_cast<SaveSnapshot*>(param);
    UserProfile* profile = CurrentProfile();
    if (profile->IsSignedIn() && profile->m_ready == 1) {
        File* file = profile->OpenFile(kSaveName, 1);
        if (file) {
            profile->WriteValue(file, save->flags);
            profile->WriteValue(file, save->chapterUnlocks);
            profile->WriteValue(file, save->deaths);
            profile->WriteValue(file, save->numLevels);
            for (const ChapterRecord& rec : save->chapters) {
                profile->WriteValue(file, rec.lightBeaten);
                profile->WriteValue(file, rec.darkBeaten);
                profile->WriteValue(file, rec.bandages);
                profile->WriteValue(file, rec.warpLevels);
                profile->WriteValue(file, rec.flags);
                profile->WriteValue(file, rec.warps);
                profile->WriteValue(file, rec.unk07);
                profile->WriteValue(file, rec.unk08);
            }
            for (const LevelRecord& r : save->levels) {
                profile->WriteValue(file, r.time);
                profile->WriteValue(file, r.flags);
                profile->WriteValue(file, r.unk08);
            }
            profile->Close(file);
        }
    }
    delete save;
    // The saving notice goes (0x00463c60).
    if (g_cutSceneManager)
        g_cutSceneManager->m_loadingTime = 0;
}

// 0x0047b250
void SMBChapterData::Save(int async)
{
    if (g_isDemo != 0 || SMB_PLAYER == 1)   // the second player's game never saves
        return;
    SaveSnapshot* save = new SaveSnapshot;
    save->flags = m_flags;
    save->chapterUnlocks = m_chapterUnlocks;
    save->deaths = m_deaths;
    save->numLevels = kNumLevelRecords;
    memcpy(save->chapters, m_chapters, sizeof(save->chapters));
    memcpy(save->levels, m_levels, sizeof(save->levels));
    if (async != 1) {
        WriteSave(save);
        return;
    }
    // One save at a time: wait for the last one.
    if (g_saveThread) {
        Platform::Thread_Wait(g_saveThread);   // 0x0044c350
        Platform::Thread_Release(g_saveThread);
    }
    g_saveThread = Platform::Thread_Start(WriteSave, save, Platform::THREAD_NORMAL);   // 0x0044c1e0
    if (!g_saveThread)
        WriteSave(save);
    // The saving notice (0x00464730).
    if (g_cutSceneManager) {
        g_cutSceneManager->m_loadingTime = 100000;
        g_cutSceneManager->m_loadingShown = 0;
    }
}

// Teh Internets' levels only keep their records. The chapter's totals are
// Super Meat World's, and none of the game's unlocks or achievements ask for
// them. TODO: whether the 360 counted more.
void SMBChapterData::RecordInternetLevel(const LevelResult& result)
{
    const ChapterLevel* level = g_chapter->Level(m_currentLevel, 0);
    if (!level || level->id < 0 || result.time >= kNotBeaten)
        return;
    LevelRecord& record = m_levels[level->id];
    uint32_t flags = record.flags | LEVEL_BEATEN | (result.flags & LEVEL_BANDAGE);
    if (flags == record.flags && result.time >= record.time)
        return;
    record.flags = flags;
    if (result.time < record.time)
        record.time = result.time;
    Save(1);
}

int SMBChapterData::Bandages() const
{
    return Race_Active() ? g_race.bandages : m_chapters[m_currentChapter].bandages;
}

// (The original goes through the whole of RecordLevel, and so also tells a
// player whose game is at 100% of Meat Ninja after each level.)
void SMBChapterData::RecordRaceLevel(const LevelResult& result)
{
    LevelRecord* record = Record(m_currentLevel, m_side);
    if (result.time < record->time)
        record->time = result.time;
    if (result.time < kNotBeaten)
        record->flags |= LEVEL_BEATEN;
    if ((result.flags & LEVEL_BANDAGE) != 0 && (record->flags & LEVEL_BANDAGE) == 0) {
        record->flags |= LEVEL_BANDAGE;
        if (g_race.skipped == 0)   // DAT_0070acf4
            ++g_race.bandages;
    }
}

// 0x0047b340
void SMBChapterData::RecordLevel(LevelResult* result)
{
    if (result->character == 7 || result->character == 14)
        return;
    if (Race_Active()) {
        RecordRaceLevel(*result);
        return;
    }
    if (IsTehInternets(m_currentChapter)) {
        RecordInternetLevel(*result);
        return;
    }
    if (m_currentChapter == 9)
        return;
    bool save = g_menuStartsLevel == 0;
    bool changed = false;
    bool newBest = false;
    LevelRecord* record = Record(m_currentLevel, m_side);
    ChapterRecord& chapter = m_chapters[m_currentChapter];
    if (result->time < record->time) {
        record->time = result->time;
        if (g_menuStartsLevel == 0)
            changed = true;
    }
    if (result->time < kNotBeaten && (record->flags & LEVEL_BEATEN) == 0) {
        if (m_side == 1) {
            bool wasOpen = IsDarkBossUnlocked();
            if (g_menuStartsLevel == 0) {
                changed = true;
                ++chapter.darkBeaten;
            }
            record->flags |= LEVEL_BEATEN;
            if (!wasOpen && IsDarkBossUnlocked() && m_currentChapter == 6 && IsBossUnlocked()) {
                g_bossPadOpened = 1;   // 0x004cb470
                g_menu->QueueMessage(LocalizedText_Get(0x4e));   // "Boss Unlocked"
            }
        } else if (m_side == 0) {
            bool wasOpen = IsBossUnlocked();
            if (g_menuStartsLevel == 0) {
                changed = true;
                ++chapter.lightBeaten;
            }
            if (!wasOpen && IsBossUnlocked()) {
                g_bossPadOpened = 1;   // 0x004cb470
                g_menu->QueueMessage(LocalizedText_Get(0x4e));   // "Boss Unlocked"
            }
            record->flags |= LEVEL_BEATEN;
        }
    }
    // The original compares again here, after the time was kept above, so
    // this never holds and the character is never stored.
    if (result->time < record->time) {
        newBest = true;
        if (g_menuStartsLevel == 0)
            changed = true;
    }
    if (m_side < 2 || m_side > 5) {
        if (result->time < kNotBeaten)
            CheckCompletion(record);   // 0x00478370
    } else {
        // A warp zone level: the zone keeps its results until it is left
        // (FinishWarpZone).
        if ((record->flags & LEVEL_BEATEN) == 0)
            m_warpCleared = 1;
        save = false;
        changed = false;
    }
    if (m_side != 0 && m_side != 1 && (result->flags & LEVEL_BANDAGE)) {
        result->flags &= ~LEVEL_BANDAGE;
        if ((record->flags & LEVEL_BANDAGE) == 0 && m_warpBandageCount < 2)
            m_warpBandages[m_warpBandageCount++] = m_currentLevel;
    }
    uint32_t got = result->flags;
    if (got != record->flags && got != 0) {
        if ((record->flags & LEVEL_BANDAGE) == 0 && (got & LEVEL_BANDAGE)) {
            if (g_menuStartsLevel == 0)
                ++chapter.bandages;
            CheckBandageUnlocks(0);
            record->flags |= LEVEL_BANDAGE;
        }
        if ((record->flags & LEVEL_FLAG8) == 0 && (got & LEVEL_FLAG8)) {
            if (g_menuStartsLevel == 0)
                ++chapter.warps;
            g_menu->QueueMessage(LocalizedText_Get(0x4f));   // "Warp Zone Unlocked"
            record->flags |= LEVEL_FLAG8;
        }
        changed = m_warpCleared == 0 && g_menuStartsLevel == 0;
    }
    if (got & LEVEL_FLAG8) {
        record->flags |= LEVEL_FLAG8;
        changed = m_warpCleared == 0 && g_menuStartsLevel == 0;
    }
    if (save && g_isDemo == 0) {
        // 0x0047b940: once in a long while, Meat Ninja's taunt.
        if (TotalPercent(1) > 25 && RandomInt(0, 2000) == 1000)
            g_hud->QueueUnlock(UNLOCK_MEATNINJA_TAUNT);
    }
    if (changed) {
        if (newBest)
            record->unk08 = (uint32_t)result->character;
        LeaderBoard_SubmitTotal();   // 0x0047b9d0
        Save(1);
    }
}

// 0x0047b710
void SMBChapterData::FinishWarpZone()
{
    ChapterRecord& chapter = m_chapters[m_currentChapter];
    if (m_side != 6) {
        if (m_warpCleared == 1) {
            chapter.warpLevels += 3;
            for (int i = 0; i < 3; ++i) {
                LevelRecord* r = Record(i, m_side);
                r->flags |= LEVEL_BEATEN;
                r->time = 5.0f;
            }
        }
        for (int i = 0; i < m_warpBandageCount && i < 2; ++i) {
            if (m_warpBandages[i] >= 0) {
                ++chapter.bandages;
                Record(m_warpBandages[i], m_side)->flags |= LEVEL_BANDAGE;
                m_warpBandages[i] = -1;
                CheckBandageUnlocks(0);
            }
        }
        m_warpCleared = 0;
        m_warpBandageCount = 0;
        m_warpBandages[0] = m_warpBandages[1] = -1;
        CheckCompletion(nullptr);
        LeaderBoard_SubmitTotal();   // 0x0047b9d0
        if (g_menuStartsLevel == 0)
            Save(1);
        return;
    }
    // The glitch level.
    m_warpCleared = 0;
    chapter.flags |= 0x20;
    Achievements_Unlock(m_currentChapter >= 2 && m_currentChapter <= 6
                            ? ACH_GLITCH_1 + m_currentChapter - 1
                            : ACH_GLITCH_1);
    if (g_menuStartsLevel == 0)
        Save(1);
    CheckCompletion(nullptr);
}

} // namespace SMB_1
