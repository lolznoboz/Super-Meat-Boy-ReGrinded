// SuperMeatBoy\Src\SMBMenu.cpp: the character select, shown between the
// level select and the level when more than one character is unlocked.
#include "SMBMenu.h"
#include "engine/Joystick.h"
#include "engine/KeyCombo.h"
#include "CutSceneManager.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SuperMeatBoy.h"
#include "MeatBoyCharactor.h"
#include "ConsoleCharacters.h"
#include "Achievements.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Keyboard.h"

#include <stdio.h>

namespace SMB_1 {

// DAT_006f79b4: the row's last turn: 0 towards the previous character,
// 1 towards the next, 2 still (keys are only taken when still).
static int g_characterRowTurn = 2;

// The cheat codes, entered while the row is up (set up at the end of
// 0x004be680). The words are spelled in engine key codes; other keys in
// between do not matter. The character comes up whether or not it is
// listed or unlocked.
static KeyCombo g_codeUnused = {      // DAT_0070ade0: followed, but gives nothing
    { { PADBUTTON_LB }, { PADBUTTON_LB }, { PADBUTTON_LB },
      { PADBUTTON_B }, { PADBUTTON_B }, { PADBUTTON_B }, { PADBUTTON_X } }, 7, 2000, 0, 0 };
static KeyCombo g_codeBrownie = {     // DAT_0070ae58
    { { PADBUTTON_RB }, { PADBUTTON_RB }, { PADBUTTON_RB },
      { PADBUTTON_B }, { PADBUTTON_B }, { PADBUTTON_B }, { PADBUTTON_X } }, 7, 2000, 0, 0 };
static KeyCombo g_codeTofuBoy = {     // DAT_0070aeb8 "petaphile"
    { { 0x61 }, { 0x20 }, { 0x7a }, { 0x0a }, { 0x61 }, { 0x36 }, { 0x38 }, { 0x3e }, { 0x20 } }, 9, 2500, 0, 1 };
static KeyCombo g_codeGooBall = {     // DAT_0070af18 "ballgoo"
    { { 0x12 }, { 0x0a }, { 0x3e }, { 0x3e }, { 0x34 }, { 0x5f }, { 0x5f } }, 7, 2500, 0, 1 };
static KeyCombo g_codeTim = {         // DAT_0070ad60 "outatime"
    { { 0x5f }, { 0x7c }, { 0x7a }, { 0x0a }, { 0x7a }, { 0x38 }, { 0x45 }, { 0x20 } }, 8, 2500, 0, 1 };
static KeyCombo* const kCodes[] = { &g_codeBrownie, &g_codeUnused, &g_codeTofuBoy, &g_codeGooBall, &g_codeTim };

// Brownie also needs chapter 4 open (0x004798a0).
static bool BrownieCodeEntered()
{
    return g_codeBrownie.IsComplete() && g_chapterData->IsChapterUnlocked(4);
}

// The locdb rows of each character's pros, cons, name and game (the
// switch in 0x004c4a30). A character missing here keeps the rows of the
// one listed before it, as in the original (the switch has no default).
struct CharacterTexts
{
    int character;
    int proText, conText, nameText, gameText;
};
static const CharacterTexts kCharacterTexts[] = {
    { 0x00, 0x86, 0x96, 0x107, -1 },     // Meat Boy
    { 0x01, 0x89, 0x99, 0x109, -1 },
    { 0x02, 0x87, 0x97, 0x108, -1 },
    { 0x03, 0x88, 0x98, 0x10a, -1 },
    { 0x07, 0x8a, 0x9a, 0x10b, 0x11c },
    { 0x08, 0x91, 0xa1, 0x114, 0x121 },  // Gish (console only: the PC switch has no row)
    { 0x09, 0x84, 0x94, 0x105, 0x123 },  // Spelunky (console only)
    { 0x0a, 0xe9, 0xea, 0x132, 0x133 },
    { 0x0b, 0x8b, 0x9b, 0x10c, 0x11d },
    { 0x0c, 0xeb, 0xec, 0x134, 0x135 },
    { 0x0e, 0xed, 0xee, 0x136, 0x137 },
    { 0x0f, 0x8f, 0x9f, 0x112, 0x11e },  // Pink Knight (console only)
    { 0x10, 0x8c, 0x9c, 0x10d, 0x120 },
    { 0x11, 0x92, 0xa2, 0x115, 0x122 },  // The Ninja (console only)
    { 0x12, 0x8e, 0x9e, 0x10f, 0x125 },
    { 0x13, 0xef, 0xf0, 0x138, 0x139 },
    { 0x15, 0xe7, 0xe8, 0x130, 0x131 },
    { 0x16, 0x8d, 0x9d, 0x10e, 0x124 },
    { 0x17, 0xe3, 0xe4, 0x12c, 0x12d },
    { 0x18, 0x83, 0x93, 0x104, 0x11a },
    { 0x1d, 0x85, 0x95, 0x106, 0x11b },  // Tim (console only: no row on PC)
    { 0x1b, 0x90, 0xa0, 0x113, 0x11f },
};

// The console characters' face clip names (Kyle's art, not in the
// original data).
static const char* ConsoleFacePrefix(int character)
{
    switch (character) {
    case CHAR_GISH:       return "gish";
    case CHAR_SPELUNKY:   return "spelunky";
    case CHAR_PINKKNIGHT: return "pinkknight";
    case CHAR_THENINJA:   return "ninja";
    case CHAR_TIM:        return "tim";
    default:              return nullptr;
    }
}

// The menu's order with the console characters (not in the original,
// which lists 0-29 in turn; the PC set keeps that): stepping right (back through the list) from Meat
// Boy, each comes just before the PC character Kyle asked for. The ids themselves (saves, replays) are unchanged.
static const int kConsoleMenuOrder[] = {
    CHAR_MEATBOY, CHAR_MEATBOY_8BIT, CHAR_MEATBOY_4COLOR, CHAR_MEATBOY_4BIT,
    CHAR_DRFETUS, CHAR_BROWNIE, CHAR_BANDAGEGIRL, CHAR_MEATNINJA,
    CHAR_NAIJA, CHAR_TIM, CHAR_COMMANDERVIDEO,
    CHAR_RUNMAN, CHAR_SPELUNKY, CHAR_GOOBALL, CHAR_MRMINECRAFT,
    CHAR_THENINJA, CHAR_FLYWRENCH, CHAR_JILL, CHAR_VVVVVV, CHAR_PINKKNIGHT,
    CHAR_TOFUBOY, CHAR_MACHINARIUM, CHAR_ALIENHOMINID, CHAR_THEKID,
    CHAR_HEADCRAB, CHAR_GISH, CHAR_OGMO, CHAR_POTATOBOY, CHAR_MEATBOY_ENDING,
    CHAR_SPRINTMEATBOY,
};
// The PC set's order: the original's 0-29, but with Alien Hominid just
// before Josef stepping right (Kyle's choice; the original puts him
// first, after Meat Boy).
static const int kPcMenuOrder[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
    CHAR_MACHINARIUM, CHAR_ALIENHOMINID, 22, 23, 24, 25, 26, 28, 29,
};
static_assert(sizeof(kPcMenuOrder) / sizeof(kPcMenuOrder[0]) == 30, "every character once");
static_assert(sizeof(kConsoleMenuOrder) / sizeof(kConsoleMenuOrder[0]) == 30, "every character once");

// 0x00479910: characters listed even while locked.
static bool AlwaysListed(int character)
{
    switch (character) {
    case 1: case 2: case 3: case 0xa: case 0xc: case 0xe: case 0x13: case 0x15: case 0x17:
        return true;
    default:
        return false;
    }
}

// 0x004c4a30
void GSMBMenu::LoadCharacterMenu()
{
    if (!m_charTransLibrary) {
        m_charTransLibrary = new FlashLibrary(PlatformPath("/Menus/chartrans.am").c_str());
        m_curtainIn = m_charTransLibrary->FindMovieClip("curtiantransin");
        m_curtainOut = m_charTransLibrary->FindMovieClip("curtiantransout");
        m_charLibrary = new FlashLibrary(PlatformPath("/Menus/charactermenu.am").c_str());
        FlashLibrary* lib = m_charLibrary;
        m_charSelect = lib->FindMovieClip("characterselect");
        m_codeSound = lib->FindMovieClip("codesound");
        m_selectIcon = lib->FindMovieClip("selecticon");
        m_rowIdleClip = lib->FindClipIndex("rowidle");
        m_rowLeftClip = lib->FindClipIndex("rowleft");
        m_rowRightClip = lib->FindClipIndex("rowright");
        m_characterText = lib->FindTextField("charactertext");
        // The slots, in the order placeholder1, 3, 2, 4.
        const int slots[4] = { lib->FindClipIndex("placeholder1"), lib->FindClipIndex("placeholder3"),
                               lib->FindClipIndex("placeholder2"), lib->FindClipIndex("placeholder4") };
        FlashMovieClip* select = m_charSelect ? (FlashMovieClip*)lib->Entry(m_charSelect->m_entry) : nullptr;
        if (select)
            m_rowElement = select->FindElement(m_rowIdleClip);
        if (m_rowIdleClip != -1) {
            FlashMovieClip* row = (FlashMovieClip*)lib->Entry(m_rowIdleClip);
            for (int i = 0; i < 4; ++i)
                m_idleSlots[i] = row->FindElement(slots[i]);
        }
        if (m_rowRightClip != -1) {
            FlashMovieClip* row = (FlashMovieClip*)lib->Entry(m_rowRightClip);
            for (int set = 0; set < 2; ++set)
                for (int i = 0; i < 4; ++i)
                    m_rightSlots[set][i] = row->FindElement(slots[i], set);
        }
        if (m_rowLeftClip != -1) {
            FlashMovieClip* row = (FlashMovieClip*)lib->Entry(m_rowLeftClip);
            for (int set = 0; set < 2; ++set)
                for (int i = 0; i < 4; ++i)
                    m_leftSlots[set][i] = row->FindElement(slots[i], set);
        }
        m_bandageNumber = lib->FindTextField("bandagenumber");
    }

    // The original appends to the list; 0x004cd900 empties it when the
    // level select is unloaded.
    m_characters.clear();
    char name[32];
    CharacterTexts texts = kCharacterTexts[0];
    for (int i = 0; i < 30; ++i) {
        int c = g_characterSet == CHARSET_PC ? kPcMenuOrder[i] : kConsoleMenuOrder[i];
        // The Characters setting (not in the original) leaves out one set
        // or the other; a console character is listed, locked, as its PC
        // one is.
        if (!CharacterOffered(c))
            continue;
        bool console = IsConsoleCharacter(c);
        bool unlocked = CharacterUnlocked(c);   // 0x004798d0
        // Alien Hominid is also listed while locked (not in the original,
        // which leaves him out until he unlocks).
        if (!unlocked && !AlwaysListed(c) && !console && c != CHAR_ALIENHOMINID)   // 0x00479910
            continue;
        CharacterMenuEntry entry;
        entry.character = c;
        snprintf(name, sizeof(name), "%i-on", c + 1);
        entry.onClip = m_charLibrary->FindClipIndex(name);
        snprintf(name, sizeof(name), "%i-off", c + 1);
        entry.offClip = m_charLibrary->FindClipIndex(name);
        snprintf(name, sizeof(name), "%i-locked", c + 1);
        entry.lockedClip = m_charLibrary->FindClipIndex(name);
        snprintf(name, sizeof(name), "%i-blocked", c + 1);
        entry.blockedClip = m_charLibrary->FindClipIndex(name);
        if (console) {
            // Kyle's faces for the console characters (charactermenu in a
            // mod package): "<name>-on", "-off", "-locked", "-banned".
            // Without them the PC slot's placeholder (slot 9's for Tim)
            // stands in.
            if (const char* prefix = ConsoleFacePrefix(c)) {
                auto find = [&](const char* state, int fallback) {
                    snprintf(name, sizeof(name), "%s-%s", prefix, state);
                    int clip = m_charLibrary->FindClipIndex(name);
                    return clip != -1 ? clip : fallback;
                };
                entry.onClip = find("on", entry.onClip);
                entry.offClip = find("off", entry.offClip);
                entry.lockedClip = find("locked", entry.lockedClip);
                entry.blockedClip = find("banned", entry.blockedClip);
            }
            if (entry.onClip == -1) {
                entry.onClip = m_charLibrary->FindClipIndex("9-on");
                entry.offClip = m_charLibrary->FindClipIndex("9-off");
            }
            if (entry.lockedClip == -1) {
                // The PC counterpart's locked face.
                snprintf(name, sizeof(name), "%i-locked", ConsolePcCounterpart(c) + 1);
                entry.lockedClip = m_charLibrary->FindClipIndex(name);
            }
        }
        if (c == CHAR_ALIENHOMINID && entry.lockedClip == -1) {
            // The PC data has no "28-locked": Josef's, who unlocks with
            // him at 30 bandages, stands in.
            snprintf(name, sizeof(name), "%i-locked", CHAR_MACHINARIUM + 1);
            entry.lockedClip = m_charLibrary->FindClipIndex(name);
        }
        entry.unlocked = unlocked ? 1 : 0;
        entry.unk18 = 1;
        for (const CharacterTexts& t : kCharacterTexts) {
            if (t.character == c) {
                texts = t;
                break;
            }
        }
        entry.proText = texts.proText;
        entry.conText = texts.conText;
        entry.nameText = texts.nameText;
        entry.gameText = texts.gameText;
        m_characters.push_back(entry);
    }
    m_selectedCharacter = 0;
    RefreshCharacterText();
    m_codeSoundReady = 1;
}

int GSMBMenu::WrapCharacter(int index) const
{
    int last = (int)m_characters.size() - 1;
    if (last < index)
        return 0;
    if (index < 0)
        return last;
    return index;
}

// 0x004c9df0
void GSMBMenu::RefreshCharacterText()
{
    if (!m_charLibrary || m_characters.empty())
        return;
    const CharacterMenuEntry& entry = CharacterAt(m_selectedCharacter);
    bool known = entry.unlocked == 1;
    if (FlashTextField* field = m_charLibrary->FindTextField("charname"))
        field->SetText(L"%ls", known ? LocalizedText_Get(entry.nameText) : L"");
    if (FlashTextField* field = m_charLibrary->FindTextField("chargame"))
        field->SetText(L"%ls", known && entry.gameText != -1 ? LocalizedText_Get(entry.gameText) : L"");
    if (FlashTextField* field = m_charLibrary->FindTextField("charpro"))
        field->SetText(L"%ls", known ? LocalizedText_Get(entry.proText) : L"");
    if (FlashTextField* field = m_charLibrary->FindTextField("charcon"))
        field->SetText(L"%ls", known ? LocalizedText_Get(entry.conText) : L"");
}

// Keys: a press, or every 100 ms while held (0x004c9120 / 0x004c90c0).
static bool CharacterKeyRepeats(const KeyState* key)
{
    return key->state == KEYSTATE_PRESSED || (key->state == KEYSTATE_HELD && key->heldMs % 100 == 0);
}
static void OnCharacterLeft(KeyState* key, void*)    // 0x004c9120
{
    if (CharacterKeyRepeats(key))
        g_menu->NextCharacter();
}
static void OnCharacterRight(KeyState* key, void*)   // 0x004c90c0
{
    if (CharacterKeyRepeats(key))
        g_menu->PreviousCharacter();
}
static void OnCharacterSelect(KeyState* key, void*)  // 0x004c91b0
{
    if (key->state == KEYSTATE_PRESSED)
        g_menu->PickCharacter();
}

// 0x004c9390: the curtain has closed on the level select.
static void OnCurtainClosed(void*, int, int)
{
    g_menuInputLock = 1;
    g_menu->ShowCharacterMenu(0);
}

// The character select part of state 7 in 0x004cdd00. TODO: 0x00460390.
void GSMBMenu::OpenCharacterMenu()
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_curtainIn;
    desc.onFinished = OnCurtainClosed;
    desc.clearScreen = 0;
    g_cutSceneManager->Play(desc);   // 0x00463f40
    m_state = MENU_CHARACTERS_IN;
}

