// SuperMeatBoy\Src\SMBPopupMenu.cpp: the menus' popup screens (credits,
// how to play, controls, statistics ...), drawn over the title or the
// pause menu from "titlepopup.am".
#pragma once

#include <stdint.h>
#include "engine/Joystick.h"

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;

// 0x004d05b0: "titlepopup.am", shared by the popups (reference counted).
extern FlashLibrary* g_titlePopupLibrary;   // DAT_0070af88
void TitlePopup_AddRef();

// The popup's states (+0x18).
enum
{
    POPUPMENU_IN = 1,      // "in" plays
    POPUPMENU_OUT = 2,     // "out" plays, then Finish
    POPUPMENU_IDLE = 3,    // the idle clip
    POPUPMENU_DONE = 4,    // gone: the menu lets go of it
};

// SMB_1::SMBPopupMenu (vtable 0x00685458, 0x4c bytes).
class SMBPopupMenu
{
public:
    SMBPopupMenu();
    virtual ~SMBPopupMenu() {}

    // vtable +0x04, 0x004cfac0: the clips: `idleName`, "in" and "out" from
    // the library at `path`, or from titlepopup.am when it is NULL.
    virtual void Load(const char* path, const char* idleName);
    // vtable +0x08: takes its clips and title.
    virtual void Init() = 0;
    // vtable +0x0c, 0x004cf380: up it comes: the keys are put aside, and
    // escape closes it.
    virtual void Open();
    // vtable +0x10, 0x004cfd60: "out" plays, and the keys come back.
    virtual void Close();
    // vtable +0x14, 0x004cff40: "out" has ended.
    virtual void Finish();
    // vtable +0x18, 0x004d13b0
    virtual void Update() {}
    // vtable +0x1c, 0x004d0e10: "in", the idle clip or "out" on the
    // 853 x 480 camera.
    virtual void Render();

    // 0x004d1330
    bool IsFinished() const { return m_state == POPUPMENU_DONE; }
    // Whether it still has the keys (Close gives them back).
    bool IsUp() const { return m_state == POPUPMENU_IN || m_state == POPUPMENU_IDLE; }

protected:
    FlashLibrary*         m_library = nullptr;   // +0x04
    FlashLibraryInstance* m_in = nullptr;        // +0x08 "in"
    FlashLibraryInstance* m_out = nullptr;       // +0x0c "out"
    FlashLibraryInstance* m_loop = nullptr;      // +0x10 played (and restarted) with flag 0x100000
    FlashLibraryInstance* m_idle = nullptr;      // +0x14
    int                   m_state = 0;           // +0x18
    uint32_t              m_flags = 0x400;       // +0x1c low 10 bits: shown; 0x400: escape closes it
    void*                 m_savedPovs[4] = {};    // +0x20 the pads' (0x00504d00)
    void*                 m_savedButtons[4] = {}; // +0x30
    void*                 m_savedKeys = nullptr; // +0x40 0x004f6aa0
    const wchar_t*        m_title;               // +0x44 "title"
};

// SMB_1::SMBCreditMenu (vtable 0x0068547c)
class SMBCreditMenu : public SMBPopupMenu
{
public:
    void Init() override;   // 0x004d0320
    void Open() override;   // 0x004ceff0
};

// SMB_1::SMBHowToPlayMenu (vtable 0x006854a0)
class SMBHowToPlayMenu : public SMBPopupMenu
{
public:
    void Init() override;   // 0x004d0340
};

// SMB_1::SMBControlsMenu (vtable 0x006854c4): the keyboard's picture, or
// the pad's while the first pad is in use.
class SMBControlsMenu : public SMBPopupMenu
{
public:
    void Init() override;     // 0x004d02c0
    void Open() override;     // 0x004cef50
    void Update() override;   // 0x004d1350
    void Render() override;   // 0x004d0db0

private:
    void PickPage();

    FlashLibraryInstance* m_keyboardIdle = nullptr;   // +0x4c "how2idle"
    FlashLibraryInstance* m_padIdle = nullptr;        // +0x50 "howidle"
};

// SMB_1::SMBCharSwitch (vtable 0x00685554): "switch character" in the
// pause menu: thirteen faces in rows of six; a pick ends the pause.
class SMBCharSwitch : public SMBPopupMenu
{
public:
    void Init() override;     // 0x004d0100
    void Open() override;     // 0x004cec20
    void Close() override;    // 0x004cfc00
    void Finish() override;   // 0x004cfeb0
    void Render() override;   // 0x004d0be0

    // 0x004d0b80 / 0x004d0a00 / 0x004d0a90 / 0x004d0af0: a row up or
    // down, one left or right.
    void MoveUp();
    void MoveDown();
    void MoveLeft();
    void MoveRight();
    // 0x004d0680: an unlocked character is played from now on.
    void Pick();

private:
    // 0x004d11b0: the character's name, or "??????" while locked.
    void ShowName();
    // The faces of the Characters setting's clip (not in the original).
    void SetupFaces();

    class FlashTextField* m_name = nullptr;           // +0x4c "charname"
    class FlashTextField* m_bandageCount = nullptr;   // +0x50 "bandagenumber"
    FlashLibraryInstance* m_bandage = nullptr;        // +0x54 "bandaid"
    FlashLibraryInstance* m_dot1 = nullptr;           // +0x58 the second "dot"
    FlashLibraryInstance* m_dot2 = nullptr;           // +0x5c the eighteenth "dot"
    FlashLibraryInstance* m_page = nullptr;           // +0x60 "page"
    int                   m_selection = 0;            // +0x64
    int                   m_picked = 0;               // +0x68 1: the pause ends with "out"
    // Not in the original: the setting the faces are for, and each
    // setting's idle clip (CharacterSet order).
    int                   m_set = -1;
    FlashLibraryInstance* m_setIdles[3] = {};
};

// SMB_1::SMBStatisticsMenu (vtable 0x006854e8)
class SMBStatisticsMenu : public SMBPopupMenu
{
public:
    void Init() override;     // 0x004d0390
    void Open() override;     // 0x004cf580
    // Not in the original: W (the pad's Y) opens the achievements' list. The
    // prompt for it is in the art ("buttony" and "achevetext" in "statsidle"),
    // which the original's titlepopup.am does not have.
    void Close() override;
};

// Puts `text` in the library's text field `name`, if it has one.
void PutTextA(FlashLibrary* library, const char* name, const char* text);
// 0x004bbef0: the credits' text fields; `withTitle` 1: the game's name too.
void PutXboxCredits(FlashLibrary* library, int withTitle);

} // namespace SMB_1
