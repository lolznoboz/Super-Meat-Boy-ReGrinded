// SMBCreditRoll (SuperMeatBoy\Src\SMBCreditRoll.cpp)
#include "SMBCreditRoll.h"

#include "CutSceneManager.h"
#include "SMBPopupMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Engine.h"

namespace SMB_1 {

// 0x004bbd50
SMBCreditRoll::SMBCreditRoll(int light)
{
    m_library = new FlashLibrary(PlatformPath(light == 1 ? "/Intro/credits.am" : "/Intro/credits2.am").c_str());   // 0x00453d80, 0x004fd200
    m_clip = m_library->FindMovieClip("intro");   // 0x00501800
    PutXboxCredits(m_library, 1);                 // 0x004bbef0
    if (light == 1) {
        PutTextA(m_library, "end", "The End?");
        PutTextA(m_library, "end2", "Find out in the Dark World");
    } else {
        PutTextA(m_library, "end", "The End");
    }
}

// 0x004bbeb0
SMBCreditRoll::~SMBCreditRoll()
{
    delete m_clip;
    delete m_library;
}

// 0x004bc1c0
void SMBCreditRoll::Play(void (*onFinished)(void*, int, int))
{
    CutSceneDesc desc;
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_clip;
    desc.onFinished = onFinished;
    desc.arg = this;
    desc.skipPressed = nullptr;
    desc.loadingText = 0;
    desc.showLayers = 0;
    desc.clearScreen = 1;
    g_cutSceneManager->Play(desc);   // 0x00463f40
}

} // namespace SMB_1