// 0x004cb8b0. TODO: +0x101c and its list.
void GSMBMenu::ShowCharacterMenu(int keepState)
{
    UnbindMenuKeys();   // 0x004c69b0
    Joystick* pad = PlayerPad();
    pad->SetPovCallback(PADPOV_LEFT, OnCharacterLeft, nullptr);
    pad->SetPovCallback(PADPOV_RIGHT, OnCharacterRight, nullptr);
    pad->SetButtonCallback(PADBUTTON_A, OnCharacterSelect, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x41, OnCharacterLeft, nullptr);     // left
        g_keyboard->SetCallback(0x6d, OnCharacterRight, nullptr);    // right
        g_keyboard->SetCallback(0x76, OnCharacterSelect, nullptr);   // space
        g_keyboard->SetCallback(0x6c, OnCharacterSelect, nullptr);   // enter
    }
    for (KeyCombo* code : kCodes)
        KeyCombo_Watch(code);
    m_state = MENU_CHARACTERS;
    if (keepState == 0 && m_curtainOut)
        m_curtainOut->Restart();
    if (m_bandageNumber)
        m_bandageNumber->SetTextA("%i", g_chapterData->TotalBandages());   // 0x00479550
}

// 0x004c60a0
void GSMBMenu::NextCharacter()
{
    if (g_characterRowTurn != 2 || m_characters.empty())
        return;
    m_selectedCharacter = WrapCharacter(m_selectedCharacter + 1);
    if (m_rowElement)
        m_rowElement->m_entry = m_rowRightClip;
    m_charSelect->m_time = 0.0f;
    g_characterRowTurn = 1;
    RefreshCharacterText();
}

