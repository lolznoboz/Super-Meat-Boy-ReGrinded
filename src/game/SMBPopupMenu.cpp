// SuperMeatBoy\Src\SMBPopupMenu.cpp: the menus' popup screens.
#include "SMBPopupMenu.h"
#include "Achievements.h"
#include "engine/Joystick.h"
#include "ReplayRecorder.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "ConsoleCharacters.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/PopupMessage.h"

#include <stdio.h>

namespace SMB_1 {

FlashLibrary* g_titlePopupLibrary = nullptr;   // DAT_0070af88
static int    g_titlePopupRefs = 0;            // DAT_0070af90

static FlashLibrary* LoadLibrary(const char* path)
{
    std::string full = PlatformPath(path);   // 0x00453d80
    FlashLibrary* library = new FlashLibrary(full.c_str());   // 0x004fd200
    library->m_ignorePause = 1;
    return library;
}

// 0x004d05b0
void TitlePopup_AddRef()
{
    if (!g_titlePopupLibrary)
        g_titlePopupLibrary = LoadLibrary("/Menus/titlepopup.am");
    ++g_titlePopupRefs;
}

// Puts `text` (used as the format, as the original does) in field `name`.
static void PutText(FlashLibrary* library, const char* name, const wchar_t* text)
{
    if (FlashTextField* field = library->FindTextField(name))   // 0x00501a60
        field->SetText(text);                                  // 0x00503c90
}

static void PutRow(FlashLibrary* library, const char* name, int row)
{
    PutText(library, name, LocalizedText_Get(row));   // 0x00452fd0
}

void PutTextA(FlashLibrary* library, const char* name, const char* text)
{
    if (FlashTextField* field = library->FindTextField(name))
        field->SetTextA(text);   // 0x00503c40
}

// ---------------------------------------------------------------------------
// SMBPopupMenu

// The base part of the popups' constructors (0x004ce490 ... 0x004ce720).
SMBPopupMenu::SMBPopupMenu()
{
    m_title = LocalizedText_Get(0x16);   // "Press Start" until Init
}

// 0x004cfac0
void SMBPopupMenu::Load(const char* path, const char* idleName)
{
    if (!path) {
        TitlePopup_AddRef();   // 0x004d05b0
        m_library = g_titlePopupLibrary;
    } else {
        m_library = LoadLibrary(path);
        if (!m_library)
            return;
    }
    m_idle = m_library->FindMovieClip(idleName);   // 0x00501800
    m_out = m_library->FindMovieClip("out");
    m_in = m_library->FindMovieClip("in");
}

// 0x004d1110: escape closes the popup.
static void OnPopupMenuCloseKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBPopupMenu*>(arg)->Close();
}

// 0x004cf380
void SMBPopupMenu::Open()
{
    m_flags = (m_flags & 0xfffffc01) | 1;
    // TODO: in the race mode (DAT_0070aca8) only the racer's pad.
    for (int i = 0; i < PAD_COUNT; ++i) {
        g_pads[i].SaveCallbacks(&m_savedButtons[i], &m_savedPovs[i]);
        if ((m_flags & 0xffc00) == 0x400)
            g_pads[i].SetButtonCallback(PADBUTTON_B, OnPopupMenuCloseKey, this);   // 0x004d1110
    }
    if (g_keyboard) {
        g_keyboard->SaveCallbacks(&m_savedKeys);   // 0x004f6aa0
        if ((m_flags & 0xffc00) == 0x400)
            g_keyboard->SetCallback(0x23, OnPopupMenuCloseKey, this);   // escape
    }
    m_state = POPUPMENU_IN;
    if (m_idle)
        m_idle->Restart();   // 0x00503900
    if (m_out)
        m_out->Restart();
    if (m_in)
        m_in->Restart();
    if (m_loop)
        m_loop->Restart();
    PutText(m_library, "title", m_title);
    PutRow(m_library, "select", 0xb7);   // "Select"
    PutRow(m_library, "ok", 4);          // "Ok"
    PutRow(m_library, "back", 10);       // "Back"
}

