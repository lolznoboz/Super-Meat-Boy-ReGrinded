// A console: no keyboard and no mouse.
#include "platform/PlatformInput.h"
#include "platform/PlatformKeyboard.h"
#include "platform/PlatformTime.h"

namespace Platform {

bool Keyboard_Open() { return true; }
void Keyboard_Close() {}
bool Keyboard_Read(void*, uint8_t*) { return false; }
uint8_t Keyboard_Char(uint8_t) { return 0; }

bool Mouse_Read(void*, MouseState*) { return false; }
void Mouse_AddWheel(float) {}
uint32_t Mouse_Time() { return Time_Ms(); }

} // namespace Platform
