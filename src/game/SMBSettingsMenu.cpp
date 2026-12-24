// SuperMeatBoy\Src\SMBSettingsMenu.cpp
#include "SMBSettingsMenu.h"
#include "engine/Joystick.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "ConsoleCharacters.h"
#include "TehInternets.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/D3DGraphics.h"
#include "engine/GameLocalizedText.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/PopupMessage.h"
#include "engine/Registry.h"
#include "engine/Window.h"
#include "engine/Win32/UserProfile.h"

#include <windows.h>

#include <utility>
#include <vector>

namespace SMB_1 {

SMBSettingsMenu* g_settingsMenu = nullptr;   // DAT_0070afd4

// The screen's modes at 50 Hz and more, each size once (DAT_0070affc
// count, DAT_0070b00c the sizes), the one picked (DAT_0070afd8) and the
// full screen choice (DAT_0070afdc).
static std::vector<std::pair<int, int>> g_displayModes;
static int g_displayMode = 0;
static int g_fullscreenChoice = 0;

static void PutTextA(FlashTextField* field, const char* text)
{
    if (field)
        field->SetTextA(text);   // 0x00503c40
}

static void PutText(FlashTextField* field, const wchar_t* text)
{
    if (field)
        field->SetText(text);   // 0x00503c90
}

// 0x004d27b0
SMBSettingsMenu::SMBSettingsMenu()
{
    m_page = 0;
    m_rowCount = 4;
    g_settingsMenu = this;
}

// 0x004d2f10
void SMBSettingsMenu::Init()
{
    Load(nullptr, "settingsidle");
    m_music = m_library->FindTextField("music");   // 0x00501a60
    m_musicNumber = m_library->FindTextField("musicnumber");
    m_sound = m_library->FindTextField("sound");
    m_soundNumber = m_library->FindTextField("soundnumber");
    m_resolution = m_library->FindTextField("resolution");
    m_resNumber = m_library->FindTextField("resnumber");
    m_fullscreen = m_library->FindTextField("fullscreen");
    m_fullscreenOn = m_library->FindTextField("fullscreenon");
    m_page = -1;
    SetPage(1);
    m_rowCount = 4;
    BuildRows(4);   // 0x004d2480
}

// 0x004d28e0: always on the audio page, its first row picked.
void SMBSettingsMenu::Open()
{
    m_page = 0;
    SMBSelectionMenu::Open();   // 0x004d2220
    m_selection = 0;
    Highlight(0);
    Unhighlight(1);
    Unhighlight(2);
    Unhighlight(3);
    BindRowKeys();
    m_busy = 0;
    m_page = 3;   // on to the first page (the original has one less)
    SetPage(1);
}

// 0x004d2af0: the volumes are kept in the profile (PROFILESETTING0 / 1).
void SMBSettingsMenu::Close()
{
    if (m_busy == 1)
        return;
    Pads_SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    Pads_SetPovCallback(PADPOV_LEFT, nullptr, nullptr);
    Pads_SetPovCallback(PADPOV_RIGHT, nullptr, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x41, nullptr, nullptr);
        g_keyboard->SetCallback(0x6d, nullptr, nullptr);
        g_keyboard->SetCallback(0x76, nullptr, nullptr);
        g_keyboard->SetCallback(0x6c, nullptr, nullptr);
    }
    SMBSelectionMenu::Close();   // 0x004d22c0
    UserProfile::Setting settings[2] = { { 0, g_musicVolume }, { 1, g_soundVolume } };
    CurrentProfile()->SaveSettings(settings, 2);   // 0x00505030, slot 18
}

