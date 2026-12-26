// "Race Mode" in the title menu (see SMBRaceMenu.h).
#include "SMBRaceMenu.h"

#include "RaceMode.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "engine/Animation.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/Input.h"
#include "engine/Keyboard.h"
#include "engine/PopupMessage.h"

#include <string>
#include <wchar.h>

namespace SMB_1 {

// The text of each choice of levels (0x7100241f00), from 1 on: the
// chapters' names and "All chapters".
static const int kChapterText[9] = { 0x13f, 0xfb, 0xfc, 0xfd, 0xfe, 0xff, 0x100, 0x101, 0x140 };
static const int kWorldsText[3] = { 0x141, 0x142, 0x143 };   // "Light levels", "Dark levels", "Light & dark"

// A chapter's levels on one side: 20, and The End's 5.
static int LevelsOf(int chapter)
{
    return chapter == 6 ? 5 : 20;
}

static void PutText(FlashTextField* field, const wchar_t* text)
{
    if (field)
        field->SetText(L"%ls", text);
}

static void PutRow(FlashTextField* field, int row)
{
    PutText(field, LocalizedText_Get(row));
}

// 0x710006b92c: "1. " and the text, broken into lines of up to 30
// characters.
static std::wstring HowToText(int number, const wchar_t* text)
{
    static const int kLineLength = 30;   // fewer in Japanese and Korean
    std::wstring out = std::to_wstring(number) + L". ";
    int column = 0;
    while (*text != 0) {
        int word = 0;
        while (text[word] != 0 && text[word] != L' ' && text[word] < 0x3000)
            ++word;
        if (column != 0 && column + word > kLineLength) {
            out += L'\n';
            column = 0;
        }
        const int taken = text[word] != 0 ? word + 1 : word;   // with the character that ends it
        out.append(text, taken);
        text += taken;
        column += taken;
    }
    return out;
}

static void OnRaceAcceptKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBRaceMenu*>(arg)->Accept();
}
static void OnRaceBackKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBRaceMenu*>(arg)->Back();
}
static void OnRaceRemoveKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBRaceMenu*>(arg)->Remove();
}
static void OnRaceLeftKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBRaceMenu*>(arg)->Change(-1);
}
static void OnRaceRightKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBRaceMenu*>(arg)->Change(1);
}

SMBRaceMenu::SMBRaceMenu()
{
    m_rowCount = 3;
}

void SMBRaceMenu::Init()
{
    Load(nullptr, "raceidle");
    if (!m_library || !m_idle || m_idle->m_entry == -1)
        return;
    static const char* const kLabels[4] = { "music", "sound", "resolution", "fullscreen" };
    static const char* const kValues[4] = { "musicnumber", "soundnumber", "resnumber", "fullscreenon" };
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);
    for (int i = 0; i < 4; ++i) {
        m_label[i] = m_library->FindTextField(kLabels[i]);
        m_value[i] = m_library->FindTextField(kValues[i]);
        m_labelElement[i] = clip->FindElement(m_library->FindClipIndex((std::string("t_") + kLabels[i]).c_str()), 0);
    }
    m_titleField = m_library->FindTextField("title");
    m_remove = m_library->FindTextField("del");
    m_ok = m_library->FindTextField("ok");
    BuildRows(4);
    m_title = LocalizedText_Get(0x13c);   // "Race Mode"
}

void SMBRaceMenu::Open()
{
    SMBSelectionMenu::Open();
    m_modeRow = 0;
    m_page = PAGE_MODE;
    Pads_SetButtonCallback(PADBUTTON_A, OnRaceAcceptKey, this);
    Pads_SetButtonCallback(PADBUTTON_B, OnRaceBackKey, this);
    Pads_SetButtonCallback(PADBUTTON_Y, OnRaceRemoveKey, this);
    Pads_SetPovCallback(PADPOV_LEFT, OnRaceLeftKey, this);
    Pads_SetPovCallback(PADPOV_RIGHT, OnRaceRightKey, this);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, OnRaceAcceptKey, this);   // space
        g_keyboard->SetCallback(0x6c, OnRaceAcceptKey, this);   // enter
        g_keyboard->SetCallback(0x23, OnRaceBackKey, this);     // escape
        g_keyboard->SetCallback(0x83, OnRaceRemoveKey, this);   // w
        g_keyboard->SetCallback(0x41, OnRaceLeftKey, this);
        g_keyboard->SetCallback(0x6d, OnRaceRightKey, this);
    }
    SetPage(PAGE_MODE);
}

