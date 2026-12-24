// SMBChapterData (SuperMeatBoy\Src\SMBChapterData.cpp): the player's
// progress, kept in UserData/savegame.dat. One object (0x3a30 bytes,
// DAT_0070a380), created by the chapter object's constructor (0x0046f400).
// Only what loading the save and the world map need is rebuilt.
#pragma once

#include <stdint.h>

namespace SMB_1 {

// A level's best result (0x0c bytes).
struct LevelRecord
{
    float    time;    // +0x00 best time in seconds; 1e8 = not beaten
    uint32_t flags;   // +0x04 LEVEL_*
    uint32_t unk08;   // +0x08
};

enum LevelFlags : uint32_t
{
    LEVEL_BANDAGE = 0x01,   // its bandage was collected
    LEVEL_BEATEN  = 0x02,
    LEVEL_FLAG8   = 0x08,   // an achievement (0xe) is given for it; meaning unknown
};

// A chapter's totals (0x0c bytes).
// What a finished level hands RecordLevel (on the caller's stack).
struct LevelResult
{
    float    time = 1e8f;     // +0x00 seconds; 1e8: not finished
    uint32_t flags = 0;       // +0x04 LEVEL_BANDAGE, LEVEL_FLAG8 collected
    int      character = 0;   // +0x08 the character played; 7 and 14 are not recorded
};

struct ChapterRecord
{
    uint8_t  lightBeaten;   // +0x00 light world levels beaten
    uint8_t  darkBeaten;    // +0x01 dark world levels beaten
    uint8_t  bandages;      // +0x02
    uint8_t  warpLevels;    // +0x03 warp zone levels beaten (3 a zone)
    uint16_t flags;         // +0x04 4: the boss is beaten; 0x20: counted by the
                            //       percentage with bonus (0x004795b0(1))
    uint8_t  warps;         // +0x06 warp zones found
    uint8_t  unk07;
    uint32_t unk08;
};

static const int kNumLevelRecords = 600;
static const int kNumChapters = 10;   // 0 unused, 1..7 the story, 8 the demo / dark, 9 Super Meat World

class SMBChapterData
{
public:
    // 0x00477940
    SMBChapterData();

    // 0x0047ae20: forgets the loaded save.
    void Reset();
    // 0x004799a0: makes `chapter` current; the first time after Reset it
    // also loads the save (or sets up a new game).
    void Load(int chapter);

    // 0x004798a0: whether `chapter` can be picked on the world map.
    bool IsChapterUnlocked(int chapter) const;
    // 0x0047b970
    void UnlockChapter(int chapter) { m_chapterUnlocks |= 1u << (chapter - 1); }
    // 0x00478fc0
    ChapterRecord& Chapter(int chapter) { return m_chapters[chapter]; }
    // 0x00479290: the chapter's completion in percent (0 = the current
    // chapter).
    float ChapterPercent(int chapter) const;
    // 0x004795b0: the whole game's completion in percent; with `bonus` 1
    // one more for every chapter with flag 0x20.
    int TotalPercent(int bonus) const;
    // 0x004793a0 / 0x004791d0: the light / dark world levels beaten, in
    // percent of 125.
    int LightPercent() const;
    int DarkPercent() const;
    // 0x00477ec0: a death in a level played normally.
    void CountDeath()
    {
        ++m_deaths;
        m_runLength = 0;
    }
    // 0x004798d0: whether bit `bit` of m_flags is set (always, but for 7,
    // when the menu started a level).
    bool IsFlagSet(int bit) const;

