// The message box ("popup") the game shows over everything: a title, a
// text and up to two buttons, with a callback for each. The module is the
// generic part at 0x00454930 .. 0x00454e50 (the export files it under
// Src\Win32\File.cpp); the HUD draws the box (popup.am, 0x00461630) and
// takes the keys while it is up (0x00460a40 / 0x00460b30).
#pragma once

#include <stdint.h>

namespace SMB_1 {

enum PopupMessageFlags : uint32_t
{
    POPUP_HIDE_LAYERS = 0x01,   // the render layers are not drawn under it
    POPUP_HOLD_GAME = 0x02,     // the game's update does not run while it is up
    POPUP_BUTTON_A = 0x08,      // shows the "ok" button
    POPUP_BUTTON_B = 0x10,      // shows the "cancel" button
};

// The box's stages (DAT_00711dd4).
enum PopupMessageState
{
    POPUP_OPENING = 0,   // "popupin" playing
    POPUP_CLOSING = 1,   // "popupout" playing
    POPUP_OPEN = 2,      // "popupidle": the buttons work
    POPUP_CLOSED = 3,    // "popupout" done: the box goes at the next draw
};

typedef void (*PopupCallback)(void* arg);

// What to show (0x38 bytes; 0x00454930 clears it).
struct PopupMessageDesc
{
    uint32_t       flags = 0;             // +0x00 POPUP_*; 0 means no box
    const wchar_t* title = nullptr;       // +0x04 up to 0x80 characters
    const wchar_t* text = nullptr;        // +0x08 up to 0x100
    const wchar_t* okText = nullptr;      // +0x0c up to 0x80
    const wchar_t* cancelText = nullptr;  // +0x10 up to 0x80
    PopupCallback  onAccept = nullptr;    // +0x14 the "ok" key, while open
    PopupCallback  onCancel = nullptr;    // +0x18 the "cancel" key, while open
    PopupCallback  onClose = nullptr;     // +0x1c once the box is gone
    PopupCallback  onUpdate = nullptr;    // +0x20 each step while it is up
    void*          unk24 = nullptr;       // +0x24
    PopupCallback  onShown = nullptr;     // +0x28 when it goes up (by the HUD)
    void*          acceptArg = nullptr;   // +0x2c
    void*          cancelArg = nullptr;   // +0x30
    void*          closeArg = nullptr;    // +0x34
};

// 0x00454a20: puts the box up at the end of this step (closing the one
// that is up first).
void PopupMessage_Show(const PopupMessageDesc& desc);
// 0x00454c60: takes the box away at once.
void PopupMessage_Dismiss();
// 0x00454c90
bool PopupMessage_IsOpen();
// 0x00454ca0: an open box starts closing; a closed one goes (and the keys
// come back when `restoreKeys` is 1).
void PopupMessage_Finish(int restoreKeys);
// 0x00454e50: the usual "ok" / "cancel": closes the box.
void PopupMessage_Close(void* arg = nullptr);
// 0x00454cf0: no box and no draw hooks.
void PopupMessage_Reset();
// 0x00454d20: the hooks that draw the box and step it.
void PopupMessage_SetHooks(void (*render)(void* arg, int state), void (*update)(void* arg));
// 0x00454d40 / 0x00454d50
bool PopupMessage_DrawsLayers();
bool PopupMessage_UpdatesGame();
// 0x00454d60
void PopupMessage_SetState(int state);
int  PopupMessage_State();
// 0x00454d70: each step, before the game's update.
void PopupMessage_Update();
// 0x00454da0: each frame, after the render layers.
void PopupMessage_Render();
// 0x00454de0 / 0x00454e00: the box's "ok" / "cancel" keys.
void PopupMessage_Accept();
void PopupMessage_Cancel();
// 0x00454e20: each step, after the game's update: the box asked for
// goes up.
void PopupMessage_ShowPending();

// What the box shows.
uint32_t       PopupMessage_Flags();
const wchar_t* PopupMessage_Title();
const wchar_t* PopupMessage_Text();
const wchar_t* PopupMessage_OkText();
const wchar_t* PopupMessage_CancelText();

// The HUD's part, which the original calls directly: 0x00460a40 when the
// box goes up, 0x00460b30 / 0x00460bb0 when it goes.
void PopupMessage_SetHudHooks(void (*shown)(const PopupMessageDesc& desc),
                              void (*hidden)(int restoreKeys),
                              void (*dismissed)());

} // namespace SMB_1
