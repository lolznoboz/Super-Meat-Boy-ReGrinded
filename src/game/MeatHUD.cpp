// SuperMeatBoy\Src\MeatHUD.cpp
#include "engine/Audio.h"
#include "RaceMode.h"
#include "engine/Joystick.h"
#include "MeatHUD.h"
#include "CutSceneManager.h"
#include "SMBChapterData.h"
#include "SMBInstructions.h"
#include "SMBMenu.h"
#include "SMBPalette.h"
#include "SMBPortal.h"
#include "TehInternets.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/Input.h"
#include "engine/Log.h"
#include "engine/Matrix.h"
#include "engine/PopupMessage.h"
#include "engine/Keyboard.h"
#include "engine/Window.h"
#include "engine/Win32/File.h"

#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

GMeatHUD* g_hud = nullptr;   // DAT_007098d8

// The startup sequence: the save notice, then the two intro movies.
static FlashLibrary*         g_saveLibrary = nullptr;     // DAT_007098ec
static FlashLibraryInstance* g_saveClip = nullptr;        // DAT_007098f0
static FlashLibrary*         g_intro1Library = nullptr;   // DAT_007098dc
static FlashLibraryInstance* g_intro1Clip = nullptr;      // DAT_007098e0
static FlashLibrary*         g_intro2Library = nullptr;   // DAT_007098e4
static FlashLibraryInstance* g_intro2Clip = nullptr;      // DAT_007098e8

// DAT_006f635c: 1 outside dev mode until the first intro starts; what
// reads it is not rebuilt yet.
int g_beforeIntro = 0;

// HUD libraries and the clips taken from them.
static FlashLibrary*         g_popupLibrary = nullptr;    // DAT_0070991c
static FlashLibraryInstance* g_popupIdle = nullptr;       // DAT_00709920
static FlashLibraryInstance* g_popupIn = nullptr;         // DAT_00709924
static FlashLibraryInstance* g_popupOut = nullptr;        // DAT_00709928
static FlashLibraryInstance* g_popupPage = nullptr;       // DAT_00709934
static FlashElement*         g_popupButtonA = nullptr;    // DAT_0070992c
static FlashElement*         g_popupButtonB = nullptr;    // DAT_00709930
static int                   g_buttonAClip = -1;          // DAT_006f6184
static int                   g_buttonBClip = -1;          // DAT_006f6188
static FlashLibrary*         g_timerLibrary = nullptr;    // DAT_007098c0
static FlashLibraryInstance* g_timerHud = nullptr;        // DAT_007098c4
static FlashLibraryInstance* g_levelText = nullptr;       // DAT_007098c8
static FlashTextField*       g_timerTime = nullptr;       // DAT_007098cc
static FlashTextField*       g_levelName = nullptr;       // DAT_007098d0
static FlashLibrary*         g_hudsLibrary = nullptr;     // DAT_007098f4
static FlashLibraryInstance* g_replayHudXbox = nullptr;   // DAT_00709904
static FlashLibraryInstance* g_replayHudDemo = nullptr;   // DAT_00709900
static FlashLibraryInstance* g_portalHud = nullptr;       // DAT_007098fc
static FlashElement*         g_portalFun = nullptr;       // DAT_007098d4
static FlashLibraryInstance* g_replayViewer = nullptr;    // DAT_00709910
static FlashLibraryInstance* g_bandageGet = nullptr;      // DAT_00709908
static FlashLibraryInstance* g_gradeA = nullptr;          // DAT_00709914
static FlashLibraryInstance* g_levelComplete = nullptr;   // DAT_0070990c
static FlashLibraryInstance* g_replayHud = nullptr;       // DAT_007098f8 the replay HUD shown

static FlashLibrary* LoadLibrary(const char* path)
{
    std::string full = PlatformPath(path);
    return new FlashLibrary(full.c_str());
}

static void PutText(FlashLibrary* library, const char* name, int row)
{
    if (FlashTextField* field = library->FindTextField(name))
        field->SetText(LocalizedText_Get(row));
}

// 0x00461c90: the intro can be skipped with any key or pad button.
static int IntroSkipPressed(void*)
{
    if (g_keyboard && g_keyboard->m_anyDown == 1)
        return 1;
    return Input_AnyPadButton() ? 1 : 0;
}

