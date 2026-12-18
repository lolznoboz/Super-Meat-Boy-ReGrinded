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

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class AudioCue;
class FlashLibrary;
class FlashLibraryInstance;
class PropertiesFile;
struct PropertiesBlock;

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
    int  unk28 = 0, unk2c = 0;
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

    // 0x00470970: level `index` (-1 the one being played) of world `side`
    // (0 light, 1 dark, 2..9 warp zone side - 2; 0xb the current side).
    // NULL past the end.
    const ChapterLevel* Level(int index, int side, int raw = 0) const;
    // 0x0046fba0
    const WarpZone* Warp(int index) const;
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
    // as it was for the warp zones). TODO: the race mode's own table.
    int CharacterForLevel(int* character) const;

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
    // (dark world), the boss's or the warp zones'. TODO: the race mode's
    // (DAT_0070aca8) own choice by its level list.
    void PlayLevelMusic();
    // 0x004771b0 (also inlined in 0x004753e0, 0x00475840, 0x00477290):
    // stops it (unless +0x2fc).
    void StopLevelMusic();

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
    int m_side = 0;                       // +0x1f0
    BossLevel m_boss;                     // +0x1f4
    std::string m_warpTrans;              // +0x27c "<art>/LevelPalettes/<warptrans>"
    std::string m_introPath;              // +0x29c "<art>/Intro/<intro>"
    FlashLibrary*         m_introLibrary = nullptr;   // +0x2b4
    FlashLibraryInstance* m_introClip = nullptr;      // +0x2b8
    std::string m_bossIntro;              // +0x2bc
    std::string m_bossOutro;              // +0x2dc
    int m_overrideChar = -1;              // +0x308 "overridechar" - 1

    // 0x004768a0: after the soundtrack changed, the chapter's music cues
    // are made again.
    void ReloadMusic();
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

} // namespace SMB_1
