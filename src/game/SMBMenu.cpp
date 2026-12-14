// SuperMeatBoy\Src\SMBMenu.cpp (title screen part), with the library
// loads of the sub-menus it owns (SMBPopupMenu.cpp,
// SMBInternetChapterSel.cpp, SMBLeaderBoard.cpp).
#include "SMBMenu.h"
#include "CutSceneManager.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/GPUState.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/UILabel.h"
#include "engine/Window.h"

#include <stdio.h>

namespace SMB_1 {

UILabel* g_versionLabel = nullptr;
int g_isDemo = 0;
int g_menuStartsLevel = 0;
int g_menuInputLock = 0;      // DAT_0070ad00
GSMBMenu* g_menu = nullptr;   // DAT_0070ac90
AudioCue* g_titleMusic = nullptr;   // DAT_0070ac9c

static FlashLibrary* LoadLibrary(const char* path)
{
    std::string full = PlatformPath(path);
    return new FlashLibrary(full.c_str());
}

// ---------------------------------------------------------------------------
// Sub-menu libraries. Each sub-menu object's Load (vtable slot 2) is only
// rebuilt as far as the libraries and clips it takes; their screens are TODO.

// 0x004d05b0: the popup library the popup menus share (reference counted).
static FlashLibrary* g_titlePopupLibrary = nullptr;   // DAT_0070af88
static int           g_titlePopupRefs = 0;            // DAT_0070af90

static void TitlePopup_AddRef()
{
    if (!g_titlePopupLibrary) {
        g_titlePopupLibrary = LoadLibrary("/Menus/titlepopup.am");
        g_titlePopupLibrary->m_ignorePause = 1;
    }
    ++g_titlePopupRefs;
}

// 0x004bc800: the online chapter list's loading screen.
static FlashLibrary* g_chapterLoadLibrary = nullptr;

static void InternetChapterSel_Load()
{
    FlashLibrary* lib = LoadLibrary("/Menus/iloading.am");
    g_chapterLoadLibrary = lib;
    lib->m_ignorePause = 1;
    lib->FindMovieClip("loadchapter");
    lib->FindMovieClip("loadchapterload");
    lib->FindMovieClip("loadin");
    lib->FindMovieClip("loadout");
    lib->FindMovieClip("loadidle");
    // TODO: 0x004d2480(5) builds the five rows ("selectbar", "name%i",
    // "time%i") and the button captions (rows 1 to 5, 0x102).
}

// 0x004d03b0: the upsell ("buy the game") popup.
static void Upsell_Load()
{
    FlashLibrary* lib = LoadLibrary("/Menus/buyscreen.am");
    lib->m_ignorePause = 1;
    lib->FindMovieClip("idle1");
    lib->FindMovieClip("in");
    lib->FindMovieClip("out");
    lib->FindMovieClip("popupin");
    lib->FindMovieClip("popupout");
    FlashLibraryInstance* idle = lib->FindMovieClip("popupidle");
    FlashLibrary* outro = LoadLibrary("/Intro/demooutro.am");
    outro->m_ignorePause = 1;
    outro->CreateInstance(0);
    FlashLibrary* overlay = LoadLibrary("/Menus/buyoverlay.am");
    overlay->m_ignorePause = 1;
    overlay->CreateInstance(0);
    int sadFace = lib->FindClipIndex("sadface");
    FlashMovieClip* clip = (FlashMovieClip*)lib->Entry(idle->m_entry);
    clip->FindElement(sadFace);
}

// 0x004bd5c0
static void LeaderBoard_Load()
{
    FlashLibrary* lib = LoadLibrary("/Menus/leaderboard.am");
    lib->m_ignorePause = 1;
    lib->FindMovieClip("leaderboard");
    lib->FindMovieClip("leaderboardload");
    lib->FindMovieClip("leaderboardin");
    lib->FindMovieClip("leaderboardout");
    lib->FindMovieClip("page");
    // TODO: the rows ("selectbar" and the per-row fields and clips) and
    // the captions.
}

// ---------------------------------------------------------------------------

// 0x004be680
GSMBMenu::GSMBMenu()
{
    if (g_menu)
        FatalError("SMBMenu == NULL && \"Menu already created\"");   // an assert in the original
    // TODO: the menu's tween tables (DAT_0070ad60 ... DAT_0070af74), the
    // device callbacks 0x004c0c70 / 0x004c1080 and the sub-menu objects
    // themselves (leaderboard, credits, how to play, settings, replays,
    // statistics, online chapters, upsell, controls, character switch,
    // move on).
    TitlePopup_AddRef();
    InternetChapterSel_Load();
    Upsell_Load();

    m_menuMeatBoyLibrary = LoadLibrary("/Menus/menumeatboy.am");
    LeaderBoard_Load();

    m_transLibrary = LoadLibrary("/Menus/menutrans.am");
    m_menuTransIn = m_transLibrary->FindMovieClip("menutransin");
    m_menuTransOut = m_transLibrary->FindMovieClip("menutransout");
    m_gameTransIn = m_transLibrary->FindMovieClip("gametransin");
    m_gameTransOut = m_transLibrary->FindMovieClip("gametransout");
    m_gameTransLoad = m_transLibrary->FindMovieClip("gametranload");
    m_worldTrans1 = m_transLibrary->FindMovieClip("worldtrans1");
    m_worldTrans2 = m_transLibrary->FindMovieClip("worldtrans2");
    m_worldRight1 = m_transLibrary->FindMovieClip("worldright1");
    m_worldRight2 = m_transLibrary->FindMovieClip("worldright2");
    m_worldLeft1 = m_transLibrary->FindMovieClip("worldleft1");
    m_worldLeft2 = m_transLibrary->FindMovieClip("worldleft2");

    m_pauseLibrary = LoadLibrary("/Menus/pausemenu.am");
    m_pauseIdle = m_pauseLibrary->FindMovieClip("idle1");
    m_pauseIn = m_pauseLibrary->FindMovieClip("pausein");
    m_pauseOut = m_pauseLibrary->FindMovieClip("pauseout");
    static const char* const kOverlays[5] = { "overlay1", "overlay2", "overlay3", "overlay5", "overlay6" };
    for (int i = 0; i < 5; ++i)
        m_overlayClips[i] = m_pauseLibrary->FindClipIndex(kOverlays[i]);
    m_pauseOverlay = m_pauseLibrary->FindMovieClip("overlay1");
    if (FlashTextField* text = m_pauseLibrary->FindTextField("pausetext"))
        text->SetText(LocalizedText_Get(0x15));
    m_pauseLibrary->m_ignorePause = 1;
    // TODO: 0x004ca6f0 x7 builds the pause menu's items.

    m_titleLibrary = LoadLibrary("/Menus/titlescreen.am");
    m_mainMenu = m_titleLibrary->FindMovieClip("mainmenu1");
    m_mainMenu2 = m_titleLibrary->FindMovieClip("mainmenu1");
    m_titleBack = m_titleLibrary->FindMovieClip("titleback");
    m_start = m_titleLibrary->FindMovieClip("start");
    m_startOut = m_titleLibrary->FindMovieClip("startout");
    m_titleOut = m_titleLibrary->FindMovieClip("titleout");
    g_versionLabel = new UILabel(&g_defaultLabelStyle);
    // The original formats "version %s" with the version string into a
    // shared buffer (0x0044b7e0) and widens it (0x0044bc70).
    g_versionLabel->SetText(L"version 1.2.5");
    g_versionLabel->SetAlignment(1);
    g_versionLabel->SetPosition((float)g_window->Width() * -0.48f,
                                (float)g_window->Height() * 0.93f * -0.5f);
    g_versionLabel->Show();

    // From here the export loses the constructor (it takes a free for a
    // function that does not return); the rest is from the disassembly,
    // 0x004bf3bf to 0x004bf689.
    if (FlashTextField* text = m_titleLibrary->FindTextField("startbutton"))
        text->SetText(LocalizedText_Get(0x16));
    FlashMovieClip* mainClip = (FlashMovieClip*)m_titleLibrary->Entry(m_mainMenu->m_entry);   // 0x005016b0
    static const int kBuildOrder[MAINMENU_COUNT] = { 0, 1, 4, 6, 2, 3, 5 };
    for (int i : kBuildOrder)
        BuildMainMenuItem(i, m_titleLibrary, mainClip, m_mainItems);
    m_mainItems[0].element->m_entry = m_mainItems[0].clipSelected;
    for (int i = 0; i < 5; ++i)
        m_pauseCopyItems[i] = m_mainItems[i];
    m_pauseCopyItems[0].element->m_entry = m_pauseCopyItems[0].clipSelected;
    // TODO: two more item arrays (+0x748 and +0x770) are copied from other
    // menus here.
    m_mainMenuButtonB = mainClip->FindElement(m_titleLibrary->FindClipIndex("buttonb"));
    AudioCueDesc world;
    world.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    world.path = "audio/smbworldloop.wav";
    m_worldMusic = AudioCue::Create(world);
    AudioCueDesc title;
    title.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    title.path = "audio/smbtitleloop.wav";
    g_titleMusic = AudioCue::Create(title);
    g_menu = this;
}

// 0x004ca6f0: item `index` of the main menu, from the names at 0x006848d0.
void GSMBMenu::BuildMainMenuItem(int index, FlashLibrary* library, FlashMovieClip* clip,
                                 MainMenuItem* items)
{
    static const char* const kNames[MAINMENU_COUNT][3] = {
        { "t_starttext2", "t_starttext", "starttext" },
        { "t_leadertext2", "t_leadertext", "leadertext" },
        { "t_stats2", "t_stats", "stats" },
        { "t_replays2", "t_replays", "replays" },
        { "t_helptext2", "t_helptext", "helptext" },
        { "t_unlock2", "t_unlock", "unlock" },
        { "t_returntext2", "t_returntext", "returntext" },
    };
    MainMenuItem& item = items[index];
    item.clip = library->FindClipIndex(kNames[index][1]);
    item.clipSelected = library->FindClipIndex(kNames[index][0]);
    item.element = clip->FindElement(item.clip);
    item.y = item.element->m_position[1];
    item.text = library->FindTextField(kNames[index][2]);
}

// The menu screens all draw on the 853 x 480 camera.
static void SetMenuCamera()
{
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);
    camera.Apply(2);
}