// 0x004d3140
void SMBSettingsMenu::SetPage(int forward)
{
    g_fullscreenChoice = g_window->Fullscreen() ? 1 : 0;
    Registry::Entry* width = nullptr;
    Registry::Entry* height = nullptr;
    g_registry->Get("winwidth", &width);   // 0x00455a70
    g_registry->Get("winheight", &height);
    if (m_page == -1) {
        DEVMODEA mode = {};
        mode.dmSize = sizeof(mode);
        for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i) {
            if (mode.dmDisplayFrequency <= 49)
                continue;
            std::pair<int, int> size((int)mode.dmPelsWidth, (int)mode.dmPelsHeight);
            size_t at = 0;
            while (at < g_displayModes.size() && g_displayModes[at] != size)
                ++at;
            if (at == g_displayModes.size())
                g_displayModes.push_back(size);
            if (size.second == height->value.i && size.first == width->value.i)
                g_displayMode = (int)at;
        }
    }

    m_page += forward ? 1 : -1;
    // The game pages are only offered on the title. (The last, with the
    // online worlds, is not in the original.)
    int pages = g_game->m_state == GAMESTATE_MAINMENU ? 4 : 2;
    if (m_page >= pages)
        m_page = 0;
    else if (m_page < 0)
        m_page = pages - 1;

    // The speaker plays on the audio page.
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);   // 0x005016b0
    if (FlashLibraryInstance* speaker = clip->FindElement(m_library->FindClipIndex("sound"), 0)) {
        if (m_page == 0)
            speaker->PlayFrom(0);   // 0x00501d30
        else
            speaker->SetFrame(0);   // 0x00501da0
    }

    if (m_page == 0) {
        PutText(m_music, LocalizedText_Get(0x4c));   // "Music Volume"
        PutText(m_sound, LocalizedText_Get(0x4d));   // "SFX Volume"
        PutTextA(m_fullscreen, "Go to Video Settings");
        PutTextA(m_resolution, "Soundtrack");
        m_title = L"Audio Settings";
    } else if (m_page == 1) {
        for (size_t i = 0; i < g_displayModes.size(); ++i) {
            if (g_displayModes[i].second == height->value.i && g_displayModes[i].first == width->value.i) {
                g_displayMode = (int)i;
                break;
            }
        }
        PutTextA(m_musicNumber, "");
        PutTextA(m_soundNumber, "");
        PutTextA(m_resNumber, "");
        PutTextA(m_fullscreenOn, "");
        PutText(m_music, LocalizedText_Get(0xf6));   // "Resolution"
        PutText(m_sound, LocalizedText_Get(0xf7));   // "Full Screen"
        PutTextA(m_resolution, "");
        PutTextA(m_fullscreen, pages > 2 ? "Go to Game Settings" : "Go to Audio Settings");
        m_title = L"Graphics Settings";
    } else if (m_page == 3) {
        PutTextA(m_music, "Worlds");   // Render writes its value
        PutTextA(m_sound, "");
        PutTextA(m_soundNumber, "");
        PutTextA(m_resolution, "");
        PutTextA(m_resNumber, "");
        PutTextA(m_fullscreen, "Go to Audio Settings");
        PutTextA(m_fullscreenOn, "");
        m_title = L"World Settings";
    } else {
        PutTextA(m_music, "Delete Save Game File");
        PutTextA(m_musicNumber, "");
        PutTextA(m_sound, "X/O Swap");   // not in the original; Render writes its value
        PutTextA(m_resolution, "Characters");   // not in the original, as is its value
        PutTextA(m_resNumber, "");
        PutTextA(m_fullscreen, "Go to World Settings");
        PutTextA(m_fullscreenOn, "");
        m_title = L"Game Settings";
    }
    PutText(m_library->FindTextField("title"), m_title);   // 0x004d1210
}

