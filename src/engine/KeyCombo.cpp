#include "KeyCombo.h"
#include "Engine.h"
#include "Joystick.h"
#include "Keyboard.h"

#include <algorithm>
#include <vector>

static std::vector<KeyCombo*> g_combos;   // the input module's +0x04 list

// 0x00506b80
bool KeyCombo::IsComplete() const
{
    for (unsigned i = 0; i < count; ++i)
        if (steps[i].done == 0)
            return false;
    return true;
}

// 0x00506d60
void KeyCombo_Watch(KeyCombo* combo)
{
    if (std::find(g_combos.begin(), g_combos.end(), combo) == g_combos.end())
        g_combos.push_back(combo);
}

// 0x00506fa0. The time already run is kept, as in the original.
void KeyCombo_Forget(KeyCombo* combo)
{
    for (unsigned i = 0; i < combo->count; ++i)
        combo->steps[i].done = 0;
    auto it = std::find(g_combos.begin(), g_combos.end(), combo);
    if (it != g_combos.end())
        g_combos.erase(it);
}

static bool PressedNow(const KeyCombo& combo, int key)
{
    if (combo.keyboard != 0)
        return g_keyboard && g_keyboard->m_keys[key].state == KEYSTATE_PRESSED;
    for (int i = 0; i < PAD_COUNT; ++i)
        if (g_pads[i].m_buttons[key].state == KEYSTATE_PRESSED)
            return true;
    return false;
}

// 0x00507000, after the devices. A finished sequence stops the ones after it.
void KeyCombo_Update()
{
    for (KeyCombo* combo : g_combos) {
        if (combo->IsComplete())
            return;
        unsigned next = 0;
        while (combo->steps[next].done != 0)
            ++next;
        if (next > 1 && g_engine)
            combo->elapsedMs += g_engine->TimeStepMs();   // 0x004f99b0
        if (combo->elapsedMs > combo->limitMs) {
            combo->elapsedMs = 0;
            for (unsigned i = 0; i < combo->count; ++i)
                combo->steps[i].done = 0;
        }
        // The press expected before the time ran out still counts.
        if (PressedNow(*combo, combo->steps[next].key))
            combo->steps[next].done = 1;
    }
}
