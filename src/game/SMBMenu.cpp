// SuperMeatBoy\Src\SMBMenu.cpp (title screen part), with the library
// loads of the sub-menus it owns (SMBPopupMenu.cpp,
// SMBInternetChapterSel.cpp).
#include "SMBMenu.h"
#include "RaceMode.h"
#include "engine/Joystick.h"
#include "CutSceneManager.h"
#include "SMBChapterData.h"
#include "SMBPortal.h"
#include "TehInternets.h"
#include "engine/PopupMessage.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/GPUState.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/Loader.h"
#include "engine/Log.h"
#include "engine/UILabel.h"
#include "engine/Window.h"
#include "engine/Win32/UserProfile.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

namespace SMB_1 {

UILabel* g_versionLabel = nullptr;
int g_isDemo = 0;
int g_menuStartsLevel = 0;
int g_menuInputLock = 0;      // DAT_0070ad00
GSMBMenu* g_menu = nullptr;   // DAT_0070ac90
AudioCue* g_titleMusic = nullptr;   // DAT_0070ac9c
SoundInstance g_titleMusicInstance;   // DAT_0070adc0

// The title loop, unless it is already playing.
static void PlayTitleMusic()
{
    if (SMB_PLAYER == 0 && g_titleMusic && !g_titleMusicInstance.IsPlaying())
        g_titleMusic->Play(1, g_musicVolume, 0, &g_titleMusicInstance);
}

static FlashLibrary* LoadLibrary(const char* path)
{
    std::string full = PlatformPath(path);
    return new FlashLibrary(full.c_str());
}

// ---------------------------------------------------------------------------
// Sub-menu libraries. Each sub-menu object's Load (vtable slot 2) is only
// rebuilt as far as the libraries and clips it takes; their screens are TODO.

// ---------------------------------------------------------------------------

// 0x006848d0: the main menu's items (highlighted clip, clip, text field).
static const char* const kTitleItemNames[MAINMENU_COUNT][3] = {
    { "t_starttext2", "t_starttext", "starttext" },
    { "t_leadertext2", "t_leadertext", "leadertext" },
    { "t_stats2", "t_stats", "stats" },
    { "t_replays2", "t_replays", "replays" },
    { "t_helptext2", "t_helptext", "helptext" },
    { "t_unlock2", "t_unlock", "unlock" },
    { "t_returntext2", "t_returntext", "returntext" },
};

// 0x00684928: the pause menu's.
static const char* const kPauseItemNames[PAUSE_COUNT][3] = {
    { "t_starttext2", "t_starttext", "starttext" },
    { "t_charselect2", "t_charselect", "char" },
    { "t_maptext2", "t_maptext", "maptext" },
    { "t_unlock2", "t_unlock", "unlock" },
    { "t_leadertext2", "t_leadertext", "leadertext" },
    { "t_achevetext2", "t_achevetext", "achevetext" },
    { "t_helptext2", "t_helptext", "helptext" },
};

// 0x004be680
GSMBMenu::GSMBMenu()
{
    if (g_menu)
        FatalError("SMBMenu == NULL && \"Menu already created\"");   // an assert in the original
    // TODO: the menu's tween tables (DAT_0070ad60 ... DAT_0070af74), the
    // device callbacks 0x004c0c70 / 0x004c1080 and the sub-menu objects
    // themselves (credits, how to play, settings, replays,
    // statistics, online chapters, upsell, controls, character switch,
    // move on).
    TitlePopup_AddRef();
    m_internetChapters.Init();   // 0x004bc800
#if defined(SMB_CONSOLE)
    TehInternets_Scan();   // now rather than when the map opens
#endif
    m_upsell.Init();   // 0x004d03b0

    m_menuMeatBoyLibrary = LoadLibrary("/Menus/menumeatboy.am");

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
    FlashMovieClip* pauseClip = (FlashMovieClip*)m_pauseLibrary->Entry(m_pauseIdle->m_entry);   // 0x005016b0
    static const int kPauseBuildOrder[PAUSE_COUNT] = { 0, 2, 1, 5, 4, 6, 3 };
    for (int i : kPauseBuildOrder)
        BuildMenuItem(i, m_pauseLibrary, pauseClip, m_pauseItems, kPauseItemNames);
    m_pauseItems[0].element->m_entry = m_pauseItems[0].clipSelected;
    // A saved replay's pause menu uses the first four.
    for (int i = 0; i < 4; ++i)
        m_replayPauseItems[i] = m_pauseItems[i];
    m_replayPauseItems[0].element->m_entry = m_pauseItems[0].clipSelected;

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
        BuildMenuItem(i, m_titleLibrary, mainClip, m_mainItems, kTitleItemNames);
    m_mainItems[0].element->m_entry = m_mainItems[0].clipSelected;
    // "Help & options" uses the first five items of each menu.
    for (int i = 0; i < HELP_COUNT; ++i)
        m_titleHelpItems[i] = m_mainItems[i];
    m_titleHelpItems[0].element->m_entry = m_titleHelpItems[0].clipSelected;
    for (int i = 0; i < HELP_COUNT; ++i)
        m_pauseHelpItems[i] = m_pauseItems[i];
    m_titleHelpItems[0].element->m_entry = m_titleHelpItems[0].clipSelected;
    m_mainMenuButtonB = mainClip->FindElement(m_titleLibrary->FindClipIndex("buttonb"));
    m_mainMenuButtonBClip = m_mainMenuButtonB->m_entry;
    AudioCueDesc world;
    world.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    world.path = "audio/smbworldloop.wav";
    m_worldMusic = AudioCue::Create(world);
    AudioCueDesc title;
    title.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    title.path = "audio/smbtitleloop.wav";
    g_titleMusic = AudioCue::Create(title);
    // 0x004bed6b: the popups take their clips (vtable +0x08). TODO: the
    // upsell and "move on" popups.
    m_leaderboards.Init();
    m_credits.Init();
    m_howToPlay.Init();
    m_statistics.Init();
    m_settings.Init();
    m_replays.Init();
    m_controls.Init();
    m_charSwitch.Init();
    m_raceMenu.Init();
    g_menu = this;
}

// 0x004ca6f0: item `index` of a menu: its highlighted clip, its clip,
// the element of `clip` showing it, the element's y and its text field.
void GSMBMenu::BuildMenuItem(int index, FlashLibrary* library, FlashMovieClip* clip,
                             MainMenuItem* items, const char* const (*names)[3])
{
    MainMenuItem& item = items[index];
    item.clip = library->FindClipIndex(names[index][1]);
    item.clipSelected = library->FindClipIndex(names[index][0]);
    item.element = clip->FindElement(item.clip);
    item.y = item.element->m_position[1];
    item.text = library->FindTextField(names[index][2]);
}

// The menu screens all draw on the 853 x 480 camera.
void SetMenuCamera()
{
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);
    camera.Apply(2);
}

