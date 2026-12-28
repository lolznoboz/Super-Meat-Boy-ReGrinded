// A chapter's level select. Part of SuperMeatBoy\Src\SMBMenu.cpp in the
// original; kept in its own file here because the menu file is long.
//
// The flow: select on the world map (0x004c11c0) loads the chapter and
// plays "levelselect"; then "worldtrans1" covers the screen (0x004cd800),
// the chapter's intro plays (0x004cce80) while the level menu loads, the
// game moves to state 9 (0x004cb520) and the intro's second clip uncovers
// the level select.
#include "SMBMenu.h"
#include "engine/Joystick.h"
#include "engine/Audio.h"
#include "CutSceneManager.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBPortal.h"
#include "MeatHUD.h"
#include "SuperMeatBoy.h"
#include "TehInternets.h"
#include "engine/Animation.h"
#include "engine/D3DGraphics.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/Loader.h"
#include "engine/Log.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace SMB_1 {

int g_levelInputLock = 0;       // DAT_0070ad04
int g_fromChapterIntro = 0;     // DAT_0070ad14
int g_chapterIntroPlaying = 0;  // DAT_0070ad18
int g_bossPadOpened = 0;        // DAT_0070ad08
int g_bossPadBeaten = 0;        // DAT_0070ad0c
int g_darkUnlockAll = 0;        // DAT_0070ad10
int g_levelIndex = 0;           // DAT_0070a348 the level being played, from 1

// DAT_006f7a4c: Meat Boy stands 10 above a pad.
static const float kBoyOffset[4] = { 0.0f, 10.0f, 0.0f, 0.0f };

static void PadPosition(const FlashElement* pad, float out[4])
{
    out[0] = pad->m_position[0] + kBoyOffset[0];
    out[1] = pad->m_position[1] + kBoyOffset[1];
    out[2] = pad->m_position[2] + kBoyOffset[2];
    out[3] = pad->m_unk30 + kBoyOffset[3];
}

static void CopyPosition(FlashLibraryInstance* to, const FlashElement* from)
{
    to->m_position[0] = from->m_position[0];
    to->m_position[1] = from->m_position[1];
    to->m_position[2] = from->m_position[2];
    to->m_unk30 = from->m_unk30;
}

// ---------------------------------------------------------------------------
// VectorTween

// 0x004be2d0
void VectorTween::Init(float* target_, const float* from_, const float* to_, int rate_,
                       float duration_, float delay_)
{
    target = target_;
    memcpy(from, from_, sizeof(from));
    memcpy(to, to_, sizeof(to));
    reverse = 0;
    paused = 0;
    running = 1;
    if (rate_ < 0)
        rate = fabsf(1.0f / (float)rate_);
    else
        rate = rate_ == 0 ? 1.0f : (float)rate_;
    duration = duration_;
    time = 0.0f;
    delay = delay_;
    delaying = 0.0f <= delay_ && delay_ != 0.0f;
    memcpy(target, from, sizeof(from));
}

// 0x004cdc60
void VectorTween::Update(float dt)
{
    if (delaying == 1 && paused == 0) {
        time += dt;
        if (delay <= time) {
            delaying = 0;
            time = 0.0f;
        }
    }
    if (delaying == 0 && paused == 0) {
        time += dt;
        if (time < duration) {
            Interpolate(time);
            return;
        }
        memcpy(target, reverse ? from : to, sizeof(from));
        running = 0;
    }
}

// 0x004c8340
void VectorTween::Start(int snap)
{
    time = 0.0f;
    if (snap == 1)
        memcpy(target, from, sizeof(from));
    reverse = 0;
    running = 1;
    delaying = 0.0f <= delay && delay != 0.0f;
}

// 0x004c0990
void VectorTween::Interpolate(float t)
{
    double x = t / duration;
    const float* a = from;
    const float* b = to;
    if (reverse == 0) {
        x = pow(x, 1.0 / rate);   // 0x005d0890
    } else {
        x = pow(x, (double)rate);
        a = to;
        b = from;
    }
    float f = (float)x;
    for (int i = 0; i < 4; ++i)   // 0x004622c0
        target[i] = a[i] * (1.0f - f) + b[i] * f;
    running = 1;
}

// 0x004cb260: Meat Boy hops from pad `from` to pad `to`.
static void HopBetween(VectorTween& tween, const FlashElement* from, const FlashElement* to)
{
    PadPosition(from, tween.from);
    PadPosition(to, tween.to);
    tween.Start(1);
}

// ---------------------------------------------------------------------------
// Entering a chapter

// 0x004c11c0
void GSMBMenu::PickChapter()
{
    if (m_worldChapter == 9)
        g_onlineWorld = m_worldOnline;
    g_chapter->Load(m_worldChapter);
    g_chapter->LoadIntroAhead();
    m_selectedLevel = 0;
    g_levelIndex = 0;
    m_side = 0;
    m_state = MENU_LEVELSELECT;
    m_worldLevelSelect->Restart();
    UnbindMenuKeys();
}

static void OnCoverDone(void*, int, int)   // 0x004c8d70
{
    g_menuInputLock = 0;
}

static void OnChapterIntroOutDone(void*, int, int forced)   // 0x004c8c10
{
    g_menuInputLock = 0;
    g_chapterIntroPlaying = 0;
    g_chapter->UnloadIntro();
    if (forced == 0)
        g_chapter->PlayMenuMusic();
    else
        g_game->ChangeState(GAMESTATE_CHAPTERMAP);
}

static void OnChapterIntroDone(void*, int, int forced)   // 0x004c8c60
{
    g_chapter->StopIntro();
    if (forced == 0) {
        g_chapterIntroPlaying = 1;
        g_fromChapterIntro = 1;
        g_game->ChangeState(GAMESTATE_CHAPTERMAP);
        // 0x00476bf0: back to the chapter's first level.
        g_levelIndex = 0;
        g_chapterData->SetCurrentLevel(0);
        g_chapter->PlayIntroOut(OnChapterIntroOutDone);
    } else {
        g_game->ChangeState(GAMESTATE_CHAPTERMAP);
    }
}

static void OnWorldCovered(void* arg, int, int)   // 0x004c8eb0
{
    ((GSMBMenu*)arg)->StartChapterIntro();
}

// 0x004cd800
void GSMBMenu::EnterChapter()
{
    if (g_menuInputLock == 1)
        return;
    g_menuInputLock = 1;
    CutSceneDesc desc;
    desc.clip = m_worldTrans1;
    desc.onFinished = OnWorldCovered;
    desc.arg = this;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
}

// 0x004cce80
void GSMBMenu::StartChapterIntro()
{
    g_chapter->PlayIntro(OnChapterIntroDone);
    m_worldMusicInstance.Stop();
    Joystick* pad = PlayerPad();
    pad->SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    for (int pov : { PADPOV_LEFT, PADPOV_RIGHT, PADPOV_UP, PADPOV_DOWN })
        pad->SetPovCallback(pov, nullptr, nullptr);
    if (g_keyboard) {
        static const int kKeys[7] = { 0x76, 0x6c, 0x71, 0x41, 0x6d, 0x7f, 0x1f };
        for (int key : kKeys)
            g_keyboard->SetCallback(key, nullptr, nullptr);
    }
    LoadLevelMenu(g_chapter->m_chapter);
    Loader_WaitAll();   // 0x00511180
    // The intro drew from the loading thread while the menu loaded; from
    // here the main loop draws it.
    g_engine->StopLoadingThread();   // 0x004f8470
    m_state = MENU_CHAPTER_INTRO;
}

// ---------------------------------------------------------------------------
// Loading the level menu

