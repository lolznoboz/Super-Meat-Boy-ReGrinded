// FinalBoss (SuperMeatBoy\Src\FinalBoss.cpp)
#include "FinalBoss.h"

#include "CutSceneManager.h"
#include "MeatBoyCharactor.h"
#include "ReplayRecorder.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBCharacters.h"
#include "SMBCreditRoll.h"
#include "Achievements.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Engine.h"
#include "engine/Loader.h"
#include "engine/Log.h"

namespace SMB_1 {

static AudioCue*     g_escapeCue = nullptr;   // DAT_0070b34c
static SoundInstance g_escapeSound;           // DAT_0070b35c

// 0x004ecba0
FinalBoss::FinalBoss()
{
    m_fetus = static_cast<DrFetus*>(LoadCharacterSlot(CHAR_DRFETUS, 1, 0));   // 0x004e9b00
    m_run = new ReplayRecorder;                                 // 0x004babd0
    m_fetus->SetRecorder(m_run);
    m_run->Clear();                                             // 0x004bb590
    m_run->Load(PlatformPath("/Bosses/drfetus.rpl").c_str());   // 0x004bb2a0
    if (g_game->m_devMode == 0)
        g_chapter->LoadBossOutro();   // 0x00477250
    AudioCueDesc desc;
    desc.flags = AUDIOCUE_MUSIC | AUDIOCUE_LOOP;   // 5
    desc.path = "audio/escape.wav";
    g_escapeCue = AudioCue::Create(desc);   // 0x004fab20
}

// 0x004ecd50
FinalBoss::~FinalBoss()
{
    delete m_endClip;
    delete m_endLibrary;
    delete m_credits;
    // On the way out the music and its cue are left alone.
    if (m_chase) {
        RemoveCharacter(m_fetus);        // 0x004e9cd0
        m_fetus->SetRecorder(nullptr);   // (the original leaves him the freed one)
        delete m_run;                    // 0x004bacf0
        if (g_escapeSound.IsPlaying())
            g_escapeSound.Stop();        // 0x004fca30
        delete g_escapeCue;              // 0x004fa200
        g_escapeCue = nullptr;
    }
}

// 0x004ecee0
void FinalBoss::CameraTarget(float out[2]) const
{
    if (!g_game->m_player) {   // the original does not check
        Position(out);
        return;
    }
    out[0] = g_game->m_player->CameraTarget()[0];   // 0x004e5300
    out[1] = g_game->m_player->CameraTarget()[1];
}

// 0x004ecf30
void FinalBoss::Position(float out[2]) const
{
    out[0] = 0.0f;
    out[1] = 0.0f;
}

// 0x004ecf60: his missiles.
bool FinalBoss::HitTest(const Bounds2D& box)
{
    return m_chase && m_fetus->MissileHits(box);   // 0x004dc4b0
}

// 0x004ed010
void FinalBoss::Reset()
{
    if (!m_chase)
        return;
    SMBBoss::Reset();         // 0x004f19f0
    m_fetus->Reset();         // vtable +0x30
    m_fetus->StartGhosts();   // 0x004e2e00: his run from its beginning
    m_fetus->m_dirty = 1;
    m_fetus->m_position[0] = m_markers[MARKER_START].position[0];
    m_fetus->m_position[1] = m_markers[MARKER_START].position[1];
    m_fetus->SetPlayXOnly(0);
    m_cutScene = false;
}

// 0x004ed210: he is gone, and Bandage Girl runs.
void FinalBoss::StartEscape()
{
    m_chase = false;
    RemoveCharacter(m_fetus);        // 0x004e9cd0
    m_fetus->SetRecorder(nullptr);
    delete m_run;                    // 0x004bacf0
    m_run = nullptr;
    m_fetus = nullptr;
    // 0x004ed300, which the original runs on a thread of its own and waits
    // for at the end (0x004ed6c0).
    m_endLibrary = new FlashLibrary(
        PlatformPath(g_chapter->m_darkBoss == 0 ? "/Intro/theend.am" : "/Intro/theend2.am").c_str());
    if (g_game->m_player)
        g_game->m_player->BindKeys();   // 0x004e28e0
    m_cutScene = false;
    if (g_escapeCue)
        g_escapeCue->Play(1, g_musicVolume, 0, &g_escapeSound);   // 0x004fbd00
}

// 0x004ed0f0
void FinalBoss::OnCaught(void*, int, int)
{
    g_chapter->FinishBossOutro(0);   // 0x004706a0
    g_game->LoadSMBLevel(g_chapter->m_darkBoss != 0 ? "boss62x" : "boss62");   // 0x004aab80
    g_game->m_levelStarting = 0;     // 0x00466960(0)
    static_cast<FinalBoss*>(g_boss)->StartEscape();
}

// 0x004ed0a0
void FinalBoss::OnCreditsDone(void*, int, int forced)
{
    if (forced == 0)
        g_menu->ShowChapterEnd();   // 0x004cb480
    Boss_Delete();                  // 0x004f19c0
}

// 0x004ed170
void FinalBoss::OnEndDone(void*, int, int)
{
    if (g_chapter->m_darkBoss == 0) {
        g_chapterData->SetBossBeaten(6);       // 0x00479fe0
        g_chapterData->UnlockChapter(7);       // 0x0047b970
    } else {
        g_chapterData->SetDarkBossBeaten(6);   // 0x00479fb0
    }
    g_chapterData->Save(0);   // 0x0047b250
    FinalBoss* boss = static_cast<FinalBoss*>(g_boss);
    delete boss->m_endClip;
    boss->m_endClip = nullptr;
    delete boss->m_endLibrary;
    boss->m_endLibrary = nullptr;
    boss->m_credits->Play(OnCreditsDone);   // 0x004bc1c0
}

// 0x004ed410
void FinalBoss::Update()
{
    if (m_cutScene || !g_game->m_player)
        return;
    if (m_chase) {
        // Past the last platform he only falls.
        const float* at = m_fetus->RunnerPosition();   // 0x004dc4a0
        const bool past = at[0] > m_markers[MARKER_CAUGHT_X].position[0];
        if (past && m_markers[MARKER_CAUGHT_Y].position[1] > at[1]) {
            m_cutScene = true;
            if (g_game->m_devMode == 0)
                g_chapter->PlayBossOutro(OnCaught);   // 0x00475840
            else
                OnCaught(nullptr, 0, 0);
            return;
        }
        if (past)
            m_fetus->SetPlayXOnly(1);
        m_fetus->Update();   // vtable +0x1c
        return;
    }
    const float* player = g_game->m_player->m_position;
    if (!(m_markers[MARKER_EXIT_X].position[0] > player[0]) || !(player[1] > m_markers[MARKER_EXIT_Y].position[1]))
        return;
    m_cutScene = true;
    Achievements_Unlock(g_chapter->m_darkBoss == 0 ? ACH_THEEND : ACH_THEREALEND);   // 0x00456c70
    m_endClip = m_endLibrary->CreateInstance(0);   // 0x00501760
    g_escapeSound.Stop();                          // 0x004fca30
    // Not in the original, where Bandage Girl could still be moved (and
    // heard) behind the cutscene and the credits: the level goes, as it does
    // for the bosses' outros (0x00475840).
    g_game->m_player->UnbindKeys();
    g_game->m_levelStarting = 1;
    g_game->SetLevel(nullptr);
    CutSceneDesc desc;   // 0x00460390
    desc.width = 640.0f;
    desc.height = 480.0f;
    desc.fullSize = 1;
    desc.clip = m_endClip;
    desc.onFinished = OnEndDone;
    desc.arg = this;
    desc.skipPressed = BossCutSceneSkipPressed;    // 0x004ed0c0, the same
    desc.loadingText = 1;
    desc.showLayers = 0;
    g_cutSceneManager->Play(desc);                 // 0x00463f40
    m_credits = new SMBCreditRoll(g_chapter->m_darkBoss == 0 ? 1 : 0);   // 0x004bbd50
    Loader_WaitAll();   // 0x00511180
    g_engine->StopLoadingThread();                 // 0x004f8470
}

} // namespace SMB_1