// 0x00461610: after the second intro: free the intro and go to the title.
static void OnIntro2Finished(void*, int, int)
{
    FreeIntroLibraries();
    g_game->ChangeState(GAMESTATE_TITLE);
}

// 0x00460e10 (through 0x00461600): the second intro.
static void OnIntro1Finished(void*, int, int)
{
    if (g_game->m_devMode != 0)
        return;
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = g_intro2Clip;
    desc.onFinished = OnIntro2Finished;
    desc.skipPressed = IntroSkipPressed;
    desc.loadingText = 0;
    desc.showLayers = 1;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);
}

// 0x00461590: after the save notice: the first intro.
static void OnSaveNoticeFinished(void*, int, int)
{
    g_beforeIntro = 0;
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = g_intro1Clip;
    desc.onFinished = OnIntro1Finished;
    desc.skipPressed = IntroSkipPressed;
    desc.loadingText = 0;
    desc.showLayers = 1;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);
}

// ---------------------------------------------------------------------------
// The message box (popup.am)

// 0x00460a20 / 0x00460a00: the box's "ok" (space, enter) and "cancel"
// (escape) keys.
static void OnPopupAcceptKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        PopupMessage_Accept();   // 0x00454de0
}
static void OnPopupCancelKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        PopupMessage_Cancel();   // 0x00454e00
}

// 0x00460a40: the box goes up: the game's clips hold, and its keys are
// the only ones bound.
static void OnPopupShown(const PopupMessageDesc& desc)
{
    Flash_SetPaused(1);   // 0x00502ae0
    for (Joystick& pad : g_pads) {
        pad.SaveCallbacks(nullptr, nullptr);   // 0x00504d00
        pad.SetButtonCallback(PADBUTTON_A, OnPopupAcceptKey, (void*)desc.onAccept);
        pad.SetButtonCallback(PADBUTTON_B, OnPopupCancelKey, (void*)desc.onCancel);
    }
    if (g_keyboard) {
        g_keyboard->SaveCallbacks(nullptr);   // 0x004f6aa0
        g_keyboard->SetCallback(0x76, OnPopupAcceptKey, (void*)desc.onAccept);   // space
        g_keyboard->SetCallback(0x6c, OnPopupAcceptKey, (void*)desc.onAccept);   // enter
        g_keyboard->SetCallback(0x23, OnPopupCancelKey, (void*)desc.onCancel);   // escape
    }
    if (desc.onShown)
        desc.onShown(nullptr);
    g_popupIdle->Restart();
    g_popupIn->Restart();
    g_popupOut->Restart();
}

static void RenderPopup(void* arg, int state);
static void StepPopup(void*) {}   // 0x004618b0 (an empty function)

// 0x00460b30: the box is gone. The game's clips play on unless the game is
// paused, and the keys it took come back when `restoreKeys` is 1.
static void OnPopupHidden(int restoreKeys)
{
    if (g_game->m_state != GAMESTATE_PAUSED)
        Flash_SetPaused(0);
    if (restoreKeys == 1) {
        if (g_keyboard)
            g_keyboard->RestoreCallbacks(nullptr);   // 0x004f6bf0
        for (Joystick& pad : g_pads)
            pad.RestoreCallbacks(nullptr, nullptr);   // 0x00504e10
    }
    PopupMessage_SetHooks(RenderPopup, StepPopup);
}

// 0x00460bb0
static void OnPopupDismissed()
{
    Flash_SetPaused(0);
    PopupMessage_SetHooks(RenderPopup, StepPopup);
}