// 0x004c1090 and the inlined copies in 0x004c2be0: links two pads on world
// `side` by where they sit: the one above (greater y) is "up" of the
// other, and so on, the axis with the larger distance deciding.
static void LinkItems(LevelMenuItem* item, LevelMenuItem* other, int side)
{
    const FlashElement* a = item->pad[side];
    const FlashElement* b = other->pad[side];
    if (!a || !b)
        return;
    float ax = a->m_position[0], ay = a->m_position[1];
    float bx = b->m_position[0], by = b->m_position[1];
    if (fabsf(ax - bx) <= fabsf(ay - by)) {
        if (ay <= by) {
            item->next[side][LEVELDIR_UP] = other;
            other->next[side][LEVELDIR_DOWN] = item;
        } else {
            item->next[side][LEVELDIR_DOWN] = other;
            other->next[side][LEVELDIR_UP] = item;
        }
    } else if (ax <= bx) {
        item->next[side][LEVELDIR_RIGHT] = other;
        other->next[side][LEVELDIR_LEFT] = item;
    } else {
        item->next[side][LEVELDIR_LEFT] = other;
        other->next[side][LEVELDIR_RIGHT] = item;
    }
}

// 0x004c2be0
void GSMBMenu::LoadLevelMenu(int chapter)
{
    // Chapter 9 has more than one menu: Super Meat World's and one for each
    // chapter of Teh Internets.
    const std::string online = IsTehInternets(chapter) ? g_chapter->m_name : std::string();
    if (chapter == m_levelMenuChapter && online == m_levelMenuOnline) {
        g_chapter->LoadWarpTransitions();   // 0x00475350
        return;
    }
    UnloadLevelMenu();
    g_chapter->DropBossIntro();   // 0x00470630

    if (chapter == 7) {
        m_levelIdle = m_menuMeatBoyLibrary->FindMovieClip("idle2");
        m_levelSelectBoy = m_menuMeatBoyLibrary->FindMovieClip("levelselect2");
        m_levelFallStart = m_menuMeatBoyLibrary->FindMovieClip("fallstart2");
    } else {
        m_levelIdle = m_menuMeatBoyLibrary->FindMovieClip("idle");
        m_levelSelectBoy = m_menuMeatBoyLibrary->FindMovieClip("levelselect");
        m_levelFallStart = m_menuMeatBoyLibrary->FindMovieClip("fallstart");
    }
    static const float kZero[4] = {};
    m_boyTween.Init(m_levelIdle->m_position, kZero, kZero, 0, 0.25f, 0.0f);
    m_levelMenuChapter = m_worldChapter;
    m_levelMenuOnline = online;

    struct LevelMenuFile { const char* path; int nameRow; int number; };
    static const LevelMenuFile kMenus[9] = {
        { "/Menus/levelmenu.am", 0xfb, 1 },
        { "/Menus/hlevelmenu.am", 0xfc, 2 },
        { "/Menus/flevelmenu.am", 0xfd, 3 },
        { "/Menus/helllevelmenu.am", 0xfe, 4 },
        { "/Menus/rlevelmenu.am", 0xff, 5 },
        { "/Menus/elevelmenu.am", 0x100, 6 },
        { "/Menus/blevelmenu.am", 0x101, 7 },
        { "/Menus/demomenu.am", 0x103, 8 },
        { "/Menus/internets2menu.am", 0x13a, 1 },
    };
    static const LevelMenuFile kTehInternets = { "/Menus/internetsmenu.am", 0x102, 1 };
    m_levelMenuNumber = 0;
    if (m_worldChapter >= 1 && m_worldChapter <= 9) {
        const LevelMenuFile& menu = IsTehInternets(m_worldChapter) ? kTehInternets : kMenus[m_worldChapter - 1];
        m_levelMenuNumber = menu.number;
        m_levelLibrary = new FlashLibrary(PlatformPath(menu.path).c_str());
        if (FlashTextField* name = m_levelLibrary->FindTextField("chaptername"))
            name->SetText(LocalizedText_Get(menu.nameRow));
    }
    if (!m_levelLibrary)
        return;
    if (IsTehInternets(m_worldChapter))
        m_levelLibrary->SetText("chaptername", "%s", g_chapter->m_name.c_str());
    else if (m_worldChapter == 9 && g_portalChapter)
        m_levelLibrary->SetText("chaptername", "%s", g_portalChapter->name.c_str());
    // TODO: the demo's text (rows 0x16 and 0x48).
    if (FlashTextField* text = m_levelLibrary->FindTextField("backtext"))
        text->SetText(LocalizedText_Get(10));
    if (FlashTextField* text = m_levelLibrary->FindTextField("select"))
        text->SetText(LocalizedText_Get(0xb7));

    FlashLibrary* lib = m_levelLibrary;
    m_leaderText = lib->FindTextField("leadertext");
    m_darkText = lib->FindTextField("darktext");
    m_levelName = lib->FindTextField("levelname");
    m_bestTime = lib->FindTextField("besttime");
    m_parTime = lib->FindTextField("partime");
    m_levelGrade = lib->FindTextField("levelgrade");
    m_bandageText = lib->FindTextField("bandagetext");
    m_completeText = lib->FindTextField("completetext");
    m_chapterPercent = lib->FindTextField("chpercent");
    m_unlockText = lib->FindTextField("unlock");
    m_levelMenu = lib->FindMovieClip("levelmenu");
    m_levelMenuAlt = lib->FindMovieClip("levelmenualt");
    m_levelA = lib->FindMovieClip("levela");
    m_levelB = lib->FindMovieClip("levelb");
    m_levelBandage = lib->FindMovieClip("levelbandaid");
    m_levelLoad = lib->FindMovieClip("levelload");
    m_levelDisabled = lib->FindMovieClip("leveldisabled");
    m_levelPopup = lib->FindMovieClip("menupopup");
    if (m_levelPopup)
        m_levelPopup->m_time = 30.0f;
    if (!m_levelMenu || !m_levelMenuAlt)
        return;

    FlashMovieClip* clip[2] = {
        (FlashMovieClip*)lib->Entry(m_levelMenu->m_entry),
        (FlashMovieClip*)lib->Entry(m_levelMenuAlt->m_entry),
    };
    m_dwButtonClip = lib->FindClipIndex("dwbutton");
    m_yButtonClip = lib->FindClipIndex("buttony");
    m_flagClip = lib->FindClipIndex("flagx");
    m_clockClip = lib->FindClipIndex("clockx");
    int hudBandage = lib->FindClipIndex("hudbandaid");
    for (int side = 0; side < 2; ++side) {
        m_dwButton[side] = clip[side]->FindElement(m_dwButtonClip);
        m_yButton[side] = clip[side]->FindElement(m_yButtonClip);
        m_clock[side] = clip[side]->FindElement(m_clockClip);
        m_flag[side] = clip[side]->FindElement(m_flagClip);
        m_hudBandage[side] = clip[side]->FindElement(hudBandage);
    }

    // The level pads, "<chapter>-<n>" in both worlds' clips ("1-<n>" in the
    // demo). A light level without a dark one gets no dark pad.
    char name[32];
    int light = 1, dark = 1, warps = 0;
    m_levelItems.clear();
    m_levelWarps.clear();
    m_characters.clear();   // +0x824 = 0
    m_levelItems.reserve(64);
    for (;;) {
        const ChapterLevel* level = g_chapter->Level(light - 1, 0, 1);
        if (!level)
            break;
        const ChapterLevel* darkLevel = m_worldChapter != 9 ? g_chapter->Level(dark - 1, 1, 0) : nullptr;
        if (m_levelMenuChapter == 8)
            sprintf_s(name, "1-%i", light);
        else
            sprintf_s(name, "%i-%i", m_levelMenuNumber, light);
        FlashElement* lightPad = clip[0]->FindElement(lib->FindClipIndex(name));
        ++light;
        FlashElement* darkPad = nullptr;
        if (darkLevel) {
            if (m_levelMenuChapter == 8)
                sprintf_s(name, "1-%i", dark);
            else
                sprintf_s(name, "%i-%i", m_levelMenuNumber, dark);
            darkPad = clip[1]->FindElement(lib->FindClipIndex(name));
            ++dark;
        }
        if (!lightPad)
            break;
        if (darkLevel && !darkPad)
            continue;
        LevelMenuItem item;
        item.pad[0] = lightPad;
        item.pad[1] = darkPad;
        m_levelItems.push_back(item);
        if (level->warpId != -1)
            ++warps;
        if (darkLevel && darkLevel->warpId != -1)
            ++warps;
    }
    int levelCount = (int)m_levelItems.size();
    // One item and one line entry for each warp zone.
    for (int i = 0; i < warps; ++i) {
        LevelMenuItem item;
        item.flags = LEVELITEM_WARP | LEVELITEM_WARP_FOUND;
        m_levelItems.push_back(item);
        LevelMenuWarp warp;
        warp.item = (int)m_levelItems.size();
        m_levelWarps.push_back(warp);
    }

    int bossPadClip = lib->FindClipIndex("bosspad");
    int glitchPadClip = lib->FindClipIndex("glitchpad");
    int glitchLineClip = lib->FindClipIndex("glitchline");
    m_bossPad[0] = clip[0]->FindElement(bossPadClip);
    m_bossPad[1] = clip[1]->FindElement(bossPadClip);
    m_bossBreak = lib->FindMovieClip("bossbreak");
    m_bossBeat = lib->FindMovieClip("bossbeat");
    for (FlashElement* pad : m_bossPad)
        if (pad)
            pad->SetFrame(1);
    m_glitchPad = clip[0]->FindElement(glitchPadClip);
    m_glitchLine = clip[0]->FindElement(glitchLineClip);
    if (m_glitchPad) {
        m_glitchPad->m_visible = 0;
        m_glitchPad->SetFrame(1);
    }
    if (m_glitchLine)
        m_glitchLine->m_visible = 0;
    m_bossItem = nullptr;
    m_glitchItem = nullptr;
    bool glitch = m_glitchPad && m_glitchLine;
    if (glitch) {
        LevelMenuItem item;
        item.flags = LEVELITEM_GLITCH;
        m_levelItems.push_back(item);
    }
    bool boss = g_chapter->m_boss.valid == 1 && bossPadClip != -1;
    if (boss) {
        LevelMenuItem item;
        item.flags = LEVELITEM_BOSS | LEVELITEM_BOSS_OPEN;
        m_levelItems.push_back(item);
        m_bossItem = &m_levelItems.back();
    }
    if (glitch)
        m_glitchItem = &m_levelItems[m_levelItems.size() - 2];
    m_selectedItem = &m_levelItems[0];

    // The levels' indices, their links to each other and to their warp
    // zones' pads.
    for (int i = 0; i < levelCount; ++i) {
        LevelMenuItem& item = m_levelItems[i];
        const ChapterLevel* level = g_chapter->Level(i, 0, 1);
        const ChapterLevel* darkLevel = m_worldChapter != 9 ? g_chapter->Level(i, 1, 0) : nullptr;
        item.level = (int16_t)i;
        memset(item.next, 0, sizeof(item.next));
        if (i > 0) {
            LinkItems(&item, &m_levelItems[i - 1], 0);
            if (darkLevel)
                LinkItems(&item, &m_levelItems[i - 1], 1);
        }
        for (int side = 0; side < 2; ++side) {
            const ChapterLevel* lv = side == 0 ? level : darkLevel;
            if (!lv || lv->warpId == -1)
                continue;
            int w = lv->warpId - 1;
            if (levelCount + w >= (int)m_levelItems.size() || w >= (int)m_levelWarps.size())
                continue;
            LevelMenuItem& warpItem = m_levelItems[levelCount + w];
            warpItem.level = (int16_t)w;
            sprintf_s(name, "warp%i", lv->warpId);
            FlashElement* pad = clip[side]->FindElement(lib->FindClipIndex(name));
            sprintf_s(name, "warp%iline", lv->warpId);
            FlashElement* line = clip[side]->FindElement(lib->FindClipIndex(name));
            warpItem.flags |= LEVELITEM_WARP | LEVELITEM_WARP_FOUND;
            warpItem.pad[side] = pad;
            warpItem.pad[side ^ 1] = nullptr;
            m_levelWarps[w].pad = pad;
            m_levelWarps[w].line = line;
            LinkItems(&warpItem, &item, side);
        }
    }

    // The boss pad follows the last level (in both worlds in chapter 6).
    int total = (int)m_levelItems.size();
    if (bossPadClip != -1 && m_levelMenuChapter != 8 && m_levelMenuChapter != 9 &&
        m_levelMenuChapter != 7 && boss && levelCount > 0) {
        LevelMenuItem& item = m_levelItems[total - 1];
        item.pad[0] = clip[0]->FindElement(bossPadClip);
        item.level = 99;
        LinkItems(&item, &m_levelItems[levelCount - 1], 0);
        if (m_levelMenuChapter == 6) {
            item.pad[1] = clip[1]->FindElement(bossPadClip);
            LinkItems(&item, &m_levelItems[levelCount - 1], 1);
        }
    }
    // The glitch pad hangs off the first level.
    if (glitch) {
        LevelMenuItem& item = m_levelItems[total - (boss ? 2 : 1)];
        item.level = 0x62;
        item.pad[0] = m_glitchPad;
        LinkItems(&item, &m_levelItems[0], 0);
    }
    LoadCharacterMenu();   // 0x004c4a30
    // TODO: the warp zone's warp.am.
    g_chapter->LoadWarpTransitions();   // 0x00475350
}

