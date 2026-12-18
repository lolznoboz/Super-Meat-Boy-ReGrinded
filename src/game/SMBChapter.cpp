// SuperMeatBoy\Src\SMBChapter.cpp
#include "SMBChapter.h"
#include "CutSceneManager.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/AudioEffects.h"
#include "engine/Engine.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/PropertiesFile.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <chrono>
#include <thread>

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

// 0x004710c0
void SMBChapter::Load(int chapter)
{
    // TODO: DAT_0070a2e8 = 0 and DAT_006f690c = 0x1e; the demo's chapter 8
    // (0x004724c0) and the online chapter's level list (0x00476660).
    const char* path = chapter >= 1 && chapter <= 9 ? kChapterFiles[chapter] : nullptr;
    if (!path)
        return;

    PropertiesFile file;
    file.Load(path, 0);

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
        m_overrideChar = overrideChar ? atoi(overrideChar->value) - 1 : -1;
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

    // TODO: the play order list (+0x1d0), shuffled with DAT_0070acc0 & 1
    // and filtered by DAT_0070acbc, for the speed run modes.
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
        warp.unk28 = warp.unk2c = 0;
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

    // TODO: the online chapter's level list (0x00474950, DAT_0070aca8).
    m_chapter = chapter;
    g_chapterData->Load(chapter);
}

// 0x00470970
const ChapterLevel* SMBChapter::Level(int index, int side, int raw) const
{
    // TODO: the online chapter (9) takes its levels from DAT_0070a3fc
    // unless `raw`.
    (void)raw;
    if (index == -1) {
        // The level being played.
        index = g_levelIndex - 1;
        if (index == -1)
            index = 0;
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
    int chapter = m_chapter;
    int side = m_side;
    if (chapter == 9) {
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
    // TODO: the first pad (0x00505010(0)) button state.
    return g_keyboard && g_keyboard->m_anyDown == 1 ? 1 : 0;
}

// 0x00475a70
void SMBChapter::PlayIntro(CutSceneDone onFinished)
{
    delete m_introLibrary;   // 0x004ff110
    m_introLibrary = nullptr;
    delete m_introClip;
    m_introClip = nullptr;
    m_introLibrary = new FlashLibrary(m_introPath.c_str());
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

// 0x00475d30 (outside the race mode)
void SMBChapter::PlayLevelMusic()
{
    // TODO: the original also checks the short at +0x300.
    if (g_menu && g_menu->m_unk1038 == 1)   // 0x004c25b0: a replay from the replays popup
        return;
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
    std::this_thread::sleep_for(std::chrono::milliseconds(10));   // Sleep(10)
    FreeMusicCues();
    const char* path = m_chapter >= 1 && m_chapter <= 9 ? kChapterFiles[m_chapter] : nullptr;   // DAT_006f6980
    if (path) {
        PropertiesFile file;   // 0x00511620
        file.Load(path, 0);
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
// in a level with a character of its own. TODO: the race mode
// (DAT_0070aca8) takes the chapter and side of its current level
// (+0x1e0, 0x10 bytes each, indexed by +0x04).
bool SMBChapter::CanSwitchCharacter(int* forced) const
{
    int chapter = m_chapter;
    int side = m_side;
    if (chapter == 9) {   // Super Meat World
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

} // namespace SMB_1