// The frame (from 1) of a button clip of `frames` frames that shows the
// button of the pad in use. The original's clips have the keyboard, an Xbox
// pad and a numbered pad; it uses the first two. A clip with more frames
// (not in the original) has the keyboard, Xbox 360, Xbox One, PS3 / PS4, PS
// Vita and PS5, then, only in accept and cancel buttons, the last three with
// X and O reversed, and at the end Switch and Wii U, which nothing uses.
static int ButtonFrame(int frames)
{
    enum { FRAME_KEYBOARD = 1, FRAME_XBOX360, FRAME_XBOXONE, FRAME_PS4, FRAME_VITA, FRAME_PS5,
           FRAME_PS4_REVERSED, FRAME_VITA_REVERSED, FRAME_PS5_REVERSED,
           FRAMES_ORIGINAL = 3, FRAMES_WITH_REVERSED = 11 };
    const int pad = Input_PromptPad();
    if (pad < 0)
        return FRAME_KEYBOARD;
    int frame = FRAME_XBOX360;
    if (frames > FRAMES_ORIGINAL) {
        const bool reversed = g_padAcceptWithO == 1 && frames >= FRAMES_WITH_REVERSED;
        if (pad == Platform::PAD_KIND_XBOXONE)
            frame = FRAME_XBOXONE;
        else if (pad == Platform::PAD_KIND_DUALSHOCK3 || pad == Platform::PAD_KIND_DUALSHOCK4)
            frame = reversed ? FRAME_PS4_REVERSED : FRAME_PS4;
        else if (pad == Platform::PAD_KIND_DUALSENSE)
            frame = reversed ? FRAME_PS5_REVERSED : FRAME_PS5;
    }
    return frame <= frames ? frame : frames;
}

// Shows the keyboard's or the pad's picture in button clip `name` wherever
// one of `clips` places it.
static void SetButtonIcon(FlashLibrary* library, FlashMovieClip* const* clips, int count, const char* name)
{
    const int button = library->FindClipIndex(name);
    if (button == -1)
        return;
    const float fps = library->Fps();
    const int frames = (int)(ClipLength(library->Entry(button)) * fps + 0.5f);
    const int frame = ButtonFrame(frames);
    // The original only sets the clip's first element.
    for (int c = 0; c < count; ++c) {
        for (int i = 0; FlashElement* element = clips[c]->FindElement(button, i); ++i) {
            // The middle of the frame: keys an editor cut a little short add
            // up to most of a frame over a longer clip.
            element->SetFrame(frame);
            element->m_time = ((float)frame - 0.5f) / fps;
            element->m_flipOffset = Input_PromptPad() >= 0 && strcmp(name, "buttona") == 0 ? -6.0f : 0.0f;
            element->m_flip = 1;
        }
    }
}

// The frames of the controls page, in order. Vita, Switch and Wii U are never
// shown. There are none with X and O reversed: jump and run stay on their
// buttons whatever the X/O Swap setting is.
enum ControlsFrame { CONTROLS_KEYBOARD = 1, CONTROLS_XBOX360, CONTROLS_XBOXONE, CONTROLS_PS3, CONTROLS_PS4,
                     CONTROLS_VITA, CONTROLS_PS5, CONTROLS_SWITCH, CONTROLS_WIIU };

static int FrameForControls()
{
    switch (Input_PromptPad()) {
    case -1:                            return CONTROLS_KEYBOARD;
    case Platform::PAD_KIND_XBOXONE:    return CONTROLS_XBOXONE;
    case Platform::PAD_KIND_DUALSHOCK3: return CONTROLS_PS3;
    case Platform::PAD_KIND_DUALSHOCK4: return CONTROLS_PS4;
    case Platform::PAD_KIND_DUALSENSE:  return CONTROLS_PS5;
    default:                            return CONTROLS_XBOX360;
    }
}

