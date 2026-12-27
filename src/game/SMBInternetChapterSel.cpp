// SuperMeatBoy\Src\SMBInternetChapterSel.cpp
#include "SMBInternetChapterSel.h"
#include "SMBMenu.h"
#include "TehInternets.h"
#include "engine/Animation.h"
#include "engine/GameLocalizedText.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"

#include <stdio.h>

namespace SMB_1 {

static void PutText(FlashTextField* field, const wchar_t* text)
{
    if (field)
        field->SetText(L"%ls", text);   // 0x00503c90
}

// 0x004bcd10
static void OnChapterAcceptKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBInternetChapterSel*>(arg)->Accept();
}

static void BindAccept(KeyCallback callback, void* arg)
{
    Pads_SetButtonCallback(PADBUTTON_A, callback, arg);
    if (!g_keyboard)
        return;
    for (int key : { 0x76, 0x6c, 0x71 })   // space, enter, s: as on the map
        g_keyboard->SetCallback(key, callback, arg);
}

// 0x004bc800
void SMBInternetChapterSel::Init()
{
    Load("/Menus/iloading.am", "loadchapter");
    m_in = m_library->FindMovieClip("loadin");
    m_out = m_library->FindMovieClip("loadout");
    m_rowCount = ROWS;
    BuildRows(ROWS);   // 0x004d2480
    char name[16];
    for (int i = 0; i < ROWS; ++i) {
        snprintf(name, sizeof(name), "name%i", i + 1);
        m_names[i] = m_library->FindTextField(name);
        snprintf(name, sizeof(name), "time%i", i + 1);
        m_counts[i] = m_library->FindTextField(name);
        PutText(m_names[i], L"");
        PutText(m_counts[i], L"");
    }
    PutText(m_library->FindTextField("date"), LocalizedText_Get(0x18));   // the original: 3, "Upload Date"
    PutText(m_library->FindTextField("cancel"), LocalizedText_Get(5));
    m_title = LocalizedText_Get(0x102);   // "Teh Internets"
}

void SMBInternetChapterSel::Open()
{
    SMBSelectionMenu::Open();
    // The original puts these in Init, where the base's Open writes over
    // them ("Select" and "Teh Internets").
    PutText(m_library->FindTextField("select"), LocalizedText_Get(1));   // "Select Chapter"
    PutText(m_library->FindTextField("title"), LocalizedText_Get(2));    // "Chapter Name"
    // On the chapter played last (the original: always the first).
    m_chapter = TehInternets_Picked() >= 0 ? TehInternets_Picked() : 0;
    int page = m_chapter - m_chapter % ROWS;
    m_selection = m_chapter - page;
    int picked = m_chapter;
    m_chapter = page;
    FillRows();
    m_chapter = picked;
    if (m_idle)
        m_idle->m_time = 30.0f;
    for (int i = 0; i < ROWS; ++i) {
        if (i == m_selection)
            Highlight(i);
        else
            Unhighlight(i);
    }
    BindAccept(OnChapterAcceptKey, this);
}

void SMBInternetChapterSel::Close()
{
    BindAccept(nullptr, nullptr);
    SMBSelectionMenu::Close();   // 0x004d22c0
}

void SMBInternetChapterSel::SelectNext()
{
    Unhighlight(m_selection);
    ++m_selection;
    ++m_chapter;
    if (m_chapter >= (int)TehInternets_Chapters().size()) {
        m_chapter = (int)TehInternets_Chapters().size() - 1;
        --m_selection;
    }
    if (m_selection >= ROWS) {
        m_selection = 0;
        FillRows();
    }
    Highlight(m_selection);
}

void SMBInternetChapterSel::SelectPrevious()
{
    if (m_chapter == 0)
        return;
    Unhighlight(m_selection);
    --m_chapter;
    if (--m_selection < 0) {
        m_selection = ROWS - 1;
        m_chapter -= ROWS - 1;
        FillRows();
        m_chapter += ROWS - 1;
    }
    Highlight(m_selection);
}

void SMBInternetChapterSel::FillRows()
{
    const std::vector<InternetChapter>& chapters = TehInternets_Chapters();
    for (int i = 0; i < ROWS; ++i) {
        int index = m_chapter + i;
        if (index < (int)chapters.size()) {
            if (m_names[i])
                m_names[i]->SetTextA("%s", chapters[index].title.c_str());
            if (m_counts[i])
                m_counts[i]->SetText(L"%i/%i", TehInternets_Beaten(index), TehInternets_Count(index));
        } else {
            PutText(m_names[i], L"");   // the original: 6, "Coming Soon"
            PutText(m_counts[i], L"");
        }
    }
}

void SMBInternetChapterSel::Accept()
{
    if (m_state == POPUPMENU_OUT || m_state == POPUPMENU_DONE || !TehInternets_Pick(m_chapter))
        return;
    Close();                // the map's keys come back, and go again
    g_menu->PickChapter();   // 0x821a4db0
}

} // namespace SMB_1