// 0x004cfd60
void SMBPopupMenu::Close()
{
    m_state = POPUPMENU_OUT;
    for (int i = 0; i < PAD_COUNT; ++i) {
        g_pads[i].SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
        g_pads[i].RestoreCallbacks(&m_savedButtons[i], &m_savedPovs[i]);
    }
    if (g_keyboard) {
        g_keyboard->SetCallback(0x23, nullptr, nullptr);
        g_keyboard->RestoreCallbacks(&m_savedKeys);   // 0x004f6bf0
    }
}

// 0x004cff40
void SMBPopupMenu::Finish()
{
    m_flags &= 0xfffffc00;
    m_state = POPUPMENU_DONE;
}

// 0x004d0e10
void SMBPopupMenu::Render()
{
    if ((m_flags & 0x3ff) == 0)
        return;
    g_graphics->SetRenderState(RS_SRCBLEND, 4);    // 0x004f2dc0
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);   // 0x005047e0
    camera.Apply(2);                                                  // 0x00504750
    FlashLibraryInstance* clips[4] = { m_idle, m_in, m_out, m_loop };
    for (FlashLibraryInstance* clip : clips) {
        if (clip)
            SetButtonIcons(clip->m_library, clip);   // 0x004ccd40
    }
    if (m_state == POPUPMENU_IN) {
        if (m_in) {
            m_in->Render();
            if (m_in->IsPlaying())   // 0x005028e0
                return;
        }
        m_state = POPUPMENU_IDLE;
    } else if (m_state == POPUPMENU_OUT) {
        if (m_out) {
            m_out->Render();
            if (m_out->IsPlaying())
                return;
        }
        Finish();
    } else if ((m_flags & 0xfff00000) == 0x100000) {
        if (m_loop) {
            m_loop->Render();
            if (!m_loop->IsPlaying())
                m_loop->Restart();
        }
    } else if (m_idle) {
        m_idle->Render();
    }
}

// ---------------------------------------------------------------------------
// Credits

// 0x004d0320
void SMBCreditMenu::Init()
{
    Load(nullptr, "creditsidle");
    m_title = LocalizedText_Get(0x23);   // "Credits"
}

