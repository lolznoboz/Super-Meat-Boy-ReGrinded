// Src\Input.cpp / Src\DIDevices.cpp / Src\Keyboard.cpp (keyboard part)
#define DIRECTINPUT_VERSION 0x0800
#include <stdlib.h>
#include "Input.h"
#include "Joystick.h"
#include "KeyCombo.h"
#include "Keyboard.h"
#include "Mouse.h"
#include "Engine.h"
#include "Log.h"
#include "Window.h"

#include <windows.h>
#include <dinput.h>
#include <mmsystem.h>
#include <string.h>

Keyboard* g_keyboard = nullptr;   // DAT_0070b6c0

static IDirectInput8A*       g_directInput = nullptr;   // DAT_0070ca50
static IDirectInputDevice8A* g_diKeyboard = nullptr;    // DAT_0070cb08
static HWND                  g_helperWindow = nullptr;  // DAT_0070ca54

// DAT_00695438: the DirectInput scan code (DIK_*) of each engine key code.
static const uint8_t kKeyScanCodes[KEY_COUNT] = {
    0x0b, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x1e, 0x73,
    0x7e, 0x4e, 0x28, 0xdd, 0x91, 0x96, 0x30, 0x0e, 0x2b, 0x2e, 0xa1, 0x3a,
    0x92, 0x33, 0x79, 0x20, 0x53, 0xd3, 0xb5, 0xd0, 0x12, 0xcf, 0x0d, 0x01,
    0x21, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57,
    0x58, 0x64, 0x65, 0x66, 0x22, 0x29, 0x23, 0xc7, 0x17, 0xd2, 0x24, 0x25,
    0x70, 0x94, 0x26, 0x1a, 0x1d, 0xcb, 0x38, 0x2a, 0xdb, 0x32, 0xec, 0xed,
    0xa4, 0x0c, 0x37, 0xa0, 0xeb, 0x31, 0xd1, 0x99, 0x7b, 0x45, 0x52, 0x4f,
    0x50, 0x51, 0x4b, 0x4c, 0x4d, 0x47, 0x48, 0x49, 0xb3, 0x9c, 0x8d, 0x18,
    0x56, 0x19, 0xc5, 0x34, 0xa2, 0xde, 0x90, 0xc9, 0x10, 0x13, 0x1b, 0x9d,
    0x1c, 0xcd, 0xb8, 0x36, 0xdc, 0x1f, 0x46, 0x27, 0x35, 0xdf, 0x39, 0x95,
    0x4a, 0xb7, 0x14, 0x0f, 0x16, 0x93, 0x97, 0xc8, 0x2f, 0xae, 0xb0, 0x11,
    0xe3, 0xea, 0xe6, 0xe9, 0xb2, 0xe7, 0xe5, 0xe8, 0x2d, 0x15, 0x7d, 0x2c
};

// 0x004f6850
Keyboard::Keyboard(bool second)
{
    memset(m_callbacks, 0, sizeof(m_callbacks));
    memset(m_saved, 0, sizeof(m_saved));
    if (second)
        return;
    if (g_keyboard)
        FatalError("A Keyboard has already been created, only support for 1 keyboard");
    g_keyboard = this;
}

// 0x004f6970
Keyboard::~Keyboard()
{
    if (g_keyboard == this)
        g_keyboard = nullptr;
}

// 0x004f6a60
void Keyboard::SetCallback(int key, KeyCallback fn, void* arg)
{
    if (key >= KEY_COUNT)
        FatalError("key < KEY_MAX_KEYS");   // an assert in the original
    m_callbacks[key].fn = fn;
    m_callbacks[key].arg = arg;
}

// 0x004f6aa0
void Keyboard::SaveCallbacks(void** out)
{
    if (out == nullptr) {
        memcpy(m_saved, m_callbacks, sizeof(m_callbacks));
    } else {
        void* block = malloc(sizeof(m_callbacks));
        memcpy(block, m_callbacks, sizeof(m_callbacks));
        *out = block;
    }
    memset(m_callbacks, 0, sizeof(m_callbacks));
}

// 0x004f6bf0
void Keyboard::RestoreCallbacks(void** in)
{
    if (in != nullptr && *in != nullptr) {
        memcpy(m_callbacks, *in, sizeof(m_callbacks));
        free(*in);
        *in = nullptr;
        return;
    }
    memcpy(m_callbacks, m_saved, sizeof(m_callbacks));
    memset(m_saved, 0, sizeof(m_saved));
}

// 0x00506aa0
void Input_StepKey(KeyState& key, bool down, int elapsedMs)
{
    if (down) {
        key.heldMs += elapsedMs;
        if (key.state == KEYSTATE_UP) {
            key.state = KEYSTATE_PRESSED;
            key.heldMs = 0;
        } else {
            key.state = KEYSTATE_HELD;
        }
        return;
    }
    key.state = (key.state == KEYSTATE_HELD || key.state == KEYSTATE_PRESSED) ? KEYSTATE_RELEASED : KEYSTATE_UP;
    key.heldMs = 0;
}