// 0x004c8110
void GSMBMenu::DrawStartFrame()
{
    // TODO: 0x00452fa0 (the menu lock DAT_0070ae40), 0x004fb230 and
    // 0x00502d70(DAT_006f79b8) around this.
    SetMenuCamera();
    g_graphics->EditMatrix(0).SetIdentity();
    m_start->m_time = 0.0f;
    m_start->Render();
}

// 0x004c6c30
void GSMBMenu::Render()
{
    switch (m_state) {
    case MENU_TITLE_START:
    case MENU_TITLE_STARTOUT:
    case MENU_TITLE_OUT:
    case MENU_MAIN:
    case MENU_TITLE_BACK:
        SetMenuCamera();
        g_graphics->EditMatrix(0).SetIdentity();
        // TODO: 0x004ccd40 picks the keyboard or pad icons for the
        // "buttony", "buttona", "buttonax", "buttonb" and "dwbutton" clips.
        if (m_state == MENU_TITLE_START)
            m_start->Render();
        else if (m_state == MENU_TITLE_STARTOUT)
            m_startOut->Render();
        else if (m_state == MENU_TITLE_OUT)
            m_titleOut->Render();
        else if (m_state == MENU_MAIN) {
            m_mainMenu->Render();
            g_versionLabel->SetPosition((float)g_window->Width() * -0.48f,
                                        (float)g_window->Height() * 0.93f * -0.5f);
            g_versionLabel->Draw();
        }
        else
            m_titleBack->Render();
        break;
    default:
        // TODO: the other menu screens.
        break;
    }
}