// 0x004bbef0: the Xbox credits' fields (titlepopup.am does not have all of
// them); `withTitle` 1 also puts the game's name in "title".
void PutXboxCredits(FlashLibrary* library, int withTitle)
{
    PutTextA(library, "before", "Before");
    PutTextA(library, "after", "After");
    if (withTitle == 1)
        PutTextA(library, "title", "Super Meat Boy!");
    PutTextA(library, "title2", "Team Meat");
    PutTextA(library, "title3", "Xbox LIVE Arcade Team");
    PutTextA(library, "cr1", "Edmund McMillen\nArt / Design");
    PutTextA(library, "ch2", "Tommy Refenes\nCode / Design");
    if (g_oldSaveFound == 0) {
        PutTextA(library, "cr3", "Ridiculon\n  David \"Scattle\" Scatliffe\n Laura Shigihara\nMusical score");
        PutTextA(library, "t_danny", "");
    } else {
        PutTextA(library, "cr3", "danny Baranowsky\nMusical score");
    }
    PutTextA(library, "cr4", "Jordan Fehr\nSound Effects");
    PutTextA(library, "cr5", "Announcer Voice: Wiggly Check\nGuitars: Logan Antelman, Peter Trentacoste");
    PutTextA(library, "cr6",
             "Warp zone art by:\n\nAdam Saltsman, Kyle Pulver, Anna Anthropy,\nAmon26, Sparky, Mike Roush,\n"
             "David Scatliffe, Messhof, Phil Fish,\nDerek Yu, Ben Ruiz, Terry Cavanagh,\n"
             "David Hellman, Matt Thorson, Jason Rohrer");
    PutTextA(library, "cr7",
             "\nTeam Meat thanks:\nTom Fulp, Jeff Roberts, Jon Blow, Danielle,\n"
             "Tom, Kim and Jamie Refenes, Jamie Baldwin\nKevin Hathaway, Will Stamper, Matthew, Andrew, Adam,\n"
             "Dan A, Jerry Holkins, Simon Carless, Meggan Scavio,\nJ Holmes, James ID, Ben Ruiz, Wiggly, Evil,\n"
             "Acacia, Anthony Carboni, Kyle G, Kyle P, Geoff Kosirog,\nMolly \"the muse\" McLarty, Myron M., OCremix,\n"
             "All of our friends and family and the fans who made\nmeat boy \"super\"!\n\nExtra Special thanks to:\n"
             "Gaijin Games, Messhof, Matt Thorson, Anna Anthropy,\nKayin O'Reilly, MetaNet, Cactus, 2d boy, Derek Yu \n"
             "The Behemoth and Blink Works");
    PutTextA(library, "cr8", "\nProducer:\nTest Lead:\nTest Manager:\nRelease Manager:\nBusiness Development:");
    PutTextA(library, "cr9", "\nKevin Hathaway\nPaul Loynd\nMatt Golz\nJosh Mulanax\nChristian Matsumori");
    PutTextA(library, "cr10",
             "\n*Special Thanks*\n\nTed Woolsey, Oliver Miyashita, Kevin Salcedo\nMac Smith, Doug McBride, Mark Yeend");
    PutTextA(library, "cr11",
             "\nProgram Manager:\nProgram Manager:\nLoc engineer:\nLoc engineer:\nTest Lead:\nTest Lead:\n"
             "Translation PM:\nTranslation PM:\nDeveloper:");
    PutTextA(library, "cr12",
             "\nShinya Muto\nMalika Kherfi\nMaosha Shi\nMichael Ivory\nJulien Chergui\nHiroyasu Mimura\n"
             "Magali Lucchini\nLizzy Untermann\nTakashi Sasaki");
    PutTextA(library, "cr13",
             "\nVMC Testing\n\nVMC Test Manager:   Scott R. Griffiths\nVMC Senior Test Lead:   Cala Posey\n"
             "VMC MAT Tester:   Justin Davis\nVMC Test Lead:   Ian Doble\nVMC Test Lead:   Wes McDaniel\n"
             "VMC Senior Tester:   Chris Mears\n\nVMC Testers:\nGregory Blake\nBrandon Carey\nDavid Cleeton\n"
             "Brianna Gerrish\nCarlton Hagler\nBrian McCarty");
    PutTextA(library, "title4", "Localization");
}

// 0x004ceff0: the four names, with the newer soundtrack's credit when
// the old one is not in use.
void SMBCreditMenu::Open()
{
    SMBPopupMenu::Open();
    wchar_t text[256];
    FlashTextField* danny = m_library->FindTextField("danny");
    if (g_oldSaveFound == 0) {
        swprintf(text, 255, L"Ridiculon\nDavid \"Scattle\" Scatliffe\nLaura Shigihara\n\n%ls",
                 LocalizedText_Get(0x81));   // 0x004d1420; "Music"
        if (danny)
            danny->SetText(text);
        PutText(m_library, "dannytitle", L"");
        swprintf(text, 255, L"%ls - %ls", LocalizedText_Get(0x119), LocalizedText_Get(0x82));   // "Jordan Fehr", "Sound Effects"
        PutText(m_library, "jordan", text);
    } else {
        swprintf(text, 255, L"%ls - %ls", LocalizedText_Get(0x118), LocalizedText_Get(0x81));   // "Danny Baranowsky", "Music"
        if (danny)
            danny->SetText(text);
        PutText(m_library, "dannytitle", L"");
        PutRow(m_library, "jordan", 0x119);
    }
    PutRow(m_library, "jordantitle", 0x82);
    // The first time, "danny" moves 40 down (its position is still 0, 0).
    if (danny && danny->m_emitter) {
        float* position = danny->m_emitter->m_position;
        if (position[0] == 0.0f && position[1] == 0.0f)
            position[1] += 40.0f;   // 0x004555e0
    }
    PutRow(m_library, "tommy", 0x116);        // "Tommy Refenes"
    PutRow(m_library, "tommytitle", 0x80);    // "Design / Programming"
    PutRow(m_library, "ed", 0x117);           // "Edmund McMillen"
    PutRow(m_library, "edtitle", 0x7f);       // "Design / Art"
    PutXboxCredits(m_library, 0);
}