bool SetControlsPage(FlashLibrary* library, FlashLibraryInstance* instance, const char* name)
{
    enum { FRAMES_ORIGINAL = 2 };   // one picture, two frames long
    const int page = library->FindClipIndex(name);
    if (page == -1 || !instance || instance->m_entry == -1)
        return false;
    const float fps = library->Fps();
    const int frames = (int)(ClipLength(library->Entry(page)) * fps + 0.5f);
    if (frames <= FRAMES_ORIGINAL)
        return false;
    FlashElement* element = ((FlashMovieClip*)library->Entry(instance->m_entry))->FindElement(page, 0);
    if (!element)
        return false;
    int frame = FrameForControls();
    if (frame > frames)
        frame = frames;
    element->SetFrame(frame);
    element->m_time = ((float)frame - 0.5f) / fps;   // as in SetButtonIcon
    return true;
}

static const char* const kButtonClips[] = { "buttony", "buttona", "buttonax", "buttonb", "dwbutton" };

// 0x004ccd40
void SetButtonIcons(FlashLibrary* library, FlashLibraryInstance* instance)
{
    if (!instance || instance->m_entry == -1 || !library)
        return;
    FlashMovieClip* clip = (FlashMovieClip*)library->Entry(instance->m_entry);
    if (!clip)
        return;
    for (const char* name : kButtonClips)
        SetButtonIcon(library, &clip, 1, name);   // 0x004c1130
}

void SetAllButtonIcons(FlashLibrary* library)
{
    std::vector<FlashMovieClip*> clips;
    for (int i = 0; i < library->NumClips(); ++i) {
        FlashLibraryEntry* entry = library->Entry(i);
        if (entry && entry->m_type == FLASH_MOVIECLIP)
            clips.push_back((FlashMovieClip*)entry);
    }
    for (const char* name : kButtonClips)
        SetButtonIcon(library, clips.data(), (int)clips.size(), name);
}

// Whether the map stops at `chapter`: the original's 0x004798a0, and for
// chapter 9 also that one of its two worlds is offered.
static bool IsMapStop(int chapter)
{
    return g_chapterData->IsChapterUnlocked(chapter) &&
           (chapter != 9 || OnlineWorldOffered(WORLD_SUPERMEATWORLD) || OnlineWorldOffered(WORLD_TEHINTERNETS));
}

// 0x004cb220: a world map pad: frame 1 for an open chapter, 2 for a locked
// one.
static void SetPadFrame(FlashElement* pad, int chapter)
{
    if (!pad)
        return;
    pad->SetFrame(IsMapStop(chapter) ? 1 : 2);
}

// 0x004c8110
void GSMBMenu::DrawStartFrame()
{
    // TODO: 0x00452fa0 (the menu lock DAT_0070ae40) around this. The
    // sound position (DAT_006f79b8) does not count at a fixed volume.
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 ... 0x004fb240
    SetMenuCamera();
    g_graphics->EditMatrix(0).SetIdentity();
    m_start->m_time = 0.0f;
    m_start->Render();
}

// 0x004c6c30
void GSMBMenu::Render()
{
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 ... 0x004fb240
    switch (m_state) {
    case MENU_TITLE_START:
    case MENU_TITLE_STARTOUT:
    case MENU_TITLE_OUT:
    case MENU_MAIN:
    case MENU_TITLE_BACK:
        SetMenuCamera();
        g_graphics->EditMatrix(0).SetIdentity();
        SetButtonIcons(m_mainMenu->m_library, m_mainMenu);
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
    case MENU_WORLDMAP:
    case MENU_LEVELSELECT:
    case 0x15: {
        SetMenuCamera();
        g_graphics->EditMatrix(0).SetIdentity();
        // The pads show which chapters are open.
        static const int kPadChapters[8] = { 1, 2, 3, 4, 5, 6, 7, 9 };
        for (int i = 0; i < 8; ++i)
            SetPadFrame(m_worldPads[i], kPadChapters[i]);
        SetButtonIcons(m_worldLibrary, m_worldMap);
        m_worldMap->Render();
        if (m_state == MENU_WORLDMAP || m_state == 0x15)
            m_worldIdle->Render();
        else if (g_menuInputLock == 0)
            m_worldLevelSelect->Render();
        break;
    }
    case MENU_CHARACTERS:
    case MENU_CHARACTER_PICKED:
        RenderCharacterMenu();
        break;
    case MENU_LEVELS:
    case MENU_LEVELS_FALL:
    case MENU_CHAPTER_INTRO:
    case MENU_LEVELS_START:
    case 10:
    case 0x14:
    case 0x16:
    case 0x17:
        if (m_levelMenu && m_levelMenuAlt)
            RenderLevelMenu();
        break;
    case MENU_PAUSE:
    case MENU_PAUSE_IN:
    case MENU_PAUSE_OUT:
        SetMenuCamera();
        g_graphics->EditMatrix(0).SetIdentity();
        SetButtonIcons(m_pauseIdle->m_library, m_pauseIdle);
        if (m_state == MENU_PAUSE) {
            // The original sets DAT_0070acb0 around this draw, which flips
            // two of the file's symbols (0x24 and 0x39); see DrawElement.
            m_pauseIdle->Render();
            m_pauseOverlay->Render();
            if (!m_pauseOverlay->IsPlaying()) {
                // Another of the five overlays, at random.
                m_pauseOverlay->m_entry = m_overlayClips[RandomInt(0, 4)];
                m_pauseOverlay->Restart();
            }
        } else if (m_state == MENU_PAUSE_IN) {
            m_pauseIn->Render();
        } else {
            m_pauseOut->Render();
        }
        break;
    default:
        // TODO: the other menu screens.
        break;
    }
    // Last, the popup over the menu (vtable +0x1c).
    if (m_popup)
        m_popup->Render();
}

