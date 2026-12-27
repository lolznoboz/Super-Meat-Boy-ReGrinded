// SuperMeatBoy\Src\SMBMenu.cpp: the pause menu, "help & options" (on the
// title and in the pause menu), and the menus' message boxes.
#include "SMBMenu.h"
#include "MeatBoyCharactor.h"
#include "SMBChapter.h"
#include "RaceMode.h"
#include "SMBEditor.h"
#include "SMBInstructions.h"
#include "engine/Joystick.h"
#include "CutSceneManager.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/GameLocalizedText.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/PopupMessage.h"
#include "engine/RenderLayer.h"
#include "platform/PlatformThread.h"

#include <string.h>

namespace SMB_1 {

// The rows of locdb.txt the menus show.
enum
{
    TEXT_OK = 4, TEXT_CANCEL = 5, TEXT_BACK = 10,
    TEXT_LEADERBOARDS = 0x1d, TEXT_HELP_OPTIONS = 0x21, TEXT_HOW_TO_PLAY = 0x22,
    TEXT_CREDITS = 0x23, TEXT_SETTINGS = 0x26, TEXT_EXIT_TO_MAP = 0x28,
    TEXT_LEADERBOARDS_TEXT = 0x3b, TEXT_LEADERBOARDS_TITLE = 0x3c,
    TEXT_UNLOCK = 0x48, TEXT_RETURN = 0x49, TEXT_EXIT_GAME = 0x5c,
    TEXT_RESUME = 0xb4, TEXT_CONTROLS = 0xb6, TEXT_SELECT = 0xb7,
    TEXT_CONFIRM_EXIT = 0xb8, TEXT_CONFIRM_EXIT_TEXT = 0xb9,
    TEXT_RETURN_TO_MAP = 0xba, TEXT_RETURN_TO_MAP_TEXT = 0xbb,
    TEXT_RETURN_TO_TITLE = 0xbc, TEXT_RETURN_TO_TITLE_TEXT = 0xbd,
    TEXT_SWITCH_CHARACTER = 0xde, TEXT_SKIP_LEVEL = 0x13d,
};

static void PutText(FlashTextField* field, int row)
{
    if (field)
        field->SetText(LocalizedText_Get(row));
}

static void PutText(FlashLibrary* library, const char* name, int row)
{
    PutText(library->FindTextField(name), row);   // 0x00501a60
}

static void ClearText(FlashTextField* field)
{
    if (field)
        field->SetText(L"");   // DAT_00681a58
}

static void CopyColour(FlashElement* to, const FlashElement* from)
{
    memcpy(to->m_colorOffset, from->m_colorOffset, sizeof(to->m_colorOffset));
}

// ---------------------------------------------------------------------------
// Keys

// 0x004c95e0 / 0x004c9770 / 0x004c96d0: the pause menu.
static void OnPauseSelectKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->PauseSelect();
}
static void OnPauseDownKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->PauseDown();
}
static void OnPauseUpKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->PauseUp();
}

// 0x004c9600 / 0x004c9790 / 0x004c96f0: a saved replay's pause menu.
static void OnReplayPauseSelectKey(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_menu->SelectReplayPause();
}
static void OnReplayPauseDownKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->MoveReplayPause(1);
}
static void OnReplayPauseUpKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->MoveReplayPause(-1);
}

// 0x004c9670 / 0x004c9750 / 0x004c96b0: "help & options" in the pause
// menu (the select key is the title's too).
static void OnHelpSelectKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->HelpSelect();
}
static void OnPauseHelpDownKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->PauseHelpDown();
}
static void OnPauseHelpUpKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->PauseHelpUp();
}

// 0x004c95b0: back out of "help & options".
static void OnHelpBackKey(KeyState* key, void*)
{
    if (!key || key->state != KEYSTATE_PRESSED)
        return;
    if (g_menu->m_state == MENU_PAUSE)
        g_menu->BackToPause();
    else
        g_menu->BackToMainMenu();
}

