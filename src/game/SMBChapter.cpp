// SuperMeatBoy\Src\SMBChapter.cpp
#include "SMBChapter.h"
#include "RaceMode.h"
#include "SMBPortal.h"
#include "engine/Joystick.h"
#include "CutSceneManager.h"
#include "SMBBoss.h"
#include "SMBChapterData.h"
#include "Achievements.h"
#include "SMBMenu.h"
#include "MeatBoyCharactor.h"
#include "MeatHUD.h"
#include "SMBPalette.h"
#include "TehInternets.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/AudioEffects.h"
#include "engine/Engine.h"
#include "engine/Keyboard.h"
#include "engine/Loader.h"
#include "engine/Log.h"
#include "engine/PropertiesFile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

extern int g_isDemo;   // SMBMenu.cpp

SMBChapter* g_chapter = nullptr;

// 0x006f6980: the chapter files, by chapter number.
static const char* const kChapterFiles[10] = {
    nullptr,
    "Levels/Forest.chapter",
    "Levels/Hospital.chapter",
    "Levels/SaltFactory.chapter",
    "Levels/Hell.chapter",
    "Levels/Rapture.chapter",
    "Levels/DrFetus.chapter",
    "Levels/Bandage.chapter",
    "Levels/demo.chapter",
    "Levels/Internets.chapter",   // 0x006f69a4
};

static void CopyName(char* out, const PropertiesValue* value)
{
    strncpy_s(out, 0x20, value->value, _TRUNCATE);   // 0x005ce720(.., 0x20)
}

// 0x0046f400
SMBChapter::SMBChapter()
{
    new SMBChapterData();
    g_chapter = this;
}

// 0x00474ba0: a looping music cue "audio/<name>" for `value`, or NULL.
static AudioCue* CreateMusic(const PropertiesValue* value)
{
    if (!value)
        return nullptr;
    std::string path = "audio/";
    path += value->value;
    AudioCueDesc desc;
    desc.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;   // 5
    desc.path = path.c_str();
    return AudioCue::Create(desc);
}

// 0x00474830: a level block. Needs "file", "name" and "par".
static bool ReadLevel(const PropertiesBlock* block, ChapterLevel* level)
{
    if (!block)
        return false;
    const PropertiesValue* file = PropertiesFile::FindValue(block, "file");
    const PropertiesValue* name = PropertiesFile::FindValue(block, "name");
    const PropertiesValue* par = PropertiesFile::FindValue(block, "par");
    const PropertiesValue* warp = PropertiesFile::FindValue(block, "warpid");
    const PropertiesValue* id = PropertiesFile::FindValue(block, "id");
    if (!file)
        return false;
    CopyName(level->file, file);
    if (!name)
        return false;
    CopyName(level->name, name);
    if (!par)
        return false;
    level->par = (float)atof(par->value);   // 0x0044b880
    level->warpId = warp ? atoi(warp->value) : -1;
    level->id = id ? atoi(id->value) : -1;
    return true;
}

// 0x00470f50: the "bosslevel" block.
static bool ReadBoss(const PropertiesBlock* block, BossLevel* boss)
{
    if (!block)
        return false;
    const PropertiesValue* file = PropertiesFile::FindValue(block, "file");
    const PropertiesValue* alt = PropertiesFile::FindValue(block, "altfile");
    const PropertiesValue* name = PropertiesFile::FindValue(block, "name");
    const PropertiesValue* par = PropertiesFile::FindValue(block, "par");
    if (file)
        CopyName(boss->file, file);
    if (alt)
        CopyName(boss->altFile, alt);
    if (name)
        CopyName(boss->name, name);
    if (par)
        boss->par = (float)atof(par->value);
    boss->valid = 1;
    return true;
}

// Chapter `chapter`'s file: one of the game's, or the Teh Internets one
// picked (on the 360, the one downloaded). False when there is none.
static bool ReadChapterFile(int chapter, PropertiesFile* file)
{
    if (IsTehInternets(chapter)) {
        file->Load(TehInternets_Text().c_str(), 1);
        return true;
    }
    const char* path = chapter >= 1 && chapter <= 9 ? kChapterFiles[chapter] : nullptr;   // DAT_006f6980
    if (!path)
        return false;
    file->Load(path, 0);   // 0x00511620
    return true;
}