// 0x004cd900
void GSMBMenu::UnloadLevelMenu()
{
    for (FlashLibraryInstance** clip : { &m_levelIdle, &m_levelSelectBoy, &m_levelFallStart,
                                         &m_levelA, &m_levelB, &m_levelBandage, &m_levelLoad,
                                         &m_levelDisabled, &m_levelMenu, &m_levelMenuAlt,
                                         &m_levelPopup, &m_bossBreak, &m_bossBeat }) {
        delete *clip;
        *clip = nullptr;
    }
    delete m_levelLibrary;
    m_levelLibrary = nullptr;
    if (g_bossPadBeaten == 0)
        UnloadChapterEnd();
    m_levelMenuChapter = 0;
    m_levelItems.clear();
    m_levelWarps.clear();
    m_characters.clear();   // +0x824 = 0
    m_selectedItem = m_bossItem = m_returnItem = m_glitchItem = nullptr;
    m_leaderText = m_unlockText = m_darkText = m_levelName = m_parTime = m_bestTime = nullptr;
    m_levelGrade = m_bandageText = m_chapterPercent = m_completeText = nullptr;
    memset(m_dwButton, 0, sizeof(m_dwButton));
    memset(m_yButton, 0, sizeof(m_yButton));
    memset(m_clock, 0, sizeof(m_clock));
    memset(m_flag, 0, sizeof(m_flag));
    memset(m_hudBandage, 0, sizeof(m_hudBandage));
    memset(m_bossPad, 0, sizeof(m_bossPad));
    m_glitchPad = m_glitchLine = nullptr;
}

// ---------------------------------------------------------------------------
// Showing it

// 0x004c9560: the unlock messages are done (none: 1 when there were none).
static void OnUnlocksShown(void*, int none, int)
{
    g_levelInputLock = 0;
    if (none == 0) {
        g_menuInputLock = 0;
        g_chapter->RefreshMenuMusicVolume();   // 0x00476c70
    }
}