// 0x004c97f0 / 0x004c9710: "help & options" on the title.
static void OnTitleHelpDownKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->TitleHelpDown();
}
static void OnTitleHelpUpKey(KeyState* key, void*)
{
    if (key && key->state == KEYSTATE_PRESSED)
        g_menu->TitleHelpUp();
}

// ---------------------------------------------------------------------------
// The pause menu

// 0x004cbdd0
void GSMBMenu::OpenPause(int keepState)
{
    m_state = MENU_PAUSE;
    m_pauseIn->Restart();
    m_pauseOut->Restart();
    m_pauseOverlay->Restart();
    m_pauseIdle->Restart();
    if (keepState == 0) {
        // Drawn over the level, under the cutscenes.
        RenderLayer_InsertBefore(this, g_cutSceneManager);   // 0x004f41e0
        m_pauseSelection = PAUSE_RESUME;
        for (MainMenuItem& item : m_pauseItems) {
            if (item.element)
                item.element->m_entry = item.clip;
        }
        if (m_unk1038 == 0) {
            RefreshPauseText();
            m_pauseItems[0].element->m_entry = m_pauseItems[0].clipSelected;
        } else {
            RefreshReplayPauseText();
            m_replayPauseItems[0].element->m_entry = m_replayPauseItems[0].clipSelected;
        }
    }
    if (m_unk1038 == 0) {
        if (g_keyboard) {
            g_keyboard->SetCallback(0x76, OnPauseSelectKey, nullptr);   // space
            g_keyboard->SetCallback(0x6c, OnPauseSelectKey, nullptr);   // return
            g_keyboard->SetCallback(0x1f, OnPauseDownKey, nullptr);     // down
            g_keyboard->SetCallback(0x7f, OnPauseUpKey, nullptr);       // up
            g_keyboard->SetCallback(0x61, OnPauseKey, nullptr);         // p
            g_keyboard->SetCallback(0x23, OnPauseKey, nullptr);         // esc
        }
        Joystick* pad = PlayerPad();
        pad->SetButtonCallback(PADBUTTON_A, OnPauseSelectKey, nullptr);
        pad->SetPovCallback(PADPOV_DOWN, OnPauseDownKey, nullptr);
        pad->SetPovCallback(PADPOV_UP, OnPauseUpKey, nullptr);
        pad->SetButtonCallback(PADBUTTON_START, OnPauseKey, nullptr);
        pad->SetButtonCallback(PADBUTTON_B, OnPauseKey, nullptr);
    } else {
        if (g_keyboard) {
            g_keyboard->SetCallback(0x76, OnReplayPauseSelectKey, nullptr);
            g_keyboard->SetCallback(0x6c, OnReplayPauseSelectKey, nullptr);
            g_keyboard->SetCallback(0x1f, OnReplayPauseDownKey, nullptr);
            g_keyboard->SetCallback(0x7f, OnReplayPauseUpKey, nullptr);
            g_keyboard->SetCallback(0x61, OnPauseKey, nullptr);
            g_keyboard->SetCallback(0x23, OnPauseKey, nullptr);
        }
        Joystick* pad = PlayerPad();
        pad->SetButtonCallback(PADBUTTON_A, OnReplayPauseSelectKey, nullptr);
        pad->SetPovCallback(PADPOV_DOWN, OnReplayPauseDownKey, nullptr);
        pad->SetPovCallback(PADPOV_UP, OnReplayPauseUpKey, nullptr);
        pad->SetButtonCallback(PADBUTTON_START, OnPauseKey, nullptr);
        pad->SetButtonCallback(PADBUTTON_B, OnPauseKey, nullptr);
    }
    g_cutSceneManager->Release();   // 0x00463c40
}

// 0x004c1e20
void GSMBMenu::ClosePause()
{
    m_state = MENU_NONE;
    RenderLayer_Remove(this);   // 0x004f4550
}