// 0x004710c0
void SMBChapter::Load(int chapter)
{
    if (Race_Active() && chapter == RACE_ALL_CHAPTERS) {
        LoadRaceMix();
        return;
    }
    PropertiesFile file;
    if (!ReadChapterFile(chapter, &file))
        return;
    DropBossIntro();   // its thread reads m_bossIntro

    // 0x00477290: forget the last chapter.
    m_levels.clear();
    m_altLevels.clear();
    m_warps.clear();
    m_boss = BossLevel();
    // Its music stops (even with +0x2fc) and the cues go.
    int keep = m_keepMusic;
    m_keepMusic = 0;
    m_menuNormal.Stop();   // 0x004fca30
    m_menuRetro.Stop();
    StopLevelMusic();
    m_keepMusic = keep;
    FreeMusicCues();

    const PropertiesBlock* header = nullptr;
    file.FindBlock(&header, "chapter");
    if (header) {
        const PropertiesValue* music = PropertiesFile::FindValue(header, "music");
        const PropertiesValue* altMusic = PropertiesFile::FindValue(header, "altmusic");
        const PropertiesValue* warpTrans = PropertiesFile::FindValue(header, "warptrans");
        const PropertiesValue* warpMusic = PropertiesFile::FindValue(header, "warpmusic");
        const PropertiesValue* menuNormal = PropertiesFile::FindValue(header, "menunormalmusic");
        const PropertiesValue* menuRetro = PropertiesFile::FindValue(header, "menuretromusic");
        const PropertiesValue* intro = PropertiesFile::FindValue(header, "intro");
        const PropertiesValue* bossMusic = PropertiesFile::FindValue(header, "bossmusic");
        const PropertiesValue* bossIntro = PropertiesFile::FindValue(header, "bossintro");
        const PropertiesValue* bossOutro = PropertiesFile::FindValue(header, "bossoutro");
        const PropertiesValue* overrideChar = PropertiesFile::FindValue(header, "overridechar");
        const PropertiesValue* name = PropertiesFile::FindValue(header, "name");
        m_name = name ? name->value : "";
        m_overrideChar = overrideChar ? atoi(overrideChar->value) - 1 : -1;
        if (IsTehInternets(chapter))
            m_overrideChar = TehInternets_Character(m_overrideChar);
        m_introPath = PlatformPath((std::string("/Intro/") + (intro ? intro->value : "")).c_str());
        m_bossIntro = PlatformPath((std::string("/Intro/") + (bossIntro ? bossIntro->value : "")).c_str());
        m_bossOutro = PlatformPath((std::string("/Intro/") + (bossOutro ? bossOutro->value : "")).c_str());
        CreateMusicCues(chapter, music, altMusic, warpMusic, menuNormal, menuRetro, bossMusic);
        if (warpTrans)
            m_warpTrans = PlatformPath((std::string("/LevelPalettes/") + warpTrans->value).c_str());
    }

    // 0x00512130: count the blocks of each kind.
    const PropertiesBlock* block = nullptr;
    m_normCount = m_altCount = m_warpCount = 0;
    for (int at = file.FindBlock(&block, "normlevel"); block; at = file.FindBlock(&block, "normlevel", at))
        ++m_normCount;
    for (int at = file.FindBlock(&block, "altlevel"); block; at = file.FindBlock(&block, "altlevel", at))
        ++m_altCount;
    for (int at = file.FindBlock(&block, "warp"); block; at = file.FindBlock(&block, "warp", at))
        ++m_warpCount;
    m_total = m_normCount + m_altCount;

    const PropertiesBlock* boss = nullptr;
    file.FindBlock(&boss, "bosslevel");
    if (!boss || !ReadBoss(boss, &m_boss))
        m_boss.valid = 0;

    unsigned at = 0;
    for (int i = 0; i < m_normCount; ++i) {
        at = file.FindBlock(&block, "normlevel", at);
        if (!block)
            break;
        m_levels.emplace_back();
        if (!ReadLevel(block, &m_levels.back()))
            break;
    }
    at = 0;
    for (int i = 0; i < m_altCount; ++i) {
        at = file.FindBlock(&block, "altlevel", at);
        if (!block)
            break;
        m_altLevels.emplace_back();
        if (!ReadLevel(block, &m_altLevels.back()))
            break;
    }

    m_warps.resize(m_warpCount);
    at = 0;
    for (int i = 0; i < m_warpCount; ++i) {
        at = file.FindBlock(&block, "warp", at);
        const PropertiesValue* intro = PropertiesFile::FindValue(block, "intro");
        const PropertiesValue* character = PropertiesFile::FindValue(block, "char");
        const PropertiesValue* id = PropertiesFile::FindValue(block, "id");
        const PropertiesValue* name = PropertiesFile::FindValue(block, "name");
        if (!intro || !character || !id)
            Log_Printf(g_engineLog, "Invalid Warpzone in chapter file");   // 0x00455fa0
        int warpId = id ? atoi(id->value) : 0;
        if (warpId < 1 || warpId > m_warpCount) {
            Log_Printf(g_engineLog, "Invalid Warpzone ID");
            continue;
        }
        WarpZone& warp = m_warps[warpId - 1];
        warp.index = warpId - 1;
        warp.introLibrary = nullptr;
        warp.introClip = nullptr;
        warp.levels.clear();
        warp.character = character ? atoi(character->value) : 0;
        if (intro)
            CopyName(warp.intro, intro);
        if (name)
            CopyName(warp.name, name);
        else
            strcpy_s(warp.name, "Warp");
        char levelBlock[32];
        sprintf_s(levelBlock, "warp%ilevel", warpId);
        const PropertiesBlock* levelData = nullptr;
        unsigned levelAt = 0;
        for (;;) {
            levelAt = file.FindBlock(&levelData, levelBlock, levelAt);
            if (!levelData)
                break;
            warp.levels.emplace_back();
            if (!ReadLevel(levelData, &warp.levels.back()))
                break;
            ++m_total;
        }
    }

    if (IsTehInternets(chapter))
        for (ChapterLevel& level : m_levels)
            if (level.id < INTERNET_FIRST_ID || level.id > INTERNET_LAST_ID)
                level.id = -1;   // never a story level's record

    m_chapter = chapter;
    if (Race_Active())
        BuildRaceList();
    g_chapterData->Load(chapter);
}

static void AddRaceLevels(std::vector<RaceLevel>& list, int first, int count, int side, int chapter)
{
    for (int i = 0; i < count; ++i) {
        RaceLevel level;
        level.index = first + i;
        level.side = side;
        level.chapter = chapter;
        list.push_back(level);
    }
}

void SMBChapter::BuildRaceList()
{
    g_race.levels.clear();
    if (g_race.worlds != RACE_DARK)
        AddRaceLevels(g_race.levels, 0, (int)m_levels.size(), 0, m_chapter);
    if (g_race.worlds != RACE_LIGHT)
        AddRaceLevels(g_race.levels, 0, (int)m_altLevels.size(), 1, m_chapter);
    if (g_race.flags & RACE_SHUFFLE)
        Race_Shuffle(g_race.levels, g_race.seed);
}