// 0x004c0690
void GSMBMenu::QueueMessage(const wchar_t* text)
{
    m_messages.push_back(std::wstring(text).substr(0, 31));
}

// The part of 0x004cdd00 that shows the waiting messages ("Boss
// Unlocked") over the level menu, one after the other.
void GSMBMenu::UpdateMessages()
{
    if (!m_levelPopup) {
        m_messages.clear();
        return;
    }
    if (m_messages.empty() || m_levelPopup->IsPlaying())
        return;
    if (m_unlockText)
        m_unlockText->SetText(m_messages.front().c_str());
    m_messages.erase(m_messages.begin());   // 0x004c68c0
    m_levelPopup->Restart();
}

// 0x004cb520
void GSMBMenu::ShowLevelMenu(int keepState)
{
    BindLevelMenuKeys();
    if (keepState == 1)
        return;
    // TODO: the rich presence (0x00456f50 / 0x00456f40).
    LevelMenuItem* previous = m_selectedItem;
    LoadLevelMenu(g_chapter->m_chapter);
    if (m_levelItems.empty())
        return;
    g_chapter->SetSide(m_side);
    if (m_selectedLevel != 99 && m_returnItem == nullptr)
        SelectLevel(m_selectedLevel, 0);
    g_chapter->SetSide(m_side);
    g_game->PreloadPalette(1, 1);      // 0x00476440: the first level's
    g_chapter->PreloadBossIntro();     // 0x00477200
    RenderLayer_Add(this);   // 0x004f3f50
    m_state = g_fromChapterIntro != 1 ? MENU_LEVELS_FALL : MENU_LEVELS;
    if (m_bossBeat)
        m_bossBeat->Restart();
    if (m_bossBreak)
        m_bossBreak->Restart();
    g_fromChapterIntro = 0;
    m_levelFallStart->Restart();
    if (m_glitchPad && m_glitchLine && m_glitchItem) {
        bool open = g_menuStartsLevel == 0 && g_chapterData->IsGlitchOpen();
        m_glitchPad->m_visible = open;
        m_glitchLine->m_visible = open;
        if (open)
            m_glitchItem->flags |= LEVELITEM_GLITCH_OPEN;
        else
            m_glitchItem->flags &= ~LEVELITEM_GLITCH_OPEN;
    }
    if (m_side == 10) {
        // Back from the boss: the world it was entered from.
        m_side = g_chapter->m_darkBoss != 0 ? 1 : 0;
        g_chapter->SetSide(m_side);
    }
    RefreshBossPad();
    const FlashElement* pad = nullptr;
    if ((!m_selectedItem || (m_selectedItem->flags & LEVELITEM_BOSS) == 0) && m_selectedLevel != 99) {
        if (m_returnItem == nullptr) {
            if (LevelMenuItem* item = ItemForLevel(m_selectedLevel))
                pad = item->pad[0];
        } else {
            m_selectedItem = m_returnItem;
            pad = m_selectedItem->pad[m_side == 0 ? 0 : 1];
        }
    } else {
        // (The original's pointer is into the pads that were freed when the
        // boss started; the new ones land in the same place.)
        m_selectedItem = previous ? previous : m_bossItem;
        if (m_selectedItem)
            pad = m_selectedItem->pad[0];
    }
    if (pad)
        HopBetween(m_boyTween, pad, pad);
    m_returnItem = nullptr;
    if (g_menuStartsLevel == 0 && g_chapterIntroPlaying == 0)
        g_chapter->PlayMenuMusic();
    RefreshLevelInfo();
    // The HUD shows its waiting messages first, then lets the keys through.
    g_levelInputLock = 1;
    g_hud->AfterUnlocks(OnUnlocksShown);   // 0x004614a0
    if (IsSuperMeatWorld(m_levelMenuChapter) && g_portal && !g_portalChapter)
        g_portal->Open();   // 0x0049ffd0
}

// 0x004c1c80
void GSMBMenu::HideLevelMenu()
{
    if (g_portal)
        g_portal->Close();   // a single level was picked in the browser
    if (g_menuStartsLevel == 0)
        UnloadLevelMenu();
    RenderLayer_Remove(this);   // 0x004f4550
    UnbindMenuKeys();
    m_state = MENU_NONE;
    g_chapter->StopMusic();
}

// ---------------------------------------------------------------------------
// Keys

static bool LevelKeyUsable(KeyState* key)
{
    return key->state == KEYSTATE_PRESSED && g_levelInputLock == 0;
}
static void OnLevelUp(KeyState* key, void*)     { if (LevelKeyUsable(key)) g_menu->MoveLevel(LEVELDIR_UP); }     // 0x004c9180
static void OnLevelDown(KeyState* key, void*)   { if (LevelKeyUsable(key)) g_menu->MoveLevel(LEVELDIR_DOWN); }   // 0x004c9090
static void OnLevelLeft(KeyState* key, void*)   { if (LevelKeyUsable(key)) g_menu->MoveLevel(LEVELDIR_LEFT); }   // 0x004c90f0
static void OnLevelRight(KeyState* key, void*)  { if (LevelKeyUsable(key)) g_menu->MoveLevel(LEVELDIR_RIGHT); }  // 0x004c9150

// 0x004c8fc0: select a level.
static void OnLevelSelect(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED || g_menuInputLock != 0 || g_menu->m_state == MENU_LEVELS_START ||
        g_levelInputLock != 0 || g_bossPadBeaten != 0 || g_bossPadOpened != 0)
        return;
    g_menu->StartLevel();   // 0x004c1270
}

// 0x004c8f80: light / dark world.
static void OnLevelSwitchWorld(KeyState* key, void*)
{
    if (g_menuInputLock != 0 || key->state != KEYSTATE_PRESSED)
        return;
    int state = g_menu->m_state;
    if (state == MENU_LEVELSELECT || state == MENU_LEVELS_START || g_levelInputLock != 0)
        return;
    g_menu->SwitchWorld();
}

// 0x004c8d80
void OnLevelBack(KeyState* key, void*)
{
    if (key && key->state != KEYSTATE_PRESSED)
        return;
    g_menu->LeaveLevelMenu();
}

// 0x004c91d0: the level's leaderboard.
static void OnLevelLeaderboard(KeyState* key, void*)
{
    if (g_menuInputLock != 0 || key->state != KEYSTATE_PRESSED)
        return;
    int state = g_menu->m_state;
    if (state == MENU_LEVELSELECT || state == MENU_LEVELS_START || g_levelInputLock != 0)
        return;
    g_menu->ShowLeaderboards();   // 0x004cbbb0
}

// 0x004c8630
void GSMBMenu::BindLevelMenuKeys()
{
    if (g_bossPadBeaten == 1) {
        // Nothing to press until the beaten boss's pad has played.
        UnbindMenuKeys();
        return;
    }
    // TODO: the demo's start button (0x004c8b20).
    Joystick* pad = PlayerPad();
    pad->SetPovCallback(PADPOV_UP, OnLevelUp, nullptr);
    pad->SetPovCallback(PADPOV_DOWN, OnLevelDown, nullptr);
    pad->SetPovCallback(PADPOV_LEFT, OnLevelLeft, nullptr);
    pad->SetPovCallback(PADPOV_RIGHT, OnLevelRight, nullptr);
    pad->SetButtonCallback(PADBUTTON_A, OnLevelSelect, nullptr);
    pad->SetButtonCallback(PADBUTTON_X, OnLevelSwitchWorld, nullptr);
    pad->SetButtonCallback(PADBUTTON_B, OnLevelBack, nullptr);
    pad->SetButtonCallback(PADBUTTON_Y, OnLevelLeaderboard, nullptr);
    if (!g_keyboard)
        return;
    g_keyboard->SetCallback(0x7f, OnLevelUp, nullptr);           // up
    g_keyboard->SetCallback(0x1f, OnLevelDown, nullptr);         // down
    g_keyboard->SetCallback(0x41, OnLevelLeft, nullptr);         // left
    g_keyboard->SetCallback(0x6d, OnLevelRight, nullptr);        // right
    g_keyboard->SetCallback(0x76, OnLevelSelect, nullptr);       // space
    g_keyboard->SetCallback(0x6c, OnLevelSelect, nullptr);       // enter
    g_keyboard->SetCallback(0x43, OnLevelSwitchWorld, nullptr);  // shift
    g_keyboard->SetCallback(0x6f, OnLevelSwitchWorld, nullptr);  // right shift
    g_keyboard->SetCallback(0x71, OnLevelSelect, nullptr);       // s
    g_keyboard->SetCallback(0x1b, OnLevelSwitchWorld, nullptr);  // d
    g_keyboard->SetCallback(0x23, OnLevelBack, nullptr);         // escape
    g_keyboard->SetCallback(0x83, OnLevelLeaderboard, nullptr);  // w
}

