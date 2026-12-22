// FactoryBoss (SuperMeatBoy\Src\FactoryBoss.cpp)
#include "FactoryBoss.h"

#include "MeatBoyCharactor.h"
#include "ReplayRecorder.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/LevelBase.h"

namespace SMB_1 {

static const float kSaltDepth = 15.0f;   // how far Meat Boy may be under its top

// 0x004ec680
FactoryBoss::FactoryBoss()
{
    m_library = new FlashLibrary(PlatformPath("/Bosses/boss3.am").c_str());   // 0x00453d80, 0x004fd200
    m_salt = m_library->FindMovieClip("saltboss");   // 0x00501800
    float centre[2];
    m_salt->GetExtents(&m_saltHalfSize[0], &m_saltHalfSize[1], centre);   // 0x005014b0
    m_brownie = LoadCharacterSlot(CHAR_BROWNIE, 1, 0);   // 0x004e9b00
    m_run = new ReplayRecorder;                          // 0x004babd0
    m_brownie->SetRecorder(m_run);
    m_run->Clear();                                      // 0x004bb590
    m_run->Load(PlatformPath("/Bosses/brownie.rpl").c_str());   // 0x004bb2a0
    if (g_game->m_devMode == 0)
        g_chapter->LoadBossOutro();   // 0x00477250
}

// 0x004ec850
FactoryBoss::~FactoryBoss()
{
    delete m_salt;
    // He stays loaded for the next try, off the list of characters drawn.
    RemoveCharacter(m_brownie);        // 0x004e9cd0
    m_brownie->SetRecorder(nullptr);   // (the original leaves him the freed one)
    delete m_run;                      // 0x004bacf0
}

// 0x004ec920
void FactoryBoss::CameraTarget(float out[2]) const
{
    if (!g_game->m_player) {   // the original does not check
        Position(out);
        return;
    }
    out[0] = g_game->m_player->CameraTarget()[0];   // 0x004e5300
    out[1] = g_game->m_player->CameraTarget()[1];
}

// 0x004ec970
void FactoryBoss::Position(float out[2]) const
{
    out[0] = 0.0f;
    out[1] = 0.0f;
}

// 0x004ec9a0: the salt has caught up with Meat Boy.
bool FactoryBoss::HitTest(const Bounds2D&)
{
    const TileLevelSetPiece* top = m_markers[MARKER_SALT].obj;
    if (!g_game->m_player || !top)   // the original does not check
        return false;
    return g_game->m_player->m_position[1] + kSaltDepth < top->m_position[1];
}

// 0x004eca80
void FactoryBoss::Reset()
{
    m_time = 0.0f;
    SMBBoss::Reset();          // 0x004f19f0
    m_brownie->Reset();        // vtable +0x30
    m_brownie->StartGhosts();  // 0x004e2e00: his run from its beginning
    m_outroStarted = false;
}

// 0x004ec9f0. (Brownie is drawn with the characters.)
void FactoryBoss::Render()
{
    const TileLevelSetPiece* top = m_markers[MARKER_SALT].obj;
    if (m_outroStarted || !top)
        return;
    m_salt->m_position[1] = top->m_position[1] - m_saltHalfSize[1];
    m_salt->m_position[0] = -m_saltHalfSize[0];
    m_salt->Render();
    m_salt->m_position[0] = m_saltHalfSize[0];
    m_salt->Render();
    m_time += (float)g_engine->TimeStep();   // 0x004f9950
}

// 0x004ecae0: the outro has ended.
static void OnFactoryOutroDone(void*, int, int forced)
{
    g_chapter->FinishBossOutro(1);     // 0x004706a0
    g_chapterData->SetBossBeaten(3);   // 0x00479fe0
    g_chapterData->UnlockChapter(4);   // 0x0047b970
    g_chapterData->Save(0);            // 0x0047b250
    if (forced == 0)
        g_menu->ShowChapterEnd();      // 0x004cb480
}

// 0x004ecb30
void FactoryBoss::Update()
{
    if (m_outroStarted || !g_game->m_player)
        return;
    if (MarkerContains(MARKER_END, g_game->m_player->m_position)) {   // 0x004f1ab0
        m_outroStarted = true;
        if (g_game->m_devMode == 0)
            g_chapter->PlayBossOutro(OnFactoryOutroDone);   // 0x00475840
        return;
    }
    m_brownie->Update();   // vtable +0x1c
}

} // namespace SMB_1