// ---------------------------------------------------------------------------
// How to play

// 0x004d0340
void SMBHowToPlayMenu::Init()
{
    Load(nullptr, "howtoidle");
    m_title = LocalizedText_Get(0x22);   // "How to Play"
}

// ---------------------------------------------------------------------------
// Controls

// 0x004d02c0
void SMBControlsMenu::Init()
{
    Load(nullptr, "howidle");
    delete m_idle;   // the original deletes it through its vtable
    m_idle = nullptr;
    m_padIdle = g_titlePopupLibrary->FindMovieClip("howidle");
    m_keyboardIdle = g_titlePopupLibrary->FindMovieClip("how2idle");
    m_idle = m_padIdle;
    m_title = LocalizedText_Get(0xb6);   // "Controls"
}

// 0x004cef50: the keyboard picture's captions.
void SMBControlsMenu::Open()
{
    SMBPopupMenu::Open();
    PutRow(m_library, "move", 0x1c);   // "Move"
    PutRow(m_library, "run", 0x1a);    // "Run / Special"
    PutRow(m_library, "jump", 0x1b);   // "Jump"
}

// 0x004d1350: the pad's picture while the current player uses a pad
// (0x00505010 on DAT_0070c0f8). TODO: profiles and pads are not rebuilt,
// so it is always the keyboard's.
void SMBControlsMenu::Update()
{
    m_idle = m_keyboardIdle;
}

// 0x004d0db0
void SMBControlsMenu::Render()
{
    m_idle = m_keyboardIdle;
    SMBPopupMenu::Render();
}

// ---------------------------------------------------------------------------
// Switch character

// DAT_006f7a70: the thirteen faces: their element ("char<row>-<column>"),
// the character (and the m_flags bit that unlocks it) and its name's row.
struct CharSwitchFace
{
    FlashLibraryInstance* element;
    int                   character;
    int                   nameRow;
};
static CharSwitchFace g_charSwitchFaces[13] = {
    { nullptr, 0x00, 0x107 },   // Meat Boy
    { nullptr, 0x0b, 0x10c },   // Commander Video
    { nullptr, 0x10, 0x10d },   // Flywrench
    { nullptr, 0x18, 0x104 },   // Ogmo
    { nullptr, 0x12, 0x10f },   // Jill
    { nullptr, 0x16, 0x10e },   // The Kid
    { nullptr, 0x17, 0x12c },   // HeadCrab
    { nullptr, 0x15, 0x130 },   // Josef
    { nullptr, 0x0a, 0x132 },   // Naija
    { nullptr, 0x0c, 0x134 },   // Runman
    { nullptr, 0x13, 0x138 },   // Captain Viridian
    { nullptr, 0x0e, 0x136 },   // Steve
    { nullptr, 0x07, 0x10b },   // Meat Ninja
};
static const int kCharSwitchFaces = 13;