// 0x004c69b0: every menu key off.
void GSMBMenu::UnbindMenuKeys()
{
    for (int pov = 0; pov < JB_MAX_POV; ++pov)
        Pads_SetPovCallback(pov, nullptr, nullptr);
    static const int kButtons[5] = { PADBUTTON_A, PADBUTTON_X, PADBUTTON_B, PADBUTTON_Y, PADBUTTON_START };
    for (int button : kButtons)
        Pads_SetButtonCallback(button, nullptr, nullptr);
    if (!g_keyboard)
        return;
    static const int kKeys[12] = { 0x7f, 0x1f, 0x41, 0x6d, 0x76, 0x6c,
                                   0x43, 0x6f, 0x1b, 0x71, 0x23, 0x83 };
    for (int key : kKeys)
        g_keyboard->SetCallback(key, nullptr, nullptr);
}

// ---------------------------------------------------------------------------
// Moving between pads

// 0x004c0200
LevelMenuItem* GSMBMenu::ItemForLevel(int level)
{
    if (level < 0 || level >= (int)m_levelItems.size())
        return nullptr;
    return &m_levelItems[level];
}

// 0x004cace0
void GSMBMenu::SelectLevel(int level, int quiet)
{
    m_selectedLevel = level;
    if (quiet != 0)
        return;
    LevelMenuItem* item = ItemForLevel(level);
    if (!item)
        return;
    m_selectedItem = item;
    if (item->pad[0])
        HopBetween(m_boyTween, item->pad[0], item->pad[0]);
    RefreshLevelInfo();
}

// 0x004c62a0 (up) / 0x004c5e10 (down) / 0x004c5f50 (left) / 0x004c6160
// (right)
void GSMBMenu::MoveLevel(int dir)
{
    if (m_state != MENU_LEVELS || g_menuInputLock == 1 || m_boyTween.IsRunning())
        return;
    if (m_side != 0 && m_side != 1)
        return;
    if (!m_selectedItem)
        return;
    LevelMenuItem* target = m_selectedItem->next[m_side][dir];
    if (target) {
        if (m_levelMenuChapter == 9 && !g_chapter->Level(target->level, 0))   // 0x004c08f0
            return;
        uint32_t flags = target->flags;
        if ((flags & LEVELITEM_WARP) && !(flags & LEVELITEM_WARP_FOUND))
            return;
        if ((flags & LEVELITEM_BOSS) && !(flags & LEVELITEM_BOSS_OPEN))
            return;
        const FlashElement* from = m_selectedItem->pad[m_side];
        if (!(flags & LEVELITEM_WARP))
            m_selectedLevel = target->level;
        m_selectedItem = target;
        if (from && target->pad[m_side])
            HopBetween(m_boyTween, from, target->pad[m_side]);
    }
    RefreshLevelInfo();
}

// ---------------------------------------------------------------------------
// The texts

// 0x004c17e0
const char* GSMBMenu::LevelTitle() const
{
    static char s_title[128];   // DAT_00711380
    const ChapterLevel* level = g_chapter->Level(m_selectedLevel, m_side);
    const char* name = level ? level->name : "Error";
    int number = m_levelMenuNumber;
    int n = m_selectedLevel + 1;
    // TODO: the demo numbers its levels after the full game's (0x004c1560).
    if (m_side != 0)
        sprintf_s(s_title, "%i-%ix %s", number, n, name);
    else if (m_levelMenuChapter == 9)
        sprintf_s(s_title, "I-%i %s", n, name);
    else
        sprintf_s(s_title, "%i-%i %s", number, n, name);
    return s_title;
}

static void SetVisible(FlashTextField* field, int visible)
{
    if (field)
        field->m_unk10 = visible;
}

static void SetText(FlashTextField* field, const wchar_t* text)
{
    if (field)
        field->SetText(L"%ls", text);
}

static void SetEntry(FlashElement* element, int entry)
{
    if (element)
        element->m_entry = entry;
}

// 0x004ca180
void GSMBMenu::RefreshLevelInfo()
{
    if (!m_selectedItem)
        return;
    uint32_t flags = m_selectedItem->flags;
    FlashElement* hudBandage = m_hudBandage[m_side == 0 ? 0 : 1];
    if ((flags & LEVELITEM_BOSS) || m_selectedLevel == 99) {
        if (m_levelName)
            m_levelName->SetTextA("%s", g_chapter->m_boss.name);
        for (FlashElement* hud : m_hudBandage)
            if (hud)
                hud->SetFrame(2);
        SetText(m_darkText, L"");
        SetText(m_leaderText, L"");
        for (int side = 0; side < 2; ++side) {
            SetEntry(m_dwButton[side], -1);
            SetEntry(m_yButton[side], -1);
            SetEntry(m_clock[side], -1);
            SetEntry(m_flag[side], -1);
        }
        SetText(m_levelGrade, L"");
        SetVisible(m_bestTime, 0);
        SetVisible(m_parTime, 0);
        return;
    }
    if (flags & (LEVELITEM_WARP | LEVELITEM_GLITCH)) {
        int warpIndex = (flags & LEVELITEM_GLITCH) ? 4 : m_selectedItem->level;
        const WarpZone* warp = g_chapter->Warp(warpIndex);
        if (m_levelName)
            m_levelName->SetTextA("%s", warp ? warp->name : "");
        int bandages = 0;
        if (!(flags & LEVELITEM_GLITCH))
            for (int i = 0; i < 3; ++i)
                bandages += g_chapterData->Record(i, m_selectedItem->level + 2)->flags & LEVEL_BANDAGE;
        if (hudBandage)
            hudBandage->SetFrame(bandages == 0 ? 2 : bandages == 1 ? 1 : 3);
        SetText(m_darkText, L"");
        SetText(m_leaderText, L"");
        SetText(m_levelGrade, L"");
        SetVisible(m_bestTime, 0);
        SetVisible(m_parTime, 0);
        for (int side = 0; side < 2; ++side) {
            SetEntry(m_dwButton[side], -1);
            SetEntry(m_yButton[side], -1);
            SetEntry(m_clock[side], -1);
            SetEntry(m_flag[side], -1);
        }
        return;
    }
    if (IsSuperMeatWorld(m_levelMenuChapter) && !g_portalChapter) {
        // Nothing picked in the browser yet.
        SetVisible(m_parTime, 0);
        SetVisible(m_bestTime, 0);
        SetText(m_levelGrade, L"");
        if (hudBandage)
            hudBandage->SetFrame(2);
        return;
    }
    const ChapterLevel* level = g_chapter->Level(m_selectedLevel, m_side);
    const LevelRecord* record = g_chapterData->Record(m_selectedLevel, 0xb);
    if (!level)
        return;
    SetVisible(m_parTime, 1);
    SetVisible(m_bestTime, 1);
    for (int side = 0; side < 2; ++side) {
        SetEntry(m_yButton[side], m_yButtonClip);
        SetEntry(m_clock[side], m_clockClip);
        SetEntry(m_flag[side], m_flagClip);
    }
    SetText(m_leaderText, LocalizedText_Get(0x1d));
    if (m_levelName)
        m_levelName->SetTextA("%s", LevelTitle());
    float best = record->time;
    if (m_bestTime) {
        if (best > 1000.0f) {
            SetText(m_bestTime, LocalizedText_Get(0x4a));
        } else {
            if (best >= 999.99f)
                best = 999.99f;
            m_bestTime->SetText(L"%.02f", (double)best);
        }
    }
    if (m_parTime)
        m_parTime->SetText(L"%.02f", (double)level->par);
    bool noGrade = level->par < record->time;
    SetText(m_levelGrade, noGrade ? L"" : L"A+");
    if (g_chapter->m_chapter != 9) {
        if (noGrade) {
            if (m_side != 0) {
                SetText(m_darkText, LocalizedText_Get(0x2a));
            } else {
                SetText(m_darkText, L"");
                SetEntry(m_dwButton[0], -1);
            }
        } else if (m_side == 0) {
            SetText(m_darkText, LocalizedText_Get(0x2b));
            SetEntry(m_dwButton[0], m_dwButtonClip);
        } else {
            SetText(m_darkText, LocalizedText_Get(0x2a));
        }
        SetEntry(m_dwButton[1], m_dwButtonClip);
    }
    if (hudBandage)
        hudBandage->SetFrame((record->flags & LEVEL_BANDAGE) ? 1 : 2);
}

