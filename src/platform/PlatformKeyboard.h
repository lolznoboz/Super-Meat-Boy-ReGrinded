// Platform keyboard: which keys are down. Keys are numbered as DirectInput
// numbers them (DIK_*: the scan codes of a PC keyboard, with 0x80 added to
// the extended ones).
#pragma once

#include <stdint.h>

namespace Platform {

// False if the system has no way to read keys at all (a missing keyboard is
// fine).
bool Keyboard_Open();
void Keyboard_Close();
// Reads all keys: bit 0x80 of keys[n] is set while key n is down. False
// without a keyboard, or while `window` is not in front.
bool Keyboard_Read(void* window, uint8_t keys[256]);
// The character the key types on the player's keyboard (upper case), or 0.
uint8_t Keyboard_Char(uint8_t key);

} // namespace Platform