// 0x004cdd00 (title states only)
void GSMBMenu::Update()
{
    switch (m_state) {
    case MENU_TITLE_STARTOUT:
        if (!m_startOut->IsPlaying())
            ShowMainMenu(0);
        break;
    case MENU_TITLE_BACK:
        if (!m_titleBack->IsPlaying())
            g_game->ChangeState(GAMESTATE_MAINMENU);
        break;
    case MENU_TITLE_OUT:
        // TODO: 0x004cc9c0 starts the game (the chapter select, state 10,
        // or the level the menu was asked to start) once "titleout" ends.
        break;
    default:
        break;
    }
}

// 0x004c9930: space / enter on the title.
static void OnTitleKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    // TODO: the original first makes sure a profile is signed in
    // (0x00505030), and signs one in otherwise.
    g_menu->StartPressed();
}

// 0x004cc260
void GSMBMenu::ShowTitle(int keepState)
{
    // TODO: 0x00453cf0
    if (keepState == 0) {
        m_state = MENU_TITLE_START;
        RenderLayer_Add(this);
        g_game->ShowGameLayers();
    }
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnTitleKey, nullptr);   // space
        g_keyboard->SetCallback(0x6c, OnTitleKey, nullptr);   // enter
    }
    // TODO: 0x004c8840(1), the main menu items' clips (+0x5cc ...), the
    // "profile changed" popup, and when keepState is 0 restarting four
    // clips (0x00503900) and starting the menu music (0x004fbd00).
}

