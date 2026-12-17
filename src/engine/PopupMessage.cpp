// The message box module (0x00454930 .. 0x00454e50).
#include "PopupMessage.h"

#include <string.h>
#include <wchar.h>

namespace SMB_1 {

static uint32_t         s_flags = 0;            // DAT_007118b0
static wchar_t          s_title[0x80 + 1];      // DAT_007118b4
static wchar_t          s_text[0x100 + 1];      // DAT_007119b4
static wchar_t          s_okText[0x80 + 1];     // DAT_00711bb4
static wchar_t          s_cancelText[0x80 + 1]; // DAT_00711cb4
static PopupCallback    s_onClose = nullptr;    // DAT_00711db4
static PopupCallback    s_onUpdate = nullptr;   // DAT_00711db8
static void*            s_unk24 = nullptr;      // DAT_00711dbc
static PopupCallback    s_onAccept = nullptr;   // DAT_00711dc0
static PopupCallback    s_onCancel = nullptr;   // DAT_00711dc4
static void*            s_acceptArg = nullptr;  // DAT_00711dc8
static void*            s_cancelArg = nullptr;  // DAT_00711dcc
static void*            s_closeArg = nullptr;   // DAT_00711dd0
static int              s_state = POPUP_OPENING;   // DAT_00711dd4
static PopupMessageDesc s_pending;              // DAT_00711e68
static int              s_hasPending = 0;       // DAT_007117a4
static void (*s_render)(void*, int) = nullptr;  // DAT_007118a8
static void (*s_update)(void*) = nullptr;       // DAT_007118ac

static void (*s_hudShown)(const PopupMessageDesc&) = nullptr;   // 0x00460a40
static void (*s_hudHidden)(int) = nullptr;                      // 0x00460b30
static void (*s_hudDismissed)() = nullptr;                      // 0x00460bb0

// Copies at most `max` characters of `src` (none if NULL).
static void CopyText(wchar_t* dst, const wchar_t* src, size_t max)
{
    size_t n = 0;
    if (src) {
        n = wcslen(src);
        if (n >= max)
            n = max;
        memcpy(dst, src, n * sizeof(wchar_t));
    }
    dst[n] = 0;
}

// 0x00454a20
void PopupMessage_Show(const PopupMessageDesc& desc)
{
    if (s_flags != 0) {
        s_state = POPUP_CLOSED;
        s_flags = 0;
        if (s_hudHidden)
            s_hudHidden(1);
        if (s_onClose)
            s_onClose(s_closeArg);
    }
    s_flags = desc.flags;
    s_onClose = desc.onClose;
    s_onUpdate = desc.onUpdate;
    s_unk24 = desc.unk24;
    s_onAccept = desc.onAccept;
    s_onCancel = desc.onCancel;
    s_cancelArg = desc.cancelArg;
    s_acceptArg = desc.acceptArg;
    s_closeArg = desc.closeArg;
    s_state = POPUP_OPENING;
    CopyText(s_text, desc.text, 0x100);
    CopyText(s_title, desc.title, 0x80);
    CopyText(s_okText, desc.okText, 0x80);
    CopyText(s_cancelText, desc.cancelText, 0x80);
    s_pending = desc;
    s_hasPending = 1;
}

// 0x00454c60
void PopupMessage_Dismiss()
{
    if (s_flags == 0)
        return;
    s_flags = 0;
    if (s_hudDismissed)
        s_hudDismissed();
    if (s_onClose)
        s_onClose(s_closeArg);
}

// 0x00454c90
bool PopupMessage_IsOpen()
{
    return s_flags != 0;
}

// 0x00454ca0
void PopupMessage_Finish(int restoreKeys)
{
    if (s_state == POPUP_CLOSED) {
        s_flags = 0;
        if (s_hudHidden)
            s_hudHidden(restoreKeys);
        if (s_onClose)
            s_onClose(s_closeArg);
    } else if (s_state == POPUP_OPEN) {
        s_state = POPUP_CLOSING;
    }
}

// 0x00454e50
void PopupMessage_Close(void*)
{
    PopupMessage_Finish(1);
}

// 0x00454cf0
void PopupMessage_Reset()
{
    s_flags = 0;
    s_title[0] = s_text[0] = s_okText[0] = s_cancelText[0] = 0;
    s_onClose = s_onUpdate = s_onAccept = s_onCancel = nullptr;
    s_unk24 = s_acceptArg = s_cancelArg = s_closeArg = nullptr;
    s_state = POPUP_OPENING;
    s_render = nullptr;
    s_update = nullptr;
}

// 0x00454d20
void PopupMessage_SetHooks(void (*render)(void*, int), void (*update)(void*))
{
    s_render = render;
    s_update = update;
}

// 0x00454d40
bool PopupMessage_DrawsLayers()
{
    return (s_flags & POPUP_HIDE_LAYERS) == 0;
}

// 0x00454d50
bool PopupMessage_UpdatesGame()
{
    return (s_flags & POPUP_HOLD_GAME) == 0;
}

// 0x00454d60
void PopupMessage_SetState(int state)
{
    s_state = state;
}

int PopupMessage_State()
{
    return s_state;
}

// 0x00454d70
void PopupMessage_Update()
{
    if (s_flags != 0 && s_update) {
        s_update(nullptr);
        if (s_onUpdate)
            s_onUpdate(nullptr);
    }
}

// 0x00454da0
void PopupMessage_Render()
{
    if (s_flags != 0 && s_render) {
        s_render(nullptr, s_state);
        if (s_state == POPUP_CLOSED)
            PopupMessage_Finish(1);
    }
}

// 0x00454de0
void PopupMessage_Accept()
{
    if (s_onAccept && s_state == POPUP_OPEN)
        s_onAccept(s_acceptArg);
}

// 0x00454e00
void PopupMessage_Cancel()
{
    if (s_onCancel && s_state == POPUP_OPEN)
        s_onCancel(s_cancelArg);
}

// 0x00454e20
void PopupMessage_ShowPending()
{
    if (s_hasPending == 1) {
        if (s_hudShown)
            s_hudShown(s_pending);
        s_hasPending = 0;
    }
}

uint32_t       PopupMessage_Flags()      { return s_flags; }
const wchar_t* PopupMessage_Title()      { return s_title; }
const wchar_t* PopupMessage_Text()       { return s_text; }
const wchar_t* PopupMessage_OkText()     { return s_okText; }
const wchar_t* PopupMessage_CancelText() { return s_cancelText; }

void PopupMessage_SetHudHooks(void (*shown)(const PopupMessageDesc&), void (*hidden)(int),
                              void (*dismissed)())
{
    s_hudShown = shown;
    s_hudHidden = hidden;
    s_hudDismissed = dismissed;
}

} // namespace SMB_1
