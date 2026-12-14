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

    // vtable slot 3: loads buttonmap.cfg, the loading screen, characters, ...
    void Init() override;
};

} // namespace SMB_1