// 0x004c6100
void GSMBMenu::PreviousCharacter()
{
    if (g_characterRowTurn != 2 || m_characters.empty())
        return;
    m_selectedCharacter = WrapCharacter(m_selectedCharacter - 1);
    if (m_rowElement)
        m_rowElement->m_entry = m_rowLeftClip;
    m_charSelect->m_time = 0.0f;
    g_characterRowTurn = 0;
    RefreshCharacterText();
}

// 0x004c6430: only an unlocked character can be picked.
void GSMBMenu::PickCharacter()
{
    if (m_characters.empty() || CharacterAt(m_selectedCharacter).unlocked != 1)
        return;
    m_state = MENU_CHARACTER_PICKED;
    m_charSelect->m_time = 0.0f;
    // 0x004c1cc0: the keys off.
    Joystick* pad = PlayerPad();
    pad->SetPovCallback(PADPOV_LEFT, nullptr, nullptr);
    pad->SetPovCallback(PADPOV_RIGHT, nullptr, nullptr);
    pad->SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    pad->SetPovCallback(PADPOV_UP, nullptr, nullptr);
    pad->SetPovCallback(PADPOV_DOWN, nullptr, nullptr);
    if (g_keyboard) {
        static const int kKeys[4] = { 0x41, 0x6d, 0x76, 0x6c };
        for (int k : kKeys)
            g_keyboard->SetCallback(k, nullptr, nullptr);
    }
}

