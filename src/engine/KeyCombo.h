// Button and key sequences the input module follows (Src\Input.cpp): the
// cheat codes of the character select. A watched sequence takes one press
// after another; other presses in between do not spoil it, but from the
// second press on it has to be finished within its time.
#pragma once

enum { KEYCOMBO_MAX_STEPS = 10 };

// 0x60 bytes in the original.
struct KeyCombo
{
    struct Step
    {
        int key;    // a pad button (PadButtonIndex) or an engine key code
        int done;
    };
    Step     steps[KEYCOMBO_MAX_STEPS];   // +0x00
    unsigned count;                       // +0x50
    unsigned limitMs;                     // +0x54
    unsigned elapsedMs;                   // +0x58 since the second press
    int      keyboard;                    // +0x5c 0 the pads' buttons, 1 the keyboard

    bool IsComplete() const;              // 0x00506b80
};

// 0x00506d60: starts following `combo` (nothing if it is followed already).
void KeyCombo_Watch(KeyCombo* combo);
// 0x00506fa0: forgets the presses and stops following it.
void KeyCombo_Forget(KeyCombo* combo);
// The end of 0x00507000: this poll's presses, once the devices were read.
void KeyCombo_Update();
