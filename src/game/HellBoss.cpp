// HellBoss (SuperMeatBoy\Src\HellBoss.cpp)
#include "HellBoss.h"

#include <stdio.h>

#include "MeatBoyCharactor.h"
#include "SMBAnimal.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Engine.h"

namespace SMB_1 {

static const float kFirstWait = 2.0f;       // seconds
static const float kDeathFade = 6.2f;       // 0x40c66666, seconds

// 0x004ee5d0
void HellBoss::Attack::Load(const char* name, int parts, FlashLibrary* library)
{
    part = 0;
    numParts = parts;
    for (int stage = 0; stage < NUM_STAGES; ++stage) {
        for (int i = 0; i < parts; ++i) {
            char clip[32];
            snprintf(clip, sizeof(clip), "%s%iv%i", name, i + 1, stage + 1);
            clips[stage][i] = library->FindMovieClip(clip);   // 0x00501800
        }
    }
}

// 0x004ee450
void HellBoss::Attack::Free()
{
    for (auto& stage : clips) {
        for (FlashLibraryInstance*& clip : stage) {
            delete clip;
            clip = nullptr;
        }
    }
}

// 0x004eeb60
void HellBoss::Attack::Restart()
{
    part = 0;
    for (auto& stage : clips)
        for (int i = 0; i < numParts; ++i)
            if (stage[i])
                stage[i]->Restart();   // 0x00503900
}

// 0x004ee920
bool HellBoss::Attack::Render(int stage, const float position[2])
{
    FlashLibraryInstance* clip = clips[stage][part];
    if (!clip) {
        part = 0;
        return false;
    }
    clip->m_position[0] = position[0];
    clip->m_position[1] = position[1];
    clip->Render();
    if (!clip->IsPlaying()) {   // 0x005028e0
        clip->Restart();
        if (++part == numParts) {
            part = 0;
            return false;
        }
        LevelCamera().Shake(5.0f, shake);   // 0x00462980
    }
    return true;
}

// 0x004ee0c0
HellBoss::HellBoss()
{
    m_library = new FlashLibrary(PlatformPath("/Bosses/boss4.am").c_str());   // 0x00453d80, 0x004fd200
    m_idle[0] = m_library->FindMovieClip("idle1");   // 0x00501800
    m_idle[1] = m_library->FindMovieClip("idle2");
    m_idle[2] = m_library->FindMovieClip("idle3");
    m_attacks[0].Load("attack1", 5, m_library);
    m_attacks[1].Load("attack2", 2, m_library);
    m_attacks[2].Load("attack3", 2, m_library);
    m_attacks[ATTACK_BOYS].Load("attack4", 2, m_library);
    m_attacks[ATTACK_BOYS].shake = 6.0f;
    m_attacks[ATTACK_LAST].Load("attack5", 2, m_library);
    // The last clip of his last attack is his death.
    m_death = m_attacks[ATTACK_LAST].clips[2][1];
    m_attacks[ATTACK_LAST].clips[2][1] = nullptr;
    m_kind = 4;
    if (g_game->m_devMode == 0)
        g_chapter->LoadBossOutro();   // 0x00477250
}

// 0x004ee340
HellBoss::~HellBoss()
{
    for (Attack& attack : m_attacks)
        attack.Free();
    for (FlashLibraryInstance* clip : m_idle)
        delete clip;
    delete m_death;
}

// 0x004ee670
void HellBoss::CameraTarget(float out[2]) const
{
    if (!g_game->m_player) {   // the original does not check
        Position(out);
        return;
    }
    out[0] = g_game->m_player->CameraTarget()[0];   // 0x004e5300
    out[1] = g_game->m_player->CameraTarget()[1];
}

// 0x004ee6c0
void HellBoss::Position(float out[2]) const
{
    out[0] = 0.0f;
    out[1] = 0.0f;
}

// 0x004ee740: only an attack kills.
bool HellBoss::HitTest(const Bounds2D& box)
{
    if (m_state != ATTACKING)
        return false;
    const Attack& attack = m_attacks[m_attack];
    FlashLibraryInstance* clip = attack.clips[m_stage][attack.part];
    return clip && clip->HitTest(box) && m_dying == 0 && m_outroStarted == 0;   // 0x00502120
}

// 0x004ee700: he has hurt himself.
void HellBoss::Hurt()
{
    if (m_stage < 2) {
        ++m_stage;
    } else if (m_stage == 2) {
        m_stage = 0;
        Die();
    }
}

// 0x004ee810
void HellBoss::Die()
{
    if (m_dying == 1)
        return;
    if (g_game->m_player)
        g_game->m_player->UnbindKeys();   // 0x004e1be0
    m_dying = 1;
    static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // DAT_006f8a70
    g_screenFade.Cover(kDeathFade, kWhite);   // 0x004693c0
    m_death->Restart();
    m_state = DYING;
}

// 0x004eebc0
void HellBoss::RestartAttacks()
{
    for (Attack& attack : m_attacks)
        attack.Restart();
}

// 0x004ee4b0
void HellBoss::NextState()
{
    // What he does in turn (+0x298, filled in by 0x004ee550).
    static const int kOrder[NUM_ORDER] = { 1, 2, 4, 3, 0, 1, 4, 3, 0, 0, 4 };
    if (m_state == WAITING) {
        RandomInt(0, 100);   // 0x00452f00: not used
        // (The original does not check: the last one ends the fight.)
        m_attack = kOrder[m_orderIndex < NUM_ORDER ? m_orderIndex : NUM_ORDER - 1];
        ++m_orderIndex;
        RestartAttacks();
        if (m_attack == ATTACK_BOYS)
            DropBoys();
        m_state = ATTACKING;
    } else if (m_state == ATTACKING) {
        m_state = WAITING;
        m_wait = 0.0f;
    }
}

// 0x004eec50: two or three little Meat Boys, more the more he is hurt.
void HellBoss::DropBoys()
{
    SMBAnimals* animals = Animals_Current();
    if (!animals)
        return;
    for (int left = RandomInt(m_stage + 2, m_stage + 3); left > 0; --left) {
        AnimalRecord boy;
        boy.type = ANIMAL_HELLBOSSBOY;
        boy.position[0] = (float)RandomInt((int)m_markers[MARKER_BOYS_LEFT].position[0],
                                           (int)m_markers[MARKER_BOYS_RIGHT].position[0]);
        boy.position[1] = m_markers[MARKER_BOYS_LEFT].position[1] + (float)RandomInt(10, 30);
        animals->Add(boy);   // 0x004d56a0
    }
}

// 0x004eea30
void HellBoss::Reset()
{
    m_outroStarted = 0;
    m_dying = 0;
    RestartAttacks();
    m_state = WAITING;
    m_wait = kFirstWait;
    m_stage = 0;
    for (FlashLibraryInstance* clip : m_idle)
        clip->Restart();
    m_orderIndex = 0;
    SMBBoss::Reset();   // 0x004f19f0
    if (SMBAnimals* animals = Animals_Current())
        animals->Clear();   // 0x004d6400
}

// 0x004ee870. The attacks move on as they are drawn.
void HellBoss::Render()
{
    if (m_outroStarted == 1)
        return;
    // His sounds are heard at full volume wherever he is.
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 / 0x004fb240
    static const float kNowhere[4] = {};
    Flash_SetSoundPosition(kNowhere);    // 0x00502d70 (DAT_006f8a54)
    const float* position = m_markers[MARKER_BOSS].position;
    if (m_state == WAITING) {
        FlashLibraryInstance* idle = m_idle[m_stage];
        idle->m_position[0] = position[0];
        idle->m_position[1] = position[1];
        idle->Render();
    } else if (m_state == ATTACKING) {
        // 0x004ee9b0
        if (!m_attacks[m_attack].Render(m_stage, position)) {
            if (m_attack == ATTACK_LAST)
                Hurt();
            NextState();
        }
    } else if (m_state == DYING) {
        m_death->Render();
    }
    Flash_SetSoundPosition(nullptr);
}

// 0x004eec00: the outro has ended.
static void OnHellOutroDone(void*, int, int forced)
{
    g_chapter->FinishBossOutro(1);     // 0x004706a0
    g_chapterData->SetBossBeaten(4);   // 0x00479fe0
    g_chapterData->UnlockChapter(5);   // 0x0047b970
    g_chapterData->Save(0);            // 0x0047b250
    if (forced == 0)
        g_menu->ShowChapterEnd();      // 0x004cb480
}

// 0x004eed10
void HellBoss::Update()
{
    if (m_outroStarted == 1)
        return;
    SMBAnimals* animals = Animals_Current();
    if (m_state == DYING) {
        if (m_death->IsPlaying())
            return;
        m_outroStarted = 1;
        if (animals)
            animals->Clear();
        if (g_game->m_devMode == 0)
            g_chapter->PlayBossOutro(OnHellOutroDone);   // 0x00475840
        return;
    }
    if (m_state == WAITING && m_wait <= 0.0f)
        NextState();
    m_wait -= (float)g_engine->TimeStep();   // 0x004f9950
    // The little Meat Boys he hits are done for.
    const int count = animals ? (int)animals->Count() : 0;   // 0x004d5b90
    for (int i = 0; i < count; ++i) {
        SMBAnimal* animal = animals->At(i);   // 0x004d59b0
        if (HitTest(animal->Box())) {
            animal->SetAnim(ANIMAL_ANIM_DEATH);
            animal->SetState(ANIMAL_STATE_DEAD);   // 0x004d8800
        }
    }
}

} // namespace SMB_1