// 0x00461630: draws the box on the 853 x 480 camera: "popupin" until it
// ends (then the box is open), "popupidle", or "popupout" until it ends
// (then it is closed).
static void RenderPopup(void*, int state)
{
    // The original first releases the race mode's text entry lock
    // (DAT_0070acb4) for the draw.
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->SetRenderState(RS_ALPHAFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
    Matrix44 projection;
    projection.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);   // 0x00452780
    g_graphics->SetMatrix(3, &projection);
    g_graphics->SetMatrixMode(0);
    g_graphics->EditMatrix(2).SetIdentity();
    g_graphics->EditMatrix(0).SetIdentity();

    if (FlashTextField* field = g_popupLibrary->FindTextField("title"))
        field->SetText(L"%ls", PopupMessage_Title());
    if (FlashTextField* field = g_popupLibrary->FindTextField("info"))
        field->SetText(L"%ls", PopupMessage_Text());
    if (FlashTextField* field = g_popupLibrary->FindTextField("ok"))
        field->SetText(L"%ls", PopupMessage_OkText());
    if (FlashTextField* field = g_popupLibrary->FindTextField("cancel"))
        field->SetText(L"%ls", PopupMessage_CancelText());
    uint32_t flags = PopupMessage_Flags();
    g_popupButtonB->m_entry = (flags & POPUP_BUTTON_B) ? g_buttonBClip : -1;
    g_popupButtonA->m_entry = (flags & POPUP_BUTTON_A) ? g_buttonAClip : -1;

    // The box's sounds at a fixed volume (0x004fb230 / 0x004fb240; the
    // sound position DAT_006f6180 does not count then).
    AudioFixedVolumeScope fixedVolume;
    SetButtonIcons(g_popupLibrary, g_popupPage);   // 0x004ccd40
    if (state == POPUP_OPEN) {
        g_popupIdle->Render();
    } else if (state == POPUP_OPENING) {
        g_popupIn->Render();
        if (!g_popupIn->IsPlaying())
            PopupMessage_SetState(POPUP_OPEN);
    } else if (state == POPUP_CLOSING) {
        g_popupOut->Render();
        if (!g_popupOut->IsPlaying())
            PopupMessage_SetState(POPUP_CLOSED);
    }
}

// The intro's part of 0x0045f8c0.
static void PlayIntro()
{
    // The save notice and the two intro movies. Consoles show the Xbox 360's
    // notice, if new_gamedata.dat has it (not in the original).
#if defined(SMB_CONSOLE)
    const bool consoleNotice = File::Exists(PlatformPath("/Intro/save_console.am").c_str(), 0);
    g_saveLibrary = LoadLibrary(consoleNotice ? "/Intro/save_console.am" : "/Intro/save.am");
#else
    g_saveLibrary = LoadLibrary("/Intro/save.am");
#endif
    g_saveClip = g_saveLibrary->CreateInstance(0);
    g_intro1Library = LoadLibrary("/Intro/intro1.am");
    g_intro1Clip = g_intro1Library->CreateInstance(0);
    g_intro2Library = LoadLibrary("/Intro/intro2.am");
    g_intro2Clip = g_intro2Library->CreateInstance(0);

    // One of five "don't turn off the power" notices (0x00452f00 = rand
    // in [0, 4]).
    static const int kSaveInfoRows[5] = { 0xf1, 0xf2, 0xf3, 0xf4, 0xf5 };
    int pick = rand() % 5;
    PutText(g_saveLibrary, "saveinfo", kSaveInfoRows[pick]);
#if defined(SMB_CONSOLE)
    PutText(g_saveLibrary, "saveinfo", 0xcb);   // "autosavemsg"
#endif
    // The intro's captions: fields "a" to "m".
    static const char* const kCaptions[13] = { "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m" };
    for (int i = 0; i < 13; ++i)
        PutText(g_intro2Library, kCaptions[i], 0x6d + i);

    if (g_game->m_devMode == 0) {
        g_graphics->SetViewportMode(1);   // 0x004f9910
        CutSceneDesc desc;
        desc.width = 640.0f;
        desc.height = 480.0f;
        desc.fullSize = 1;
        desc.clip = g_saveClip;
        desc.onFinished = OnSaveNoticeFinished;
        desc.loadingText = 1;   // keeps the notice drawn while the rest loads
        desc.showLayers = 1;
        desc.clearScreen = 1;
        g_cutSceneManager->Play(desc);
    }
}

