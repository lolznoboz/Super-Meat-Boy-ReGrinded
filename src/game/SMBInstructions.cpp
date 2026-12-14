// SuperMeatBoy\Src\SMBInstructions.cpp (startup part)
#include "SMBInstructions.h"
#include "CutSceneManager.h"
#include "engine/Animation.h"
#include "engine/Engine.h"

namespace SMB_1 {

SMBInstructions* g_instructions = nullptr;   // DAT_0070b02c

// 0x004d4530
SMBInstructions::SMBInstructions()
{
    // The original loads "/Inst/instxbox.am" when the active profile uses a
    // pad (0x00505010); profiles are not rebuilt yet.
    std::string path = PlatformPath("/Inst/inst.am");
    m_library = new FlashLibrary(path.c_str());
    m_cutScenes = new GSMBCutSceneManager(0);
    g_instructions = this;
}

} // namespace SMB_1
