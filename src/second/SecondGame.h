// The second player's game. The two-player race runs the game twice: the
// first player in the game itself, the second in a copy of it that has its
// own level, characters, menus, keys and picture, and that draws into the
// right half of the screen. The copy is made by compiling the game's source
// files a second time inside `namespace Player2` (CMakeLists.txt,
// Source.cpp.in), with the parts of the engine that keep the game's state;
// the rest of the engine (graphics, sound, files, textures) is shared.
//
// The copy never writes the save, the settings or the achievements, and
// plays no music.
#pragma once

namespace Player2 {

// Starts the race set up in g_raceLink. The first one makes the copy, which
// loads what the game loads when it starts.
void SecondGame_Start();
// One step, after the first player's. `held`: the first player is being
// asked something, so nothing moves.
void SecondGame_Update(bool held);
// Draws it (into the viewport set).
void SecondGame_Render();
// The race is over: nothing of it is left on the screen or in memory but
// what a new race needs.
void SecondGame_Stop();

// The second player's devices (Devices.cpp).
void Devices_Create();
void Devices_Read();

} // namespace Player2