// Not in the original: with only the console characters (the Characters
// setting), a replaced PC character's face picks its console one. The
// faces' pictures are the PC ones.
static void SetCharSwitchSet()
{
    static const struct { int pc, console, nameRow; } kSwaps[] = {
        { 0x17, 0x08, 0x114 },   // HeadCrab -> Gish
        { 0x0a, 0x1d, 0x106 },   // Naija -> Tim
        { 0x0c, 0x09, 0x105 },   // Runman -> Spelunky
        { 0x13, 0x0f, 0x112 },   // Captain Viridian -> Pink Knight
        { 0x0e, 0x11, 0x115 },   // Steve -> The Ninja
    };
    static CharSwitchFace pcFaces[kCharSwitchFaces];
    static bool saved = false;
    if (!saved) {
        for (int i = 0; i < kCharSwitchFaces; ++i)
            pcFaces[i] = g_charSwitchFaces[i];
        saved = true;
    }
    for (int i = 0; i < kCharSwitchFaces; ++i) {
        g_charSwitchFaces[i].character = pcFaces[i].character;
        g_charSwitchFaces[i].nameRow = pcFaces[i].nameRow;
        if (g_characterSet != CHARSET_CONSOLE)
            continue;
        for (const auto& swap : kSwaps) {
            if (swap.pc == pcFaces[i].character) {
                g_charSwitchFaces[i].character = swap.console;
                g_charSwitchFaces[i].nameRow = swap.nameRow;
            }
        }
    }
}

// 0x004d0100
void SMBCharSwitch::Init()
{
    Load(nullptr, "charselectidle");
    SetCharSwitchSet();
    m_title = LocalizedText_Get(0xde);   // "Switch Character"
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);   // 0x005016b0
    m_name = m_library->FindTextField("charname");
    m_bandageCount = m_library->FindTextField("bandagenumber");
    m_bandage = clip->FindElement(m_library->FindClipIndex("bandaid"), 0);   // 0x00501280, 0x005009f0
    m_dot1 = clip->FindElement(m_library->FindClipIndex("dot"), 1);
    m_dot2 = clip->FindElement(m_library->FindClipIndex("dot"), 0x11);
    m_page = clip->FindElement(m_library->FindClipIndex("page"), 0);
    char name[16];
    int face = 0;
    for (int column = 1; column <= 6; ++column) {
        snprintf(name, sizeof(name), "char%i-%i", 1, column);   // 0x0044b7e0
        g_charSwitchFaces[face++].element = clip->FindElement(m_library->FindClipIndex(name), 0);
    }
    for (int column = 1; column <= 6; ++column) {
        snprintf(name, sizeof(name), "char%i-%i", 2, column);
        g_charSwitchFaces[face++].element = clip->FindElement(m_library->FindClipIndex(name), 0);
    }
    snprintf(name, sizeof(name), "char%i-%i", 3, 1);
    g_charSwitchFaces[face].element = clip->FindElement(m_library->FindClipIndex(name), 0);
}

// 0x004d11b0
void SMBCharSwitch::ShowName()
{
    if (!m_name)
        return;
    const CharSwitchFace& face = g_charSwitchFaces[m_selection];
    if (CharacterUnlocked(face.character))   // 0x004798d0
        m_name->SetText(LocalizedText_Get(face.nameRow));
    else
        m_name->SetTextA("??????");
}

// 0x004d1010 / 0x004d0f90 / 0x004d0fb0 / 0x004d0fd0 / 0x004d0ff0
static void OnCharSwitchUpKey(KeyState* key, void* arg)
{
    if (key && key->state == KEYSTATE_PRESSED)
        static_cast<SMBCharSwitch*>(arg)->MoveUp();
}
static void OnCharSwitchDownKey(KeyState* key, void* arg)
{
    if (key && key->state == KEYSTATE_PRESSED)
        static_cast<SMBCharSwitch*>(arg)->MoveDown();
}
static void OnCharSwitchLeftKey(KeyState* key, void* arg)
{
    if (key && key->state == KEYSTATE_PRESSED)
        static_cast<SMBCharSwitch*>(arg)->MoveLeft();
}
static void OnCharSwitchRightKey(KeyState* key, void* arg)
{
    if (key && key->state == KEYSTATE_PRESSED)
        static_cast<SMBCharSwitch*>(arg)->MoveRight();
}
static void OnCharSwitchSelectKey(KeyState* key, void* arg)
{
    if (key && key->state == KEYSTATE_PRESSED)
        static_cast<SMBCharSwitch*>(arg)->Pick();
}

