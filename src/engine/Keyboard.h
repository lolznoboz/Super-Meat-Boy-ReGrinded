// Keyboard (Src\Keyboard.cpp). Key codes are the engine's own numbering,
// an index into g_keyNames: for example 31 "down", 65 "left", 67 "shift",
// 109 "right", 118 "space", 127 "up".
#pragma once

enum { KEY_COUNT = 0x90 };

extern const char* const g_keyNames[KEY_COUNT];

// 0x004f6b40: the key code for a buttonmap.cfg name, 0 if unknown.
int Keyboard_KeyFromName(const char* name);


#include <stdint.h>

// One key's state (0x0c bytes), stepped by 0x00506aa0 each poll.
enum KeyStateValue
{
    KEYSTATE_UP = 0,
    KEYSTATE_PRESSED = 1,    // down this poll, up the last
    KEYSTATE_HELD = 2,
    KEYSTATE_RELEASED = 3,
    KEYSTATE_DISABLED = 4,   // what KeyState returns while input is blocked
};

struct KeyState
{
    int state = KEYSTATE_UP;   // +0x00
    int heldMs = 0;            // +0x04
    int unk08 = 0;
};

typedef void (*KeyCallback)(KeyState* key, void* arg);

// The keyboard (0x1c18 bytes), created by the input module. The first
// 0x10 bytes are the Src\Input.cpp device header the poll fills in.
class Keyboard
{
public:
    // 0x004f6850. `second` (not in the original): the second player's in a
    // two-player race, which does not become g_keyboard.
    explicit Keyboard(bool second = false);
    ~Keyboard();   // 0x004f6970

    // 0x004f6ba0: KEYSTATE_* of `key`, or KEYSTATE_DISABLED while blocked.
    int State(int key) const { return m_blocked == 0 ? m_keys[key].state : KEYSTATE_DISABLED; }
    // 0x004f6a60: `fn(key, arg)` is called on every poll the key is not up.
    void SetCallback(int key, KeyCallback fn, void* arg);
    // 0x004f6a50: called whenever any key goes down.
    void SetAnyKeyCallback(void (*fn)(int, int)) { m_anyKeyCallback = fn; }
    // 0x004f6aa0: takes every key callback off, keeping them in *out (a
    // new block) or, with NULL, in m_saved.
    void SaveCallbacks(void** out);
    // 0x004f6bf0: puts back the callbacks SaveCallbacks kept in *in (and
    // frees the block), or with NULL (or an empty *in) those in m_saved.
    void RestoreCallbacks(void** in);

    int      m_lastKey = 0;       // +0x00 engine code of the key that went down
    uint8_t  m_lastChar = 0;      // +0x04 its character (0x0052dd50)
    int      m_anyDown = 0;       // +0x08 1 while some key is down
    int      m_anyState = 0;      // +0x0c KEYSTATE_* of "any key"
    KeyState m_keys[0x100];       // +0x10
    int      m_blocked = 0;       // +0xc10
    struct { KeyCallback fn; void* arg; } m_callbacks[0x100];   // +0xc14
    struct { KeyCallback fn; void* arg; } m_saved[0x100];       // +0x1414
    void (*m_anyKeyCallback)(int, int) = nullptr;               // +0x1c14
};

extern Keyboard* g_keyboard;   // DAT_0070b6c0