// 0x004cdd00 (the title, world map and level select states)
void GSMBMenu::Update()
{
    // TODO: the HUD messages (0x00457090), the profile sign-in checks.
    if (m_popup) {
        m_popup->Update();          // vtable +0x18
        if (m_popup->IsFinished())  // 0x004d1330
            m_popup = nullptr;
    }
    if (m_state == MENU_CHARACTER_PICKED && m_charSelect && !m_charSelect->IsPlaying()) {
        StartWithCharacter();   // 0x004c9b10
        m_state = MENU_CHARACTERS;
    }
    if (m_demoEnded && m_state == MENU_LEVELS_FALL) {
        m_upsell.Show(true);   // its vtable +0x0c
        m_demoEnded = false;
        return;
    }
    if (g_menuInputLock == 1 || m_state == 0x15)
        return;
    switch (m_state) {
    case MENU_LEVELS:
    case MENU_LEVELS_FALL:
    case MENU_LEVELS_START:
    case MENU_LEVELS_BOSS_OPENS:
    case MENU_LEVELS_BOSS_BEATEN:
        if (IsSuperMeatWorld(m_levelMenuChapter) && g_portal) {
            g_portal->UpdateBrowser();   // 0x004a11d0
            if (g_menuInputLock == 1)
                break;
        }
        m_boyTween.Update(g_engine ? (float)g_engine->TimeStep() : 0.0f);   // 0x004f9950
        UpdateMessages();
        if (m_state == MENU_LEVELS_START)
            UpdateLevelStart();
        break;
    case MENU_LEVELSELECT:
        if (!m_worldLevelSelect->IsPlaying() && g_menuInputLock == 0)
            EnterChapter();
        break;
    case MENU_TITLE_STARTOUT:
        if (!m_startOut->IsPlaying())
            ShowMainMenu(0);
        break;
    case MENU_TITLE_BACK:
        if (!m_titleBack->IsPlaying())
            g_game->ChangeState(GAMESTATE_MAINMENU);
        break;
    case MENU_TITLE_OUT:
        if (!m_titleOut->IsPlaying())
            StartGame();
        break;
    case MENU_PAUSE_IN:
        if (!m_pauseIn->IsPlaying()) {
            m_pauseIn->Restart();
            m_state = MENU_PAUSE;
        }
        break;
    case MENU_PAUSE_OUT:
        if (!m_pauseOut->IsPlaying()) {
            m_pauseOut->Restart();
            m_state = MENU_NONE;
            RenderLayer_Remove(this);
        }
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
    Pads_Reset();   // 0x00504db0 on the four pads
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
    // 0x004c8840(1): the player's pad is free again, and A or start on any
    // pad starts.
    PlayerPad_Reset();   // 0x00505040
    Pads_SetButtonCallback(PADBUTTON_A, OnTitleKey, nullptr);
    Pads_SetButtonCallback(PADBUTTON_START, OnTitleKey, nullptr);
    // TODO: the main menu items' clips (+0x5cc ...), the
    // "profile changed" popup, and when keepState is 0 restarting four
    // clips (0x00503900).
    if (keepState == 0)
        PlayTitleMusic();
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
    Pads_SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    Pads_SetButtonCallback(PADBUTTON_START, nullptr, nullptr);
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
    Pads_SetButtonCallback(PADBUTTON_A, OnMainMenuSelectKey, nullptr);
    Pads_SetPovCallback(PADPOV_DOWN, OnMainMenuDownKey, nullptr);
    Pads_SetPovCallback(PADPOV_UP, OnMainMenuUpKey, nullptr);
    if (keepState == 0) {
        m_mainMenu->Restart();
        PlayTitleMusic();
        RefreshMainMenuText();
        // TODO: the rich presence (0x00456f40, and 0x00456f70 when a
        // level start is pending).
    }
}

// 0x004caf60
void GSMBMenu::RefreshMainMenuText()
{
    static const int kTextRows[MAINMENU_COUNT] = { 0x47, 0x1d, 0x1f, 0x1e, 0x21, 0x13c, 0x5c };
    for (int i = 0; i < MAINMENU_COUNT; ++i) {
        if (kTextRows[i] >= 0 && m_mainItems[i].text)
            m_mainItems[i].text->SetText(LocalizedText_Get(
                i == MAINMENU_START && g_race.offered ? 0x13c : kTextRows[i]));   // "Race Mode"
    }
    // In the original "exit" takes the unlock item's place outside the demo.
    // Here that place is the Switch's "Race Mode" item, the last of its menu
    // (0x71000afd00), which has no "exit".
    m_mainItems[MAINMENU_EXIT].element->m_position[1] = m_mainItems[MAINMENU_EXIT].y;
    if (g_isDemo == 1 && m_mainItems[MAINMENU_UNLOCK].text)
        m_mainItems[MAINMENU_UNLOCK].text->SetText(LocalizedText_Get(0x48));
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
    if (m_mainSelection == -1)
        m_mainSelection = MAINMENU_COUNT - 1;
    m_mainItems[previous].element->m_entry = m_mainItems[previous].clip;
    m_mainItems[m_mainSelection].element->m_entry = m_mainItems[m_mainSelection].clipSelected;
}

// 0x71000b1864
void GSMBMenu::StartTwoPlayerRace(int chapter, int worlds, uint32_t flags, const int* picked, int randomCount)
{
    if (m_state != MENU_MAIN)
        return;
    Race_PrepareTwoPlayers(chapter, worlds, flags, picked, randomCount);
    m_state = MENU_TITLE_OUT;
}

// 0x004c0bc0
void GSMBMenu::MainMenuSelect()
{
    if (m_state != MENU_MAIN)
        return;
    switch (m_mainSelection) {
    case MAINMENU_START:
        g_menuStartsLevel = 0;
        if (g_race.offered)
            Race_Prepare();
        m_state = MENU_TITLE_OUT;   // "titleout", then the game
        if (!Race_Active())
            LoadWorldMapAhead();
        break;
    case MAINMENU_LEADERBOARDS:
        ShowLeaderboards();   // 0x004cbbb0
        break;
    case MAINMENU_STATS:
        ShowStatistics();   // 0x004cc630
        break;
    case MAINMENU_REPLAYS:
        if (g_isDemo == 1)
            m_upsell.Show(false);   // 0x004cc8f0
        else
            ShowReplays(0);         // 0x004cc1e0
        break;
    case MAINMENU_HELP:
        ShowTitleHelp();   // 0x004cc650
        break;
    case MAINMENU_UNLOCK:
        if (g_isDemo == 1)
            UnlockFullGame();   // 0x004539f0
        else
            OpenPopup(&m_raceMenu);
        break;
    case MAINMENU_EXIT:
        ConfirmExit();   // 0x004cbaa0
        break;
    default:
        break;
    }
}

// 0x004539f0 / 0x004669c0: the demo becomes the whole game, from the title.
void GSMBMenu::UnlockFullGame()
{
    g_isDemo = 0;
    g_chapterData->Reset();
    g_chapterData->Load(1);
    if (m_state == MENU_MAIN) {
        RefreshMainMenuText();
    } else {
        LeaveForTitle();   // 0x004cd5a0
    }
}

// 0x004c1410
void GSMBMenu::StartPressed()
{
    UserProfile* profile = CurrentProfile();
    // TODO: profile slot 5 (with 0).
    (void)profile;
    g_chapterData->Reset();
    g_chapterData->Load(1);
    g_game->ChangeState(GAMESTATE_MAINMENU);
    m_state = MENU_TITLE_STARTOUT;
    // TODO: DAT_0070ac8c = 0.

    // The profile's settings (PROFILESETTING0 / 1), clamped to 0..100; one
    // the profile does not have yet gets the default.
    g_musicVolume = kMusicVolumeDefault;
    g_soundVolume = kSoundVolumeDefault;
    UserProfile::Setting settings[2] = { { 0, 0 }, { 1, 0 } };
    profile->LoadSettings(settings, 2);
    int* values[2] = { &g_musicVolume, &g_soundVolume };
    for (int i = 0; i < 2; ++i) {
        int v = settings[i].value;
        if (v == -1)
            settings[i].value = *values[i];
        else if (v < 100)
            *values[i] = v < 0 ? 0 : v;
        else
            *values[i] = 100;
    }
    Audio_SetMusicVolume(g_musicVolume);   // 0x004fc910
    profile->SaveSettings(settings, 2);
}

// 0x004c1f20
void GSMBMenu::HideMainMenu()
{
    int previous = m_state;
    m_state = MENU_NONE;
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, nullptr, nullptr);
        g_keyboard->SetCallback(0x6c, nullptr, nullptr);
        g_keyboard->SetCallback(0x7f, nullptr, nullptr);
        g_keyboard->SetCallback(0x1f, nullptr, nullptr);
    }
    Pads_SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    Pads_SetPovCallback(PADPOV_UP, nullptr, nullptr);
    Pads_SetPovCallback(PADPOV_DOWN, nullptr, nullptr);
    if (m_unk1038 == 0 && previous != MENU_TITLE_BACK) {
        g_titleMusicInstance.Stop();
    }
}