// 0x004c9b10. A cheat code entered on this screen picks its character
// whichever one was selected.
void GSMBMenu::StartWithCharacter()
{
    CoverForLevel();   // 0x004ccfc0
    int character = CharacterAt(m_selectedCharacter).character;
    if (BrownieCodeEntered())
        character = CHAR_BROWNIE;
    else if (g_codeTofuBoy.IsComplete())
        character = CHAR_TOFUBOY;
    else if (g_codeGooBall.IsComplete())
        character = CHAR_GOOBALL;
    else if (g_codeTim.IsComplete())
        character = CHAR_TIM;
    for (KeyCombo* code : kCodes)
        KeyCombo_Forget(code);
    g_game->SetCharacter(character);   // 0x004665c0
}

// 0x004c6490: "codesound" plays once, until the menu is next loaded, when
// a code is in; Tim's code has no sound. Tofu Boy's gives his achievement.
void GSMBMenu::UpdateCodeSound()
{
    if (!m_codeSound || m_codeSoundReady == 0)
        return;
    if (BrownieCodeEntered() || g_codeTofuBoy.IsComplete() || g_codeGooBall.IsComplete())
        m_codeSoundPlaying = 1;
    if (g_codeTofuBoy.IsComplete())
        Achievements_Unlock(ACH_CHAR_TOFU);   // 0x00456c70
    if (m_codeSoundPlaying != 0) {
        m_codeSound->Render();
        if (!m_codeSound->IsPlaying()) {
            m_codeSoundReady = 0;
            m_codeSound->Restart();
            m_codeSoundPlaying = 0;
        }
    }
}

