// HospitalBoss (SuperMeatBoy\Src\HospitalBoss.cpp)
#include "HospitalBoss.h"

#include "MeatBoyCharactor.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "SMBMenu.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Engine.h"

namespace SMB_1 {

static const float kRiseStep = 0.0025f;        // a step
static const float kPoolOffset = 49.0f;        // the pool's middle under the blood's level
static const float kMonsterOffset = 30.0f;     // and the monster's over it
static const float kCameraOffset = 350.0f;     // the camera's over the pool
static const float kDeathFade = 6.2f;          // 0x40c66666, seconds
static const int   kQuietSteps = 120;          // steps before the markers count

static int g_hospitalSteps = 0;                // DAT_0070b3b8 steps since the level started

// 0x004eee10
HospitalBoss::HospitalBoss()
{
    m_library = new FlashLibrary(PlatformPath("/Bosses/boss2.am").c_str());   // 0x00453d80, 0x004fd200
    m_pool = m_library->FindMovieClip("bloodpool");   // 0x00501800
    m_poolRise = m_library->FindMovieClip("bloodpool2");
    m_idle = m_library->FindMovieClip("bossidle1");
    m_death = m_library->FindMovieClip("bossdeath");
    m_jump = m_library->FindMovieClip("bossjump");
    m_jumpSide = m_library->FindMovieClip("bossjump2");
    m_charge = m_library->FindMovieClip("bosscharge");
    m_appear = m_library->FindMovieClip("bossappear");
    m_dive = m_library->FindMovieClip("bossdive");
    if (g_game->m_devMode == 0)
        g_chapter->LoadBossOutro();   // 0x00477250
    m_current = m_idle;
}

// 0x004ef010
HospitalBoss::~HospitalBoss()
{
    delete m_pool;
    delete m_poolRise;
    delete m_idle;
    delete m_death;
    delete m_jump;
    delete m_jumpSide;
    delete m_charge;
    delete m_appear;
    delete m_dive;
}

// 0x004ef130
void HospitalBoss::SetState(int state)
{
    FlashLibraryInstance* clip = nullptr;
    switch (state) {
    case CHARGE:
        clip = m_charge;
        clip->m_position[0] = m_markers[MARKER_CHARGE].position[0];
        clip->m_scale[0] = 1.0f;
        break;
    case IDLE:
        clip = m_idle;
        break;
    case DYING: {
        static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // DAT_006f8ae4
        clip = m_death;
        g_screenFade.Cover(kDeathFade, kWhite);   // 0x004693c0
        break;
    }
    case JUMP:
        clip = m_jump;
        break;
    case JUMP_SIDE:
        clip = m_jumpSide;
        if (RandomInt(0, 10) < 6) {   // 0x00452f00
            clip->m_position[0] = m_markers[MARKER_JUMP].position[0];
            clip->m_scale[0] = -1.0f;
        } else {
            clip->m_position[0] = -m_markers[MARKER_JUMP].position[0];
            clip->m_scale[0] = 1.0f;
        }
        break;
    case APPEAR:
        clip = m_appear;
        break;
    case DIVE:
        clip = m_dive;
        break;
    default:
        m_current = nullptr;
        return;
    }
    m_state = state;
    if (clip)
        clip->Restart();   // 0x00503900
    if (m_current && clip) {
        m_current->m_speed = 1.0f;
        clip->m_position[1] = m_current->m_position[1];
    }
    m_current = clip;
}

// 0x004ef2a0
void HospitalBoss::CameraTarget(float out[2]) const
{
    out[0] = m_pool->m_position[0];
    out[1] = m_pool->m_position[1] + kCameraOffset;
}

// 0x004ef2d0
void HospitalBoss::Position(float out[2]) const
{
    out[0] = 0.0f;
    out[1] = 0.0f;
}

// 0x004ef300: the monster and the blood both kill.
bool HospitalBoss::HitTest(const Bounds2D& box)
{
    if (!(m_current && m_current->HitTest(box)) && !m_pool->HitTest(box))   // 0x00502120
        return false;
    return m_dying == 0 && m_outroStarted == 0;
}

// 0x004ef360: Meat Boy is through; the monster still finishes its clip,
// twice as fast.
void HospitalBoss::Die()
{
    if (m_dying == 1)
        return;
    m_stage = -1;
    if (g_game->m_player)
        g_game->m_player->UnbindKeys();   // 0x004e1be0
    m_dying = 1;
    if (m_current)   // the original does not check
        m_current->m_speed = 2.0f;
    g_chapter->LoadBossOutro();           // 0x00477250
}

// 0x004ef4e0
void HospitalBoss::Reset()
{
    m_reached = 0;
    m_level = 0;
    m_nextLevel = -1;
    m_stage = -1;
    m_rise = 1.0f;
    m_from[0] = m_markers[MARKER_LEVELS].position[0];
    m_from[1] = m_markers[MARKER_LEVELS].position[1];
    g_hospitalSteps = 0;
    m_current = nullptr;
    SetState(DIVE);
    m_current->m_speed = 1.0f;
    m_dying = 0;
    m_outroStarted = 0;
    m_poolRising = 0;
    SMBBoss::Reset();   // 0x004f19f0
}

// 0x004ef3c0
void HospitalBoss::Render()
{
    if (m_outroStarted == 1)
        return;
    {
        // Its sounds are heard at full volume wherever it is.
        AudioFixedVolumeScope fixedVolume;   // 0x004fb230 / 0x004fb240
        static const float kNowhere[4] = {};
        Flash_SetSoundPosition(kNowhere);    // 0x00502d70 (DAT_006f8ae0)
        if (m_current)
            m_current->Render();
        Flash_SetSoundPosition(nullptr);
    }
    bool rising = m_rise < 1.0f;
    if (rising)
        LevelCamera().Shake(2.0f, 6.0f);   // 0x00462980
    if (m_poolRising == 1) {
        m_poolRise->m_position[0] = m_pool->m_position[0];
        m_poolRise->m_position[1] = m_pool->m_position[1];
        m_poolRise->Render();
        // It loops until the blood has risen.
        if (!m_poolRise->IsPlaying()) {   // 0x005028e0
            if (!rising && m_nextLevel == -1)
                m_poolRising = 0;
            else
                m_poolRise->Restart();
        }
    }
    m_pool->Render();
}

// 0x004ef5c0: the outro has ended.
static void OnHospitalOutroDone(void*, int, int forced)
{
    g_chapter->FinishBossOutro(1);     // 0x004706a0
    g_chapterData->SetBossBeaten(2);   // 0x00479fe0
    g_chapterData->UnlockChapter(3);   // 0x0047b970
    g_chapterData->Save(0);            // 0x0047b250
    if (forced == 0)
        g_menu->ShowChapterEnd();      // 0x004cb480
}

// 0x004ef610
void HospitalBoss::Update()
{
    if (m_outroStarted == 1)
        return;
    if (m_state == DYING && !m_death->IsPlaying()) {
        m_outroStarted = 1;
        if (g_game->m_devMode == 0)
            g_chapter->PlayBossOutro(OnHospitalOutroDone);   // 0x00475840
        return;
    }
    // The blood, and the monster on it.
    const float* to = m_markers[MARKER_LEVELS + m_level].position;
    float height = m_from[1] * (1.0f - m_rise) + to[1] * m_rise;   // 0x00462310
    m_pool->m_position[0] = 0.0f;
    m_pool->m_position[1] = height - kPoolOffset;
    m_current->m_position[1] = height + kMonsterOffset;
    if (m_nextLevel != -1 && !m_current->IsPlaying()) {
        m_level = m_nextLevel;
        m_nextLevel = -1;
        m_rise = 0.0f;
    }
    m_rise += kRiseStep;
    if (m_rise > 1.0f) {
        m_rise = 1.0f;
        m_reached = m_level;
    }
    if (m_rise == 1.0f && m_nextLevel == -1) {
        if (!m_current->IsPlaying()) {
            if (m_dying == 1) {
                SetState(DYING);
                return;
            }
            SetState(RandomInt(0, 1) == 0 ? JUMP : JUMP_SIDE);
        }
    } else if (m_rise < 1.0f && !m_current->IsPlaying()) {
        SetState(CHARGE);
    }

    ++g_hospitalSteps;
    MeatBoyCharactor* player = g_game->m_player;
    if (!player || (player->m_flags & CHARF_DEAD) != 0 || g_hospitalSteps <= kQuietSteps)
        return;
    const Bounds2D& box = player->HazardBox();   // +0x44
    int next = -1;
    if (m_nextLevel == -1) {
        if (m_level == 0 && MarkerTouches(MARKER_RISE_1, box))   // 0x004f1b00
            next = 1;
        else if (m_level == 1 && MarkerTouches(MARKER_RISE_2, box))
            next = 2;
    }
    if (next != -1) {
        m_nextLevel = next;
        m_from[0] = m_pool->m_position[0];
        m_from[1] = m_pool->m_position[1] + kPoolOffset;
        m_stage = next;
        m_poolRising = 1;
        m_poolRise->Restart();
    } else if (MarkerTouches(MARKER_LAST, box)) {
        m_stage = 3;
    }
    if (m_state != DYING && m_stage == 3 && MarkerTouches(MARKER_END, box)) {
        player->SetPosition(m_markers[MARKER_END].position);   // 0x0049b540
        Die();
    }
}

} // namespace SMB_1
