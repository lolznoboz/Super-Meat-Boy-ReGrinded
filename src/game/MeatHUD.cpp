// SuperMeatBoy\Src\MeatHUD.cpp
#include "MeatHUD.h"
#include "CutSceneManager.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/Input.h"
#include "engine/Keyboard.h"

#include <stdlib.h>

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

// 0x0045f8c0
GMeatHUD::GMeatHUD()
{
    // The save notice and the two intro movies.
    g_saveLibrary = LoadLibrary("/Intro/save.am");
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
    // TODO: 0x00454d20 registers the popup callbacks 0x00461630 / 0x004618b0.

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

// 0x00461010. Only the intro modes are rebuilt; the level timer (0xb),
// level complete (7, 9) and replay (0xd) screens are TODO.
void GMeatHUD::Render()
{
    // TODO: 0x00452fa0 / 0x00452fc0 bracket this with a lock, and the
    // original returns at once when DAT_006f64b0 (HUD shown) is 0.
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
    // TODO: 0x004d4740 (the instructions overlay) when not in a replay.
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