// Whether a race lets the pause menu's item be picked: no leaderboards or
// help, a skip only for its bandages, and the characters only where the
// level has none of its own.
static bool PauseItemUsable(int item)
{
    if (!Race_Active())
        return true;
    int forced = 0;
    switch (item) {
    case PAUSE_CHARACTER:    return g_chapter->CanSwitchCharacter(&forced);   // 0x004703e0
    case PAUSE_MAP:          return Race_CanSkip();
    case PAUSE_LEADERBOARDS:
    case PAUSE_HELP:         return false;
    default:                 return true;
    }
}

// Greyed when it cannot be used, else as the first item.
static void ColourPauseItem(MainMenuItem* items, int item)
{
    static const float kGrey[4] = { 0.3f, 0.3f, 0.3f, 1.0f };   // DAT_006f7a3c
    if (PauseItemUsable(item))
        CopyColour(items[item].element, items[PAUSE_RESUME].element);
    else
        memcpy(items[item].element->m_colorOffset, kGrey, sizeof(kGrey));
}

// 0x004ca8a0
void GSMBMenu::RefreshPauseText()
{
    PutText(m_pauseItems[PAUSE_RESUME].text, TEXT_RESUME);
    if (Race_Active()) {
        PutText(m_pauseItems[PAUSE_MAP].text, TEXT_SKIP_LEVEL);
        ClearText(m_pauseItems[PAUSE_LEADERBOARDS].text);
        ClearText(m_pauseItems[PAUSE_HELP].text);
    } else {
        PutText(m_pauseItems[PAUSE_MAP].text, TEXT_EXIT_TO_MAP);
        PutText(m_pauseItems[PAUSE_LEADERBOARDS].text, TEXT_LEADERBOARDS);
        PutText(m_pauseItems[PAUSE_HELP].text, TEXT_HELP_OPTIONS);
    }
    ColourPauseItem(m_pauseItems, PAUSE_MAP);
    ColourPauseItem(m_pauseItems, PAUSE_HELP);
    PutText(m_pauseItems[PAUSE_EXIT].text, TEXT_EXIT_GAME);
    PutText(m_pauseItems[PAUSE_CHARACTER].text, TEXT_SWITCH_CHARACTER);
    ColourPauseItem(m_pauseItems, PAUSE_CHARACTER);
    if (g_isDemo == 0) {
        // No "unlock": the items under it move up one place.
        ClearText(m_pauseItems[PAUSE_UNLOCK].text);
        for (int i = PAUSE_UNLOCK; i < PAUSE_COUNT; ++i)
            m_pauseItems[i].element->m_position[1] = m_pauseItems[i - 1].y;
    } else {
        PutText(m_pauseItems[PAUSE_UNLOCK].text, TEXT_UNLOCK);
        for (MainMenuItem& item : m_pauseItems)
            item.element->m_position[1] = item.y;
    }
    PutText(m_pauseLibrary, "cancel", TEXT_BACK);
    PutText(m_pauseLibrary, "select", TEXT_SELECT);
}

// 0x004c9240: yes to "return to the map?"
static void OnReturnToMapYes(void*)
{
    g_instructions->Hide();         // 0x004d4720
    g_cutSceneManager->Release();   // 0x00463c40
    g_game->ClosePauseMenu();       // 0x00466f20
    g_menu->UnbindMenuKeys();       // 0x004c69b0
    OnLevelQuitKey(nullptr, nullptr);   // 0x00469ee0
    PopupMessage_Close();           // 0x00454e50
}