// 0x0045f8c0
GMeatHUD::GMeatHUD()
{
    if (SMB_PLAYER == 0)
        PlayIntro();
    else
        m_mode = MODE_GAME;   // the second player's game starts without one
    // TODO: device callbacks 0x00460980 / 0x004609e0 (0x004f3570 /
    // 0x004f3610).

    g_popupLibrary = LoadLibrary("/HUD/popup.am");
    g_popupLibrary->m_ignorePause = 1;
    g_popupIdle = g_popupLibrary->FindMovieClip("popupidle");
    g_popupIn = g_popupLibrary->FindMovieClip("popupin");
    g_popupOut = g_popupLibrary->FindMovieClip("popupout");
    g_popupPage = g_popupLibrary->FindMovieClip("page");
    FlashLibraryInstance* page = g_popupLibrary->FindMovieClip("page");
    FlashMovieClip* pageClip = (FlashMovieClip*)g_popupLibrary->Entry(page->m_entry);
    g_buttonAClip = g_popupLibrary->FindClipIndex("buttona");
    g_popupButtonA = pageClip->FindElement(g_buttonAClip);
    g_buttonBClip = g_popupLibrary->FindClipIndex("buttonb");
    g_popupButtonB = pageClip->FindElement(g_buttonBClip);
    delete page;
    PopupMessage_SetHooks(RenderPopup, StepPopup);   // 0x00454d20
    // The original's message box module calls these HUD functions
    // directly.
    PopupMessage_SetHudHooks(OnPopupShown, OnPopupHidden, OnPopupDismissed);

    g_timerLibrary = LoadLibrary("/HUD/timerhud.am");
    g_timerHud = g_timerLibrary->FindMovieClip("timerhud1");
    g_levelText = g_timerLibrary->FindMovieClip("leveltext");
    g_levelName = g_timerLibrary->FindTextField("levelname");
    g_timerTime = g_timerLibrary->FindTextField("time");
    if (g_timerTime)
        g_timerTime->SetText(L"0.0");

    g_hudsLibrary = LoadLibrary("/HUD/meathuds.am");
    g_replayHudXbox = g_hudsLibrary->FindMovieClip("replayhud_xbox");
    g_replayHudDemo = g_hudsLibrary->FindMovieClip("replayhuddemo");
    g_portalHud = g_hudsLibrary->FindMovieClip("portalhud");
    FlashMovieClip* portalClip = (FlashMovieClip*)g_hudsLibrary->Entry(g_portalHud->m_entry);
    g_portalFun = portalClip->FindElement(g_hudsLibrary->FindClipIndex("fun"));
    g_hudsLibrary->SetText("skip", "%s", "Skip Vote");
    g_replayViewer = g_hudsLibrary->FindMovieClip("replayviewer");
    g_bandageGet = g_hudsLibrary->FindMovieClip("bandageget");
    g_gradeA = g_hudsLibrary->FindMovieClip("gradea");
    g_levelComplete = g_hudsLibrary->FindMovieClip("lvlcomplete");
    PutText(g_hudsLibrary, "next", 0x30);
    PutText(g_hudsLibrary, "back", 0x50);
    PutText(g_hudsLibrary, "replay", 0x32);
    PutText(g_hudsLibrary, "save", 0x31);
    PutText(g_hudsLibrary, "restart", 0xc4);
    PutText(g_hudsLibrary, "back2", 10);
    m_bestText = g_hudsLibrary->FindTextField("time");
    m_timeText = g_hudsLibrary->FindTextField("par");
    m_bandageText = g_hudsLibrary->FindTextField("bandageget");
    m_levelDoneText = g_hudsLibrary->FindTextField("levelcompletetext");
    if (m_bandageText)
        m_bandageText->SetText(LocalizedText_Get(0x126));
    if (m_levelDoneText)
        m_levelDoneText->SetText(LocalizedText_Get(0x10));
    m_emitter = new FontEmitter(nullptr, g_font);
    g_hud = this;
}

// 0x00461bd0
void GMeatHUD::ShowIntro()
{
    m_mode = MODE_INTRO;
    RenderLayer_Add(this);
}

