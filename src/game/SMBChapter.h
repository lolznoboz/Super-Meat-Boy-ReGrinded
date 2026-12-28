// SMBChapter (SuperMeatBoy\Src\SMBChapter.cpp): the chapter being played,
// read from Levels/<name>.chapter. It is embedded in the game object at
// +0x50 (so g_game + 0x23c is its chapter number).
//
// A .chapter file is a PropertiesFile: a "chapter" block (music, intro,
// boss files), then "normlevel" (light world), "altlevel" (dark world),
// "bosslevel", "warp" and "warp%ilevel" blocks.
#pragma once

#include "engine/Audio.h"
#include "engine/PropertiesFile.h"
#include "platform/PlatformThread.h"

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;

// A level of the chapter (0x50 bytes).
struct ChapterLevel
{
    char  file[0x20] = {};   // +0x00 "1-1" (Levels/<file>.smbl)
    char  name[0x20] = {};   // +0x20 "Hello World"
    float par = 0.0f;        // +0x40 seconds for the A+ grade
    int   warpId = -1;       // +0x44 the warp zone found in it, from 1
    int   id = -1;           // +0x48 index of its LevelRecord in the save
    int   unk4c = 0;
};

// A warp zone (0x8c bytes).
struct WarpZone
{
    char intro[0x20] = {};          // +0x00
    int  index = 0;                 // +0x20 "id" - 1
    int  character = 0;             // +0x24 "char": the retro character it unlocks
    FlashLibrary*         introLibrary = nullptr;   // +0x28 "<art>/LevelPalettes/<intro>"
    FlashLibraryInstance* introClip = nullptr;      // +0x2c its first clip, played on the way in
    FlashLibrary*         livesLibrary = nullptr;   // +0x30 the palette's transition library
    FlashLibraryInstance* livesClip = nullptr;      // +0x34 lives left / game over / outro
    char name[0x20] = {};           // +0x38 "Warp" unless named
    std::vector<ChapterLevel> levels;   // +0x58 "warp%ilevel" blocks
};

// The boss level (+0x1f4, 0x68 bytes).
struct BossLevel
{
    char  file[0x20] = {};      // +0x00
    char  altFile[0x20] = {};   // +0x20
    char  name[0x20] = {};      // +0x40
    float par = 0.0f;           // +0x60
    int   valid = 0;            // +0x64 the chapter has one
};

// Called when a cutscene ends: (arg, skipped, forced).
typedef void (*CutSceneDone)(void* arg, int skipped, int forced);

class SMBChapter
{
public:
    // 0x0046f400: also creates the save data (SMBChapterData).
    SMBChapter();

    // 0x004710c0: reads chapter `chapter`'s file (1..7 the story, 8 the
    // demo, 9 Super Meat World), creates its music cues and makes the
    // save data's current chapter follow it.
    void Load(int chapter);

    // 0x0048b5e0: the chapter of the level being played (in a race of
    // several, the level's own).
    int LevelChapter() const;

    // 0x00470970: level `index` (-1 the one being played) of world `side`
    // (0 light, 1 dark, 2..9 warp zone side - 2; 0xb the current side).
    // NULL past the end.
    const ChapterLevel* Level(int index, int side, int raw = 0) const;
    // 0x0046fba0
    const WarpZone* Warp(int index) const;
    WarpZone* Warp(int index) { return const_cast<WarpZone*>(static_cast<const SMBChapter*>(this)->Warp(index)); }

    // The warp zones (SMBChapter.cpp). 0x00475350: loads the warp
    // transitions ("warptrans") if they are not loaded.
    void LoadWarpTransitions();
    // 0x0046fc70: into warp zone `warp`; NULL: the one of the level being
    // played (`glitch` 1: the chapter's glitch level, warp 4). The level is
    // recorded as having its warp found, the screen covered by a warp
    // transition and the zone's intro loaded.
    void ActivateWarp(WarpZone* warp, int glitch);
    // 0x00470010: the menu starts warp zone `index` (no record is kept).
    void StartWarpFromMenu(int index);
    // 0x00475fb0: covered: the zone's intro plays.
    void StartWarpIntro();
    // 0x004753e0: the intro is over: the zone's first level, its character
    // and music.
    void BeginWarp();
    // 0x00477060: the lives left after `deaths` deaths ("life<level>-<n>").
    void ShowWarpLives(int deaths);
    // 0x00476f70: no lives left: "gameover", then out of the zone.
    void WarpGameOver();
    // 0x00476100: the zone's last level was beaten: an outro, and the
    // zone's character unlocked.
    void FinishWarp();
    // 0x004707f0: back to the level the zone was found in, on the level
    // menu.
    void LeaveWarp();
    // 0x00470c90: the light and dark levels together.
    int NumLevels() const { return m_total; }