// How many levels each picked chapter gives a random race (part of
// 0x004724c0): the end a quarter of the others, for its five levels; what
// the division leaves over goes to chapters at random. (As in the original
// a chapter not picked can draw one too, which makes the race shorter.)
static void RaceQuotas(int quota[8])
{
    memset(quota, 0, 8 * sizeof(int));
    int weights = 0;
    for (int c = 1; c <= 7; ++c)
        if (g_race.picked[c])
            weights += c == 6 ? 1 : 4;
    if (weights == 0)
        return;
    const int share = g_race.randomCount * 4 / weights;
    int left = g_race.randomCount - share * weights / 4;
    for (int c = 1; c <= 7; ++c) {
        if (!g_race.picked[c])
            continue;
        if (c != 6) {
            quota[c] = share;
        } else if (share / 4 != 0) {
            quota[c] = share / 4;
        } else if (left > 0) {
            quota[c] = 1;
            --left;
        }
    }
    uint32_t seed = g_race.seed + 0x2a;
    while (left > 0) {
        for (int c = 1; c <= 7 && left > 0; ++c) {
            seed = Race_NextRandom(seed);
            if ((seed & 3) == 0) {
                ++quota[c];
                --left;
            }
        }
    }
}

// Part of 0x004724c0: `count` of `from` at random to the end of the race's
// list. (The original reads past the end when the chapter has fewer.)
static void DrawRaceLevels(std::vector<RaceLevel> from, int count, uint32_t* seed)
{
    const int size = (int)from.size();
    for (int i = 1; i <= count && i <= size; ++i) {
        if (i < size) {
            *seed = Race_NextRandom(*seed);
            std::swap(from[i - 1], from[i + (int)(*seed % (uint32_t)(size - i))]);
        }
        g_race.levels.push_back(from[i - 1]);
    }
}

// 0x004724c0
void SMBChapter::LoadRaceMix()
{
    const bool random = (g_race.flags & RACE_RANDOM) != 0;
    int quota[8];
    RaceQuotas(quota);
    uint32_t seed = g_race.seed;
    std::vector<ChapterLevel> levels, altLevels;
    std::vector<AudioCue*> music(10), altMusic(10);
    g_race.levels.clear();
    for (int c = 1; c <= 7; ++c) {
        if (random ? g_race.picked[c] == 0 : c == 7)
            continue;
        // The chapter is read as when it is entered; its levels go behind
        // the ones before and its music is kept.
        std::vector<RaceLevel> soFar;
        soFar.swap(g_race.levels);
        Load(c);
        g_race.levels.swap(soFar);
        std::vector<RaceLevel> light, dark;
        AddRaceLevels(light, (int)levels.size(), (int)m_levels.size(), 0, c);
        AddRaceLevels(dark, (int)altLevels.size(), (int)m_altLevels.size(), 1, c);
        levels.insert(levels.end(), m_levels.begin(), m_levels.end());
        altLevels.insert(altLevels.end(), m_altLevels.begin(), m_altLevels.end());
        std::swap(music[c], m_music[c]);
        std::swap(altMusic[c], m_altMusic[c]);
        const bool both = g_race.worlds == RACE_BOTH;
        if (!random) {
            light.resize(g_race.worlds != RACE_DARK ? light.size() : 0);
            dark.resize(g_race.worlds != RACE_LIGHT ? dark.size() : 0);
            g_race.levels.insert(g_race.levels.end(), light.begin(), light.end());
            g_race.levels.insert(g_race.levels.end(), dark.begin(), dark.end());
        } else {
            if (g_race.worlds != RACE_DARK)
                DrawRaceLevels(light, both ? quota[c] - quota[c] / 2 : quota[c], &seed);
            if (g_race.worlds != RACE_LIGHT)
                DrawRaceLevels(dark, both ? quota[c] / 2 : quota[c], &seed);
        }
    }
    if (g_race.flags & (RACE_SHUFFLE | RACE_RANDOM))
        Race_Shuffle(g_race.levels, g_race.seed);

    m_levels.swap(levels);
    m_altLevels.swap(altLevels);
    m_warps.clear();
    m_boss = BossLevel();
    m_normCount = (int)m_levels.size();
    m_altCount = (int)m_altLevels.size();
    m_warpCount = 0;
    m_total = m_normCount + m_altCount;
    m_overrideChar = -1;
    g_race.tracks.clear();
    for (int c = 0; c < 10; ++c) {
        std::swap(music[c], m_music[c]);
        std::swap(altMusic[c], m_altMusic[c]);
        if (m_music[c] && g_race.worlds != RACE_DARK)
            g_race.tracks.push_back(m_music[c]);
        if (m_altMusic[c] && g_race.worlds != RACE_LIGHT)
            g_race.tracks.push_back(m_altMusic[c]);
    }
    if (random) {
        // The tracks change places with near ones.
        const int count = (int)g_race.tracks.size();
        uint32_t value = g_race.seed;
        for (int i = 0; i < count; ++i) {
            value = Race_NextRandom(value);
            int other = i + (int)(value % 5) - 2;
            other = other < 0 ? 0 : other >= count ? count - 1 : other;
            std::swap(g_race.tracks[i], g_race.tracks[other]);
        }
    }
    m_chapter = RACE_ALL_CHAPTERS;
    g_chapterData->Load(RACE_ALL_CHAPTERS);
}

// 0x0048b5e0
int SMBChapter::LevelChapter() const
{
    const RaceLevel* level = Race_CurrentLevel();
    return level ? level->chapter : m_chapter;
}

// 0x00470970
const ChapterLevel* SMBChapter::Level(int index, int side, int raw) const
{
    if (index == -1) {
        // The level being played.
        index = g_levelIndex - 1;
        if (index == -1)
            index = 0;
    }
    if (IsSuperMeatWorld(m_chapter) && raw == 0 && g_portalChapter) {
        // Super Meat World's come from the site.
        PortalLevel* level = g_portalChapter->Level(index);
        return level ? &level->level : nullptr;
    }
    if (side == 0xb)
        side = m_side;
    const std::vector<ChapterLevel>* levels = &m_levels;
    if (side == 1) {
        levels = &m_altLevels;
    } else if (side >= 2 && side <= 9) {
        const WarpZone* warp = Warp(side - 2);
        if (!warp)
            return nullptr;
        levels = &warp->levels;
    }
    if (index < 0 || index >= (int)levels->size())
        return nullptr;
    return &(*levels)[index];
}