// The state 4 / 5 part of 0x004c6c30.
void GSMBMenu::RenderCharacterMenu()
{
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);   // 0x005047e0
    camera.Apply(2);                                                  // 0x00504750
    if (!m_charSelect || m_characters.empty())
        return;

    auto set = [](FlashElement* slot, int clip) {
        if (slot)
            slot->m_entry = clip;
    };
    int s = m_selectedCharacter;
    if (g_characterRowTurn == 2) {
        // Still: the selected one in the middle (lit once picked), its
        // neighbours either side.
        const CharacterMenuEntry& mid = CharacterAt(s);
        int middle = m_state == MENU_CHARACTER_PICKED ? mid.onClip : mid.Face();
        set(m_idleSlots[0], CharacterAt(WrapCharacter(s + 1)).Face());
        set(m_idleSlots[1], CharacterAt(WrapCharacter(s - 1)).Face());
        set(m_idleSlots[2], middle);
        set(m_idleSlots[3], -1);
    } else if (g_characterRowTurn == 1) {
        // Turning to the next: the old middle moves out.
        int from = WrapCharacter(s - 1);
        int faces[4] = { CharacterAt(WrapCharacter(from + 1)).Face(),
                         CharacterAt(WrapCharacter(from - 1)).Face(),
                         CharacterAt(from).Face(),
                         CharacterAt(WrapCharacter(WrapCharacter(from + 1) + 1)).Face() };
        for (int set_ = 0; set_ < 2; ++set_)
            for (int i = 0; i < 4; ++i)
                set(m_rightSlots[set_][i], faces[i]);
    } else {
        // Turning to the previous.
        int from = WrapCharacter(s + 1);
        int faces[4] = { CharacterAt(WrapCharacter(from + 1)).Face(),
                         CharacterAt(WrapCharacter(from - 1)).Face(),
                         CharacterAt(from).Face(),
                         CharacterAt(WrapCharacter(WrapCharacter(from - 1) - 1)).Face() };
        for (int set_ = 0; set_ < 2; ++set_)
            for (int i = 0; i < 4; ++i)
                set(m_leftSlots[set_][i], faces[i]);
    }

    UpdateCodeSound();
    if (m_selectIcon)
        SetButtonIcons(m_selectIcon->m_library, m_selectIcon);   // 0x004ccd40
    m_charSelect->Render();
    if (!m_charSelect->IsPlaying() && m_rowElement && m_rowElement->m_entry != m_rowIdleClip) {
        // The turn has played: back to the still row.
        m_rowElement->m_entry = m_rowIdleClip;
        g_characterRowTurn = 2;
        m_charSelect->m_time = 0.0f;
        m_charSelect->Restart();
    }
    if (m_curtainOut)
        m_curtainOut->Render();
}

} // namespace SMB_1
