// ForestBoss (SuperMeatBoy\Src\ForestBoss.cpp)
#include "ForestBoss.h"

#include "MeatBoyCharactor.h"
#include "SMBAnimal.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Engine.h"

#include <math.h>
#include <string.h>

namespace SMB_1 {

static const float kWalkSpeed = 200.0f;
static const int kHitFlashFrames = 60;

// 0x004ed6f0
ForestBoss::ForestBoss()
{
    m_library = new FlashLibrary(PlatformPath("/Bosses/forestboss.am").c_str());   // 0x00453d80, 0x004fd200
    m_stepClips[0] = m_library->FindClipIndex("step1");   // 0x00501280
    m_stepClips[1] = m_library->FindClipIndex("step2");
    m_flashClips[0] = m_library->FindClipIndex("step1flash");
    m_flashClips[1] = m_library->FindClipIndex("step2flash");
    m_bloodyClips[0] = m_library->FindClipIndex("stepbloody1");
    m_bloodyClips[1] = m_library->FindClipIndex("stepbloody2");
    m_death = m_library->FindMovieClip("death");   // 0x00501800
    m_steps[0] = m_library->FindMovieClip("step1");
    m_steps[1] = m_library->FindMovieClip("step2");
    m_current = m_steps[0];
    if (g_game->m_devMode == 0)
        g_chapter->LoadBossOutro();   // 0x00477250 (on a thread of its own in the original)
}

// 0x004ed970
ForestBoss::~ForestBoss()
{
    delete m_death;
    delete m_steps[0];
    delete m_steps[1];
}

// 0x004eda10
void ForestBoss::CameraTarget(float out[2]) const
{
    out[0] = g_game->m_player ? g_game->m_player->CameraTarget()[0] : m_position[0];
    out[1] = m_markers[MARKER_CAMERA].position[1];
}

// 0x004eda50
void ForestBoss::Position(float out[2]) const
{
    out[0] = m_position[0];
    out[1] = m_position[1];
}

// 0x004eda80
bool ForestBoss::HitTest(const Bounds2D& box)
{
    if (m_state == DYING)
        return false;
    return m_current->HitTest(box);   // 0x00502120
}

// 0x004edaa0
void ForestBoss::Die()
{
    if (m_state == DYING)
        return;
    m_state = DYING;
    m_death->Restart();   // 0x00503900
    // The screen goes white over the length of the clip.
    static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // DAT_006f89e4
    g_screenFade.Cover(ClipLength(m_library->Entry(m_death->m_entry)), kWhite);   // 0x004693c0
    if (g_game->m_player)
        g_game->m_player->UnbindKeys();   // 0x004e1be0
}

// 0x004edd00
void ForestBoss::Reset()
{
    memcpy(m_start, m_markers[MARKER_START].position, sizeof(m_start));
    memcpy(m_end, m_markers[MARKER_END].position, sizeof(m_end));
    for (int i = 0; i < 2; ++i)
        m_steps[i]->m_entry = m_stepClips[i];
    m_steps[0]->m_position[0] = m_start[0];
    m_steps[0]->m_position[1] = m_start[1];
    m_steps[0]->m_scale[0] = fabsf(m_steps[0]->m_scale[0]);
    m_position[0] = m_start[0];
    m_position[1] = m_start[1];
    m_current = m_steps[0];
    m_current->Restart();
    m_playerPassedEnd = false;
    m_flashFrames = 0;
    m_bloody = false;
    m_state = WALKING;
    SMBBoss::Reset();   // 0x004f19f0
}

// 0x004edb20
void ForestBoss::Render()
{
    if (m_outroStarted)
        return;
    if (m_state == DYING) {
        m_death->m_position[0] = m_position[0];
        m_death->m_position[1] = m_position[1];
        m_death->m_scale[0] = m_scale[0];
        m_death->m_scale[1] = m_scale[1];
        m_death->Render();
        return;
    }
    if (m_state != WALKING)
        return;
    // The critters it runs over make it flash, then leave it bloody.
    int foot = m_current == m_steps[0] ? 0 : 1;
    if (m_flashFrames > 0) {
        --m_flashFrames;
        m_bloody = true;
        m_current->m_entry = m_flashClips[foot];
    } else {
        m_current->m_entry = m_bloody ? m_bloodyClips[foot] : m_stepClips[foot];
    }
    m_current->Render();
    if (m_current->IsPlaying())   // 0x005028e0
        return;
    // The foot is down: the other one's turn, and the ground shakes.
    const FlashLibraryInstance* last = m_current;
    m_current = m_steps[1 - foot];
    memcpy(m_current->m_position, last->m_position, sizeof(m_current->m_position));
    m_current->m_unk30 = last->m_unk30;
    memcpy(m_current->m_scale, last->m_scale, sizeof(m_current->m_scale));
    memcpy(m_current->m_skew, last->m_skew, sizeof(m_current->m_skew));
    m_current->Restart();
    LevelCamera().Shake(1.0f, 0.2f);   // 0x00462980
}

// 0x004edde0: the outro has ended.
static void OnForestOutroDone(void*, int, int forced)
{
    g_chapter->FinishBossOutro(1);   // 0x004706a0
    g_chapterData->SetBossBeaten(1);   // 0x00479fe0
    g_chapterData->UnlockChapter(2);   // 0x0047b970
    g_chapterData->Save(0);            // 0x0047b250
    if (forced == 0)
        g_menu->ShowChapterEnd();      // 0x004cb480
}

// 0x004ede30
void ForestBoss::Update()
{
    if (m_outroStarted)
        return;
    if (m_state == DYING) {
        if (!m_death->IsPlaying()) {
            m_outroStarted = true;
            if (g_game->m_devMode == 0)
                g_chapter->PlayBossOutro(OnForestOutroDone);   // 0x00475840
        }
        return;
    }
    MeatBoyCharactor* player = g_game->m_player;
    if (!player)   // the original does not check
        return;
    // It waits for Meat Boy to appear, then never stops.
    if (m_state == WALKING && player->Anim() != ANIM_APPEAR) {
        m_position[0] += kWalkSpeed * (float)g_engine->TimeStep();   // 0x004f9950
        m_current->m_position[0] = m_position[0];
        m_current->m_position[1] = m_position[1];
    }
    // Meat Boy has made it over the last gap: it follows him in.
    float playerX = player->m_position[0];
    if (playerX > m_markers[MARKER_END].position[0])
        m_playerPassedEnd = true;
    if (m_playerPassedEnd && m_position[0] >= m_markers[MARKER_END].position[0])
        Die();

    SMBAnimals* animals = Animals_Current();
    if (!animals)
        return;
    const int count = (int)animals->Count();   // 0x004d5b90
    for (int m = MARKER_CRITTERS; m < MARKER_CRITTERS + 3; ++m) {
        BossMarker& marker = m_markers[m];
        if (!marker.active || playerX <= marker.position[0])
            continue;
        for (int i = 0; i < count; ++i) {
            SMBAnimal* animal = animals->At(i);   // 0x004d59b0
            if (animal->m_position[0] <= marker.position[0] || animal->m_position[0] >= 999999.0f)
                continue;
            animal->SetAnim(ANIMAL_ANIM_ALERT);              // 0x004d8950
            animal->SetWaypoint(0, animal->m_position);      // 0x004d89e0
        }
        marker.active = 0;
    }
    // The ones that reach it are done for.
    for (int i = 0; i < count; ++i) {
        SMBAnimal* animal = animals->At(i);
        if (animal->State() != ANIMAL_STATE_CHASE || !HitTest(animal->Box()))
            continue;
        animal->SetAnim(ANIMAL_ANIM_DEATH);
        animal->SetState(ANIMAL_STATE_DEAD);   // 0x004d8800
        LevelCamera().Shake(1.0f, 0.1f);
        m_flashFrames = kHitFlashFrames;
    }
}

} // namespace SMB_1