// 0x004c9c40
void GSMBMenu::RefreshBossPad()
{
    FlashElement* pad = m_bossPad[0];
    if (m_side == 1 && m_bossPad[1])
        pad = m_bossPad[1];
    if (!pad)
        return;
    pad->m_visible = 1;
    int dark = 0;
    bool open, beaten;
    if (m_levelMenuChapter == 6 && m_side == 1) {
        open = g_chapterData->IsDarkBossUnlocked();
        beaten = g_chapterData->IsDarkBossBeaten();
        dark = 1;
    } else {
        open = g_chapterData->IsBossUnlocked();
        beaten = g_chapterData->IsBossBeaten();
    }
    if (g_bossPadBeaten == 1) {
        m_state = MENU_LEVELS_BOSS_BEATEN;
        pad->SetFrame(2);
    } else if (g_bossPadOpened == 1) {
        m_state = MENU_LEVELS_BOSS_OPENS;
        pad->SetFrame(1);
    } else {
        pad->SetFrame(open ? (beaten ? 3 : 2) : 1);
    }
    if (m_bossItem) {
        if (open)
            m_bossItem->flags |= LEVELITEM_BOSS_OPEN;
        else
            m_bossItem->flags &= ~LEVELITEM_BOSS_OPEN;
    }
    int beatenCount = 0, needed = 0;
    g_chapterData->BossProgress(&beatenCount, &needed, dark);
    if (FlashTextField* text = m_levelLibrary->FindTextField("bossnumbertext"))
        text->SetText(L"%i", needed);
    if (FlashTextField* text = m_levelLibrary->FindTextField("bosstotaltext"))
        text->SetText(L"%i", beatenCount);
}

// ---------------------------------------------------------------------------
// Light and dark world, and leaving

static void OnWorldSwitchCovered(void* arg, int, int)   // 0x004c93b0
{
    ((GSMBMenu*)arg)->SwitchWorldCovered();
}

// 0x004c2650
void GSMBMenu::SwitchWorld()
{
    if (!m_selectedItem)
        return;
    uint32_t flags = m_selectedItem->flags;
    if ((flags & (LEVELITEM_WARP | LEVELITEM_BOSS)) != 0 || m_levelMenuChapter == 9 ||
        (flags & LEVELITEM_GLITCH) != 0)
        return;
    if (m_boyTween.IsRunning())
        return;
    g_menuInputLock = 1;
    CutSceneDesc desc;
    desc.clip = m_menuTransIn;
    desc.onFinished = OnWorldSwitchCovered;
    desc.arg = this;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
}

// 0x004ccdd0
void GSMBMenu::SwitchWorldCovered()
{
    m_side = m_side == 0;
    RefreshBossPad();
    g_chapter->SetSide(m_side);
    RefreshLevelInfo();
    g_chapter->CrossfadeMenuMusic();   // 0x004704d0
    CutSceneDesc desc;
    desc.clip = m_menuTransOut;
    desc.onFinished = OnCoverDone;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
}

static void OnLevelMenuCovered(void* arg, int, int)   // 0x004c8f70 -> 0x004cd300
{
    GSMBMenu* menu = (GSMBMenu*)arg;
    CutSceneDesc desc;
    desc.clip = menu->m_worldTrans2;
    desc.onFinished = OnCoverDone;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    g_aspectMode = 0;   // DAT_0070acb4
    g_game->ChangeState(GAMESTATE_WORLDMAP);
}

// 0x004c8d80 / 0x004cd380
void GSMBMenu::LeaveLevelMenu()
{
    if (g_menuInputLock != 0 || m_state == MENU_LEVELS_START)
        return;
    if (IsSuperMeatWorld(m_levelMenuChapter) && g_portal) {
        if (!g_portal->IsOpen()) {   // 0x004a0030
            // From a downloaded chapter back to the browser.
            g_portal->Open();
            RefreshLevelInfo();
            return;
        }
        g_portal->Close();
    }
    g_menuInputLock = 1;
    CutSceneDesc desc;
    desc.clip = m_worldTrans1;
    desc.onFinished = OnLevelMenuCovered;
    desc.arg = this;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    LoadWorldMapAhead();
    UnbindMenuKeys();
}

// ---------------------------------------------------------------------------
// Drawing (the level select part of 0x004c6c30)