// ---------------------------------------------------------------------------
// The world map (chapter select)

// 0x004cc9c0
void GSMBMenu::StartGame()
{
    // TODO: the online chapters' RemoteFolder (+0xaf8: 0x00458e90, a stub
    // that returns NULL on the PC, then 0x004bcd30).
    if (Race_Active()) {
        DropPopup();   // the race menu
        // The second player's game takes a while to load, a console seconds.
        const bool twoPlayers = g_race.twoPlayers;
        if (twoPlayers)
            g_engine->StartLoadingThread(&DrawLevelLoading);
        Race_Start();
        if (twoPlayers) {
            Loader_WaitAll();
            g_engine->StopLoadingThread();
        }
        return;
    }
    g_game->ChangeState(GAMESTATE_WORLDMAP);
    g_chapterData->UnlockChapter(1);
    g_chapterData->UnlockChapter(9);
    m_returnItem = nullptr;   // +0x8d4
    m_messages.clear();
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_worldTrans2;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
}

// 0x004cdba0
void GSMBMenu::UnloadWorldMap()
{
    // TODO: skipped while DAT_0070ad1c is set.
    delete m_worldIdle;
    m_worldIdle = nullptr;
    delete m_worldLevelSelect;
    m_worldLevelSelect = nullptr;
    delete m_worldMap;
    m_worldMap = nullptr;
    delete m_worldLibrary;   // 0x004ff110
    m_worldLibrary = nullptr;
}

