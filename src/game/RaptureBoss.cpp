// RaptureBoss (SuperMeatBoy\Src\RaptureBoss.cpp)
#include "RaptureBoss.h"

#include <math.h>
#include <stdio.h>

#include "MeatBoyCharactor.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "SMBMenu.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Engine.h"

namespace SMB_1 {

static const float kHiddenY = -1000.0f;
static const float kGravity = 1000.0f;
static const float kJumpSpeed = 1000.0f;
static const float kCrossSpeed = 500.0f;
static const float kCrossDistance = 100.0f;   // starts this far to the other side
static const float kCrossHeight = 20.0f;
static const float kPull = 500.0f;            // towards Meat Boy in the air
static const float kMaggotRadius = 20.0f;     // for the saws
static const float kBulletSpeed = 400.0f;
static const float kBulletRadius = 10.0f;
static const float kPartTime = 0.4f;          // seconds between a dying one's parts
static const float kDeathFade = 6.2f;         // 0x40c66666, seconds

// 0x00687610: how far behind the head each part is, in steps.
static const int kPartDelay[7] = { 0, 4, 8, 12, 15, 18, 20 };

static void ShakeCamera()   // 0x004f0370
{
    LevelCamera().Shake(5.0f, 1.0f);   // 0x00462980
}

static float TimeStep()
{
    return (float)g_engine->TimeStep();   // 0x004f9950
}

// 0x004efb20
RaptureBoss::RaptureBoss()
{
    m_library = new FlashLibrary(PlatformPath("/Bosses/boss5.am").c_str());   // 0x00453d80, 0x004fd200
    for (int i = 0; i < NUM_PARTS; ++i) {
        char name[32];
        snprintf(name, sizeof(name), "maggotbody%i", i);
        m_body[i] = m_library->FindMovieClip(name);   // 0x00501800
    }
    m_spikes = m_library->FindMovieClip("attack1");
    m_enterGround = m_library->FindMovieClip("enterground");
    m_burst = m_library->FindMovieClip("burst");
    m_burstOut = m_library->FindMovieClip("burst12");
    m_bullet = m_library->FindMovieClip("maggotbullet");
    m_death = m_library->FindMovieClip("death");
    Reset();
    m_kind = 3;
    if (g_game->m_devMode == 0)
        g_chapter->LoadBossOutro();   // 0x00477250
}

// 0x004efdf0
RaptureBoss::~RaptureBoss()
{
    for (FlashLibraryInstance* clip : m_body)
        delete clip;
    delete m_spikes;
    delete m_enterGround;
    delete m_burst;
    delete m_burstOut;
    delete m_bullet;
    delete m_death;
}

// 0x004effb0
void RaptureBoss::CameraTarget(float out[2]) const
{
    if (!g_game->m_player) {   // the original does not check
        Position(out);
        return;
    }
    out[0] = g_game->m_player->CameraTarget()[0];   // 0x004e5300
    out[1] = g_game->m_player->CameraTarget()[1];
}

// 0x004f0000
void RaptureBoss::Position(float out[2]) const
{
    out[0] = 0.0f;
    out[1] = 0.0f;
}

// 0x004f0a10
void RaptureBoss::ResetMaggot(Maggot& maggot)
{
    maggot.trailIndex = 0;
    maggot.trailCount = 0;
    maggot.deadParts = 0;
    maggot.state = UNDERGROUND_NEW;
    maggot.m_dirty = 1;
    maggot.m_position[0] = 0.0f;
    maggot.m_position[1] = kHiddenY;
    maggot.timer = 0.0f;
    for (float* point : maggot.trail) {
        point[0] = 0.0f;
        point[1] = kHiddenY;
    }
}

// 0x004f0aa0
void RaptureBoss::ResetMaggots()
{
    for (Maggot& maggot : m_maggots)
        ResetMaggot(maggot);
    for (Bullet& bullet : m_bullets)
        bullet.active = 0;
    for (Effect& effect : m_effects)
        effect.clip = nullptr;
    m_killed = 0;
    m_outroStarted = false;
}

// 0x004f09c0
void RaptureBoss::Reset()
{
    ResetMaggots();
    for (Maggot& maggot : m_maggots)
        maggot.slow = true;
    SMBBoss::Reset();   // 0x004f19f0
    m_outroStarted = false;
    m_dying = false;
}

// 0x004f03a0
void RaptureBoss::Die()
{
    if (m_dying)
        return;
    static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // DAT_006f8b58
    g_screenFade.Cover(kDeathFade, kWhite);   // 0x004693c0
    if (g_game->m_player)
        g_game->m_player->UnbindKeys();   // 0x004e1be0
    m_dying = true;
}

// 0x004eff50
void RaptureBoss::AddEffect(FlashLibraryInstance* clip, float x, float y)
{
    for (Effect& effect : m_effects) {
        if (effect.clip)
            continue;
        effect.clip = clip;
        effect.position[0] = x;
        effect.position[1] = y;
        effect.time = 0.0f;
        return;
    }
}

// 0x004f0be0: six bullets, from one side over the top to the other.
void RaptureBoss::FireBullets(float x, float y)
{
    float angle = 0.0f;
    for (int i = 0; i < 6; ++i) {
        Bullet* bullet = nullptr;
        for (Bullet& b : m_bullets) {
            if (b.active == 0) {
                bullet = &b;
                break;
            }
        }
        if (!bullet)
            return;
        bullet->velocity[0] = (float)cos((double)angle) * kBulletSpeed;   // 0x005d0500
        bullet->velocity[1] = (float)sin((double)angle) * kBulletSpeed;   // 0x005d06c0
        bullet->position[0] = x;
        bullet->position[1] = y;
        bullet->angle = angle;
        bullet->active = 1;
        bullet->time = 0.0f;
        angle += 0.62831855f;
    }
}

const float* RaptureBoss::PartPosition(const Maggot& maggot, int part) const
{
    if (maggot.trailCount < kPartDelay[part])
        return nullptr;
    int newest = maggot.trailIndex - 1;
    if (newest < 0)
        newest = TRAIL_LENGTH - 1;
    int index = newest - kPartDelay[part];
    if (index < 0)
        index += TRAIL_LENGTH;
    return maggot.trail[index];
}

float RaptureBoss::ClampX(float x) const
{
    const float left = m_markers[MARKER_LEFT].position[0];
    const float right = m_markers[MARKER_RIGHT].position[0];
    float clamped = right > x ? x : right;
    return left > clamped ? left : clamped;
}

// 0x004f0230: the spikes, or a maggot out of the ground (not while it
// falls back at the end of a crossing).
bool RaptureBoss::MaggotHits(const Bounds2D& box)
{
    const float ground = m_markers[MARKER_GROUND].position[1];
    for (Maggot& maggot : m_maggots) {
        if (maggot.state == SPIKES) {
            m_spikes->m_time = maggot.clipTime;
            m_spikes->m_position[0] = maggot.m_position[0];
            m_spikes->m_position[1] = maggot.m_position[1];
            if (m_spikes->HitTest(box))   // 0x00502120
                return true;
        } else if (maggot.state == JUMP_START || maggot.state == JUMP || maggot.state == ENTER ||
                   maggot.state == CROSS) {
            for (int part = NUM_PARTS - 1; part >= 0; --part) {
                const float* position = PartPosition(maggot, part);
                if (!position || !(position[1] > ground))
                    continue;
                m_body[part]->m_position[0] = position[0];
                m_body[part]->m_position[1] = position[1];
                if (m_body[part]->HitTest(box))
                    return true;
            }
        }
    }
    return false;
}

// 0x004f0190
bool RaptureBoss::BulletHits(const Bounds2D& box) const
{
    for (const Bullet& bullet : m_bullets) {
        if (bullet.active != 1)
            continue;
        Bounds2D circle;
        circle.SetCircle(bullet.position, kBulletRadius);
        if (BoundsIntersect(circle, box))   // 0x005197d0
            return true;
    }
    return false;
}

// 0x004f0160
bool RaptureBoss::HitTest(const Bounds2D& box)
{
    return MaggotHits(box) || BulletHits(box);
}

// 0x004f0470. The states that wait for a clip move on as it is drawn.
void RaptureBoss::RenderMaggot(Maggot& maggot)
{
    if (maggot.state == SPIKES || maggot.state == BURST) {
        FlashLibraryInstance* clip = maggot.state == SPIKES ? m_spikes : m_burst;
        clip->m_time = maggot.clipTime;
        clip->m_position[0] = maggot.m_position[0];
        clip->m_position[1] = maggot.m_position[1];
        clip->m_speed = 2.0f;
        clip->Render();
        maggot.clipTime = clip->m_time;
        if (clip->IsPlaying())   // 0x005028e0
            return;
        if (maggot.state == SPIKES) {
            maggot.state = UNDERGROUND_NEW;
            return;
        }
        AddEffect(m_burstOut, maggot.m_position[0], m_markers[MARKER_BURST].position[1]);
        // The first one always jumps.
        if (m_killed == 0 || RandomInt(0, 100) < 50)   // 0x00452f00
            maggot.state = JUMP_START;
        else
            maggot.state = CROSS_START;
        ShakeCamera();
        return;
    }
    if (maggot.state != JUMP && maggot.state != JUMP_START && maggot.state != ENTER && maggot.state != DYING &&
        maggot.state != CROSS && maggot.state != CROSS_START && maggot.state != CROSS_END)
        return;

    const float ground = m_markers[MARKER_GROUND].position[1];
    int drawn = 0;
    bool headUnder = false, partDied = false;
    for (int part = NUM_PARTS - 1; part >= 0; --part) {
        const float* position = PartPosition(maggot, part);
        if (!position)
            continue;
        if (!(position[1] > ground) && maggot.state != DYING) {
            if (part == 0)
                headUnder = true;
            continue;
        }
        ++drawn;
        FlashLibraryInstance* clip = m_body[part];
        clip->m_position[0] = position[0];
        clip->m_position[1] = position[1];
        if (part == 0) {
            clip->m_scale[0] = maggot.m_velocity[0] > 0.0f ? -1.0f : 1.0f;
            clip->m_scale[1] = 1.0f;
        }
        if (maggot.state == DYING) {
            if (part == maggot.deadParts) {
                maggot.timer -= TimeStep();
                if (maggot.timer < 0.0f) {
                    AddEffect(m_death, position[0], position[1]);
                    ShakeCamera();
                    maggot.timer = kPartTime;
                    partDied = true;
                }
            }
            if (part < maggot.deadParts)
                continue;
        }
        clip->Render();
    }
    if (partDied)
        ++maggot.deadParts;
    if (drawn == 0 && maggot.state == ENTER)
        maggot.state = UNDERGROUND_NEW;
    if (headUnder && (maggot.state == JUMP || maggot.state == CROSS_END)) {
        AddEffect(m_enterGround, maggot.m_position[0], m_markers[MARKER_BURST].position[1]);
        ShakeCamera();
        maggot.state = ENTER;
        ShakeCamera();
    }
}

// 0x004f08d0
void RaptureBoss::RenderEffects()
{
    for (Effect& effect : m_effects) {
        if (!effect.clip)
            continue;
        effect.clip->m_time = effect.time;
        effect.clip->m_position[0] = effect.position[0];
        effect.clip->m_position[1] = effect.position[1];
        effect.clip->Render();
        effect.time = effect.clip->m_time;
        if (!effect.clip->IsPlaying())
            effect.clip = nullptr;
    }
}

// 0x004f0920
void RaptureBoss::RenderBullets()
{
    for (Bullet& bullet : m_bullets) {
        if (bullet.active != 1)
            continue;
        m_bullet->m_time = bullet.time;
        m_bullet->m_position[0] = bullet.position[0];
        m_bullet->m_position[1] = bullet.position[1];
        m_bullet->m_skew[0] = bullet.angle;
        m_bullet->m_skew[1] = bullet.angle;
        m_bullet->m_scale[1] = bullet.angle <= 1.5707964f ? 1.0f : -1.0f;
        m_bullet->Render();
        bullet.time = m_bullet->m_time;
    }
}

// 0x004f03f0
void RaptureBoss::Render()
{
    if (m_outroStarted)
        return;
    // Their sounds are heard at full volume wherever they are.
    static const float kNowhere[4] = {};
    Flash_SetSoundPosition(kNowhere);    // 0x00502d70 (DAT_006f8b54)
    AudioFixedVolumeScope fixedVolume;   // 0x004fb230 / 0x004fb240
    for (Maggot& maggot : m_maggots)
        if (maggot.state != GONE)
            RenderMaggot(maggot);
    RenderEffects();
    RenderBullets();
    Flash_SetSoundPosition(nullptr);
}

// 0x004f0b90: the outro has ended.
static void OnRaptureOutroDone(void*, int, int forced)
{
    g_chapter->FinishBossOutro(1);     // 0x004706a0
    g_chapterData->SetBossBeaten(5);   // 0x00479fe0
    g_chapterData->UnlockChapter(6);   // 0x0047b970
    g_chapterData->Save(0);            // 0x0047b250
    if (forced == 0)
        g_menu->ShowChapterEnd();      // 0x004cb480
}

// 0x004f0d70
void RaptureBoss::UpdateMaggot(Maggot& maggot)
{
    const float left = m_markers[MARKER_LEFT].position[0];
    const float right = m_markers[MARKER_RIGHT].position[0];
    const float* player = g_game->m_player ? g_game->m_player->m_position : maggot.m_position;   // the original does not check
    const float dt = TimeStep();
    maggot.timer -= dt;
    float* head = maggot.trail[maggot.trailIndex];

    switch (maggot.state) {
    case UNDERGROUND_NEW: {
        RandomInt(0, 100);   // not used
        ResetMaggot(maggot);
        int wait = maggot.slow ? RandomInt(1500, 1800) : RandomInt(500, 1200);
        maggot.state = UNDERGROUND;
        maggot.timer = (float)wait / 1000.0f;
        maggot.m_position[0] = ClampX(player[0] + (float)RandomInt(-30, 30));
        maggot.m_position[1] = m_markers[MARKER_GROUND].position[1];
        maggot.m_velocity[0] = maggot.m_velocity[1] = 0.0f;
        maggot.m_acceleration[0] = maggot.m_acceleration[1] = 0.0f;
        maggot.clipTime = 0.0f;
        break;
    }
    case UNDERGROUND:
        if (!(maggot.timer < 0.0f))
            return;
        // One at a time comes out.
        maggot.state = SPIKES;
        if (RandomInt(0, 100) > 50) {
            bool out = false;
            for (const Maggot& other : m_maggots)
                out = out || other.state == BURST || other.state == JUMP_START || other.state == ENTER;
            if (!out)
                maggot.state = BURST;
        }
        return;
    case CROSS_START: {
        maggot.m_position[1] = m_markers[MARKER_GROUND].position[1] + kCrossHeight;
        float x = maggot.m_position[0];
        if (player[0] > x) {
            x -= kCrossDistance;
            maggot.m_velocity[0] = kCrossSpeed;
        } else {
            x += kCrossDistance;
            maggot.m_velocity[0] = -kCrossSpeed;
        }
        maggot.m_position[0] = ClampX(x);
        maggot.Integrate(dt);   // 0x005177b0
        head[0] = maggot.m_position[0];
        head[1] = maggot.m_position[1];
        maggot.state = CROSS;
        break;
    }
    case CROSS:
        maggot.Integrate(dt);
        head[0] = maggot.m_position[0];
        head[1] = maggot.m_position[1];
        if (maggot.m_position[0] > right || left > maggot.m_position[0])
            maggot.state = CROSS_END;
        break;
    case CROSS_END:
        maggot.m_acceleration[1] -= kGravity;
        maggot.Integrate(dt);
        head[0] = maggot.m_position[0];
        head[1] = maggot.m_position[1];
        break;
    case JUMP_START:
        maggot.m_velocity[1] = kJumpSpeed;
        maggot.Integrate(dt);
        head[0] = maggot.m_position[0];
        head[1] = maggot.m_position[1];
        maggot.state = JUMP;
        if (m_killed != 0)
            FireBullets(maggot.m_position[0], m_markers[MARKER_BULLETS].position[1]);
        break;
    case JUMP:
    case ENTER: {
        float to[2] = { player[0] - maggot.m_position[0], player[1] - maggot.m_position[1] };
        float length = sqrtf(to[0] * to[0] + to[1] * to[1]);   // 0x00455260
        if (length > 0.0f) {
            to[0] /= length;
            to[1] /= length;
        }
        maggot.m_acceleration[0] = to[0] * kPull;
        maggot.m_acceleration[1] = to[1] * kPull;
        maggot.m_acceleration[1] -= kGravity;
        maggot.Integrate(dt);
        head[0] = maggot.m_position[0];
        head[1] = maggot.m_position[1];
        Bounds2D circle;
        circle.SetCircle(maggot.m_position, kMaggotRadius);
        SMBPalette* palette = SMBPalette_Current();
        if (maggot.state == JUMP && (left > maggot.m_position[0] || maggot.m_position[0] > right) && palette &&
            palette->CheckHazards(&maggot, circle)) {   // 0x0048e550
            maggot.state = DYING;
            maggot.clipTime = 0.0f;
            if (++m_killed == NUM_MAGGOTS)
                Die();
        }
        break;
    }
    default:
        return;
    }

    ++maggot.trailIndex;
    if (++maggot.trailCount > TRAIL_LENGTH)
        maggot.trailCount = TRAIL_LENGTH;
    if (maggot.trailIndex == TRAIL_LENGTH)
        maggot.trailIndex = 0;
}

// 0x004f1350: a bullet flies until it leaves the level.
void RaptureBoss::UpdateBullets()
{
    const float dt = TimeStep();
    for (Bullet& bullet : m_bullets) {
        if (bullet.active != 1)
            continue;
        bullet.position[0] += bullet.velocity[0] * dt;
        bullet.position[1] += bullet.velocity[1] * dt;
        if (!g_game->m_level->Contains(bullet.position))   // 0x0050c9d0
            bullet.active = 0;
    }
}

// 0x004f0cc0
void RaptureBoss::Update()
{
    if (m_outroStarted)
        return;
    if (m_dying) {
        int playing = 0;
        for (const Effect& effect : m_effects)
            if (effect.clip)
                ++playing;
        if (playing == 0) {
            m_outroStarted = true;
            if (g_game->m_devMode == 0)
                g_chapter->PlayBossOutro(OnRaptureOutroDone);   // 0x00475840
            return;
        }
    }
    for (Maggot& maggot : m_maggots)
        if (maggot.state != GONE)
            UpdateMaggot(maggot);
    UpdateBullets();
}

} // namespace SMB_1