void GSMBMenu::RenderLevelMenu()
{
    SetMenuCamera();
    g_graphics->EditMatrix(0).SetIdentity();
    int side = m_side == 0 ? 0 : 1;

    // The pads' frames: 1 not beaten, 2 beaten, 3 a dark level still
    // locked; the warp zones found show their pads and lines.
    for (size_t i = 0; i < m_levelItems.size(); ++i) {
        LevelMenuItem& item = m_levelItems[i];
        if ((item.flags & (LEVELITEM_WARP | LEVELITEM_BOSS | LEVELITEM_GLITCH)) == 0) {
            if (!g_chapter->Level((int)i, 0))
                continue;
            const ChapterLevel* level = g_chapter->Level((int)i, m_side);
            const LevelRecord* record = g_chapterData->Record((int)i, m_side);
            const LevelRecord* lightRecord = g_chapterData->Record((int)i, 0);
            if (!level)
                continue;
            if (level->warpId != -1 && level->warpId - 1 < (int)m_levelWarps.size()) {
                LevelMenuWarp& warp = m_levelWarps[level->warpId - 1];
                int found = (record->flags & LEVEL_FLAG8) != 0;
                if (warp.line)
                    warp.line->m_visible = found;
                if (warp.pad)
                    warp.pad->m_visible = found;
                if (LevelMenuItem* warpItem = ItemForLevel(warp.item - 1)) {
                    if (found)
                        warpItem->flags |= LEVELITEM_WARP_FOUND;
                    else
                        warpItem->flags &= ~LEVELITEM_WARP_FOUND;
                }
            }
            FlashElement* pad = item.pad[side];
            if (!pad)
                continue;
            if (record->time >= 1e8f) {
                if (side == 0)
                    pad->SetFrame(1);
                else
                    pad->SetFrame(lightRecord->time > level->par && g_darkUnlockAll == 0 ? 3 : 1);
            } else {
                pad->SetFrame(2);
            }
        } else if (item.flags & LEVELITEM_WARP_FOUND) {
            if (FlashElement* pad = item.pad[side])
                pad->Render();
        }
    }

    if (m_bandageText)
        m_bandageText->SetText(L"%ls: %i/%i", LocalizedText_Get(0x17), g_chapterData->Bandages(),
                               g_chapterData->MaxBandages(0));
    if (m_chapterPercent)
        m_chapterPercent->SetText(L"%ls: %i%ls", LocalizedText_Get(0x18),
                                  (int)ceil((double)(IsTehInternets(m_levelMenuChapter)
                                                          ? TehInternets_Percent(TehInternets_Picked())
                                                          : g_chapterData->ChapterPercent(0))),
                                  L"%");

    FlashLibraryInstance* menu = side == 0 ? m_levelMenu : m_levelMenuAlt;
    SetButtonIcons(m_levelLibrary, menu);
    menu->Render();

    // The bandage and A+ marks on the levels.
    size_t count = m_levelMenuChapter != 9 ? m_levelItems.size() : 20;
    for (size_t i = 0; i < count && i < m_levelItems.size(); ++i) {
        LevelMenuItem& item = m_levelItems[i];
        if (item.flags & (LEVELITEM_BOSS | LEVELITEM_WARP | LEVELITEM_GLITCH))
            continue;
        const FlashElement* pad = item.pad[side];
        if (!pad)
            continue;
        const LevelRecord* record = g_chapterData->Record((int)i, m_side);
        if (IsSuperMeatWorld(m_levelMenuChapter) && g_portalChapter && !g_portalChapter->Level((int)i)) {
            if (m_levelDisabled) {
                CopyPosition(m_levelDisabled, pad);
                m_levelDisabled->m_time = menu->m_time;
                m_levelDisabled->Render();
            }
            continue;
        }
        if ((record->flags & LEVEL_BANDAGE) && m_levelBandage) {
            CopyPosition(m_levelBandage, pad);
            m_levelBandage->Render();
        }
        const ChapterLevel* level = g_chapter->Level((int)i, m_side);
        if (level && level->par > record->time && m_levelA) {
            CopyPosition(m_levelA, pad);
            m_levelA->m_time = menu->m_time;
            m_levelA->Render();
        }
    }
    if (g_chapterData->IsGlitchOpen() && m_glitchPad && side == 0 && m_levelA) {
        CopyPosition(m_levelA, m_glitchPad);
        m_levelA->m_time = m_levelMenu->m_time;
        m_levelA->Render();
    }

    // Meat Boy.
    const FlashElement* selectedPad = nullptr;
    if (m_selectedItem)
        selectedPad = m_selectedItem->pad[side] ? m_selectedItem->pad[side] : m_selectedItem->pad[0];
    if (m_state == MENU_LEVELS_FALL) {
        if (selectedPad) {
            float pos[4];
            PadPosition(selectedPad, pos);
            memcpy(m_levelFallStart->m_position, pos, sizeof(float) * 3);
            m_levelFallStart->m_unk30 = pos[3];
        }
        m_levelFallStart->Render();
        if (!m_levelFallStart->IsPlaying())
            m_state = MENU_LEVELS;
    } else if (m_state == MENU_LEVELS || m_state == MENU_CHAPTER_INTRO || m_state == 0x14 ||
               m_state == MENU_LEVELS_BOSS_BEATEN || m_state == MENU_LEVELS_BOSS_OPENS) {
        m_levelIdle->Render();
    } else {
        if (selectedPad) {
            float pos[4];
            PadPosition(selectedPad, pos);
            memcpy(m_levelSelectBoy->m_position, pos, sizeof(float) * 3);
            m_levelSelectBoy->m_unk30 = pos[3];
        }
        m_levelSelectBoy->Render();
    }
    if (g_menuInputLock == 0 && (m_state == MENU_LEVELS_BOSS_BEATEN || m_state == MENU_LEVELS_BOSS_OPENS))
        RenderBossPad();
    if (m_levelPopup)
        m_levelPopup->Render();
    if (IsSuperMeatWorld(m_levelMenuChapter) && g_portal)
        g_portal->RenderBrowser();   // 0x004a0230
}

// The clip plays in the boss pad's place; when it ends the pad comes back
// with its new frame. After a beaten boss the game then goes on to the
// next open chapter by itself.
void GSMBMenu::RenderBossPad()
{
    bool beaten = m_state == MENU_LEVELS_BOSS_BEATEN;
    FlashElement* pad = m_side == 1 && m_bossPad[1] ? m_bossPad[1] : m_bossPad[0];
    FlashLibraryInstance* clip = beaten ? m_bossBeat : m_bossBreak;
    if (pad && clip) {   // the original does not check
        CopyPosition(clip, pad);
        clip->m_scale[0] = pad->m_scale[0];
        clip->m_scale[1] = pad->m_scale[1];
        pad->m_visible = 0;
        clip->Render();
        if (clip->IsPlaying())   // 0x005028e0
            return;
        pad->m_visible = 1;
        pad->SetFrame(beaten ? 3 : 2);   // 0x00501da0
    }
    m_state = MENU_LEVELS;
    if (!beaten) {
        g_bossPadOpened = 0;
        return;
    }
    m_worldChapter = NextChapter(1);   // inlined 0x004c19a0
    LeaveLevelMenu();                  // 0x004c8d80
    g_bossPadBeaten = 0;
}

// ---------------------------------------------------------------------------
// Starting a level

// 0x004c1270: select on a pad. Meat Boy jumps ("levelselect"); the menu's
// update starts the level when he lands (state 7).
void GSMBMenu::StartLevel()
{
    // TODO: the menu lock (DAT_0070ae40).
    if (m_state == MENU_LEVELS_START || m_state == MENU_LEVELS_FALL || g_bossPadBeaten == 1)
        return;
    g_levelIndex = m_selectedLevel;
    if (IsSuperMeatWorld(m_levelMenuChapter) &&
        (!g_portalChapter || !g_portalChapter->Level(m_selectedLevel)))
        return;   // 0x004c1950
    if (IsTehInternets(m_levelMenuChapter)) {
        const ChapterLevel* level = g_chapter->Level(m_selectedLevel, 0);
        std::string data;
        if (!level || !TehInternets_ReadLevel(level->file, &data))
            return;
    }
    m_returnItem = nullptr;
    uint32_t flags = m_selectedItem->flags;
    if (flags & (LEVELITEM_WARP | LEVELITEM_GLITCH)) {
        // A warp zone (or the glitch level, warp 4) found earlier: straight
        // in, with no record kept, and the menu music stops.
        m_returnItem = m_selectedItem;   // +0x8d4
        g_chapter->m_currentLevel = m_selectedLevel;   // 0x00476f40
        g_chapter->StartWarpFromMenu((flags & LEVELITEM_GLITCH) ? 4 : m_selectedItem->level);   // 0x00470010
        g_chapter->StopMusic();   // 0x00477180
        UnbindMenuKeys();         // 0x004c69b0
        return;
    }
    if (!(flags & LEVELITEM_BOSS)) {
        // A dark world level needs its light one's A+ first (unless
        // g_darkUnlockAll).
        if (m_side == 1 && g_darkUnlockAll == 0) {
            const ChapterLevel* level = g_chapter->Level(m_selectedLevel, 0, 0);
            const LevelRecord* record = g_chapterData->Record(m_selectedLevel, 0);
            if (level && record && level->par <= record->time)
                return;
        }
        if (m_boyTween.IsRunning())
            return;   // still hopping between pads
    }
    m_state = MENU_LEVELS_START;
    m_levelSelectBoy->Restart();   // 0x00503900
    UnbindMenuKeys();              // 0x004c69b0
}