// 0x0046fba0
const WarpZone* SMBChapter::Warp(int index) const
{
    if (index < 0 || index >= (int)m_warps.size())
        return nullptr;
    return &m_warps[index];
}

// 0x00470bb0
int SMBChapter::NumLevelsOnSide() const
{
    if (m_side == 1)
        return m_altCount;
    if (m_side >= 2 && m_side <= 9) {
        const WarpZone* warp = Warp(m_side - 2);   // 0x0046fba0
        return warp ? (int)warp->levels.size() : 0;
    }
    return m_normCount;
}

// 0x00470ee0. TODO: the short at +0x18 set makes every level have a next
// one.
bool SMBChapter::HasNextLevel() const
{
    if (m_replayLevel == 1)
        return true;
    int next = g_chapterData->CurrentLevel() + 1;
    if (NumLevelsOnSide() <= next)
        return false;
    if (m_side == 0)
        return true;
    const LevelRecord* light = g_chapterData->Record(next, 0);   // 0x00479040
    const ChapterLevel* level = Level(next, 0);
    return level && light->time <= level->par && level->par != light->time;
}

// 0x004703e0
int SMBChapter::CharacterForLevel(int* character) const
{
    int chapter = LevelChapter();
    int side = m_side;
    if (IsSuperMeatWorld(chapter)) {
        *character = 0;
        return 0;
    }
    if (chapter == 7 || chapter == 6) {
        if (side != 0 && side != 1)
            return 0;
    } else {
        if (side == 0 || side == 1) {
            if (m_overrideChar == -1) {
                *character = 0;
                return 1;
            }
            *character = m_overrideChar;
            return 0;
        }
        return 0;
    }
    if (chapter == 7) {
        *character = 6;
        return 0;
    }
    *character = 0;   // chapter 6
    return 0;
}

// 0x00476f50
void SMBChapter::SetSide(int side)
{
    m_side = side;
    g_chapterData->m_side = side;   // 0x0047b920
}

// 0x00476e50: any key or the pad's A button skips the intro.
static int IntroSkipPressed(void*)
{
    if (g_keyboard && g_keyboard->m_anyDown == 1)
        return 1;
    return PlayerPad()->m_anyPressed == 1 ? 1 : 0;
}

void SMBChapter::LoadIntroAhead()
{
    FlashLibrary_LoadAhead(m_introPath.c_str());
}

// 0x00475a70
void SMBChapter::PlayIntro(CutSceneDone onFinished)
{
    delete m_introLibrary;   // 0x004ff110
    m_introLibrary = nullptr;
    delete m_introClip;
    m_introClip = nullptr;
    m_introLibrary = FlashLibrary_Open(m_introPath.c_str());
    m_introClip = m_introLibrary->CreateInstance(0);
    CutSceneDesc desc;
    desc.clip = m_introClip;
    desc.onFinished = onFinished;
    desc.arg = this;
    desc.skipPressed = IntroSkipPressed;
    desc.loadingText = 1;
    desc.showLayers = 0;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);
}

// 0x00475ba0
void SMBChapter::PlayIntroOut(CutSceneDone onFinished)
{
    if (!m_introLibrary)
        m_introLibrary = new FlashLibrary(m_introPath.c_str());
    m_introClip = m_introLibrary->CreateInstance(1);
    CutSceneDesc desc;
    desc.clip = m_introClip;
    desc.onFinished = onFinished;
    desc.arg = this;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
}

// 0x00470730
void SMBChapter::StopIntro()
{
    delete m_introClip;
    m_introClip = nullptr;
    if (g_audio)
        g_audio->StopSounds(0);   // 0x004fb090: the intro's sounds
}

// 0x00470760
void SMBChapter::UnloadIntro()
{
    delete m_introClip;
    m_introClip = nullptr;
    delete m_introLibrary;
    m_introLibrary = nullptr;
}

// 0x00475ca0
void SMBChapter::PlayMenuMusic()
{
    if (!m_menuNormalMusic)
        return;
    bool light = m_side == 0 || m_side == 10;
    m_menuNormalMusic->Play(1, light ? g_musicVolume : 0, 0, &m_menuNormal);
    if (m_menuRetroMusic)
        m_menuRetroMusic->Play(1, light ? 0 : g_musicVolume, 0, &m_menuRetro);
}

// 0x00476c70
void SMBChapter::RefreshMenuMusicVolume()
{
    if (!m_menuNormalMusic)
        return;
    bool light = m_side == 0 || m_side == 10;
    m_menuNormal.SetVolume(light ? g_musicVolume : 0);
    m_menuRetro.SetVolume(light ? 0 : g_musicVolume);
}

// 0x004704d0: the new world's loop (source 1) comes up from silence to
// the music volume while the old one's (source 2) goes down.
void SMBChapter::CrossfadeMenuMusic()
{
    AudioEffectFadeDesc desc;
    desc.flags = 1;
    if (m_side == 0) {
        desc.source1 = &m_menuNormal;
        desc.source2 = &m_menuRetro;
    } else {
        desc.source1 = &m_menuRetro;
        desc.source2 = &m_menuNormal;
    }
    desc.volume1 = g_musicVolume;
    desc.volume2 = 0;
    desc.duration = 1.0f;
    if (g_audio)
        g_audio->AddEffect(AudioEffectFade::Create(desc));   // 0x00517520, 0x004fbad0
}

// The race's part of 0x00475d30: a chapter's own for its world, and in a mix
// the next of its tracks every five levels.
void SMBChapter::PlayRaceMusic()
{
    const int index = Race_MusicLevel();
    if (index < 0 || index >= (int)g_race.levels.size())
        return;
    const RaceLevel* level = &g_race.levels[index];
    AudioCue* cue = nullptr;
    if (m_chapter != RACE_ALL_CHAPTERS)
        cue = level->side == 1 ? m_altMusic[level->chapter] : m_music[level->chapter];
    else if (!g_race.tracks.empty())
        cue = g_race.tracks[(index / 5) % (int)g_race.tracks.size()];
    if (!cue || (cue == g_race.track && m_levelMusic.IsPlaying()))
        return;
    m_levelMusic.Stop();
    g_race.track = cue;
    cue->Play(1, g_musicVolume, 0, &m_levelMusic);
}