// 0x004c92b0: yes to "return to the title?" (DAT_0070acf8 = 2 is for the
// online mode).
static void OnReturnToTitleYes(void*)
{
    if (Race_Active())
        g_chapter->StopLevelMusic();   // 0x004771b0
    g_instructions->Hide();         // 0x004d4720
    g_cutSceneManager->Release();   // 0x00463c40
    if (g_race.twoPlayers) {
        // It may be the second player who leaves.
        g_raceLink.leaving = true;
        g_menu->DropPopup();
        if (g_game->m_state == GAMESTATE_PAUSED)
            g_game->ClosePauseMenu();
        if (g_game->m_player)
            g_game->m_player->UnbindKeys();
    } else {
        g_game->ClosePauseMenu();   // 0x00466f20
    }
    g_game->QuitToTitle();          // 0x0046a460(0)
    PopupMessage_Close();           // 0x00454e50
    Pads_Reset();                   // 0x00504db0 on each pad
}

// 0x004c8a00: no to "return to the title?"
static void OnReturnToTitleNo(void*)
{
    PopupMessage_Close();
}

// A yes / no box (flags 0x1e).
static void AskYesNo(int title, int text, PopupCallback yes, PopupCallback no)
{
    PopupMessageDesc desc;   // 0x00454930
    desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A | POPUP_BUTTON_B;
    desc.title = LocalizedText_Get(title);
    desc.text = LocalizedText_Get(text);
    desc.okText = LocalizedText_Get(TEXT_OK);
    desc.cancelText = LocalizedText_Get(TEXT_CANCEL);
    desc.onAccept = yes;
    desc.onCancel = no;
    PopupMessage_Show(desc);   // 0x00454a20
}

void GSMBMenu::AskReturnToTitle()
{
    AskYesNo(TEXT_RETURN_TO_TITLE, TEXT_RETURN_TO_TITLE_TEXT, OnReturnToTitleYes, OnReturnToTitleNo);
}

// 0x004c0ac0
void GSMBMenu::PauseSelect()
{
    switch (m_pauseSelection) {
    case PAUSE_RESUME:
        g_game->ClosePauseMenu();   // 0x00466f20
        break;
    case PAUSE_CHARACTER:
        OpenPopup(&m_charSwitch);
        break;
    case PAUSE_MAP:
        if (g_game->m_devMode == 1) {
            // Trying a level: back to the editor. (In the original this
            // ends in a black screen, as the map is never loaded.)
            g_game->ClosePauseMenu();
            g_editor->Toggle();
            break;
        }
        if (Race_Active()) {
            if (Race_CanSkip()) {   // 0x00479480
                Race_PayForSkip();
                g_game->ClosePauseMenu();
                g_game->LevelComplete(0);   // 0x00466250
            }
            break;
        }
        AskYesNo(TEXT_RETURN_TO_MAP, TEXT_RETURN_TO_MAP_TEXT, OnReturnToMapYes,
                 PopupMessage_Close);
        break;
    case PAUSE_UNLOCK:
        g_instructions->Hide();
        g_cutSceneManager->Release();
        g_game->ClosePauseMenu();
        UnlockFullGame();   // 0x004539f0
        break;
    case PAUSE_LEADERBOARDS:
        ShowLeaderboards();   // inlined in the original
        break;
    case PAUSE_HELP:
        ShowPauseHelp();
        break;
    case PAUSE_EXIT:
        if (g_game->m_devMode == 1) {
            AskYesNo(TEXT_CONFIRM_EXIT, TEXT_CONFIRM_EXIT_TEXT, [](void*) { g_game->RequestQuit(); }, PopupMessage_Close);
            break;
        }
        // DAT_0070acf8 = 1 (the online mode)
        if (SMB_PLAYER == 1)
            g_raceLink.askQuit = true;   // the first player is asked
        else
            AskReturnToTitle();
        break;
    default:
        break;
    }
}

// 0x004c20e0 / 0x004c0d20: the next item down or up, past the demo's
// "unlock" when there is none and what a race cannot use.
void GSMBMenu::PauseDown()
{
    int previous = m_pauseSelection;
    do {
        ++m_pauseSelection;
    } while ((m_pauseSelection == PAUSE_UNLOCK && g_isDemo == 0) || !PauseItemUsable(m_pauseSelection));
    if (m_pauseSelection == PAUSE_COUNT)
        m_pauseSelection = 0;
    m_pauseItems[previous].element->m_entry = m_pauseItems[previous].clip;
    m_pauseItems[m_pauseSelection].element->m_entry = m_pauseItems[m_pauseSelection].clipSelected;
}