// 0x004c1e40
void GSMBMenu::HideTitle()
{
    m_state = MENU_TITLE_STARTOUT;
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, nullptr, nullptr);
        g_keyboard->SetCallback(0x6c, nullptr, nullptr);
    }
    RenderLayer_Remove(this);
    // TODO: the pad bindings (0x00504c80).
}

// 0x004c9690 / 0x004c9850 / 0x004c9730: the main menu's keys.
static void OnMainMenuSelectKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->MainMenuSelect();
}
static void OnMainMenuDownKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->MainMenuDown();
}
static void OnMainMenuUpKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->MainMenuUp();
}

// 0x004cc780
void GSMBMenu::ShowMainMenu(int keepState)
{
    // TODO: 0x00453cf0
    g_menuInputLock = 0;   // DAT_0070ad00
    if (keepState == 0) {
        m_state = MENU_MAIN;
        RenderLayer_Add(this);
        m_unk1038 = 0;
    }
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnMainMenuSelectKey, nullptr);   // space
        g_keyboard->SetCallback(0x6c, OnMainMenuSelectKey, nullptr);   // enter
        g_keyboard->SetCallback(0x1f, OnMainMenuDownKey, nullptr);     // down
        g_keyboard->SetCallback(0x7f, OnMainMenuUpKey, nullptr);       // up
    }
    // TODO: the same on each pad (0x00504c80 / 0x00504cc0).
    if (keepState == 0) {
        m_mainMenu->Restart();
        // TODO: the title music (0x004fbd00) unless music is playing
        // (0x004fb900).
        RefreshMainMenuText();
        // TODO: the rich presence (0x00456f40, and 0x00456f70 when a
        // level start is pending).
    }
}