// 0x004c7f90 (through 0x004c8100, on the loading thread): the loading
// clip ("gametransload") on black.
static void DrawLevelLoading()
{
    static const Color black = { 0.0f, 0.0f, 0.0f, 0.0f };   // DAT_0070af78
    g_graphics->SetViewportMode(0);
    g_d3dGraphics->ResetViewport(0);
    g_graphics->Clear(black, 1);
    g_graphics->SetViewportMode(1);
    g_d3dGraphics->ResetViewport(1);
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->SetRenderState(RS_ALPHAFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
    Matrix44 ortho;
    ortho.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);
    g_graphics->SetMatrix(3, &ortho);
    g_graphics->SetMatrixMode(0);
    g_graphics->EditMatrix(2).SetIdentity();
    g_graphics->EditMatrix(0).SetIdentity();
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 / 0x004fb240
    if (g_menu->m_gameTransLoad)
        g_menu->m_gameTransLoad->Render();
    g_cutSceneManager->DrawLoadingIcon();   // 0x00464400
}

// 0x004c8e80: the level is showing.
static void OnLevelShown(void*, int, int)
{
    g_menuInputLock = 0;
    OnLevelUncovered(nullptr, 0, 0);   // 0x00468d50
}

// 0x004c53e0: from the menu to the level.
static void EnterLevel()
{
    if (g_menu->m_unk1038 != 0) {
        g_game->ChangeState(GAMESTATE_GAME);   // a saved replay: ShowGame loads its level
        return;
    }
    int level = g_menu->m_selectedLevel;
    // (The boss's pad is gone by now, with the level select; the original
    // still reads its flags there.)
    char boss = (level == 99 || (g_menu->m_selectedItem && (g_menu->m_selectedItem->flags & LEVELITEM_BOSS))) ? 1 : 0;
    g_game->m_startingLevel = 1;
    // TODO: +0x350 = 1 (a short).
    g_game->m_bossLevel = boss;
    if (!boss) {
        g_game->ChangeState(GAMESTATE_GAME);   // 0x0046a5d0
        // TODO: 0x00476f40(level): the chapter's level.
        (void)level;
    } else {
        g_game->SetLevel(nullptr);     // 0x00469070
        if (g_game->m_state != GAMESTATE_GAME)
            g_game->ChangeState(GAMESTATE_GAME);
        g_chapter->StartBossLevel();   // 0x00471040
        g_game->m_bossLevel = 0;
    }
    g_game->m_startingLevel = 0;
    g_chapter->StopMusic();   // 0x00477180
    if (!boss)
        g_chapter->PlayLevelMusic();   // 0x00475d30
    // TODO: 0x0044c440 / 0x00458350 / 0x0044c470 (rich presence).
}

// 0x004c8bb0: the boss's intro has ended.
static void OnBossIntroDone(void*, int, int)
{
    g_menuInputLock = 0;
    g_chapter->DropBossIntro();   // 0x00470630
    EnterLevel();                 // 0x004c53e0
    g_game->m_startingLevel = 1;
    g_game->ChangeState(GAMESTATE_GAME);   // the level's layers, keys and HUD
    g_game->m_startingLevel = 0;
    g_game->m_levelStarting = 0;   // 0x00466960(0)
}

// 0x004c63f0
void GSMBMenu::StartBoss()
{
    g_chapter->PlayBossIntro(OnBossIntroDone);   // 0x00475660
    m_side = 10;
    m_selectedItem = m_bossItem;
    m_selectedLevel = 99;
}

// 0x004cd400 (through 0x004c8ec0): the screen is covered: load the level
// behind the loading clip, then uncover it.
static void OnLevelCovered(void*, int, int)
{
    g_engine->StartLoadingThread(&DrawLevelLoading);   // 0x004f85f0
    EnterLevel();
    Loader_WaitAll();   // 0x00511180
    if (g_menu->m_unk1038 == 1) {
        RenderLayer_Remove(g_menu);   // 0x004f4550
        g_menu->m_replays.LoadSelected();   // 0x004d1eb0
        g_game->StartReplay(0);             // 0x00469600
    }
    g_engine->StopLoadingThread();   // 0x004f8470
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = g_menu->m_gameTransOut;
    desc.onFinished = OnLevelShown;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    g_game->m_levelStarting = 0;      // 0x00466960(0)
}

// 0x004cd620 (through 0x004c8f60): the screen is covered: back to the
// chapter map behind the loading clip, then uncover it.
static void OnLevelLeftCovered(void*, int, int)
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = g_menu->m_gameTransOut;
    desc.onFinished = OnCoverDone;   // 0x004c8d70
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    g_engine->StartLoadingThread(&DrawLevelLoading);   // 0x004f85f0
    g_game->ChangeState(GAMESTATE_CHAPTERMAP);         // 0x0046a5d0(9)
    g_engine->StopLoadingThread();   // 0x004f8470
    g_game->m_levelStarting = 0;      // 0x00466960(0)
}

// 0x004cd040: covers the screen ("gametransin") to leave the level.
void GSuperMeatBoy::ReturnToChapterMap()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = g_menu->m_gameTransIn;
    desc.onFinished = OnLevelLeftCovered;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    m_levelStarting = 1;              // 0x00466960(1)
    g_menuInputLock = 1;              // DAT_0070ad00
}

// 0x004ccfc0: covers the screen ("gametransin").
void GSMBMenu::CoverForLevel()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_gameTransIn;
    desc.onFinished = OnLevelCovered;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    g_menuInputLock = 1;
}

static void OnPortalChapterCovered(void* arg, int, int)   // 0x004c8ea0
{
    static_cast<GSMBMenu*>(arg)->PortalChapterCovered();
}

// 0x004cd180
void GSMBMenu::OpenPortalChapter()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_gameTransIn;
    desc.onFinished = OnPortalChapterCovered;
    desc.arg = this;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    g_menuInputLock = 1;
    SelectLevel(0, 0);
}

// 0x004cd740
void GSMBMenu::PortalChapterCovered()
{
    g_engine->StartLoadingThread(&DrawLevelLoading);   // 0x004f85f0
    bool fetched = g_portal->FetchChapter();           // 0x004a0040
    g_engine->StopLoadingThread();                     // 0x004f8470
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_gameTransOut;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    g_menuInputLock = 0;
    if (!fetched)
        return;   // the browser is still up
    BindLevelMenuKeys();
    if (m_levelLibrary)
        m_levelLibrary->SetText("chaptername", "%s", g_portalChapter->name.c_str());
    RefreshLevelInfo();
}

// 0x004a0a00
void GSMBMenu::StartPortalLevel(int character)
{
    m_selectedLevel = 0;
    g_levelIndex = 0;
    g_game->SetCharacter(character >= 0 && character <= 28 ? character : 0);   // 0x004665c0
    CoverForLevel();   // 0x004ccfc0
}

// 0x004cdd00, state 7: Meat Boy has jumped: on to the level (or the
// character select).
void GSMBMenu::UpdateLevelStart()
{
    if (m_levelSelectBoy->IsPlaying())
        return;
    if (m_selectedItem->flags & LEVELITEM_BOSS) {
        StartBoss();       // 0x004c63f0
        HideLevelMenu();   // 0x004c1c80
        return;
    }
    // 0x004703e0: the character the level is played with, or whether the
    // player picks one. With more than one character unlocked the
    // character select comes first.
    int character = 0;
    bool pick = g_chapter->CharacterForLevel(&character) == 1;
    if (g_chapterData->m_flags < 2 || !pick) {
        CoverForLevel();
        g_game->SetCharacter(character);
    } else {
        OpenCharacterMenu();
    }
}

} // namespace SMB_1