// 0x00475d30
void SMBChapter::PlayLevelMusic()
{
    if (SMB_PLAYER == 1)
        return;   // the first player's game plays it for both
    // TODO: the original also checks the short at +0x300.
    if (g_menu && g_menu->m_unk1038 == 1)   // 0x004c25b0: a replay from the replays popup
        return;
    if (Race_Active()) {
        PlayRaceMusic();
        return;
    }
    if (m_side == 0 || m_side == 1) {
        AudioCue* const* cues = m_side == 0 ? m_music : m_altMusic;
        if (m_chapter >= 0 && m_chapter < 10 && cues[m_chapter] && !m_levelMusic.IsPlaying())
            cues[m_chapter]->Play(1, g_musicVolume, 0, &m_levelMusic);
    } else if (m_side == 10) {
        if (m_bossMusic && !m_bossMusicPlaying.IsPlaying())
            m_bossMusic->Play(1, g_musicVolume, 0, &m_bossMusicPlaying);
    } else {
        if (m_warpMusic && !m_warpMusicPlaying.IsPlaying())
            m_warpMusic->Play(1, g_musicVolume, 0, &m_warpMusicPlaying);
    }
}

// 0x004747c0: the music of the downloaded chapter, by its number.
void SMBChapter::SetPortalMusic(int index)
{
    static const char* const kMusic[14] = {   // PTR_006f69b0
        "smbforest5", "smbforestalt", "ch2track", "ch2trackalt", "factory", "altfactory", "hell",
        "hardhell", "ch5", "ch5hard", "ch6", "bgirl", "ch2retro", "retrohell",
    };
    index = index < 0 ? 0 : index > 13 ? 13 : index;
    m_levelMusic.Stop();
    delete m_music[9];
    std::string path = std::string("audio/") + kMusic[index] + ".wav";
    AudioCueDesc desc;
    desc.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    desc.path = path.c_str();
    m_music[9] = AudioCue::Create(desc);
}

// 0x004771b0
void SMBChapter::StopLevelMusic()
{
    if (m_keepMusic == 1)
        return;
    if (m_side == 0 || m_side == 1)
        m_levelMusic.Stop();
    else if (m_side == 10)
        m_bossMusicPlaying.Stop();
    else if (m_warpMusic)
        m_warpMusicPlaying.Stop();
}

// The cues' part of 0x00477290 and 0x004768a0.
void SMBChapter::FreeMusicCues()
{
    for (int i = 0; i < 10; ++i) {
        delete m_music[i];   // 0x004fa200
        m_music[i] = nullptr;
        delete m_altMusic[i];
        m_altMusic[i] = nullptr;
    }
    delete m_warpMusic;
    m_warpMusic = nullptr;
    delete m_menuNormalMusic;
    m_menuNormalMusic = nullptr;
    delete m_menuRetroMusic;
    m_menuRetroMusic = nullptr;
    delete m_bossMusic;
    m_bossMusic = nullptr;
}

// 0x00477180
void SMBChapter::StopMusic()
{
    if (m_keepMusic != 0)
        return;
    m_menuNormal.Stop();
    m_menuRetro.Stop();
}

// The cues from the chapter block's "music", "altmusic", "warpmusic",
// "menunormalmusic", "menuretromusic" (not in Super Meat World) and
// "bossmusic" (part of 0x004710c0 and 0x004768a0).
void SMBChapter::CreateMusicCues(int chapter, const PropertiesValue* music, const PropertiesValue* altMusic,
                                 const PropertiesValue* warpMusic, const PropertiesValue* menuNormal,
                                 const PropertiesValue* menuRetro, const PropertiesValue* bossMusic)
{
    m_music[chapter] = CreateMusic(music);   // 0x00474ba0
    m_warpMusic = CreateMusic(warpMusic);
    m_menuNormalMusic = CreateMusic(menuNormal);
    if (chapter != 9)
        m_menuRetroMusic = CreateMusic(menuRetro);
    m_bossMusic = CreateMusic(bossMusic);
    m_altMusic[chapter] = CreateMusic(altMusic);
}

// 0x004768a0: the soundtrack changed: the music stops and the chapter's
// cues are made again.
void SMBChapter::ReloadMusic()
{
    m_levelMusic.Stop();   // 0x004fca30
    m_warpMusicPlaying.Stop();
    m_bossMusicPlaying.Stop();
    m_menuRetro.Stop();
    m_menuNormal.Stop();
    Platform::Thread_Sleep(10);   // Sleep(10)
    FreeMusicCues();
    PropertiesFile file;
    if (ReadChapterFile(m_chapter, &file)) {
        const PropertiesBlock* header = nullptr;
        file.FindBlock(&header, "chapter");
        if (header) {
            CreateMusicCues(m_chapter, PropertiesFile::FindValue(header, "music"),
                            PropertiesFile::FindValue(header, "altmusic"),
                            PropertiesFile::FindValue(header, "warpmusic"),
                            PropertiesFile::FindValue(header, "menunormalmusic"),
                            PropertiesFile::FindValue(header, "menuretromusic"),
                            PropertiesFile::FindValue(header, "bossmusic"));
        }
    }
    PlayLevelMusic();   // 0x00475d30
}

// 0x004703e0: only on the light and dark worlds of a chapter, and not
// in a level with a character of its own.
bool SMBChapter::CanSwitchCharacter(int* forced) const
{
    int chapter = LevelChapter();
    int side = m_side;
    if (IsSuperMeatWorld(chapter)) {
        *forced = 0;
        return false;
    }
    if (chapter != 7 && chapter != 6) {
        if (side == 0 || side == 1) {
            if (m_overrideChar == -1) {
                *forced = 0;
                return true;
            }
            *forced = m_overrideChar;
            return false;
        }
        return false;   // the warp zones
    }
    // Chapters 6 and 7: never, and chapter 7 wants character 6.
    if (side != 0 && side != 1)
        return false;
    if (chapter == 7) {
        *forced = 6;
        return false;
    }
    *forced = 0;
    return false;
}