// 0x0052f230 and the keyboard half of 0x0052e6a0 (the device enumeration
// callback, which creates the keyboard and mouse once).
void Input_Init()
{
    HMODULE instance = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "TOMMUNISMENGINE_HELPERWIN";
    wc.hInstance = instance;
    RegisterClassExA(&wc);
    g_helperWindow = CreateWindowExA(0, "TOMMUNISMENGINE_HELPERWIN", "HELPERWIN", WS_OVERLAPPEDWINDOW,
                                     CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                     HWND_MESSAGE, nullptr, instance, nullptr);
    if (FAILED(DirectInput8Create(instance, DIRECTINPUT_VERSION, IID_IDirectInput8A,
                                  (void**)&g_directInput, nullptr)))
        FatalError("Couldn't create the DirectInput interface");
    if (SUCCEEDED(g_directInput->CreateDevice(GUID_SysKeyboard, &g_diKeyboard, nullptr))) {
        g_diKeyboard->SetDataFormat(&c_dfDIKeyboard);
        // The original asks for exclusive access (1) on the helper window
        // and polls only while the game window is in front; background
        // non-exclusive access gives the same result and always succeeds.
        g_diKeyboard->SetCooperativeLevel(g_helperWindow, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
    }
    new Mouse();   // 0x0051d370
    new Keyboard();
}

// 0x0052f380
void Input_Shutdown()
{
    delete g_mouse;
    if (g_diKeyboard) {
        g_diKeyboard->Unacquire();
        g_diKeyboard->Release();
        g_diKeyboard = nullptr;
    }
    if (g_directInput) {
        g_directInput->Release();
        g_directInput = nullptr;
    }
    if (g_helperWindow) {
        DestroyWindow(g_helperWindow);
        UnregisterClassA("TOMMUNISMENGINE_HELPERWIN", GetModuleHandleA(nullptr));
        g_helperWindow = nullptr;
    }
}

// The keys as they were last read, for the second player.
static BYTE  g_keysRead[256];
static bool  g_keysFresh = false;

// The rest of 0x0052ecc0: one reading into `kb`, calling its callbacks.
// True when a key went down.
static bool ApplyKeys(Keyboard* kb, const BYTE* keys, int elapsed)
{
    // The original loops over 0x100 codes, reading the table past its 0x90
    // entries; those extra slots only repeat real keys.
    bool anyPressed = false;
    int pressedKey = 0;
    uint8_t pressedScan = 0;
    for (int i = 0; i < KEY_COUNT; ++i) {
        KeyState& key = kb->m_keys[i];
        Input_StepKey(key, (keys[kKeyScanCodes[i]] & 0x80) != 0, elapsed);
        if (key.state == KEYSTATE_PRESSED) {
            pressedScan = kKeyScanCodes[i];
            anyPressed = true;
            pressedKey = i;
        }
        if (key.state != KEYSTATE_UP && kb->m_callbacks[i].fn)
            kb->m_callbacks[i].fn(&key, kb->m_callbacks[i].arg);
    }
    if (anyPressed) {
        kb->m_anyState = kb->m_anyState != 0 ? KEYSTATE_HELD : KEYSTATE_PRESSED;
        // 0x0052dd50 turns the scan code into a character (MapVirtualKey).
        UINT vk = MapVirtualKeyA(pressedScan, MAPVK_VSC_TO_VK);
        kb->m_lastChar = (uint8_t)MapVirtualKeyA(vk, MAPVK_VK_TO_CHAR);
        kb->m_lastKey = pressedKey;
        kb->m_anyDown = 1;
        if (kb->m_anyKeyCallback)
            kb->m_anyKeyCallback(0, 0);
    } else {
        if (kb->m_anyState == KEYSTATE_PRESSED || kb->m_anyState == KEYSTATE_HELD)
            kb->m_anyState = KEYSTATE_RELEASED;
        else if (kb->m_anyState == KEYSTATE_RELEASED)
            kb->m_anyState = KEYSTATE_UP;
        kb->m_lastChar = 0;
        kb->m_lastKey = 0;
        kb->m_anyDown = 0;
    }
    return anyPressed;
}

static const BYTE kNoKeys[256] = {};

// 0x0052ecc0
static void PollKeyboard()
{
    Keyboard* kb = g_keyboard;
    g_keysFresh = false;
    if (!kb || !g_diKeyboard || !g_window || GetForegroundWindow() != g_window->Handle())
        return;
    if (FAILED(g_diKeyboard->Poll()) && FAILED(g_diKeyboard->Acquire()))
        return;
    if (FAILED(g_diKeyboard->GetDeviceState(sizeof(g_keysRead), g_keysRead)))
        return;
    g_keysFresh = true;
    static DWORD lastPoll = timeGetTime();   // DAT_0070cb28
    DWORD now = timeGetTime();
    const bool mine = Input_KeyboardPlayer() == 0;
    if (ApplyKeys(kb, mine ? g_keysRead : kNoKeys, (int)(now - lastPoll)))
        Input_KeyboardUsed(0);   // not in the original
    lastPoll = now;
}

void Input_ReadSecondPlayer(Joystick& pad, Keyboard& keyboard)
{
    Input_ReadSecondPad(pad);
    if (!g_keysFresh)
        return;
    static DWORD lastPoll = timeGetTime();
    DWORD now = timeGetTime();
    const bool theirs = Input_KeyboardPlayer() == 1;
    if (ApplyKeys(&keyboard, theirs ? g_keysRead : kNoKeys, (int)(now - lastPoll)))
        Input_KeyboardUsed(1);
    lastPoll = now;
}

// 0x00507000 (0x0052f510: pads 0x0052eb70, mouse 0x0052ef50, keyboard)
void Input_Update()
{
    Input_PollPads();
    Mouse_Poll();   // 0x0052ef50
    PollKeyboard();
    KeyCombo_Update();
}

// Part of 0x00461c90: a button of any pad went down this poll.
bool Input_AnyPadButton()
{
    for (int i = 0; i < PAD_COUNT; ++i)
        if (g_pads[i].m_anyPressed == 1)
            return true;
    return false;
}