void SMBRaceMenu::Close()
{
    if (m_page == PAGE_HOW_TO)
        SetPage(PAGE_MODE);   // its labels go back
    for (int button : { PADBUTTON_A, PADBUTTON_Y })
        Pads_SetButtonCallback(button, nullptr, nullptr);
    for (int pov : { PADPOV_LEFT, PADPOV_RIGHT })
        Pads_SetPovCallback(pov, nullptr, nullptr);
    if (g_keyboard)
        for (int key : { 0x76, 0x6c, 0x83, 0x41, 0x6d })
            g_keyboard->SetCallback(key, nullptr, nullptr);
    SMBSelectionMenu::Close();
}

void SMBRaceMenu::ListPicked()
{
    m_sideCount = 0;
    int length = swprintf(m_pickedText, 256, L"%ls\n", LocalizedText_Get(0x150));   // "Chapters added:"
    if (length < 0)
        length = 0;
    bool any = false;
    for (int c = 1; c <= 7; ++c) {
        if (!g_chapterData->IsChapterUnlocked(c))
            m_picked[c] = 0;
        if (m_picked[c] == 0)
            continue;
        m_sideCount += LevelsOf(c);
        const int added = swprintf(m_pickedText + length, 256 - length, L"%lsCH%d", any ? L", " : L"", c);
        if (added > 0)
            length += added;
        any = true;
    }
}

int SMBRaceMenu::MaxCount() const
{
    return m_worlds == RACE_BOTH ? m_sideCount * 2 : m_sideCount;
}

void SMBRaceMenu::MoveLabel(FlashTextField* field, float x, float y)
{
    if (!field || !field->m_emitter)
        return;
    field->m_emitter->m_position[0] += x;
    field->m_emitter->m_position[1] += y;
}

void SMBRaceMenu::SelectRow(int row)
{
    m_selection = row;
    for (int i = 0; i < 4; ++i) {
        if (i == row)
            Highlight(i);
        else
            Unhighlight(i);
    }
}

void SMBRaceMenu::SetPage(int page)
{
    // The three texts of "How to Play" stand in the rows' labels, moved.
    static const float kHowToMove[3][2] = { { -25.0f, 0.0f }, { -25.0f, -15.0f }, { -25.0f, -50.0f } };
    const int from = m_page;
    if (from == PAGE_MODE)
        m_modeRow = m_selection;
    if (from == PAGE_HOW_TO && page != PAGE_HOW_TO)
        for (int i = 0; i < 3; ++i)
            MoveLabel(m_label[i], -kHowToMove[i][0], -kHowToMove[i][1]);
    m_page = page;
    for (int i = 0; i < 4; ++i) {
        PutText(m_label[i], L"");
        PutText(m_value[i], L"");
    }
    PutText(m_remove, L"");
    PutRow(m_titleField, page == PAGE_HOW_TO ? 0x22                                          // "How to Play"
                         : page == PAGE_RANDOM || page == PAGE_RANDOM_2 ? 0x149 : 0x13c);   // "Random Mode"
    int row = 0;
    switch (page) {
    case PAGE_MODE:
        PutRow(m_label[0], 0x148);   // "Normal Mode"
        PutRow(m_label[1], 0x149);
        PutRow(m_label[2], 0x22);
        PutRow(m_ok, 4);
        m_rowCount = 3;
        row = m_modeRow;
        break;
    case PAGE_NORMAL:
        PutRow(m_label[0], 0x144);   // "Levels"
        PutRow(m_label[1], 0x145);   // "Race type"
        PutRow(m_ok, 0x146);         // "Start race"
        m_rowCount = 2;
        break;
    case PAGE_RANDOM:
        ListPicked();
        PutRow(m_label[0], 0x144);
        PutRow(m_label[3], 0x151);   // "Next"
        m_rowCount = 4;
        row = from == PAGE_RANDOM_2 ? 3 : 0;
        break;
    case PAGE_RANDOM_2:
        PutText(m_label[0], m_pickedText);
        PutRow(m_label[2], 0x144);
        PutRow(m_label[3], 0x145);
        PutRow(m_ok, 0x146);
        m_rowCount = 4;
        row = 2;
        break;
    case PAGE_HOW_TO:
        for (int i = 0; i < 3; ++i) {
            PutText(m_label[i], HowToText(i + 1, LocalizedText_Get(0x14b + i)).c_str());
            MoveLabel(m_label[i], kHowToMove[i][0], kHowToMove[i][1]);
        }
        PutText(m_ok, L"");
        m_rowCount = 1;
        row = -1;   // (the Switch's arrow stands on the "1.")
        break;
    }
    SelectRow(row);
}