// ---------------------------------------------------------------------------
// The bosses

// 0x00476e20: any key or the pad's A button skips.
int BossCutSceneSkipPressed(void*)
{
    if (g_keyboard && g_keyboard->m_anyDown == 1)
        return 1;
    return PlayerPad()->m_anyPressed == 1 ? 1 : 0;
}

// 0x00475660(.., 1)
void SMBChapter::LoadBossIntro()
{
    if (m_bossIntro.empty())
        return;
    m_bossIntroLibrary = new FlashLibrary(m_bossIntro.c_str());   // 0x004fd200
    m_bossIntroClip = m_bossIntroLibrary->CreateInstance(0);      // 0x00501760
}

// 0x00477200 (its thread runs 0x00471020)
void SMBChapter::PreloadBossIntro()
{
    if (m_chapter >= 7)
        return;
    DropBossIntro();
    m_bossIntroThread = Platform::Thread_ForLoading([this] { LoadBossIntro(); });
}

void SMBChapter::WaitBossIntro()
{
    if (m_bossIntroThread.joinable())
        m_bossIntroThread.join();
}

// 0x00475660
void SMBChapter::PlayBossIntro(CutSceneDone onFinished)
{
    WaitBossIntro();
    if (!m_bossIntroClip)
        LoadBossIntro();
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_bossIntroClip;
    desc.onFinished = onFinished;
    desc.arg = this;
    desc.skipPressed = BossCutSceneSkipPressed;
    desc.loadingText = 1;
    desc.showLayers = 1;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    StopMusic();                     // the menu loops, unless +0x2fc
    m_darkBoss = m_side != 0;
    m_side = 10;
    Boss_Create(-1);                 // 0x004f1600
    g_game->SetCharacter(0);         // 0x004665c0: always Meat Boy
    g_game->LoadPlayer(1);           // 0x00467db0
    Loader_WaitAll();   // 0x00511180
    g_engine->StopLoadingThread();   // 0x004f8470
    PlayLevelMusic();                // 0x00475d30
}

// 0x00470630
void SMBChapter::DropBossIntro()
{
    WaitBossIntro();
    delete m_bossIntroClip;
    m_bossIntroClip = nullptr;
    delete m_bossIntroLibrary;   // 0x004ff110
    m_bossIntroLibrary = nullptr;
}

// 0x00471040
void SMBChapter::StartBossLevel()
{
    if (m_boss.valid != 1)
        return;
    const char* file = m_darkBoss != 0 ? m_boss.altFile : m_boss.file;
    m_side = 10;
    Boss_Create(-1);             // 0x004f1600
    g_game->LoadSMBLevel(file);  // 0x004aab80
}

// 0x00475840(.., 1)
void SMBChapter::LoadBossOutro()
{
    delete m_bossOutroClip;
    m_bossOutroClip = nullptr;
    delete m_bossOutroLibrary;
    m_bossOutroLibrary = nullptr;
    if (m_bossOutro.empty())
        return;
    m_bossOutroLibrary = new FlashLibrary(m_bossOutro.c_str());
    m_bossOutroClip = m_bossOutroLibrary->CreateInstance(0);
}

// 0x00475840(.., 0)
void SMBChapter::PlayBossOutro(CutSceneDone onFinished)
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_bossOutroClip;
    desc.onFinished = onFinished;
    desc.arg = this;
    desc.skipPressed = BossCutSceneSkipPressed;
    desc.loadingText = 1;
    desc.showLayers = 0;
    desc.clearScreen = 1;
    StopLevelMusic();   // inlined 0x004771b0
    m_side = 10;
    g_game->m_levelStarting = 1;     // 0x00466960(1)
    g_game->SetLevel(nullptr);       // 0x00469070
    g_cutSceneManager->Play(desc);   // 0x00463f40
    g_menu->LoadLevelMenu(m_chapter);   // 0x004c2be0
    g_menu->LoadChapterEnd();           // 0x004c26e0
    if (m_chapter == 6) {
        // Dr. Fetus's end leaves Bandage Girl to play the way out.
        g_game->SetCharacter(0x1a);
        g_game->LoadPlayer(1);
    }
    Loader_WaitAll();   // 0x00511180
    g_engine->StopLoadingThread();   // 0x004f8470
}

// 0x004706a0
void SMBChapter::FinishBossOutro(int dropBoss)
{
    delete m_bossOutroClip;
    m_bossOutroClip = nullptr;
    delete m_bossOutroLibrary;
    m_bossOutroLibrary = nullptr;
    if (dropBoss == 1)
        Boss_Delete();           // 0x004f19c0
    g_game->HideGameLayers();    // 0x00467ed0
}

// ---------------------------------------------------------------------------
// The warp zones

// 0x00476ec0 / 0x00476f00: any key or the pad's A button skips.
static int WarpSkipPressed(void*)
{
    if (g_keyboard && g_keyboard->m_anyDown == 1)
        return 1;
    return PlayerPad()->m_anyPressed == 1 ? 1 : 0;
}

static void OnWarpCovered(void* arg, int, int)   // 0x00476e90
{
    static_cast<SMBChapter*>(arg)->StartWarpIntro();
}

static void OnWarpIntroDone(void* arg, int, int)   // 0x00476e80
{
    static_cast<SMBChapter*>(arg)->BeginWarp();
}

static void OnWarpLivesDone(void*, int, int)   // 0x00476eb0
{
    g_game->m_levelStarting = 0;   // 0x00466960(0)
}

static void OnWarpLeft(void* arg, int, int)   // 0x00476ea0 / 0x00476ef0
{
    static_cast<SMBChapter*>(arg)->LeaveWarp();
}

// 0x00475350
void SMBChapter::LoadWarpTransitions()
{
    if (!m_warpTransLibrary && !m_warpTrans.empty())
        m_warpTransLibrary = new FlashLibrary(m_warpTrans.c_str());   // 0x004fd200
}