// The libraries of the maps, and the rows with their names.
struct WorldMenu { const char* path; int nameRow; };
static const WorldMenu kWorldMenus[9] = {
    { "/Menus/worldmenu.am", 0xfb },       // 1 the forest
    { "/Menus/hworldmenu.am", 0xfc },      // 2 the hospital
    { "/Menus/fworldmenu.am", 0xfd },      // 3 the salt factory
    { "/Menus/hellworldmenu.am", 0xfe },   // 4 hell
    { "/Menus/rworldmenu.am", 0xff },      // 5 rapture
    { "/Menus/eworldmenu.am", 0x100 },     // 6 the end
    { "/Menus/bworldmenu.am", 0x101 },     // 7 the cotton alley
    { "/Menus/dworldmenu.am", 0x103 },     // 8 the demo's
    { "/Menus/i2worldmenu.am", -1 },       // 9 Super Meat World
};
static const WorldMenu kTehInternets = { "/Menus/iworldmenu.am", 0x102 };   // the 360's 9

static const WorldMenu& MenuOfWorld(int chapter, int world)
{
    return chapter == 9 && world == WORLD_TEHINTERNETS ? kTehInternets : kWorldMenus[chapter - 1];
}

void GSMBMenu::LoadWorldMapAhead(int chapter, int world)
{
    if (chapter == 0)
        chapter = m_worldChapter != 0 ? m_worldChapter : g_isDemo == 1 ? 8 : 1;
    if (chapter >= 1 && chapter <= 9)
        FlashLibrary_LoadAhead(PlatformPath(MenuOfWorld(chapter, world == -1 ? m_worldOnline : world).path).c_str());
}

// 0x004c5570
void GSMBMenu::LoadWorldMap(int chapter)
{
    if (m_worldChapter == 8 && g_isDemo == 0) {   // just unlocked
        UnloadWorldMap();
        m_worldChapter = 0;
    }
    if (m_worldChapter == 0) {
        chapter = g_isDemo == 1 ? 8 : 1;
    } else if (chapter != m_worldChapter) {
        UnloadWorldMap();
    }
    if (chapter == 7) {
        m_worldIdle = m_menuMeatBoyLibrary->FindMovieClip("idle2");
        m_worldLevelSelect = m_menuMeatBoyLibrary->FindMovieClip("levelselect2");
    } else {
        m_worldIdle = m_menuMeatBoyLibrary->FindMovieClip("idle");
        m_worldLevelSelect = m_menuMeatBoyLibrary->FindMovieClip("levelselect");
    }

    if (chapter >= 1 && chapter <= 9) {
        const WorldMenu& menu = MenuOfWorld(chapter, m_worldOnline);
        m_worldLibrary = FlashLibrary_Open(PlatformPath(menu.path).c_str());
        if (FlashTextField* name = m_worldLibrary->FindTextField("chaptername"))
            name->SetText(menu.nameRow >= 0 ? LocalizedText_Get(menu.nameRow) : L"Super Meat World");
    }

    m_worldMap = m_worldLibrary->FindMovieClip("worldmap");
    FlashLibraryInstance* icon = m_worldLibrary->FindMovieClip("chaptericon");
    FlashMovieClip* mapClip = (FlashMovieClip*)m_worldLibrary->Entry(m_worldMap->m_entry);
    char name[16];
    for (int i = 0; i < 8; ++i) {
        sprintf_s(name, "worldpad%d", i + 1);
        m_worldPads[i] = mapClip->FindElement(m_worldLibrary->FindClipIndex(name));
    }
    FlashElement* iconElement = mapClip->FindElement(icon->m_entry);
    delete icon;
    if (FlashTextField* text = m_worldLibrary->FindTextField("back"))
        text->SetText(LocalizedText_Get(10));
    if (FlashTextField* text = m_worldLibrary->FindTextField("select"))
        text->SetText(LocalizedText_Get(0xb7));
    // Meat Boy stands 15 above the chapter's icon.
    for (FlashLibraryInstance* boy : { m_worldIdle, m_worldLevelSelect }) {
        boy->m_position[0] = iconElement->m_position[0];
        boy->m_position[1] = iconElement->m_position[1] + 15.0f;   // DAT_006f7a5c
        boy->m_position[2] = iconElement->m_position[2];
        boy->m_unk30 = iconElement->m_unk30;
    }
    m_worldChapter = chapter;
    RefreshWorldMapText();
}