    // 0x00470bb0: the levels of the current side (a warp zone's three).
    int NumLevelsOnSide() const;
    // 0x00470ee0: whether the level after the current one can be played
    // (a dark world level needs its light one's A+).
    bool HasNextLevel() const;

    // 0x00476f50: the world the menu shows (0 light, 1 dark).
    void SetSide(int side);
    // 0x004703e0: 1 when the player picks the character for this chapter
    // and side (*character 0); 0 when it is fixed (*character set, or left
    // as it was for the warp zones).
    int CharacterForLevel(int* character) const;
    // Not in the original: starts to load what PlayIntro shows
    // (FlashLibrary_LoadAhead).
    void LoadIntroAhead();

    // 0x00475a70: loads the chapter's intro (fintro.am ...) and plays its
    // first clip as a cutscene.
    void PlayIntro(CutSceneDone onFinished);
    // 0x00475ba0: plays the intro's second clip (the intro library is
    // loaded again if needed).
    void PlayIntroOut(CutSceneDone onFinished);
    // 0x00470730: deletes the intro clip and stops its sounds.
    void StopIntro();
    // 0x00470760: deletes the intro clip and library.
    void UnloadIntro();

    // 0x00475ca0: starts the chapter's two menu loops (normal and retro)
    // together, the one for the current world audible and the other silent.
    void PlayMenuMusic();
    // 0x00476c70: the two loops' volumes for the current world.
    void RefreshMenuMusicVolume();
    // 0x004704d0: the world changed: the loops swap, fading across in a
    // second (AudioEffectFade).
    void CrossfadeMenuMusic();
    // 0x00477180: stops the menu loops (unless +0x2fc).
    void StopMusic();

    // 0x00475d30: starts the music of the side being played, unless it is
    // already playing: the chapter's "music" (light world) or "altmusic"
    // (dark world), the boss's or the warp zones'. A race's goes by its list.
    void PlayLevelMusic();
    void PlayRaceMusic();   // its part for a race
    void SetPortalMusic(int index);
    // 0x004771b0 (also inlined in 0x004753e0, 0x00475840, 0x00477290):
    // stops it (unless +0x2fc).
    void StopLevelMusic();

    // The bosses (SMBChapter.cpp). The original loads both cutscenes ahead
    // of time on threads of their own (0x00477200 when the level select
    // opens, 0x00477250 when the boss is made); here only the intro is.
    // 0x00477200
    void PreloadBossIntro();
    // 0x00475660: plays the chapter's boss intro and, behind it, makes the
    // boss and starts its music.
    void PlayBossIntro(CutSceneDone onFinished);
    // 0x00470630: frees the boss intro.
    void DropBossIntro();
    // 0x00471040: the boss's level.
    void StartBossLevel();
    // 0x00475840: with `preload` 1 it only loads the boss outro, else it
    // plays it: the level goes, and the level select and the chapter end
    // screen are loaded behind it.
    void LoadBossOutro();
    void PlayBossOutro(CutSceneDone onFinished);
    // 0x004706a0: frees the boss outro and (`dropBoss` 1) the boss.
    void FinishBossOutro(int dropBoss);

