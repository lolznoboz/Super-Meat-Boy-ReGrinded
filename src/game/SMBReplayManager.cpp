// SMB_1::SMBReplayManager (SuperMeatBoy\Src\SMBMenu.cpp)
#include "SMBReplayManager.h"
#include "engine/Joystick.h"
#include "SMBChapter.h"
#include "MeatBoyCharactor.h"
#include "ReplayRecorder.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/GameLocalizedText.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/PopupMessage.h"
#include "engine/Win32/File.h"
#include "platform/PlatformFile.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

namespace SMB_1 {

static void PutText(FlashTextField* field, const wchar_t* text)
{
    if (field)
        field->SetText(text);   // 0x00503c90
}

// 0x004d1450
SMBReplayManager::SMBReplayManager()
{
    m_rowCount = 3;
}

SMBReplayManager::~SMBReplayManager()
{
    delete m_files;
    delete[] m_entries;
}

// 0x004d1a70
void SMBReplayManager::Init()
{
    Load(nullptr, "replayidle");
    BuildRows(3);   // 0x004d2480
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(m_idle->m_entry);   // 0x005016b0
    char name[16];
    for (int i = 0; i < 3; ++i) {
        snprintf(name, sizeof(name), "name%i", i + 1);
        m_names[i] = m_library->FindTextField(name);   // 0x00501a60
        snprintf(name, sizeof(name), "date%i", i + 1);
        m_dates[i] = m_library->FindTextField(name);
        snprintf(name, sizeof(name), "icon%i", i + 1);
        m_icons[i] = clip->FindElement(m_library->FindClipIndex(name), 0);   // 0x00501800, 0x005009f0
    }
    for (int i = 0; i < 3; ++i) {
        PutText(m_names[i], L"");
        PutText(m_dates[i], L"");
        if (m_icons[i])
            m_icons[i]->SetFrame(0x31);   // 0x00501da0: no icon
    }
    m_title = LocalizedText_Get(0x7e);   // "Replay Manager"
}

// 0x004d2140: space / enter: watch.
static void OnWatchKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBReplayManager*>(arg)->Watch();   // 0x004d1e20
}

// 0x004d2080: space in mode 1: closes.
static void OnCloseKey(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBReplayManager*>(arg)->Close();   // vtable +0x10
}

// 0x004d20a0: yes: the file goes.
static void OnDeleteYes(void* arg)
{
    static_cast<SMBReplayManager*>(arg)->DeleteSelected();   // 0x004d1920
}

// 0x004d20b0: "w" (the pad's Y): "do you want to delete this replay?"
static void OnDeleteKey(KeyState* key, void* arg);

// 0x004d1570
void SMBReplayManager::Open()
{
    SMBSelectionMenu::Open();   // 0x004d2220
    ReadList();
    m_top = 0;
    m_watch = 0;
    m_selection = 0;
    ShowRows();
    if (m_mode == 0) {
        PutText(m_library->FindTextField("ok"), LocalizedText_Get(4));   // "Ok"
        Pads_SetButtonCallback(PADBUTTON_A, OnWatchKey, this);
        if (g_keyboard)
            g_keyboard->SetCallback(0x76, OnWatchKey, this);   // space
    } else {
        PutText(m_library->FindTextField("ok"), LocalizedText_Get(5));   // "Cancel"
        Pads_SetButtonCallback(PADBUTTON_A, OnCloseKey, this);
        if (g_keyboard)
            g_keyboard->SetCallback(0x76, OnCloseKey, this);
    }
    if (g_isDemo == 0) {
        Pads_SetButtonCallback(PADBUTTON_Y, OnDeleteKey, this);
        if (g_keyboard)
            g_keyboard->SetCallback(0x83, OnDeleteKey, this);   // w
    }
    PutText(m_library->FindTextField("date"), LocalizedText_Get(0x46));     // "Date"
    PutText(m_library->FindTextField("cancel"), LocalizedText_Get(5));
    PutText(m_library->FindTextField("del"), LocalizedText_Get(0xb5));      // "Delete"
}