// The keys the popup binds over the base's escape.
static const int kCharSwitchKeys[6] = { 0x7f, 0x1f, 0x41, 0x6d, 0x76, 0x6c };   // up, down, left, right, space, enter

// 0x004cec20: only where the level lets the character change, and not
// while a replay plays; otherwise a notice says why.
void SMBCharSwitch::Open()
{
    int forced = 0;
    int reason = 0;
    if (!g_chapter->CanSwitchCharacter(&forced))   // 0x004703e0
        reason = 0xe1;   // "disabled for this level"
    else if (!g_replayRecorder || !g_replayRecorder->Recording())
        reason = 0xe2;   // "disabled for replays"
    if (reason != 0) {
        PopupMessageDesc desc;   // 0x00454930
        desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A;
        desc.title = LocalizedText_Get(0xe0);   // "Character Select Disabled"
        desc.text = LocalizedText_Get(reason);
        desc.okText = LocalizedText_Get(4);
        desc.onAccept = PopupMessage_Close;      // 0x00454e50
        desc.onCancel = PopupMessage_Close;
        PopupMessage_Show(desc);                 // 0x00454a20
        return;
    }
    SMBPopupMenu::Open();
    ShowName();
    // TODO: in the race mode (DAT_0070aca8) only the racer's pad, with the
    // bandage count hidden.
    Pads_SetPovCallback(PADPOV_UP, OnCharSwitchUpKey, this);
    Pads_SetPovCallback(PADPOV_DOWN, OnCharSwitchDownKey, this);
    Pads_SetPovCallback(PADPOV_LEFT, OnCharSwitchLeftKey, this);
    Pads_SetPovCallback(PADPOV_RIGHT, OnCharSwitchRightKey, this);
    Pads_SetButtonCallback(PADBUTTON_A, OnCharSwitchSelectKey, this);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x7f, OnCharSwitchUpKey, this);
        g_keyboard->SetCallback(0x1f, OnCharSwitchDownKey, this);
        g_keyboard->SetCallback(0x41, OnCharSwitchLeftKey, this);
        g_keyboard->SetCallback(0x6d, OnCharSwitchRightKey, this);
        g_keyboard->SetCallback(0x76, OnCharSwitchSelectKey, this);
        g_keyboard->SetCallback(0x6c, OnCharSwitchSelectKey, this);
    }
    if (m_bandageCount)
        m_bandageCount->m_unk10 = 1;
    if (m_bandage)
        m_bandage->m_visible = 1;
    if (m_dot1)
        m_dot1->m_visible = 1;
    if (m_dot2)
        m_dot2->m_visible = 1;
    if (m_bandageCount)
        m_bandageCount->SetTextA("%i", g_chapterData->TotalBandages());   // 0x00479550
    m_picked = 0;
}

// 0x004cfc00
void SMBCharSwitch::Close()
{
    if (g_keyboard) {
        for (int key : kCharSwitchKeys)
            g_keyboard->SetCallback(key, nullptr, nullptr);
    }
    for (int pov = 0; pov < JB_MAX_POV; ++pov)
        Pads_SetPovCallback(pov, nullptr, nullptr);
    Pads_SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    SMBPopupMenu::Close();   // 0x004cfd60
}

// 0x004cfeb0
void SMBCharSwitch::Finish()
{
    SMBPopupMenu::Finish();
    if (m_picked == 1)
        OnPauseKey(nullptr, nullptr);   // 0x0046a0d0: the pause menu closes too
}

// 0x004d0b80
void SMBCharSwitch::MoveUp()
{
    m_selection -= 6;
    if (m_selection < 0)
        m_selection = 0;
    ShowName();
}

// 0x004d0a00: Meat Ninja is skipped until he is unlocked.
void SMBCharSwitch::MoveDown()
{
    m_selection += 6;
    if ((unsigned)m_selection >= 12)
        m_selection = 12;
    if (g_charSwitchFaces[m_selection].character == 7 && !g_chapterData->IsFlagSet(7))
        --m_selection;
    ShowName();
}