    int m_normCount = 0;                  // +0x08 "normlevel" blocks
    int m_altCount = 0;                   // +0x0c "altlevel" blocks
    int m_warpCount = 0;                  // +0x10 "warp" blocks
    int m_total = 0;                      // +0x14 light + dark (+ warp zone levels)
    AudioCue* m_music[10] = {};           // +0x1c + chapter * 4 ("music")
    AudioCue* m_altMusic[10] = {};        // +0x44 + chapter * 4 ("altmusic")
    AudioCue* m_warpMusic = nullptr;      // +0x6c
    AudioCue* m_menuNormalMusic = nullptr;   // +0x70
    AudioCue* m_menuRetroMusic = nullptr;    // +0x74
    AudioCue* m_bossMusic = nullptr;      // +0x78
    SoundInstance m_levelMusic;           // +0x7c the playing "music" / "altmusic"
    SoundInstance m_warpMusicPlaying;     // +0x9c the playing "warpmusic"
    SoundInstance m_bossMusicPlaying;     // +0xbc the playing "bossmusic"
    SoundInstance m_menuNormal;           // +0xdc the playing "menunormalmusic"
    SoundInstance m_menuRetro;            // +0xfc the playing "menuretromusic"
    int m_keepMusic = 0;                  // +0x2fc StopMusic leaves the loops playing
    std::vector<ChapterLevel> m_levels;   // +0x11c (data +0x144)
    std::vector<ChapterLevel> m_altLevels;   // +0x150 (data +0x178)
    std::vector<WarpZone>     m_warps;    // +0x184 (data +0x1ac)
    int m_chapter = 0;                    // +0x1ec
    std::string m_name;                   // the file's "name" (not in the original), Teh Internets' only use
    int m_side = 0;                       // +0x1f0
    BossLevel m_boss;                     // +0x1f4
    std::string m_warpTrans;              // +0x27c "<art>/LevelPalettes/<warptrans>"
    std::string m_introPath;              // +0x29c "<art>/Intro/<intro>"
    FlashLibrary*         m_introLibrary = nullptr;   // +0x2b4
    FlashLibraryInstance* m_introClip = nullptr;      // +0x2b8
    void LoadBossIntro();   // 0x00475660 with `preload` 1
    void WaitBossIntro();
    Platform::Thread m_bossIntroThread;        // DAT_0070a2f4
    std::string m_bossIntro;              // +0x2bc
    FlashLibrary*         m_bossIntroLibrary = nullptr;   // +0x2d4
    FlashLibraryInstance* m_bossIntroClip = nullptr;      // +0x2d8
    std::string m_bossOutro;              // +0x2dc
    FlashLibrary*         m_bossOutroLibrary = nullptr;   // +0x2f4
    FlashLibraryInstance* m_bossOutroClip = nullptr;      // +0x2f8
    int16_t m_darkBoss = 0;               // +0x302 1: the boss was entered from the dark world ("altfile")
    int m_overrideChar = -1;              // +0x308 "overridechar" - 1
    int m_currentLevel = 0;               // +0x00 a copy of g_levelIndex
    int16_t m_replayLevel = 0;            // +0x18 1 while W plays the level again: always a next level
    int16_t m_warpFromMenu = 0;           // +0x1a 1: the menu started the warp zone
    int m_returnSide = 0;                 // +0x25c the side the warp zone was found on
    int m_returnLevel = 0;                // +0x260 and its level
    FlashLibrary*         m_warpTransLibrary = nullptr;   // +0x294 from m_warpTrans
    FlashLibraryInstance* m_warpTransClip = nullptr;      // +0x298
    WarpZone* m_warp = nullptr;           // +0x304 the warp zone entered

    // 0x004768a0: after the soundtrack changed, the chapter's music cues
    // are made again.
    void ReloadMusic();
    // 0x004724c0: a race through several chapters: their levels, one
    // chapter after the other, and their music.
    void LoadRaceMix();
    // The race's list for this chapter alone (part of 0x004710c0).
    void BuildRaceList();
    // The music cues freed (part of 0x00477290 and 0x004768a0).
    void FreeMusicCues();
    // The music cues of a chapter block (part of 0x004710c0).
    void CreateMusicCues(int chapter, const PropertiesValue* music, const PropertiesValue* altMusic,
                         const PropertiesValue* warpMusic, const PropertiesValue* menuNormal,
                         const PropertiesValue* menuRetro, const PropertiesValue* bossMusic);
    // 0x004703e0: whether the character may be switched in the level
    // being played; *forced is the character the level wants.
    bool CanSwitchCharacter(int* forced) const;
};

extern SMBChapter* g_chapter;   // &g_game->m_chapter (DAT_0070a1a0 + 0x50)

// 0x00476e20: any key or the pad's A button skips a boss cutscene.
int BossCutSceneSkipPressed(void*);

} // namespace SMB_1
