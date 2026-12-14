// SMBInstructions (SuperMeatBoy\Src\SMBInstructions.cpp): the "how to
// play" overlays shown in the first levels. 0x20 bytes.
#pragma once

namespace SMB_1 {

class FlashLibrary;
class GSMBCutSceneManager;

class SMBInstructions
{
public:
    // 0x004d4530
    SMBInstructions();

    FlashLibrary*        m_library = nullptr;   // +0x00 inst.am (instxbox.am with a pad)
    int                  m_unk04[5] = {};       // +0x04
    int                  m_unk18 = 3;           // +0x18
    GSMBCutSceneManager* m_cutScenes = nullptr; // +0x1c its own player, without a loading screen
};

extern SMBInstructions* g_instructions;   // DAT_0070b02c

} // namespace SMB_1