    // 0x00479040: the record of the current chapter's level `index` on
    // world `side` (0 light, 1 dark, 2..9 warp zone side - 2, 0xb the
    // current side; index -1 the current level). The original keeps
    // pointer tables (+0x34 ...) filled by Load; this looks the level's id
    // up in the chapter instead.
    LevelRecord* Record(int index, int side);
    // 0x0047b8d0
    void SetCurrentLevel(int index) { m_currentLevel = index; }
    int CurrentLevel() const { return m_currentLevel; }
    // 0x00479440: the bandages chapter `chapter` has (0 = current).
    int MaxBandages(int chapter) const;
    // 0x00479480: the bandages found in the current chapter.
    // In a race, what is left of its own.
    int Bandages() const;
    // 0x00479550: the bandages of every chapter.
    int TotalBandages() const
    {
        int total = 0;
        for (int i = 0; i < kNumChapters; ++i)
            total += m_chapters[i].bandages;
        return total;
    }
    // 0x00479860 / 0x00479820: the light boss can be fought / was beaten.
    bool IsBossUnlocked() const;
    bool IsBossBeaten() const { return (m_chapters[m_currentChapter].flags & 4) != 0; }
    // 0x00479fe0: chapter `chapter`'s light boss was beaten: its pad says so
    // on the level select.
    void SetBossBeaten(int chapter);
    // 0x00479fb0: the same for the dark boss.
    void SetDarkBossBeaten(int chapter) { m_chapters[chapter].flags |= 8; }
    // 0x004794f0 / 0x004794b0: the light / dark levels chapter `chapter` has
    // (0 = current; as many of each). 0x00479520: its warp zones.
    int MaxLevels(int chapter) const;
    static int MaxWarps(int chapter);
    // 0x00479790 / 0x00479750: the same for the dark boss (chapter 6).
    bool IsDarkBossUnlocked() const;
    bool IsDarkBossBeaten() const { return (m_chapters[m_currentChapter].flags & 8) != 0; }
    // 0x00478ea0: light (or, with `dark`, all dark) levels beaten, and
    // how many the boss needs.
    void BossProgress(int* beaten, int* needed, int dark) const;
    // 0x004787e0: whether this go at the level ends in the glitch level
    // (asked each time the level starts over): never in the demo, a replay
    // from the menu, the race mode, a warp zone, the Cotton Alley chapter
    // (7) or Super Meat World (9), nor once the chapter's glitch level was
    // found (flag 1), nor before its boss is beaten; then 1 in 11 at 100%
    // and otherwise percent in 2001.
    bool RollGlitchWarp() const;
    // 0x00479960: the chapter's glitch level is open (flag 0x20).
    bool IsGlitchOpen() const { return (m_chapters[m_currentChapter].flags >> 5 & 1) != 0; }

    // 0x00478760: deletes savegame.dat (if there is one) and starts a new
    // game.
    void DeleteSave();
    // 0x0047b250: writes savegame.dat (not in the demo), from a copy of
    // the progress taken now; `async` 1 writes it on a thread of its own.
    void Save(int async);
    // 0x0047b340: a level of the current chapter was finished (or died
    // in, time 1e8): keeps the best time, counts the level as beaten, the
    // bandage and flag 8, and saves when anything changed.
    void RecordLevel(LevelResult* result);
    void RecordInternetLevel(const LevelResult& result);   // its part for Teh Internets
    // The race's part of 0x0047b340: only its own table and bandages.
    void RecordRaceLevel(const LevelResult& result);
    // 0x0047b710: the current warp zone was finished: its bandages and
    // (for a cleared zone) its levels count now.
    void FinishWarpZone();

private:
    // 0x0047a080: reads savegame.dat through the current profile.
    void ReadSave();
    // The new game defaults (also the tail of 0x0047a080 without a save).
    void SetDefaults();
    // 0x00477f60: unlocks for the bandage total. `quiet` 1: no popups.
    void CheckBandageUnlocks(int quiet);
    // 0x00478370: achievements, and the 100% flag. `finished` is the level
    // just finished (NULL: none), for the runs without dying.
    void CheckCompletion(const LevelRecord* finished);
    // 0x00478680: chapter `chapter`'s levels under its time in all.
    void CheckTime(int chapter);
    // Not in the original: the achievements a save shows were earned before
    // they were kept here.
    void GrantFromSave();
    // The old save format's fix-ups (part of 0x0047a080).
    void ConvertOldSave();

public:
    int           m_loaded = 0;                              // +0x5c
    LevelRecord   m_levels[kNumLevelRecords];                // +0x60
    LevelRecord   m_levels2[kNumLevelRecords];               // +0x1c80 a race's results, never saved
    int           m_unk38a0 = 0;                             // +0x38a0 saved
    int           m_deaths = 0;                              // +0x38ac saved; the statistics' total deaths
    uint8_t       m_warpBandageCount = 0;                    // +0x38b0 bandages found in the warp zone so far
    int           m_warpBandages[2] = { -1, -1 };            // +0x38b4 their levels
    int           m_currentChapter = 0;                      // +0x38bc
    int           m_side = 0;                                // +0x38c0
    int           m_currentLevel = 0;                        // +0x38c4
    int           m_noSave = 0;                              // +0x38c8 1: no profile, nothing loaded
    ChapterRecord m_chapters[kNumChapters];                  // +0x38cc
    uint32_t      m_flags = 1;                               // +0x3950 unlocks and story flags
    uint32_t      m_chapterUnlocks = 0x101;                  // +0x3954 bit (chapter - 1)
    int           m_runChapter = 0;                          // +0x3958 the run without dying: its chapter,
    int           m_runSide = 0;                             // +0x395c its world,
    int           m_runLength = 0;                           // +0x3960 its different levels (0 after a death)
    const LevelRecord* m_runLevels[40] = {};                 // +0x3964 and which
    int           m_warpCleared = 0;                         // +0x3a2c the warp zone's last level was beaten
};

extern SMBChapterData* g_chapterData;   // DAT_0070a380

} // namespace SMB_1