void SMBRaceMenu::SelectNext()
{
    if (m_page == PAGE_HOW_TO)
        return;
    int row = m_selection;
    do
        row = row + 1 < m_rowCount ? row + 1 : 0;
    while ((m_page == PAGE_RANDOM && (row == 1 || row == 2)) || (m_page == PAGE_RANDOM_2 && row < 2));
    SelectRow(row);
}

void SMBRaceMenu::SelectPrevious()
{
    if (m_page == PAGE_HOW_TO)
        return;
    int row = m_selection;
    do
        row = row > 0 ? row - 1 : m_rowCount - 1;
    while ((m_page == PAGE_RANDOM && (row == 1 || row == 2)) || (m_page == PAGE_RANDOM_2 && row < 2));
    SelectRow(row);
}

void SMBRaceMenu::Accept()
{
    if (!IsUp())
        return;
    switch (m_page) {
    case PAGE_MODE:
        SetPage(m_selection == 0 ? PAGE_NORMAL : m_selection == 1 ? PAGE_RANDOM : PAGE_HOW_TO);
        break;
    case PAGE_NORMAL:
    case PAGE_RANDOM_2:
        StartRace();
        break;
    case PAGE_RANDOM:
        if (m_selection == 0) {   // "Add", 0x710006a5a0
            for (int c = 1; c <= 7; ++c)
                if (m_randomChapter == c || m_randomChapter == RACE_ALL_CHAPTERS)
                    m_picked[c] = 1;
            ListPicked();
        } else if (m_sideCount > 0) {
            SetPage(PAGE_RANDOM_2);
        }
        break;
    default:
        break;
    }
}

void SMBRaceMenu::Remove()
{
    if (!IsUp() || m_page != PAGE_RANDOM || m_selection != 0)
        return;
    for (int c = 1; c <= 7; ++c)   // 0x710006a5fc
        if (m_randomChapter == c || m_randomChapter == RACE_ALL_CHAPTERS)
            m_picked[c] = 0;
    ListPicked();
}

void SMBRaceMenu::Back()
{
    if (!IsUp())
        return;
    if (m_page == PAGE_MODE)
        Close();
    else
        SetPage(m_page == PAGE_RANDOM_2 ? PAGE_RANDOM : PAGE_MODE);
}