// 0x004d1760
void SMBReplayManager::Close()
{
    Pads_SetButtonCallback(PADBUTTON_A, nullptr, nullptr);
    Pads_SetButtonCallback(PADBUTTON_Y, nullptr, nullptr);
    if (g_keyboard) {
        g_keyboard->SetCallback(0x76, nullptr, nullptr);
        g_keyboard->SetCallback(0x83, nullptr, nullptr);
    }
    SMBSelectionMenu::Close();   // 0x004d22c0
    for (int i = 0; i < 3; ++i) {
        PutText(m_names[i], L"");
        PutText(m_dates[i], L"");
    }
    if (m_mode == 1)
        g_game->m_levelStarting = 0;   // 0x00466960(0)
}

// 0x004d1840: once it is gone, the replay picked plays.
void SMBReplayManager::Finish()
{
    SMBPopupMenu::Finish();   // 0x004cff40
    if (m_watch == 1)
        g_menu->StartReplay();   // 0x004c53c0
    m_watch = 0;
}

// 0x004d2160
void SMBReplayManager::SetMode(int mode)
{
    m_mode = mode;
    if (mode == 1)
        g_game->m_levelStarting = 1;   // 0x00466960
}

// 0x004d1cc0 (with WinUserProfile slot 15, 0x004566c0 / 0x00454320, and
// the header read 0x004bb080); the date is the file's.
void SMBReplayManager::ReadList()
{
    delete m_files;
    m_files = nullptr;
    delete[] m_entries;
    m_entries = nullptr;
    // The profile is always signed in and ready on the PC.
    m_files = new std::vector<std::string>(Platform::File_List("UserData", ".rpl"));
    // In the order Windows finds them.
    std::sort(m_files->begin(), m_files->end(), [](const std::string& a, const std::string& b) {
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
            return toupper((unsigned char)x) < toupper((unsigned char)y);
        });
    });
    m_entries = new ReplayListEntry[m_files->size() + 1];
    for (size_t i = 0; i < m_files->size(); ++i) {
        ReplayListEntry& entry = m_entries[i];
        std::string path = "UserData/" + (*m_files)[i];
        // The file starts: the name (16 bytes), a byte that is 0 when the
        // replay is unusable, the icon byte, 2 bytes and 4 bytes.
        uint8_t header[0x18] = {};
        bool read = false;
        if (Platform::ReadFile* file = Platform::File_OpenRead(path.c_str())) {
            read = Platform::File_ReadAt(file, 0, header, sizeof(header)) == sizeof(header);
            Platform::File_Close(file);
        }
        memcpy(entry.name, header, 16);
        entry.name[15] = 0;
        entry.icon = header[0x11];
        entry.broken = (!read || header[0x10] == 0) ? 1 : 0;
        // 0x004545c0: the file's time.
        Platform::FileTime time;
        if (Platform::File_Time(path.c_str(), &time)) {
            entry.month = (uint16_t)time.month;
            entry.day = (uint16_t)time.day;
            entry.year = (uint16_t)time.year;
            entry.unk1a[0] = (uint16_t)time.hour;
            entry.unk1a[1] = (uint16_t)time.minute;
            entry.unk1a[2] = (uint16_t)time.second;
        }
    }
}

// 0x004d1f00
void SMBReplayManager::ShowRows()
{
    int count = m_files ? (int)m_files->size() : 0;
    for (int row = 0; row < 3; ++row) {
        int frame = 0x31;
        int index = m_top + row;
        if (count != 0 && index < count) {
            ReplayListEntry& entry = m_entries[index];
            if (entry.broken == 0) {
                if (m_names[row])
                    m_names[row]->SetTextA(entry.name);   // 0x00503c40
                // TODO: y/m/d when the Steam language is Japanese (0x00453c90).
                if (m_dates[row])
                    m_dates[row]->SetText(L"%i/%i/%i", entry.month, entry.day, entry.year);
                frame = entry.icon == 5 ? 1 : entry.icon + 1;
            } else {
                PutText(m_names[row], LocalizedText_Get(0xb1));   // "Replay Error"
                PutText(m_dates[row], L"0/0/0");
                frame = 1;
            }
        } else {
            PutText(m_names[row], LocalizedText_Get(0x45));   // "Empty"
            PutText(m_dates[row], L"--");
        }
        if (m_icons[row])
            m_icons[row]->SetFrame(frame);
        if (count != 0 && row == m_selection)
            Highlight(row);
        else
            Unhighlight(row);
    }
}

