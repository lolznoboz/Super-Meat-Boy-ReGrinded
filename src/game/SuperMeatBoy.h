// GSuperMeatBoy: the game object (SuperMeatBoy\Src\SuperMeatBoy.cpp).
// 0x3a0 bytes in the original, constructed at 0x00465480 from the command
// line. The GameInterface base sits at +0x10.
#pragma once

#include "engine/GameInterface.h"

namespace SMB_1 {

class GSuperMeatBoy : public GameInterface
{
public:
    // 0x00465480
    explicit GSuperMeatBoy(const char* commandLine);

    // 0x00467060 (vtable slot 3): loads buttonmap.cfg, the loading screen,
    // characters, ... Only the start of it is rebuilt so far.
    void Init() override;
};

// 0x00467a60: reads buttonmap.cfg into the control globals below. A file
// with a missing key resets everything to the defaults and shows an error.
void LoadButtonMap();

// Keyboard bindings (engine key codes, see engine/Keyboard.h).
extern int g_keyJump;      // DAT_006f83b0  default 118 "space"
extern int g_keySpecial;   // DAT_006f83b4  default 67  "shift"
extern int g_keyLeft;      // DAT_006f83b8  default 65  "left"
extern int g_keyRight;     // DAT_006f83bc  default 109 "right"
extern int g_keyUp;        // DAT_006f83c0  default 127 "up"
extern int g_keyDown;      // DAT_006f83c4  default 31  "down"
// Gamepad: button numbers (file value - 1, clamped to 0..11).
extern int g_padJump;      // DAT_0070b1c4  default 0
extern int g_padSpecial;   // DAT_006f83c8  default 2
extern int g_padUseAnalog; // DAT_006f83cc  default 1

// Settings kept in Reg0.dat as PROFILESETTING0 / PROFILESETTING1
// (defaults 50 and 70; probably the music and sound volumes).
extern int g_profileSetting0;   // DAT_006f9154
extern int g_profileSetting1;   // DAT_006f9158
extern int g_oldSaveFound;      // DAT_0070c168 "oldost": a savegame.dat existed on first run

} // namespace SMB_1