// 0x00461010
void GMeatHUD::Render()
{
    // TODO: 0x00452fa0 / 0x00452fc0 bracket this with a lock, and the
    // original returns at once when DAT_006f64b0 (HUD shown) is 0.
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 ... 0x004fb240
    if (m_mode == MODE_INTRO)
        m_mode = MODE_INTRO_DRAWN;
    if (m_mode == MODE_INTRO_DRAWN) {
        // Draws the title's "start" frame under the intro so the cut to
        // the title is seamless.
        if (g_menu)
            g_menu->DrawStartFrame();
        if (g_intro1Clip == nullptr)
            m_mode = MODE_GAME;
    } else if (m_mode == MODE_GAME) {
        if (g_intro1Clip == nullptr)
            m_mode = MODE_GAME;
    }

    if (m_mode == MODE_TIMER) {
        if (g_chapter->m_side > 1 || g_game->m_levelStarting == 1)
            return;
        g_graphics->ClearPixelStages();   // 0x004f2af0
        g_graphics->ClearTexGens();       // 0x004f2b10
        SetMenuCamera();
        g_levelText->Render();
        if (Race_Active() && g_race.twoPlayers)
            return;   // one clock for both, over the two pictures (RaceOverlay.h)
        if (Race_Active()) {
            // The race's clock. (The original writes it but leaves its panel
            // undrawn, so that the time is only seen on the end screen.)
            const int seconds = Race_CountingDown() ? 0 : (int)g_race.clock;
            if (g_timerTime)
                g_timerTime->SetText(L"%02d:%02d", seconds / 60, seconds % 60);
            g_timerHud->Render();
            return;
        }
        if (g_timerTime) {
            g_timerTime->SetText(L"%.02f", (double)m_time);
            if (g_window->Height() <= 480) {
                // 0x00500220: a little taller on small screens.
                g_timerTime->m_emitter->m_unk84 = 1.0f;
                g_timerTime->m_emitter->m_unk88 = 1.1f;
            }
        }
        g_timerHud->Render();
    } else if (m_mode == MODE_LEVEL_DONE || m_mode == MODE_LEVEL_DONE2) {
        if (g_chapter->m_side > 1)
            return;
        g_graphics->ClearPixelStages();
        g_graphics->ClearTexGens();
        SetMenuCamera();
        g_levelComplete->Render();
        const LevelRecord* record = g_chapterData->Record(-1, 0xb);   // 0x00479040
        const ChapterLevel* level = g_chapter->Level(-1, 0xb);        // 0x00470970
        if (g_levelPickups & 1)
            g_bandageGet->Render();
        if (level && record->time <= level->par && level->par != record->time)
            g_gradeA->Render();   // under the par time: A+
    }
    if (m_mode == MODE_REPLAY && g_replayHud && !Race_Active()) {
        g_graphics->ClearPixelStages();
        g_graphics->ClearTexGens();
        SetButtonIcons(g_hudsLibrary, g_replayHud);   // 0x004ccd40
        SetMenuCamera();
        if (m_bestText)
            m_bestText->SetText(L"%.02f", (double)m_time);
        if (!(g_menu && g_menu->m_unk1038 != 0)) {
            const ChapterLevel* level = g_chapter->Level(-1, 0xb);
            if (level && m_timeText)
                m_timeText->SetText(L"%.02f", (double)level->par);
        }
        if (g_portalFun && g_portal)   // the rating given, 7 none yet
            g_portalFun->SetFrame(g_portal->Rated() ? (int)g_portal->Rating() + 1 : 7);
        g_replayHud->Render();
    }
    if (g_instructions && !Race_Active())
        g_instructions->Render();   // 0x004d4740
}

// 0x00461cd0
void GMeatHUD::Update()
{
    UpdateUnlocks();
    if (m_timerStopped == 0)
        m_time += (float)g_engine->TimeStep();   // 0x004f9950
    if ((m_mode == MODE_INTRO_DRAWN || m_mode == MODE_GAME) && g_intro1Clip) {
        if (!g_intro1Clip->IsPlaying() && m_mode != MODE_GAME) {
            FreeIntroLibraries();   // 0x00460ce0
            m_mode = MODE_GAME;
        }
    }
    if (g_instructions)
        g_instructions->Update();   // 0x004d4b70
}

// The chapter and number in a level's file name ("1-4", "3-12x", "i-2";
// 'i' is chapter 9, 'b' chapter 7), the part of 0x004c1560 used here.
void ParseLevelFile(const char* file, int* chapter, int* number)
{
    char buf[32];
    strncpy_s(buf, file, _TRUNCATE);
    const char* second = buf;
    for (char* c = buf; *c; ++c) {
        if (*c == '-') {
            *c = 0;
            second = c + 1;
        } else if (*c == 'x' || *c == '.') {
            *c = 0;
        }
    }
    if (buf[0] == 'i')
        *chapter = 9;
    else if (buf[0] == 'b')
        *chapter = 7;
    else
        *chapter = atoi(buf);
    *number = atoi(second);
}