// 0x004d3720: the values, then the base's draw.
void SMBSettingsMenu::Render()
{
    if (m_page == 0) {
        if (m_soundNumber)
            m_soundNumber->SetText(L"%i", g_soundVolume);
        if (m_musicNumber)
            m_musicNumber->SetText(L"%i", g_musicVolume);
        // The soundtrack: the 2010 one, or the 2015 one.
        PutText(m_resNumber, g_oldSaveFound == 1 ? L"2010" : L"2015");
    } else if (m_page == 1) {
        if (m_musicNumber && g_displayMode < (int)g_displayModes.size())
            m_musicNumber->SetTextA("%i x %i", g_displayModes[g_displayMode].first,
                                    g_displayModes[g_displayMode].second);
        PutText(m_soundNumber, g_fullscreenChoice == 1 ? L"On" : L"Off");
    } else if (m_page == 3) {
        static const wchar_t* const kWorlds[ONLINEWORLDS_COUNT] = { L"Both", L"Super Meat World", L"Teh Internets" };
        PutText(m_musicNumber, kWorlds[g_onlineWorldSet]);
    } else {
        PutText(m_soundNumber, g_padAcceptWithO == 1 ? L"On" : L"Off");
        static const wchar_t* const kSets[CHARSET_COUNT] = { L"PC + Console", L"PC", L"Console" };
        PutText(m_resNumber, kSets[g_characterSet]);
    }
    SMBPopupMenu::Render();   // 0x004d0e10
}

// 0x004d2de0: the video and game pages have no third row (in the original
// the game page has no second one either).
void SMBSettingsMenu::SelectNext()
{
    if (m_busy == 1)
        return;
    Unhighlight(m_selection);
    ++m_selection;
    if (m_selection >= m_rowCount) {
        m_selection = 0;
    } else if (m_page == 1 && m_selection == 2) {
        // (Not in the original: the game page's third row is Characters.)
        m_selection = m_rowCount - 1;
    } else if (m_page == 3 && m_selection == 1) {
        m_selection = m_rowCount - 1;   // it has one row
    }
    BindRowKeys();
    Highlight(m_selection);
}

// 0x004d2c20
void SMBSettingsMenu::SelectPrevious()
{
    if (m_busy == 1)
        return;
    Unhighlight(m_selection);
    --m_selection;
    if (m_selection < 0)
        m_selection = m_rowCount - 1;
    else if (m_page == 1 && m_selection == 2)
        m_selection = 1;
    else if (m_page == 3 && m_selection == 2)
        m_selection = 0;
    BindRowKeys();
    Highlight(m_selection);
}

// ---------------------------------------------------------------------------
// The rows' keys

// 0x004d3ba0 / 0x004d3cb0: the music volume, in steps of 5.
static void OnMusicDownKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_musicVolume = g_musicVolume - 5 > 0 ? g_musicVolume - 5 : 0;
    Audio_SetMusicVolume(g_musicVolume);   // 0x004fc910
}
static void OnMusicUpKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_musicVolume = g_musicVolume + 5 < 100 ? g_musicVolume + 5 : 100;
    Audio_SetMusicVolume(g_musicVolume);
}

// 0x004d3c10 / 0x004d3d30: the sound volume.
static void OnSoundDownKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_soundVolume = g_soundVolume - 5 > 0 ? g_soundVolume - 5 : 0;
}
static void OnSoundUpKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_soundVolume = g_soundVolume + 5 < 100 ? g_soundVolume + 5 : 100;
}

// 0x004d3b00: the other soundtrack ("oldost"); the music playing is
// loaded again.
static void OnSoundtrackKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_oldSaveFound = g_oldSaveFound == 0 ? 1 : 0;
    Registry::Entry* entry = nullptr;
    g_registry->Get("oldost", &entry);
    entry->value.i = g_oldSaveFound;
    entry->type = Registry::TYPE_INT;
    g_registry->Save();   // 0x00455bd0
    if (g_game->m_state == GAMESTATE_MAINMENU)
        g_menu->ReloadTitleMusic();   // 0x004c67c0
    else
        g_chapter->ReloadMusic();     // 0x004768a0
}

// 0x004d3d60: the last row: the next (`arg` 1) or previous page.
static void OnPageKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        g_settingsMenu->SetPage(arg != nullptr);
}

