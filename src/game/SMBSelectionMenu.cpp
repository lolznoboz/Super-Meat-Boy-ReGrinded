// SuperMeatBoy\Src\SMBSelectionMenu.cpp
#include "SMBSelectionMenu.h"
#include "engine/Joystick.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/Keyboard.h"

#include <stdio.h>

namespace SMB_1 {

SMBSelectionMenu::~SMBSelectionMenu()
{
    delete[] m_rows;
}

// 0x004d2630: down: a press moves at once, a held key after 240 ms and
// then every 120 ms.
void OnSelectionDownKey(KeyState* key, void* arg)
{
    SMBSelectionMenu* menu = static_cast<SMBSelectionMenu*>(arg);
    if (key->state == KEYSTATE_PRESSED) {
        menu->SelectNext();   // vtable +0x20
        menu->m_downRepeat = 240;
    } else if (key->state == KEYSTATE_HELD) {
        menu->m_downRepeat -= g_engine->TimeStepMs();   // 0x004f99b0
        if (menu->m_downRepeat < 1) {
            menu->SelectNext();
            menu->m_downRepeat = 120;
        }
    }
}

// 0x004d25e0: the same for up.
void OnSelectionUpKey(KeyState* key, void* arg)
{
    SMBSelectionMenu* menu = static_cast<SMBSelectionMenu*>(arg);
    if (key->state == KEYSTATE_PRESSED) {
        menu->SelectPrevious();   // vtable +0x24
        menu->m_upRepeat = 240;
    } else if (key->state == KEYSTATE_HELD) {
        menu->m_upRepeat -= g_engine->TimeStepMs();
        if (menu->m_upRepeat < 1) {
            menu->SelectPrevious();
            menu->m_upRepeat = 120;
        }
    }
}

// 0x004d2220
void SMBSelectionMenu::Open()
{
    SMBPopupMenu::Open();
    if (m_upDownKeys == 1) {
        if (g_keyboard) {
            g_keyboard->SetCallback(0x1f, OnSelectionDownKey, this);   // down
            g_keyboard->SetCallback(0x7f, OnSelectionUpKey, this);     // up
        }
        Pads_SetPovCallback(PADPOV_DOWN, OnSelectionDownKey, this);
        Pads_SetPovCallback(PADPOV_UP, OnSelectionUpKey, this);
    }
}

// 0x004d22c0
void SMBSelectionMenu::Close()
{
    if (m_upDownKeys == 1) {
        if (g_keyboard) {
            g_keyboard->SetCallback(0x1f, nullptr, nullptr);
            g_keyboard->SetCallback(0x7f, nullptr, nullptr);
        }
        Pads_SetPovCallback(PADPOV_DOWN, nullptr, nullptr);
        Pads_SetPovCallback(PADPOV_UP, nullptr, nullptr);
    }
    SMBPopupMenu::Close();   // 0x004cfd60
}

// 0x004d2480
void SMBSelectionMenu::BuildRows(int count)
{
    delete[] m_rows;
    m_rows = new SelectionRow[count];
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);   // 0x005016b0
    int selectBar = m_library->FindClipIndex("selectbar");   // 0x00501280
    char name[16];
    for (int i = 0; i < count; ++i) {
        SelectionRow& row = m_rows[i];
        snprintf(name, sizeof(name), "row%isel", i + 1);   // 0x0044b7e0
        row.clipSelected = m_library->FindClipIndex(name);
        snprintf(name, sizeof(name), "row%idis", i + 1);
        row.clipDisabled = m_library->FindClipIndex(name);
        snprintf(name, sizeof(name), "row%ioff", i + 1);
        row.clipOff = m_library->FindClipIndex(name);
        row.element = clip->FindElement(row.clipOff, 0);   // 0x005009f0
        row.selectBarClip = selectBar;
        row.selectBar = clip->FindElement(selectBar, i);
    }
}

// 0x004d26a0: the row's bar lights (frame 1) and it shows "row<n>sel".
void SMBSelectionMenu::Highlight(int row)
{
    if (m_rows[row].selectBar)
        m_rows[row].selectBar->SetFrame(1);   // 0x00501da0
    if (m_rows[row].element)
        m_rows[row].element->m_entry = m_rows[row].clipSelected;
}

// 0x004d26e0: frame 2 and "row<n>off".
void SMBSelectionMenu::Unhighlight(int row)
{
    if (m_rows[row].selectBar)
        m_rows[row].selectBar->SetFrame(2);
    if (m_rows[row].element)
        m_rows[row].element->m_entry = m_rows[row].clipOff;
}

} // namespace SMB_1
