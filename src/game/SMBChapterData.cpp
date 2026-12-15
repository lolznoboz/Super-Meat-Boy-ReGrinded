#include "SMBChapterData.h"
#include "SMBChapter.h"
#include "SMBMenu.h"
#include "engine/Log.h"
#include "engine/Win32/File.h"
#include "engine/Win32/UserProfile.h"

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
    m_unk38ac = 0;
    // TODO: +0x38c0, +0x38c4, +0x38b0 = 0; +0x38b4, +0x38b8 = -1.
}

bool SMBChapterData::IsChapterUnlocked(int chapter) const
{
    if (chapter == 0 || chapter == 10)
        return false;
    return (m_chapterUnlocks & (1u << (chapter - 1))) != 0;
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

// 0x00477f60
void SMBChapterData::CheckBandageUnlocks(int quiet)
{
    (void)quiet;   // 0: the unlock popups (0x00460900, TODO) are shown
    if (g_menuStartsLevel == 1)
        return;
    int total = 0;
    for (const ChapterRecord& rec : m_chapters)
        total += rec.bandages;
    // Each step also gives an achievement (0x00456c70, TODO) where noted.
    switch (total) {
    case 10:  m_flags |= 0x800000; break;     // popup 3, achievement 0x17
    case 20:  m_chapterUnlocks |= 0x100; break;
    case 30:                                  // popup 4, achievement 0x18
        m_flags |= 0x200000;
        m_flags |= 0x8000000;                 // when DAT_0070a378 is 1 (always, see the constructor)
        break;
    case 40:  m_flags |= 0x2; break;          // popup 1
    case 50:  m_flags |= 0x400; break;        // popup 7, achievement 0x19
    case 60:  m_flags |= 0x8; break;          // popup 0
    case 70:  m_flags |= 0x1000; break;       // popup 6, achievement 0x1b
    case 80:  m_flags |= 0x4; break;          // popup 2
    case 90:  m_flags |= 0x80000; break;      // popup 9, achievement 0x1c
    case 100: m_flags |= 0x4000; break;       // popup 8, achievement 0x1a
    default:  break;
    }
    CheckCompletion(0);
}

// 0x00478370
void SMBChapterData::CheckCompletion(int popups)
{
    // TODO: the chapter's time achievement (0x00478680), the dark world
    // ones for chapter 7, and the warp zone ones (0xf, 0x10, 0x11).
    if (TotalPercent(0) == 100) {
        // Achievement 0x14 (TODO).
        if (g_menuStartsLevel != 0 || (m_flags & 0x80) == 0) {
            m_flags |= 0x80;
            // TODO: popup 0xe (0x00460900).
        }
    }
    if (popups == 0)
        return;
    // TODO: the rest (only reached with popups).
}

// 0x004799a0
void SMBChapterData::Load(int chapter)
{
    m_currentChapter = chapter;
    if (m_loaded != 0) {
        // 0x004788a0: the chapter's bandage count, from its levels'
        // records (TODO: 0x00478c30 for the online chapter).
        if (g_chapter && chapter >= 0 && chapter < kNumChapters) {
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
    m_unk38ac = 0;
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
    if (!File::Exists(backup.c_str(), 0) && profile->FileExists(kSaveName)) {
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
    profile->Read(file, &magic, 4);
    bool oldFormat = magic != kSaveMagic;
    if (oldFormat)
        file->Rewind();   // the old format has no magic
    profile->Read(file, &m_flags, 4);
    profile->Read(file, &m_chapterUnlocks, 4);
    profile->Read(file, &m_unk38ac, 4);
    profile->Read(file, &m_unk38a0, 4);
    for (ChapterRecord& rec : m_chapters) {
        profile->Read(file, &rec.lightBeaten, 1);
        profile->Read(file, &rec.darkBeaten, 1);
        profile->Read(file, &rec.bandages, 1);
        profile->Read(file, &rec.warpLevels, 1);
        profile->Read(file, &rec.flags, 2);
        profile->Read(file, &rec.unk06, 1);
        profile->Read(file, &rec.unk07, 1);
        profile->Read(file, &rec.unk08, 4);
    }
    for (LevelRecord& r : m_levels) {
        profile->Read(file, &r.time, 4);
        profile->Read(file, &r.flags, 4);
        profile->Read(file, &r.unk08, 4);
    }
    profile->Close(file);

    if (oldFormat)
        ConvertOldSave();

    // TODO: 0x00478680 for chapters 1 to 5 and 7 (time achievements).
    if (TotalPercent(0) > 99)
        m_flags |= 0x80;
    CheckCompletion(0);
    // TODO: achievements 0x1d (flag 0x800), 0x1f (0x1000000), 0x20
    // (0x10000), 0x1e (0x40000) and 0x21 (0x400000); all of them when the
    // menu started a level.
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
            // TODO: achievement 0xe when LEVEL_FLAG8 is set.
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
    // TODO: the online chapter (9) keeps its records with its levels
    // (DAT_0070a3fc).
    static LevelRecord s_none = { kNotBeaten, 0, 0 };
    if (index == -1)
        index = m_currentLevel;
    if (side == 0xb)
        side = m_side;
    if (side >= 2 && index > 2)
        index = 2;
    const ChapterLevel* level = g_chapter ? g_chapter->Level(index, side) : nullptr;
    if (!level || level->id < 0 || level->id >= kNumLevelRecords)
        return &s_none;
    return &m_levels[level->id];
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

} // namespace SMB_1