// 0x004d3bd0 / 0x004d3cf0: the previous and next mode, wrapping.
static void OnModeDownKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    --g_displayMode;
    if ((int)g_displayModes.size() - 1 < g_displayMode)
        g_displayMode = 0;
    else if (g_displayMode < 0)
        g_displayMode = (int)g_displayModes.size() - 1;
}
static void OnModeUpKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    ++g_displayMode;
    if ((int)g_displayModes.size() - 1 < g_displayMode)
        g_displayMode = 0;
    else if (g_displayMode < 0)
        g_displayMode = (int)g_displayModes.size() - 1;
}

// 0x004d3ae0
static void OnFullscreenKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_fullscreenChoice = g_fullscreenChoice == 0 ? 1 : 0;
}

// 0x004d3950: the mode and full screen picked are asked of the device
// (reset at the start of the next frame) and kept in the registry.
static void OnApplyVideoKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED || g_displayMode >= (int)g_displayModes.size())
        return;
    // Without a device that can be reset (no D3D9Ex) they wait for the
    // next start.
    if (g_d3dGraphics && g_d3dGraphics->CanReset()) {
        g_videoMode.width = g_displayModes[g_displayMode].first;
        g_videoMode.height = g_displayModes[g_displayMode].second;
        g_videoMode.fullscreen = g_fullscreenChoice;
        g_deviceLost = 4;
    }
    Registry::Entry* entry = nullptr;
    g_registry->Get("winheight", &entry);
    entry->value.i = g_displayModes[g_displayMode].second;
    entry->type = Registry::TYPE_INT;
    g_registry->Get("winwidth", &entry);
    entry->value.i = g_displayModes[g_displayMode].first;
    entry->type = Registry::TYPE_INT;
    g_registry->Get("fullscreen", &entry);
    entry->type = Registry::TYPE_INT;
    entry->value.i = g_fullscreenChoice;
    g_registry->Save();   // 0x00455bd0
}

// 0x004d38f0: yes: the save is deleted and a new game set up; the world
// map goes back to the first chapter.
static void OnDeleteSaveYes(void*)
{
    g_chapterData->DeleteSave();   // 0x00478760
    g_menu->m_worldChapter = 1;    // 0x004c9b00
    PopupMessage_Close(nullptr);   // 0x00454e50
}

// 0x004d3c40: "are you sure?"
static void OnDeleteSaveKey(KeyState* key, void* arg)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    PopupMessageDesc desc;   // 0x00454930
    desc.title = L"WARNING!!!!";
    desc.text = L"This will delete your save game\nall progress will be lost.\nAre you sure?";
    desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A | POPUP_BUTTON_B;   // 0x1e
    desc.okText = LocalizedText_Get(4);       // "Ok"
    desc.cancelText = LocalizedText_Get(5);   // "Cancel"
    desc.acceptArg = arg;
    desc.onAccept = OnDeleteSaveYes;
    desc.onCancel = PopupMessage_Close;
    PopupMessage_Show(desc);   // 0x00454a20
}

// Not in the original: X/O Swap makes O accept and X cancel on a Sony pad.
static void OnPadAcceptKey(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_padAcceptWithO = g_padAcceptWithO == 0 ? 1 : 0;
    Registry::Entry* entry = nullptr;
    g_registry->Get("padacceptwitho", &entry);
    entry->value.i = g_padAcceptWithO;
    entry->type = Registry::TYPE_INT;
    g_registry->Save();   // 0x00455bd0
}

// Not in the original: the Characters setting, in turn PC + Console, PC
// and Console (right and select), or back (left).
static void OnCharacterSetKey(KeyState* key, void* arg)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    int step = arg ? 1 : CHARSET_COUNT - 1;
    g_characterSet = (g_characterSet + step) % CHARSET_COUNT;
    Registry::Entry* entry = nullptr;
    g_registry->Get("characterset", &entry);
    entry->value.i = g_characterSet;
    entry->type = Registry::TYPE_INT;
    g_registry->Save();   // 0x00455bd0
}