// 0x004cb0d0
void GSMBMenu::RefreshWorldMapText()
{
    // TODO: the rich presence chapter (DAT_006f79ac: 8 shows as 1, 9 as 8)
    // and 0x00456f50 / 0x00456f40.
    ChapterRecord& record = g_chapterData->Chapter(m_worldChapter);
    float percent = g_chapterData->ChapterPercent(m_worldChapter);
    int bandages = record.bandages;
    if (m_worldChapter == 9 && m_worldOnline == WORLD_TEHINTERNETS) {
        percent = TehInternets_Percent(-1);
        bandages = 0;
    }
    if (FlashTextField* text = m_worldLibrary->FindTextField("percent"))
        text->SetText(L"%ls: %i%ls", LocalizedText_Get(0x18), (int)ceil((double)percent), L"%");
    if (FlashTextField* text = m_worldLibrary->FindTextField("bandaids"))
        text->SetText(L"%i", bandages);
}

void GSMBMenu::OpenInternetChapters()
{
    TehInternets_Scan();
    if (!TehInternets_Chapters().empty()) {
        OpenPopup(&m_internetChapters);
        return;
    }
    PopupMessageDesc desc;   // 0x00454930
    desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A;   // 0x0e
    desc.title = LocalizedText_Get(0x102);
    desc.text = L"No chapters were found in\nLevels/TehInternets";
    desc.okText = LocalizedText_Get(4);
    desc.onAccept = PopupMessage_Close;   // 0x00454e50
    PopupMessage_Show(desc);              // 0x00454a20
}

// 0x004c8cd0: select on the world map.
static void OnWorldSelectKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    if (g_menu->m_state == MENU_LEVELSELECT || g_menu->m_state == 0x15)
        return;
    if (g_menu->m_worldChapter == 9 && g_menu->m_worldOnline == WORLD_TEHINTERNETS) {
        g_menu->OpenInternetChapters();
        return;
    }
    g_menu->PickChapter();
    PlayerPad()->SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    PlayerPad()->SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
    if (g_keyboard)
        g_keyboard->SetCallback(0x23, nullptr, nullptr);   // escape
}

// 0x004c99e0: back on the world map.
static void OnWorldBackKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_menu->LeaveWorldMap();
    PlayerPad()->SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    PlayerPad()->SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x23, nullptr, nullptr);
        g_keyboard->SetCallback(0x76, nullptr, nullptr);
        g_keyboard->SetCallback(0x6c, nullptr, nullptr);
    }
}

// 0x004c9050 / 0x004c9010: left / right on the world map.
static void OnWorldLeftKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED || g_menuInputLock != 0)
        return;
    if (g_menu->m_state == 7 || g_menu->m_state == 0x15)
        return;
    g_menu->UnbindWorldMapKeys();
    g_menu->ChangeChapter(0);
}
static void OnWorldRightKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED || g_menuInputLock != 0)
        return;
    if (g_menu->m_state == 7 || g_menu->m_state == 0x15)
        return;
    g_menu->UnbindWorldMapKeys();
    g_menu->ChangeChapter(1);
}

// 0x004c88d0
void GSMBMenu::BindWorldMapKeys()
{
    Joystick* pad = PlayerPad();
    pad->SetButtonCallback(PADBUTTON_A, OnWorldSelectKey, nullptr);
    pad->SetButtonCallback(PADBUTTON_B, OnWorldBackKey, nullptr);
    pad->SetPovCallback(PADPOV_LEFT, OnWorldLeftKey, nullptr);
    pad->SetPovCallback(PADPOV_RIGHT, OnWorldRightKey, nullptr);
    // (In a race X cycled its worlds, 0x004c9a60; the race here is set up
    // on the command line and skips the map.)
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnWorldSelectKey, nullptr);   // space
        g_keyboard->SetCallback(0x6c, OnWorldSelectKey, nullptr);   // enter
        g_keyboard->SetCallback(0x71, OnWorldSelectKey, nullptr);   // s
        g_keyboard->SetCallback(0x41, OnWorldLeftKey, nullptr);     // left
        g_keyboard->SetCallback(0x6d, OnWorldRightKey, nullptr);    // right
        g_keyboard->SetCallback(0x23, OnWorldBackKey, nullptr);     // escape
    }
}

// 0x004c6b30
void GSMBMenu::UnbindWorldMapKeys()
{
    Joystick* pad = PlayerPad();
    pad->SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    pad->SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
    for (int pov = 0; pov < JB_MAX_POV; ++pov)
        pad->SetPovCallback(pov, nullptr, nullptr);
    if (g_keyboard) {
        static const int kKeys[6] = { 0x76, 0x6c, 0x71, 0x41, 0x6d, 0x23 };
        for (int key : kKeys)
            g_keyboard->SetCallback(key, nullptr, nullptr);
    }
}

// 0x004cc940
void GSMBMenu::ShowWorldMap(int keepState)
{
    if (keepState == 0) {
        g_bossPadBeaten = 0;
        g_bossPadOpened = 0;
        TehInternets_Scan();
        if (m_worldChapter == 9 && !OnlineWorldOffered(m_worldOnline)) {
            // The setting or the save changed, or the chapters are gone.
            UnloadWorldMap();
            int other = m_worldOnline == WORLD_SUPERMEATWORLD ? WORLD_TEHINTERNETS : WORLD_SUPERMEATWORLD;
            if (OnlineWorldOffered(other))
                m_worldOnline = other;
            else
                m_worldChapter = NextChapter(1);
        }
        if (!m_worldLibrary)
            LoadWorldMap(m_worldChapter);
        RenderLayer_Add(this);
        if (m_worldMusic)
            m_worldMusic->Play(1, g_musicVolume, 0, &m_worldMusicInstance);
        RefreshWorldMapText();
    }
    BindWorldMapKeys();
    m_state = MENU_WORLDMAP;
    m_messages.clear();
}