// 0x00461bb0
void GMeatHUD::ShowLevelName()
{
    m_mode = MODE_TIMER;
    if (g_game->m_devMode != 0)
        return;
    if (g_chapter->m_side > 1) {
        // No name in a warp zone: the band plays on from its last frames.
        // (Stopping it there instead left the empty band on screen in
        // every level after.)
        g_levelText->PlayFrom(100);   // 0x00501d30
        return;
    }
    if (g_menu && g_menu->m_unk1038 != 0) {
        g_levelName->SetText(LocalizedText_Get(0x32));
    } else if (IsSuperMeatWorld(g_chapter->m_chapter) && g_portal) {
        g_levelName->SetTextA("%s", g_portal->LevelName().c_str());   // 0x0049edf0
    } else if (Race_Active() || !(g_menu && g_menu->m_selectedItem && (g_menu->m_selectedItem->flags & LEVELITEM_BOSS))) {
        const ChapterLevel* level = g_chapter->Level(-1, 0xb);
        if (level && IsTehInternets(g_chapter->m_chapter)) {
            // Its files have all kinds of names.
            g_levelName->SetTextA("I-%i: %s", g_chapterData->CurrentLevel() + 1, level->name);
        } else if (level) {
            int chapter = 0, number = 0;
            ParseLevelFile(level->file, &chapter, &number);
            bool dark = strstr(level->file, "x") != nullptr;
            if (chapter == 9)
                g_levelName->SetTextA(dark ? "I-%ix: %s" : "I-%i: %s", number, level->name);
            else
                g_levelName->SetTextA(dark ? "%i-%ix: %s" : "%i-%i: %s", chapter, number, level->name);
        }
    }
    g_levelText->Restart();   // 0x00503900
}

// 0x00461b40
void GMeatHUD::ShowLevelComplete()
{
    m_mode = MODE_LEVEL_DONE;
    if (g_replayHudDemo)
        g_replayHudDemo->Restart();
    if (g_portalHud)
        g_portalHud->Restart();
    if (g_replayHudXbox)
        g_replayHudXbox->Restart();
    if (g_replayViewer)
        g_replayViewer->Restart();
    g_levelComplete->Restart();
    g_bandageGet->Restart();
    g_gradeA->Restart();
}

// 0x00461c20. TODO: the demo's HUD (0x004539c0).
void GMeatHUD::ShowReplayHud()
{
    m_mode = MODE_REPLAY;
    g_replayHud = IsSuperMeatWorld(g_chapter->m_chapter) && g_portalHud ? g_portalHud : g_replayHudXbox;
    if (g_menu && g_menu->m_unk1038 == 1)
        g_replayHud = g_replayViewer;
    if (g_replayHud)
        g_replayHud->Restart();
}

// 0x006f6190: each unlock message's library and text rows ("You Unlocked
// <who>", "From <game>").
struct UnlockInfo
{
    const char* library;
    int         who;
    int         from;   // -1: none
};
static const UnlockInfo kUnlockInfo[] = {
    { "/HUD/4bitunlocked.am",      0x10a, -1 },
    { "/HUD/8bitunlocked.am",      0x109, -1 },
    { "/HUD/gbunlocked.am",        0x108, -1 },
    { "/HUD/crabunlocked.am",      0x12c, 0x12d },
    { "/HUD/mechunlocked.am",      0x130, 0x131 },
    { "/HUD/cvunlocked.am",        0x10c, 0x11d },
    { "/HUD/rununlocked.am",       0x134, 0x135 },
    { "/HUD/aquunlocked.am",       0x132, 0x133 },
    { "/HUD/mineunlocked.am",      0x136, 0x137 },
    { "/HUD/vunlocked.am",         0x138, 0x139 },
    { "/HUD/ogmounlocked.am",      0x104, 0x11a },
    { "/HUD/jillunlocked.am",      0x10f, 0x125 },
    { "/HUD/kidunlocked.am",       0x10e, 0x124 },
    { "/HUD/flyunlocked.am",       0x10d, 0x120 },
    { "/HUD/meatninjaunlocked.am", 0x10b, -1 },
    { "/HUD/bgirlunlocked.am",     0x101, -1 },
    { "/HUD/intertetsunlocked.am", 0x13a, -1 },
    { "/HUD/dwunlocked.am",        0x2b,  -1 },
    { nullptr,                     -1,    -1 },      // the taunt (no library)
    // The console characters (not in the original's table).
    { "/HUD/gishunlocked.am",      0x114, 0x121 },
    { "/HUD/timunlocked.am",       0x106, 0x11b },
    { "/HUD/spelunkyunlocked.am",  0x105, 0x123 },
    { "/HUD/ccunlocked.am",        0x112, 0x11e },
    { "/HUD/nunlocked.am",         0x115, 0x122 },
    { "/HUD/intertetsunlocked.am", 0x102, -1 },      // Teh Internets
};