void GSMBMenu::PauseUp()
{
    int previous = m_pauseSelection;
    do {
        --m_pauseSelection;
    } while ((m_pauseSelection == PAUSE_UNLOCK && g_isDemo == 0) || !PauseItemUsable(m_pauseSelection));
    if (m_pauseSelection == -1)
        m_pauseSelection = PAUSE_COUNT - 1;
    m_pauseItems[previous].element->m_entry = m_pauseItems[previous].clip;
    m_pauseItems[m_pauseSelection].element->m_entry = m_pauseItems[m_pauseSelection].clipSelected;
}

// ---------------------------------------------------------------------------
// The pause menu of a saved replay: resume, leaderboards, help & options
// and exit game.

// 0x004caba0
void GSMBMenu::RefreshReplayPauseText()
{
    static const int kText[4] = { TEXT_RESUME, TEXT_LEADERBOARDS, TEXT_HELP_OPTIONS, TEXT_RETURN };
    for (MainMenuItem& item : m_pauseItems) {
        ClearText(item.text);
        item.element->m_position[1] = item.y;
    }
    for (int i = 0; i < 4; ++i)
        PutText(m_replayPauseItems[i].text, kText[i]);
    for (MainMenuItem& item : m_replayPauseItems)
        item.element->m_position[1] = item.y;
    PutText(m_pauseLibrary, "cancel", TEXT_BACK);
    PutText(m_pauseLibrary, "select", TEXT_SELECT);
}

// 0x004c9790 / 0x004c0e20: the next item down (1) or up (-1).
void GSMBMenu::MoveReplayPause(int step)
{
    int previous = m_pauseSelection;
    m_pauseSelection = (previous + step + 4) % 4;
    m_replayPauseItems[previous].element->m_entry = m_replayPauseItems[previous].clip;
    m_replayPauseItems[m_pauseSelection].element->m_entry = m_replayPauseItems[m_pauseSelection].clipSelected;
}

// Part of 0x004c9600
void GSMBMenu::SelectReplayPause()
{
    switch (m_pauseSelection) {
    case 0:
        g_game->ClosePauseMenu();   // 0x00466f20
        break;
    case 1:
        ShowLeaderboards();   // 0x004cbbb0
        break;
    case 2:
        ShowPauseHelp();   // 0x004cbca0
        break;
    default:
        AskYesNo(TEXT_RETURN_TO_TITLE, TEXT_RETURN_TO_TITLE_TEXT, OnReturnToTitleYes,
                 OnReturnToTitleNo);   // 0x004cb3d0
        break;
    }
}

// ---------------------------------------------------------------------------
// Help & options

// 0x004c0ac0, item 5
void GSMBMenu::ShowPauseHelp()
{
    UnbindMenuKeys();   // 0x004c69b0 ("p" stays: it still closes the menu)
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnHelpSelectKey, nullptr);
        g_keyboard->SetCallback(0x6c, OnHelpSelectKey, nullptr);
        g_keyboard->SetCallback(0x1f, OnPauseHelpDownKey, nullptr);
        g_keyboard->SetCallback(0x7f, OnPauseHelpUpKey, nullptr);
        g_keyboard->SetCallback(0x23, OnHelpBackKey, nullptr);
    }
    // 0x004cbca0
    Pads_SetButtonCallback(PADBUTTON_A, OnHelpSelectKey, nullptr);
    Pads_SetButtonCallback(PADBUTTON_B, OnHelpBackKey, nullptr);
    Pads_SetPovCallback(PADPOV_DOWN, OnPauseHelpDownKey, nullptr);
    Pads_SetPovCallback(PADPOV_UP, OnPauseHelpUpKey, nullptr);
    RefreshPauseHelpText();   // 0x004ca780
    m_helpSelection = HELP_HOW_TO_PLAY;
    m_pauseHelpItems[0].element->m_entry = m_pauseHelpItems[0].clipSelected;
    m_pauseItems[m_pauseSelection].element->m_entry = m_pauseItems[m_pauseSelection].clip;
}