// 0x004d0a90
void SMBCharSwitch::MoveLeft()
{
    m_selection -= 1;
    if (m_selection < 0)
        m_selection = 0;
    ShowName();
}

// 0x004d0af0
void SMBCharSwitch::MoveRight()
{
    m_selection += 1;
    if ((unsigned)m_selection >= 12)
        m_selection = 12;
    if (g_charSwitchFaces[m_selection].character == 7 && !g_chapterData->IsFlagSet(7))
        --m_selection;
    ShowName();
}

// 0x004d0680
void SMBCharSwitch::Pick()
{
    int character = g_charSwitchFaces[m_selection].character;
    if (!CharacterUnlocked(character))
        return;
    m_picked = 1;
    g_game->SetCharacter(character);   // 0x004665c0
    Close();                           // vtable +0x10
}

// 0x004d0be0: every face's frame (1 picked, 2 unlocked, 5 / 6 the same
// locked), then the base's draw.
void SMBCharSwitch::Render()
{
    for (int i = 0; i < kCharSwitchFaces; ++i) {
        FlashLibraryInstance* element = g_charSwitchFaces[i].element;
        if (!element)
            continue;
        element->m_flip = 2;
        bool unlocked = CharacterUnlocked(g_charSwitchFaces[i].character);
        if (m_selection == i)
            element->SetFrame(unlocked ? 1 : 5);   // 0x00501da0
        else
            element->SetFrame(unlocked ? 2 : 6);
    }
    SMBPopupMenu::Render();
}

// ---------------------------------------------------------------------------
// Statistics

// 0x004d0390
void SMBStatisticsMenu::Init()
{
    Load(nullptr, "statsidle");
    m_title = LocalizedText_Get(0x1f);   // "Statistics"
}

// Not in the original: Steam's overlay showed the achievements.
static void OnAchievementsKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        AchievementList_Open();
}

// 0x004cf580: deaths and the three completion percentages.
void SMBStatisticsMenu::Open()
{
    SMBPopupMenu::Open();
    // The original's format is L"%s:", a wide string with the old MSVC
    // meaning of %s.
    struct { const char* name; int row; } labels[4] = {
        { "deathstat", 0x2e }, { "totalstat", 0x2f }, { "lightstat", 0x2a }, { "darkstat", 0x2b },
    };
    for (const auto& label : labels) {
        if (FlashTextField* field = m_library->FindTextField(label.name))
            field->SetText(L"%ls:", LocalizedText_Get(label.row));
    }
    if (FlashTextField* field = m_library->FindTextField("deathnum"))
        field->SetText(L"%i", g_chapterData->m_deaths);
    if (FlashTextField* field = m_library->FindTextField("totalnum"))
        field->SetText(L"%i%ls", g_chapterData->TotalPercent(1), L"%");   // 0x004795b0
    if (FlashTextField* field = m_library->FindTextField("lightnum"))
        field->SetText(L"%i%ls", g_chapterData->LightPercent(), L"%");    // 0x004793a0
    if (FlashTextField* field = m_library->FindTextField("darknum"))
        field->SetText(L"%i%ls", g_chapterData->DarkPercent(), L"%");     // 0x004791d0
    Pads_SetButtonCallback(PADBUTTON_Y, OnAchievementsKey, nullptr);
    if (g_keyboard)
        g_keyboard->SetCallback(0x83, OnAchievementsKey, nullptr);   // w
}

void SMBStatisticsMenu::Close()
{
    Pads_SetButtonCallback(PADBUTTON_Y, nullptr, nullptr);
    if (g_keyboard)
        g_keyboard->SetCallback(0x83, nullptr, nullptr);
    SMBPopupMenu::Close();
}

void SMBStatisticsMenu::Render()
{
    SMBPopupMenu::Render();
    if (m_state == POPUPMENU_IDLE)
        AchievementList_DrawHint();
}

} // namespace SMB_1
