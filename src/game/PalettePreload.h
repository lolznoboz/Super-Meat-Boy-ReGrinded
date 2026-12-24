// Loading the next level's palette ahead of time (the object at game +
// 0x378). While a level is played its successor's palette is made on a
// thread of its own, so that the next level opens without a wait.
#pragma once

namespace SMB_1 {

class SMBPalette;

// 0x0048d580: starts making the palette `name`, on a thread if `async` is
// 1. Nothing happens if it is the one in use or already on its way.
void PalettePreload_Start(const char* name, int async);

// 0x0048d470 and 0x0048ba20: the palette `name` if it was made ahead of
// time (waiting for it if it is still loading), which the caller then
// owns; NULL if another one was, or none.
SMBPalette* PalettePreload_Take(const char* name);

// 0x0048e530: waits for the thread and frees a palette nobody took.
void PalettePreload_Drop();

} // namespace SMB_1