// 0x004ca780
void GSMBMenu::RefreshPauseHelpText()
{
    for (MainMenuItem& item : m_pauseItems) {
        ClearText(item.text);
        item.element->m_position[1] = item.y;
    }
    PutText(m_pauseHelpItems[HELP_HOW_TO_PLAY].text, TEXT_HOW_TO_PLAY);
    PutText(m_pauseHelpItems[HELP_CONTROLS].text, TEXT_CONTROLS);
    PutText(m_pauseHelpItems[HELP_CREDITS].text, TEXT_CREDITS);
    PutText(m_pauseHelpItems[HELP_SETTINGS].text, TEXT_SETTINGS);
    PutText(m_pauseHelpItems[HELP_BACK].text, TEXT_BACK);
    PutText(m_pauseLibrary, "cancel", TEXT_BACK);
    PutText(m_pauseLibrary, "select", TEXT_SELECT);
}

// 0x004c2090
void GSMBMenu::PauseHelpDown()
{
    int previous = m_helpSelection;
    m_helpSelection = previous + 1 == HELP_COUNT ? 0 : previous + 1;
    m_pauseHelpItems[previous].element->m_entry = m_pauseHelpItems[previous].clip;
    m_pauseHelpItems[m_helpSelection].element->m_entry = m_pauseHelpItems[m_helpSelection].clipSelected;
}

// 0x004c0cd0
void GSMBMenu::PauseHelpUp()
{
    int previous = m_helpSelection;
    m_helpSelection = previous - 1 == -1 ? HELP_COUNT - 1 : previous - 1;
    m_pauseHelpItems[previous].element->m_entry = m_pauseHelpItems[previous].clip;
    m_pauseHelpItems[m_helpSelection].element->m_entry = m_pauseHelpItems[m_helpSelection].clipSelected;
}

// 0x004c1d80
void GSMBMenu::BackToPause()
{
    UnbindMenuKeys();   // 0x004c69b0
    OpenPause(1);
    if (m_unk1038 == 0) {
        RefreshPauseText();
        m_pauseHelpItems[m_helpSelection].element->m_entry = m_pauseHelpItems[m_helpSelection].clip;
        m_pauseItems[m_pauseSelection].element->m_entry = m_pauseItems[m_pauseSelection].clipSelected;
    } else {
        RefreshReplayPauseText();
        m_pauseHelpItems[m_helpSelection].element->m_entry = m_pauseHelpItems[m_helpSelection].clip;
        m_replayPauseItems[m_pauseSelection].element->m_entry = m_replayPauseItems[m_pauseSelection].clipSelected;
    }
}

// 0x004cc650
void GSMBMenu::ShowTitleHelp()
{
    UnbindMenuKeys();   // 0x004c69b0
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnHelpSelectKey, nullptr);
        g_keyboard->SetCallback(0x6c, OnHelpSelectKey, nullptr);
        g_keyboard->SetCallback(0x1f, OnTitleHelpDownKey, nullptr);
        g_keyboard->SetCallback(0x7f, OnTitleHelpUpKey, nullptr);
        g_keyboard->SetCallback(0x23, OnHelpBackKey, nullptr);
    }
    Pads_SetButtonCallback(PADBUTTON_A, OnHelpSelectKey, nullptr);
    Pads_SetButtonCallback(PADBUTTON_B, OnHelpBackKey, nullptr);
    Pads_SetPovCallback(PADPOV_DOWN, OnTitleHelpDownKey, nullptr);
    Pads_SetPovCallback(PADPOV_UP, OnTitleHelpUpKey, nullptr);
    RefreshTitleHelpText();   // 0x004cae30
    m_helpSelection = HELP_HOW_TO_PLAY;
    m_titleHelpItems[0].element->m_entry = m_titleHelpItems[0].clipSelected;
    m_mainItems[m_mainSelection].element->m_entry = m_mainItems[m_mainSelection].clip;
}