void SMBRaceMenu::Change(int step)
{
    if (!IsUp())
        return;
    if ((m_page == PAGE_NORMAL || m_page == PAGE_RANDOM) && m_selection == 0) {
        // 0x710006a2f0, 0x710006a208: the open chapters, and all of them
        // together (in a normal race, once the last is open).
        int& chapter = m_page == PAGE_NORMAL ? m_chapter : m_randomChapter;
        for (int tries = 0; tries < RACE_ALL_CHAPTERS; ++tries) {
            chapter += step;
            if (chapter < 1)
                chapter = RACE_ALL_CHAPTERS;
            else if (chapter > RACE_ALL_CHAPTERS)
                chapter = 1;
            const bool all = chapter == RACE_ALL_CHAPTERS;
            if ((all && m_page == PAGE_RANDOM) || g_chapterData->IsChapterUnlocked(all ? 7 : chapter))
                break;
        }
    } else if ((m_page == PAGE_NORMAL && m_selection == 1) || (m_page == PAGE_RANDOM_2 && m_selection == 3)) {
        m_worlds = (m_worlds + step + 3) % 3;
    } else if (m_page == PAGE_RANDOM_2 && m_selection == 2) {
        // 0x710006a43c, 0x710006a4e8: in tens.
        m_count = step > 0 ? (m_count / 10 + 1) * 10 : (m_count - 1) / 10 * 10;
    }
}

void SMBRaceMenu::StartRace()
{
    if (!Input_CanSplit()) {
        // (The Switch shows its own window for the controllers.)
        PopupMessageDesc desc;
        desc.title = LocalizedText_Get(0x13c);
        desc.text = L"Race Mode is for two players.\nConnect a controller: one player\ncan use the keyboard.";
        desc.flags = POPUP_HOLD_GAME | 0x04 | POPUP_BUTTON_A;
        desc.okText = LocalizedText_Get(4);
        desc.onAccept = PopupMessage_Close;
        PopupMessage_Show(desc);
        return;
    }
    const bool random = m_page == PAGE_RANDOM_2;
    const int chapter = random ? RACE_ALL_CHAPTERS : m_chapter;
    const int count = m_count;
    Close();
    g_menu->StartTwoPlayerRace(chapter, m_worlds, random ? RACE_RANDOM : 0, m_picked, count);
}

// A button and its words show only where it does something.
void SMBRaceMenu::ShowButton(const char* clip, bool shown)
{
    FlashMovieClip* idle = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);
    if (FlashLibraryInstance* element = idle->FindElement(m_library->FindClipIndex(clip), 0))
        element->m_visible = shown ? 1 : 0;
}

void SMBRaceMenu::Render()
{
    if (!m_library || !m_idle || m_idle->m_entry == -1)
        return;
    // Labels that only tell something, or that cannot be picked yet, are
    // grey (0x7100294748).
    bool grey[4] = {};
    bool accept = m_page != PAGE_HOW_TO;
    const bool any = m_sideCount > 0;
    if (m_page == PAGE_NORMAL) {
        PutRow(m_value[0], kChapterText[m_chapter]);
        PutRow(m_value[1], kWorldsText[m_worlds]);
    } else if (m_page == PAGE_RANDOM) {   // 0x710006c9c4
        if (m_selection == 0) {
            PutRow(m_ok, 0x14e);       // "Add"
            PutRow(m_remove, 0x14f);   // "Remove"
        } else {
            PutText(m_ok, any ? LocalizedText_Get(4) : L"");
            PutText(m_remove, L"");
            accept = any;
        }
        PutRow(m_value[0], kChapterText[m_randomChapter]);
        PutText(m_label[1], m_pickedText);
        grey[1] = true;
        grey[3] = !any;
    } else if (m_page == PAGE_RANDOM_2) {   // 0x710006c9ec
        if (m_count > MaxCount())
            m_count = MaxCount();
        if (m_count < 10 && MaxCount() >= 10)
            m_count = 10;
        if (m_value[2])
            m_value[2]->SetText(L"%d", m_count);
        PutRow(m_value[3], kWorldsText[m_worlds]);
        grey[0] = true;
    }
    for (int i = 0; i < 4; ++i)
        if (m_labelElement[i])
            for (int k = 0; k < 3; ++k)
                m_labelElement[i]->m_colorOffset[k] = grey[i] ? 0.3f : 1.0f;
    ShowButton("buttona", accept);
    ShowButton("buttony", m_page == PAGE_RANDOM && m_selection == 0);
    SMBPopupMenu::Render();
}

} // namespace SMB_1