// Not in the original: the Online Worlds setting, in turn both, Super Meat
// World and Teh Internets (right and select), or back (left).
static void OnOnlineWorldsKey(KeyState* key, void* arg)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    int step = arg ? 1 : ONLINEWORLDS_COUNT - 1;
    g_onlineWorldSet = (g_onlineWorldSet + step) % ONLINEWORLDS_COUNT;
    Registry::Entry* entry = nullptr;
    g_registry->Get("onlineworlds", &entry);
    entry->value.i = g_onlineWorldSet;
    entry->type = Registry::TYPE_INT;
    g_registry->Save();   // 0x00455bd0
}

// 0x004d42e0 (with 0x004d4040, 0x004d4220, 0x004d4440, 0x004d3f90,
// 0x004d4100, 0x004d3ee0 and 0x004d3e30 for each row). The pads' d-pad
// left / right and A do the same on every pad.
void SMBSettingsMenu::BindRowKeys()
{
    Pads_SetPovCallback(PADPOV_LEFT, nullptr, nullptr);
    Pads_SetPovCallback(PADPOV_RIGHT, nullptr, nullptr);
    Pads_SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    if (!g_keyboard)
        return;
    g_keyboard->SetCallback(0x41, nullptr, nullptr);   // left
    g_keyboard->SetCallback(0x6d, nullptr, nullptr);   // right
    g_keyboard->SetCallback(0x76, nullptr, nullptr);   // space
    g_keyboard->SetCallback(0x6c, nullptr, nullptr);   // enter
    auto bind = [](KeyCallback left, void* leftArg, KeyCallback right, void* rightArg,
                   KeyCallback select, void* selectArg) {
        Pads_SetPovCallback(PADPOV_LEFT, left, leftArg);
        Pads_SetPovCallback(PADPOV_RIGHT, right, rightArg);
        Pads_SetButtonCallback(PADBUTTON_A, select, selectArg);
        g_keyboard->SetCallback(0x41, left, leftArg);
        g_keyboard->SetCallback(0x6d, right, rightArg);
        g_keyboard->SetCallback(0x76, select, selectArg);
        g_keyboard->SetCallback(0x6c, select, selectArg);
    };
    void* next = (void*)1;
    if (m_selection == 3) {   // every page: on to the next page
        bind(OnPageKey, nullptr, OnPageKey, next, OnPageKey, next);   // 0x004d3f90
        return;
    }
    if (m_page == 0) {
        if (m_selection == 0)
            bind(OnMusicDownKey, this, OnMusicUpKey, this, nullptr, nullptr);   // 0x004d4040
        else if (m_selection == 1)
            bind(OnSoundDownKey, this, OnSoundUpKey, this, nullptr, nullptr);   // 0x004d4220
        else if (m_selection == 2)
            bind(OnSoundtrackKey, this, OnSoundtrackKey, this, OnSoundtrackKey, this);   // 0x004d4440
    } else if (m_page == 1) {
        if (m_selection == 0)
            bind(OnModeDownKey, nullptr, OnModeUpKey, nullptr, OnApplyVideoKey, nullptr);   // 0x004d4100
        else if (m_selection == 1)
            bind(OnFullscreenKey, nullptr, OnFullscreenKey, nullptr, OnApplyVideoKey, nullptr);   // 0x004d3ee0
    } else if (m_page == 2) {
        if (m_selection == 0)
            bind(nullptr, nullptr, nullptr, nullptr, OnDeleteSaveKey, nullptr);   // 0x004d3e30
        else if (m_selection == 1)
            bind(OnPadAcceptKey, nullptr, OnPadAcceptKey, nullptr, OnPadAcceptKey, nullptr);
        else if (m_selection == 2)
            bind(OnCharacterSetKey, nullptr, OnCharacterSetKey, next, OnCharacterSetKey, next);
    } else if (m_page == 3) {
        if (m_selection == 0)
            bind(OnOnlineWorldsKey, nullptr, OnOnlineWorldsKey, next, OnOnlineWorldsKey, next);
    }
}

} // namespace SMB_1