// 0x00470010
void SMBChapter::StartWarpFromMenu(int index)
{
    m_warpFromMenu = 1;
    ActivateWarp(Warp(index), 0);
}

// 0x0046fc70. Nothing happens in a race. TODO: the
// static zone at DAT_00680228 (no intro) is never entered here; 0x004cb2d0(1).
void SMBChapter::ActivateWarp(WarpZone* warp, int glitch)
{
    if (Race_Active())
        return;
    Log_Printf(g_engineLog, "Activating Warp Zone");
    Log::Indent(g_engineLog);
    // 0x0047af40: no warp zone bandages yet.
    g_chapterData->m_warpBandageCount = 0;
    g_chapterData->m_warpBandages[0] = -1;
    g_chapterData->m_warpBandages[1] = -1;
    if (!warp) {
        if (glitch != 0) {
            warp = Warp(4);
        } else if (const ChapterLevel* level = Level(-1, 0xb)) {   // 0x00470a90(0xb), 0x004606c0
            if (level->warpId != -1)
                warp = Warp(level->warpId - 1);
        }
    }
    m_warp = warp;
    if (m_warp) {
        bool glitchZone = m_warp->index == 4;
        m_warp->livesClip = nullptr;
        m_warp->livesLibrary = nullptr;
        if (m_warpFromMenu == 0) {
            // The level counts its warp zone as found (the glitch level
            // marks the chapter instead, 0x0047b9b0), with the time so far
            // for the glitch level and none for a warp.
            LevelResult result;
            if (glitchZone) {
                g_chapterData->Chapter(g_chapterData->m_currentChapter).flags |= 1;
                result.time = g_hud->m_time;
            } else {
                g_levelPickups |= LEVEL_FLAG8;
            }
            result.flags = g_levelPickups & (LEVEL_BANDAGE | LEVEL_FLAG8);
            result.character = g_game->m_character;
            g_chapterData->RecordLevel(&result);   // 0x0047b340
        }
        // The warp transition: by the zone (the glitch level 4/5, the
        // character zone 2/3, others 0/1) and, while playing, the player's
        // look.
        int retro = (g_game->m_player && g_game->m_player->Type() != 0) ? 1 : 0;   // 0x0046b3a0(1) +0x9f4
        int transition = 0;
        if (g_game->m_state == GAMESTATE_GAME) {
            if (glitchZone)
                transition = retro ? 5 : 4;
            else if (m_warp->index == 1)
                transition = retro ? 3 : 2;
            else
                transition = retro ? 1 : 0;
        } else if (glitchZone) {
            transition = 4;
        } else if (m_warp->index == 1) {
            transition = 2;
        }
        delete m_warpTransClip;
        m_warpTransClip = m_warpTransLibrary ? m_warpTransLibrary->CreateInstance(transition) : nullptr;   // 0x00501760
        CutSceneDesc desc;   // 0x00460390
        desc.width = 640.0f;
        desc.height = 480.0f;
        desc.fullSize = 1;
        desc.clip = m_warpTransClip;
        desc.onFinished = OnWarpCovered;
        desc.arg = this;
        desc.loadingText = 1;
        desc.clearScreen = 0;
        g_cutSceneManager->Play(desc);   // 0x00463f40
        // The zone's intro, loaded while the transition plays.
        std::string path = PlatformPath((std::string("/LevelPalettes/") + m_warp->intro).c_str());   // 0x00453d80
        delete m_warp->introLibrary;
        m_warp->introLibrary = new FlashLibrary(path.c_str());   // 0x004fd200
        Loader_WaitAll();   // 0x00511180
        g_engine->StopLoadingThread();   // 0x004f8470
    }
    if (m_warp && m_warp->index != 4)
        Achievements_Unlock(ACH_WARP_1);   // 0x00456c70
    g_game->m_levelStarting = 1;   // 0x00466960(1)
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "End Activating Warp Zone");
}

// 0x00475fb0. TODO: rich presence (0x00456f40, 5).
void SMBChapter::StartWarpIntro()
{
    Log_Printf(g_engineLog, "Starting Warp Intro");
    Log::Indent(g_engineLog);
    delete m_warpTransClip;
    m_warpTransClip = nullptr;
    if (m_warp) {
        delete m_warp->introClip;
        m_warp->introClip = m_warp->introLibrary ? m_warp->introLibrary->CreateInstance(0) : nullptr;
        CutSceneDesc desc;
        desc.width = 640.0f;
        desc.height = 480.0f;
        desc.fullSize = 1;
        desc.clip = m_warp->introClip;
        desc.onFinished = OnWarpIntroDone;
        desc.arg = this;
        desc.skipPressed = WarpSkipPressed;
        desc.loadingText = 1;
        g_cutSceneManager->Play(desc);
        StopLevelMusic();   // 0x004771b0
        m_side = m_warp->index + 2;
        g_chapterData->m_side = m_side;   // 0x0047b920
        g_game->PreloadPalette(1, 0);   // 0x00476440: the zone's first level
        Loader_WaitAll();   // 0x00511180
        g_engine->StopLoadingThread();   // 0x004f8470
    }
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Starting Warp Intro");
}

// 0x004753e0. TODO: 0x004ccc60 (the menu's selected pad).
void SMBChapter::BeginWarp()
{
    m_returnLevel = m_warpFromMenu != 1 ? g_levelIndex - 1 : g_levelIndex;
    m_returnSide = m_side;
    if (!m_warp)
        return;
    if (m_warp->character != 0)
        g_game->SetCharacter(m_warp->character - 1);   // 0x004665c0
    delete m_warp->introClip;
    m_warp->introClip = nullptr;
    delete m_warp->introLibrary;   // 0x004ff110
    m_warp->introLibrary = nullptr;
    StopLevelMusic();   // inlined 0x004771b0
    m_side = m_warp->index + 2;
    g_chapterData->m_side = m_side;   // 0x0047b920
    PlayLevelMusic();   // 0x00475d30
    // 0x00476bf0: from the zone's first level.
    g_levelIndex = 0;
    g_chapterData->SetCurrentLevel(0);   // 0x0047b8d0
    m_currentLevel = g_levelIndex;
    g_game->SetLevel(nullptr);   // 0x00469070
    g_game->ChangeState(GAMESTATE_GAME);   // 0x0046a5d0
    g_game->m_levelStarting = 0;   // 0x00466960(0)
    if (m_side != 3)
        ShowWarpLives(0);   // 0x00477060
}