// 0x004caf60
void GSMBMenu::RefreshMainMenuText()
{
    static const int kTextRows[MAINMENU_COUNT] = { 0x47, 0x1d, 0x1f, 0x1e, 0x21, -1, 0x5c };
    for (int i = 0; i < MAINMENU_COUNT; ++i) {
        if (kTextRows[i] >= 0 && m_mainItems[i].text)
            m_mainItems[i].text->SetText(LocalizedText_Get(kTextRows[i]));
    }
    if (g_isDemo == 1) {
        m_mainItems[MAINMENU_EXIT].element->m_position[1] = m_mainItems[MAINMENU_EXIT].y;
        if (m_mainItems[MAINMENU_UNLOCK].text)
            m_mainItems[MAINMENU_UNLOCK].text->SetText(LocalizedText_Get(0x48));
    } else {
        // No unlock item: "exit" takes its place.
        m_mainItems[MAINMENU_EXIT].element->m_position[1] = m_mainItems[MAINMENU_UNLOCK].y;
        if (m_mainItems[MAINMENU_UNLOCK].text)
            m_mainItems[MAINMENU_UNLOCK].text->SetText(L"");
    }
    if (FlashTextField* text = m_titleLibrary->FindTextField("cancel"))
        text->SetText(L"");
    if (FlashTextField* text = m_titleLibrary->FindTextField("select"))
        text->SetText(LocalizedText_Get(0xb7));
    m_mainMenuButtonB->m_entry = -1;   // no "back" button on the main menu
}

// 0x004c2230
void GSMBMenu::MainMenuDown()
{
    if (m_state != MENU_MAIN)
        return;
    int previous = m_mainSelection;
    ++m_mainSelection;
    if (m_mainSelection == MAINMENU_UNLOCK && g_isDemo == 0)
        ++m_mainSelection;
    if (m_mainSelection == MAINMENU_COUNT)
        m_mainSelection = 0;
    m_mainItems[previous].element->m_entry = m_mainItems[previous].clip;
    m_mainItems[m_mainSelection].element->m_entry = m_mainItems[m_mainSelection].clipSelected;
}

// 0x004c0e70
void GSMBMenu::MainMenuUp()
{
    if (m_state != MENU_MAIN)
        return;
    int previous = m_mainSelection;
    --m_mainSelection;
    if (m_mainSelection == MAINMENU_UNLOCK && g_isDemo == 0)
        --m_mainSelection;
    if (m_mainSelection == -1)
        m_mainSelection = MAINMENU_COUNT - 1;
    m_mainItems[previous].element->m_entry = m_mainItems[previous].clip;
    m_mainItems[m_mainSelection].element->m_entry = m_mainItems[m_mainSelection].clipSelected;
}

// 0x004c0bc0
void GSMBMenu::MainMenuSelect()
{
    if (m_state != MENU_MAIN)
        return;
    switch (m_mainSelection) {
    case MAINMENU_START:
        g_menuStartsLevel = 0;
        m_state = MENU_TITLE_OUT;   // "titleout", then the game (TODO)
        break;
    case MAINMENU_LEADERBOARDS:
        // TODO: 0x004cbbb0 opens the leaderboards.
        Log_Printf(g_engineLog, "TODO: leaderboards");
        break;
    case MAINMENU_STATS:
        // TODO: 0x004cc630 opens the stats.
        Log_Printf(g_engineLog, "TODO: stats");
        break;
    case MAINMENU_REPLAYS:
        // TODO: 0x004cc1e0(0) opens the replays (0x004cc8f0 in the demo).
        Log_Printf(g_engineLog, "TODO: replays");
        break;
    case MAINMENU_HELP:
        // TODO: 0x004cc650 opens how to play.
        Log_Printf(g_engineLog, "TODO: help");
        break;
    case MAINMENU_UNLOCK:
        // 0x004539f0: the demo's unlock (clears the demo flag and
        // reloads, 0x004669c0, TODO).
        g_isDemo = 0;
        break;
    case MAINMENU_EXIT:
        // The original asks first (0x004cbaa0: a message box with rows
        // 0xb8 / 0xb9 and the yes / no rows 4 / 5) and quits on yes
        // (0x004c8e70). The message box is TODO, so this quits at once.
        g_game->RequestQuit();
        break;
    default:
        break;
    }
}

// 0x004c1410
void GSMBMenu::StartPressed()
{
    // TODO: profile setup (0x00505030 slots 5, 0x13, 0x12), 0x0047ae20,
    // 0x004799a0(1) and loading the profile's settings.
    g_game->ChangeState(GAMESTATE_MAINMENU);
    m_state = MENU_TITLE_STARTOUT;
}

} // namespace SMB_1