// 0x004cae30
void GSMBMenu::RefreshTitleHelpText()
{
    for (MainMenuItem& item : m_mainItems) {
        ClearText(item.text);
        item.element->m_position[1] = item.y;
    }
    PutText(m_titleHelpItems[HELP_HOW_TO_PLAY].text, TEXT_HOW_TO_PLAY);
    PutText(m_titleHelpItems[HELP_CONTROLS].text, TEXT_CONTROLS);
    PutText(m_titleHelpItems[HELP_CREDITS].text, TEXT_CREDITS);
    PutText(m_titleHelpItems[HELP_SETTINGS].text, TEXT_SETTINGS);
    PutText(m_titleHelpItems[HELP_BACK].text, TEXT_BACK);
    PutText(m_titleLibrary, "cancel", TEXT_BACK);
    PutText(m_titleLibrary, "select", TEXT_SELECT);
    m_mainMenuButtonB->m_entry = m_mainMenuButtonBClip;   // "back" shows
}

// 0x004c97f0
void GSMBMenu::TitleHelpDown()
{
    int previous = m_helpSelection;
    m_helpSelection = previous + 1 == HELP_COUNT ? 0 : previous + 1;
    m_titleHelpItems[previous].element->m_entry = m_titleHelpItems[previous].clip;
    m_titleHelpItems[m_helpSelection].element->m_entry = m_titleHelpItems[m_helpSelection].clipSelected;
}

// 0x004c0c80
void GSMBMenu::TitleHelpUp()
{
    int previous = m_helpSelection;
    m_helpSelection = previous - 1 == -1 ? HELP_COUNT - 1 : previous - 1;
    m_titleHelpItems[previous].element->m_entry = m_titleHelpItems[previous].clip;
    m_titleHelpItems[m_helpSelection].element->m_entry = m_titleHelpItems[m_helpSelection].clipSelected;
}

// 0x004c1ed0
void GSMBMenu::BackToMainMenu()
{
    UnbindMenuKeys();   // 0x004c69b0
    ShowMainMenu(1);
    RefreshMainMenuText();   // 0x004caf60
    m_titleHelpItems[m_helpSelection].element->m_entry = m_titleHelpItems[m_helpSelection].clip;
    m_mainItems[m_mainSelection].element->m_entry = m_mainItems[m_mainSelection].clipSelected;
}

// 0x004c0a50
void GSMBMenu::HelpSelect()
{
    switch (m_helpSelection) {
    case HELP_HOW_TO_PLAY:
        OpenPopup(&m_howToPlay);
        break;
    case HELP_CONTROLS:
        OpenPopup(&m_controls);
        break;
    case HELP_CREDITS:
        OpenPopup(&m_credits);
        break;
    case HELP_SETTINGS:
        if (g_menuStartsLevel == 0)   // not in the race mode
            ShowSettings();           // 0x004cc240
        break;
    case HELP_BACK:
        HelpBack();   // 0x004c0930
        break;
    default:
        break;
    }
}

// The popups are opened the same way everywhere: made current, then
// their vtable +0x0c.
void GSMBMenu::OpenPopup(SMBPopupMenu* popup)
{
    m_popup = popup;
    popup->Open();
}

void GSMBMenu::DropPopup()
{
    if (!m_popup)
        return;
    if (m_popup->IsUp())
        m_popup->Close();
    m_popup->Finish();
    m_popup = nullptr;
}

// 0x004cc630
void GSMBMenu::ShowStatistics()
{
    OpenPopup(&m_statistics);
}