// 0x004d19f0: the list scrolls under the last row.
void SMBReplayManager::SelectNext()
{
    if (!m_files || m_files->empty() || (m_flags & 0xfff00000) == 0x100000)
        return;
    int count = (int)m_files->size();
    Unhighlight(m_selection);
    ++m_selection;
    ++m_top;
    if (m_top == count) {
        m_top = count - 1;
        --m_selection;
    }
    if (m_selection >= m_rowCount) {
        m_selection = 0;
        ShowRows();
    }
    Highlight(m_selection);
}

// 0x004d1870
void SMBReplayManager::SelectPrevious()
{
    if (!m_files || m_files->empty() || (m_flags & 0xfff00000) == 0x100000)
        return;
    Unhighlight(m_selection);
    if (--m_top < 0)
        m_top = 0;
    if (--m_selection < 0) {
        int top = m_top;
        m_selection = m_rowCount - 1;
        if (top > 0) {
            m_top = top - m_rowCount + 1;
            ShowRows();
            m_top = top;
            Highlight(m_selection);
            return;
        }
        m_top = top;
        m_selection = 0;
    }
    Highlight(m_selection);
}

// 0x004d1c00: whether the replay picked can be opened. (The original only
// opens the file; here the header and the level it names must be good too,
// since the original would go on without a level.)
bool SMBReplayManager::CanWatch() const
{
    const ReplayListEntry& entry = m_entries[m_top];
    if (entry.broken != 0 || entry.icon > CHAR_TIM)
        return false;
    std::string path = std::string("Levels/") + entry.name + ".smbl";
    return File::Exists(path.c_str(), 0);
}

// 0x004d19d0 (through 0x004c18c0)
const ReplayListEntry* SMBReplayManager::Selected() const
{
    return m_entries && m_files && m_top < (int)m_files->size() ? &m_entries[m_top] : nullptr;
}

// 0x004d1eb0
void SMBReplayManager::LoadSelected()
{
    if (!Selected())
        return;
    std::string path = "UserData/" + (*m_files)[m_top];
    g_replayRecorder->Load(path.c_str());   // 0x004bb2a0
}

// 0x004d1e20
void SMBReplayManager::Watch()
{
    if (!m_files || m_files->empty())
        return;
    if (CanWatch()) {
        m_watch = 1;
        Close();
        return;
    }
    m_watch = 0;
    PopupMessageDesc desc;   // 0x00454930
    desc.flags = 0x0e;
    desc.title = LocalizedText_Get(0xae);   // "Save File Corrupt"
    desc.text = LocalizedText_Get(0xdf);    // "Replay is corrupted and cannot be loaded..."
    desc.okText = LocalizedText_Get(4);
    desc.onAccept = PopupMessage_Close;
    PopupMessage_Show(desc);   // 0x00454a20
}

static void OnDeleteKey(KeyState* key, void* arg)
{
    SMBReplayManager* menu = static_cast<SMBReplayManager*>(arg);
    if (key->state != KEYSTATE_PRESSED || g_isDemo != 0)
        return;
    PopupMessageDesc desc;
    desc.title = LocalizedText_Get(0x53);   // "Confirm Delete"
    desc.text = LocalizedText_Get(0x54);    // "Do you want to delete this replay?"
    desc.flags = 0x1e;
    desc.okText = LocalizedText_Get(4);
    desc.cancelText = LocalizedText_Get(5);
    desc.onAccept = OnDeleteYes;
    desc.onCancel = PopupMessage_Close;
    desc.acceptArg = menu;
    PopupMessage_Show(desc);
}

// 0x004d1920 (WinUserProfile slot 14, 0x004567b0: DeleteFile on
// UserData/<name>).
void SMBReplayManager::DeleteSelected()
{
    if (!m_files || m_files->empty())
        return;
    std::string path = "UserData/" + (*m_files)[m_top];
    Platform::File_Delete(path.c_str());
    m_top = 0;
    m_selection = 0;
    PopupMessage_Finish(1);   // 0x00454ca0
    ReadList();
    ShowRows();
}

} // namespace SMB_1