// 0x004c2010
void GSMBMenu::HideWorldMap()
{
    UnloadWorldMap();
    RenderLayer_Remove(this);
    m_worldMusicInstance.Stop();
    UnbindWorldMapKeys();
    m_state = MENU_NONE;
}

// 0x004c19a0
int GSMBMenu::NextChapter(int direction) const
{
    int chapter;
    if (direction == 1) {
        chapter = m_worldChapter + 1;
        while (!IsMapStop(chapter)) {
            int next = chapter + 1;
            if (next == 8 || next == 0)
                next = chapter + 2;
            chapter = next > 9 ? 1 : next;
        }
    } else {
        chapter = m_worldChapter - 1;
        while (!IsMapStop(chapter)) {
            if (chapter == 0)
                chapter = 9;
            else if (--chapter == 8)
                chapter = 7;
        }
    }
    return chapter;
}

void GSMBMenu::NextMapStop(int direction, int* chapter, int* world) const
{
    static const int kOrder[2] = { WORLD_SUPERMEATWORLD, WORLD_TEHINTERNETS };
    *world = m_worldOnline;
    if (m_worldChapter == 9) {
        // To the other one, if it is on this side.
        int other = kOrder[direction == 1 ? 1 : 0];
        if (m_worldOnline != other && OnlineWorldOffered(other)) {
            *chapter = 9;
            *world = other;
            return;
        }
    }
    *chapter = NextChapter(direction);
    if (*chapter == 9 && m_worldChapter != 9) {
        int first = kOrder[direction == 1 ? 0 : 1], second = kOrder[direction == 1 ? 1 : 0];
        *world = OnlineWorldOffered(first) ? first : second;
    }
}

// 0x004c9590: the slide has ended.
static void OnChapterSlideIn(void*, int, int)
{
    g_menuInputLock = 0;
    g_menu->BindWorldMapKeys();
}

// 0x004c93c0 / 0x004c9480: the screen is covered: swap the chapter and
// slide back in.
static void OnChapterSlideOut(void* arg, int, int)
{
    int direction = (int)(intptr_t)arg;
    int chapter, world;
    g_menu->NextMapStop(direction, &chapter, &world);
    if (world != g_menu->m_worldOnline)
        g_menu->UnloadWorldMap();
    g_menu->m_worldOnline = world;
    g_menu->LoadWorldMap(chapter);
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = direction == 1 ? g_menu->m_worldRight2 : g_menu->m_worldLeft2;
    desc.onFinished = OnChapterSlideIn;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
}

// 0x004cd0c0
void GSMBMenu::ChangeChapter(int direction)
{
    int chapter = m_worldChapter, world = m_worldOnline;
    if (g_isDemo != 1)   // it has one stop, and looking for another never ends
        NextMapStop(direction, &chapter, &world);
    if (g_isDemo != 1 && (chapter != m_worldChapter || world != m_worldOnline)) {
        g_menuInputLock = 1;
        CutSceneDesc desc;   // 0x00460390 defaults
        desc.width = 640.0f;
        desc.height = 480.0f;
        desc.fullSize = 1;
        desc.clearScreen = 0;
        desc.clip = direction == 1 ? m_worldRight1 : m_worldLeft1;
        desc.onFinished = OnChapterSlideOut;
        desc.arg = (void*)(intptr_t)direction;   // the original has one callback each way
        LoadWorldMapAhead(chapter, world);
        g_cutSceneManager->Play(desc);
        return;
    }
    BindWorldMapKeys();
}

// 0x004c9a90: the screen is covered: back to the title.
static void OnLeftWorldMap(void*, int, int)
{
    g_menuInputLock = 0;
    g_menu->m_state = MENU_TITLE_BACK;
    Race_Stop();
    g_menu->m_titleBack->Restart();
    PlayTitleMusic();
}

// 0x004cd880
void GSMBMenu::LeaveWorldMap()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_worldTrans1;
    desc.onFinished = OnLeftWorldMap;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);
    // 0x004c69b0: every menu key off.
    for (int pov = 0; pov < JB_MAX_POV; ++pov)
        Pads_SetPovCallback(pov, nullptr, nullptr);
    static const int kButtons[5] = { PADBUTTON_A, PADBUTTON_X, PADBUTTON_B, PADBUTTON_Y, PADBUTTON_START };
    for (int button : kButtons)
        Pads_SetButtonCallback(button, nullptr, nullptr);
    if (g_keyboard) {
        static const int kKeys[12] = { 0x7f, 0x1f, 0x41, 0x6d, 0x76, 0x6c,
                                       0x43, 0x6f, 0x1b, 0x71, 0x23, 0x83 };
        for (int key : kKeys)
            g_keyboard->SetCallback(key, nullptr, nullptr);
    }
}

} // namespace SMB_1
