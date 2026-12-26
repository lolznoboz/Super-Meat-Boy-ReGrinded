// SuperMeatBoy\Src\SMBSelectionMenu.cpp: a popup with rows picked with up
// and down (the settings and the replays).
#pragma once

#include "SMBPopupMenu.h"
#include "engine/Keyboard.h"

namespace SMB_1 {

class FlashLibraryInstance;
class SMBSelectionMenu;

// 0x004d2630 / 0x004d25e0: the down and up keys.
void OnSelectionDownKey(::KeyState* key, void* arg);
void OnSelectionUpKey(::KeyState* key, void* arg);

// One row (0x18 bytes, array at +0x4c).
struct SelectionRow
{
    int                   clipSelected = -1;   // +0x00 "row<n>sel"
    int                   clipDisabled = -1;   // +0x04 "row<n>dis"
    int                   clipOff = -1;        // +0x08 "row<n>off"
    FlashLibraryInstance* element = nullptr;   // +0x0c the row's element (placed from "row<n>off")
    int                   selectBarClip = -1;  // +0x10 "selectbar"
    FlashLibraryInstance* selectBar = nullptr; // +0x14 the row's select bar
};

// SMB_1::SMBSelectionMenu (constructor 0x004d21a0).
class SMBSelectionMenu : public SMBPopupMenu
{
public:
    SMBSelectionMenu() = default;
    ~SMBSelectionMenu() override;

    // 0x004d2220: up and down move the selection (with repeat).
    void Open() override;
    // 0x004d22c0
    void Close() override;

    // vtable +0x20 / +0x24: the next and the previous row.
    virtual void SelectNext() {}
    virtual void SelectPrevious() {}

protected:
    // 0x004d2480: rows "row1..." to "row<count>..." of the idle clip.
    void BuildRows(int count);
    // 0x004d26a0 / 0x004d26e0
    void Highlight(int row);
    void Unhighlight(int row);

    friend void OnSelectionDownKey(::KeyState*, void*);
    friend void OnSelectionUpKey(::KeyState*, void*);

    SelectionRow* m_rows = nullptr;     // +0x4c
    int           m_selection = 0;      // +0x54
    int           m_rowCount = 0;       // +0x5c
    int           m_upRepeat = 0;       // +0x60 ms until up repeats
    int           m_downRepeat = 0;     // +0x64 ms until down repeats
    int           m_upDownKeys = 1;     // +0x68 1: up and down are bound
};

} // namespace SMB_1