// 0x004cc1e0
void GSMBMenu::ShowReplays(int mode)
{
    g_chapter->SetSide(0);   // 0x00476f50
    m_replays.SetMode(mode);
    OpenPopup(&m_replays);
    if (g_game->m_state == GAMESTATE_GAME) {
        RenderLayer_Add(this);   // 0x004f3f50
        m_state = MENU_NONE;
    }
}

// 0x004c53c0
void GSMBMenu::StartReplay()
{
    m_unk1038 = 1;
    UnbindMenuKeys();   // 0x004c69b0
    CoverForLevel();    // 0x004ccfc0
}

// 0x004cc240
void GSMBMenu::ShowSettings()
{
    OpenPopup(&m_settings);
}

// 0x004c67c0
void GSMBMenu::ReloadTitleMusic()
{
    g_titleMusicInstance.Stop();   // 0x004fca30
    m_worldMusicInstance.Stop();
    Platform::Thread_Sleep(10);
    delete g_titleMusic;           // 0x004fa200
    g_titleMusic = nullptr;
    delete m_worldMusic;
    m_worldMusic = nullptr;
    AudioCueDesc title;
    title.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    title.path = "audio/smbtitleloop.wav";
    g_titleMusic = AudioCue::Create(title);   // 0x004fab20
    if (!g_titleMusicInstance.IsPlaying())    // 0x004fb900
        g_titleMusic->Play(1, g_musicVolume, 0, &g_titleMusicInstance);   // 0x004fbd00
    AudioCueDesc world;
    world.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;
    world.path = "audio/smbworldloop.wav";
    m_worldMusic = AudioCue::Create(world);
}

// 0x004c0930
void GSMBMenu::HelpBack()
{
    if (m_state == MENU_PAUSE)
        BackToPause();
    else
        BackToMainMenu();
}

// ---------------------------------------------------------------------------
// The menus' message boxes

// 0x004cbbb0. Without Steam (0x004539e0, 0x004539d0) the original has a
// notice here that the leaderboards cannot be reached; these always can.
void GSMBMenu::ShowLeaderboards()
{
    bool levelPicked = m_selectedLevel != 99 && m_selectedLevel != 0x62 && m_selectedItem &&
                       (m_selectedItem->flags & (LEVELITEM_WARP | LEVELITEM_BOSS)) == 0;
    if (!levelPicked && m_state != MENU_MAIN && m_state != MENU_PAUSE)
        return;
    OpenPopup(&m_leaderboards);
}

// 0x004c8e70: yes to "leave the game?"
static void OnExitYes(void*)
{
    g_game->RequestQuit();   // the game's +0x10 vtable +0x14
}

// 0x004cbaa0
void GSMBMenu::ConfirmExit()
{
    AskYesNo(TEXT_CONFIRM_EXIT, TEXT_CONFIRM_EXIT_TEXT, OnExitYes, PopupMessage_Close);
}

// 0x004c8b90: the screen is covered: the title comes back.
static void OnLeftForTitle(void*, int, int)
{
    g_menuInputLock = 0;   // DAT_0070ad00
    g_menu->ShowTitleBack();
}

// 0x004cd5a0
void GSMBMenu::LeaveForTitle()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_worldTrans1;
    desc.onFinished = OnLeftForTitle;
    desc.showLayers = 1;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    UnbindMenuKeys();   // 0x004c69b0
}

// 0x004cd230
void GSMBMenu::ShowTitleBack()
{
    g_game->ChangeState(GAMESTATE_MAINMENU);   // 0x0046a5d0
    m_state = MENU_TITLE_BACK;
    Race_Stop();
    m_titleBack->Restart();
    if (g_titleMusic && !g_titleMusicInstance.IsPlaying())   // 0x004fb900
        g_titleMusic->Play(1, g_musicVolume, 0, &g_titleMusicInstance);   // 0x004fbd00
}

} // namespace SMB_1