static int g_volumeBeforeUnlocks = 0;   // DAT_00709938

// 0x004614a0
void GMeatHUD::AfterUnlocks(void (*then)(void*, int, int))
{
    if (m_unlocks.empty()) {
        then(nullptr, 1, 0);
        return;
    }
    m_showUnlocks = 1;
    g_volumeBeforeUnlocks = g_musicVolume;
    m_afterUnlocks = then;
    Audio_SetMusicVolume(0);   // 0x004fc910
}

// 0x004618c0: between two messages.
static void OnUnlockShown(void*, int, int)
{
}

// The first part of 0x00461cd0.
void GMeatHUD::UpdateUnlocks()
{
    if (m_showUnlocks != 1)
        return;
    if (m_unlockClip && !g_cutSceneManager->IsActive()) {
        delete m_unlockClip;
        m_unlockClip = nullptr;
        delete m_unlockLibrary;
        m_unlockLibrary = nullptr;
        if (m_unlocks.empty()) {
            Audio_SetMusicVolume(g_volumeBeforeUnlocks);
            m_showUnlocks = 0;
            m_afterUnlocks(nullptr, 0, 0);
        }
    }
    if (m_unlocks.empty() || m_unlockClip)
        return;

    int message = m_unlocks.front();
    if (message == UNLOCK_MEATNINJA_TAUNT) {
        m_unlockClip = g_timerLibrary->FindMovieClip("meatninja");
        if (FlashTextField* field = g_timerLibrary->FindTextField("unlock")) {
            int pick = RandomInt(0, 125);   // 0x00452f00
            int row = pick < 25 ? 0x127 : pick < 50 ? 0x128 : pick < 75 ? 0x129 : pick < 100 ? 0x12a : 0x12b;
            field->SetText(LocalizedText_Get(row));
        }
    } else {
        const UnlockInfo& info = kUnlockInfo[message];
        m_unlockLibrary = LoadLibrary(info.library);
        m_unlockClip = m_unlockLibrary->FindMovieClip("cvunlock");
        if (FlashTextField* field = m_unlockLibrary->FindTextField("unlock"))
            field->SetText(LocalizedText_Get(0x5d), LocalizedText_Get(info.who));
        FlashTextField* from = m_unlockLibrary->FindTextField("info");
        if (from && info.from != -1)
            from->SetText(LocalizedText_Get(0x5e), LocalizedText_Get(info.from));
        if (!m_unlockClip) {
            delete m_unlockLibrary;
            m_unlockLibrary = nullptr;
        }
    }
    if (m_unlockClip) {
        CutSceneDesc desc;   // 0x00460390
        desc.width = 640.0f;
        desc.height = 480.0f;
        desc.fullSize = 1;
        desc.clip = m_unlockClip;
        desc.onFinished = m_unlocks.size() == 1 ? nullptr : OnUnlockShown;
        desc.skipPressed = IntroSkipPressed;   // 0x004618d0: any key or button
        desc.loadingText = 0;
        g_cutSceneManager->Play(desc);   // 0x00463f40
    }
    m_unlocks.erase(m_unlocks.begin());   // 0x00460f50
    // The original waits forever when the last message has no clip.
    if (!m_unlockClip && m_unlocks.empty()) {
        Audio_SetMusicVolume(g_volumeBeforeUnlocks);
        m_showUnlocks = 0;
        m_afterUnlocks(nullptr, 0, 0);
    }
}

// 0x00460ce0
void FreeIntroLibraries()
{
    delete g_intro2Clip;
    g_intro2Clip = nullptr;
    delete g_intro2Library;
    g_intro2Library = nullptr;
    delete g_intro1Clip;
    g_intro1Clip = nullptr;
    delete g_intro1Library;
    g_intro1Library = nullptr;
    delete g_saveClip;
    g_saveClip = nullptr;
    delete g_saveLibrary;
    g_saveLibrary = nullptr;
}

} // namespace SMB_1