// 0x00477060
void SMBChapter::ShowWarpLives(int deaths)
{
    if (!m_warp)
        return;
    delete m_warp->livesClip;
    m_warp->livesClip = nullptr;
    SMBPalette* palette = SMBPalette_Current();   // DAT_0070a22c
    m_warp->livesLibrary = palette ? palette->TransitionLibrary() : nullptr;
    if (!m_warp->livesLibrary)
        return;
    char name[32];
    snprintf(name, sizeof(name), "life%i-%i", g_levelIndex, 3 - deaths);
    m_warp->livesClip = m_warp->livesLibrary->FindMovieClip(name);   // 0x00501800
    if (!m_warp->livesClip)
        return;
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_warp->livesClip;
    desc.onFinished = OnWarpLivesDone;
    desc.arg = this;
    g_cutSceneManager->Play(desc);
    g_game->m_levelStarting = 1;   // 0x00466960(1)
}

// 0x00476f70
void SMBChapter::WarpGameOver()
{
    if (!m_warp)
        return;
    delete m_warp->livesClip;
    m_warp->livesClip = nullptr;
    if (!m_warp->livesLibrary) {
        SMBPalette* palette = SMBPalette_Current();
        m_warp->livesLibrary = palette ? palette->TransitionLibrary() : nullptr;
    }
    m_warp->livesClip = m_warp->livesLibrary ? m_warp->livesLibrary->FindMovieClip("gameover") : nullptr;
    g_game->m_levelStarting = 1;
    if (!m_warp->livesClip) {
        LeaveWarp();
        return;
    }
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_warp->livesClip;
    desc.onFinished = OnWarpLeft;
    desc.arg = this;
    desc.skipPressed = WarpSkipPressed;
    desc.skipArg = nullptr;
    desc.loadingText = 1;
    desc.showLayers = 1;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);
    g_menu->LoadLevelMenu(m_chapter);   // 0x004c2be0
    Loader_WaitAll();   // 0x00511180
    g_engine->StopLoadingThread();   // 0x004f8470
}

// 0x00476100
void SMBChapter::FinishWarp()
{
    if (!m_warp)
        return;
    delete m_warp->livesClip;
    m_warp->livesClip = nullptr;
    if (!m_warp->livesLibrary) {
        SMBPalette* palette = SMBPalette_Current();
        m_warp->livesLibrary = palette ? palette->TransitionLibrary() : nullptr;
    }
    // One of the outros at random ("outro1" .. "outro20"), else "outro".
    for (int tries = 0; !m_warp->livesClip && m_warp->livesLibrary; ) {
        char name[32];
        snprintf(name, sizeof(name), "outro%i", RandomInt(1, 20));   // 0x00452f00
        m_warp->livesClip = m_warp->livesLibrary->FindMovieClip(name);
        if (++tries == 20) {
            m_warp->livesClip = m_warp->livesLibrary->FindMovieClip("outro");
            break;
        }
    }
    StopLevelMusic();   // inlined 0x004771b0
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_warp->livesClip;
    desc.onFinished = OnWarpLeft;
    desc.arg = this;
    desc.skipPressed = WarpSkipPressed;
    desc.skipArg = nullptr;
    desc.loadingText = 1;
    desc.showLayers = 1;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);
    if (m_warp->index == 1) {
        // The character zone's character, the first time.
        struct Unlock { int character, flag; UnlockMessage message; int achievement; };
        static const Unlock kUnlocks[5] = {
            { 0x0c, 0x0b, UNLOCK_COMMANDERVIDEO, ACH_CHAR_CV },
            { 0x11, 0x10, UNLOCK_FLYWRENCH, ACH_CHAR_FLY },
            { 0x13, 0x12, UNLOCK_JILL, ACH_CHAR_JILL },
            { 0x17, 0x16, UNLOCK_THEKID, ACH_CHAR_KID },
            { 0x19, 0x18, UNLOCK_OGMO, ACH_CHAR_OGMO },
        };
        for (const Unlock& unlock : kUnlocks) {
            if (m_warp->character != unlock.character)
                continue;
            if (!g_chapterData->IsFlagSet(unlock.flag)) {   // 0x004798d0
                g_chapterData->m_flags |= 1u << unlock.flag;   // 0x0047b990
                g_hud->QueueUnlock(unlock.message);   // 0x00460900
                Achievements_Unlock(unlock.achievement);   // 0x00456c70
                g_chapterData->Save(1);   // 0x0047b250
            }
            break;
        }
    }
    g_menu->LoadLevelMenu(m_chapter);   // 0x004c2be0
    Loader_WaitAll();   // 0x00511180
    g_engine->StopLoadingThread();   // 0x004f8470
}

// 0x004707f0
void SMBChapter::LeaveWarp()
{
    StopLevelMusic();   // inlined 0x004771b0
    if (m_warp) {
        delete m_warp->livesClip;
        m_warp->livesClip = nullptr;
    }
    m_side = m_returnSide;
    g_chapterData->m_side = m_side;   // 0x0047b920
    m_currentLevel = m_returnLevel;
    g_levelIndex = m_returnLevel;
    g_menu->SelectLevel(m_returnLevel, 1);   // 0x004cace0
    g_game->ChangeState(GAMESTATE_CHAPTERMAP);   // 0x0046a5d0(9)
    m_warpFromMenu = 0;
    g_game->m_levelStarting = 0;   // 0x00466960(0)
}

} // namespace SMB_1
