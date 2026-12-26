// MeatBoyCharactor movement and drawing (SuperMeatBoy\Src\MeatBoyCharactor.cpp):
// the key callbacks, the step (0x004e3000), jumping, wall sliding and the
// draw (0x004e1db0).
//
// The level's y axis points up: gravity (props value 7) is negative, a
// floor is hit moving down (side 2) and a ceiling moving up (side 1).
#include "MeatBoyCharactor.h"
#include "engine/Joystick.h"
#include "SMBAnimal.h"
#include "SMBBoss.h"
#include "SMBChapter.h"
#include "MeatChunks.h"
#include "MeatHUD.h"
#include "ReplayRecorder.h"
#include "SMBChapterData.h"
#include "SMBGameCamera.h"
#include "SMBMenu.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Keyboard.h"

#include <math.h>
#include <stdlib.h>

namespace SMB_1 {

namespace {

// 0x00452f00: rand() scaled into [lo, hi].
int RandomInt(int lo, int hi)
{
    return (int)((float)rand() * 3.0517578e-05f * (float)((hi - lo) + 1) + (float)lo);
}

float StepSeconds()
{
    return g_engine ? (float)g_engine->TimeStep() : 0.0f;   // 0x004f9950
}

int ShapeOf(const LevelTile* tile)
{
    return (((const uint16_t*)tile)[1] >> 2) & 3;
}

// The slope bits of the flags (16-26, sign-extended); 5 when not on a slope.
int SlopeField(uint32_t flags)
{
    return (int)(flags << 5) >> 0x15;
}

// 0x004e1620: whether the character stands on the slope `tile` it touched
// on `side`; `corner` gets its corner (0x0048bba0). Only the floors
// (corners 0 and 1, the right angle at the bottom) count, met from above or
// from the low side.
int OnSlope(const LevelTile* tile, const float* centre, int side, int* corner)
{
    int k = SlopeCorner(tile, centre);
    *corner = k;
    if (side == 1)
        return 0;
    if (k == 0) {
        if (side == 4)
            return 1;
    } else if (k == 1) {
        if (side == 8)
            return 1;
    } else {
        return 0;
    }
    return side == 2 ? 1 : 0;
}

// 0x004e0ba0 .. 0x004e0c00: the keyboard callbacks, which pass the key on
// to the character's own slot.
void JumpKeyCallback(KeyState* key, void* arg)    { ((MeatBoyCharactor*)arg)->OnJumpKey(key); }
void LeftKeyCallback(KeyState* key, void* arg)    { ((MeatBoyCharactor*)arg)->OnLeftKey(key); }
void RightKeyCallback(KeyState* key, void* arg)   { ((MeatBoyCharactor*)arg)->OnRightKey(key); }
void SpecialKeyCallback(KeyState* key, void* arg) { ((MeatBoyCharactor*)arg)->OnSpecialKey(key); }

// 0x0048cd40: whether a tile beside the character holds it to a wall: any
// tile with art outside the special group (TODO: the special group's own
// blocks, +0x2eb0 / +0xda8).
bool IsWallTile(const LevelTile* tile)
{
    return (*tile & 0xff) != 0;
}

} // namespace

// 0x004e28e0: the keyboard, then the player's pad: the configured jump
// and special buttons, the triggers run too, the d-pad (and, with
// "useanalog", the left stick) moves; none in a saved replay. (In a race
// each racer has one device, DAT_006f83d4; alone both work.)
// Not in the original, at Kyle's request: B jumps too and the right bumper
// runs too, unless buttonmap.cfg gives them another use.
static bool SecondJumpIsFree() { return g_padJump != PADBUTTON_B && g_padSpecial != PADBUTTON_B; }
static bool SecondRunIsFree() { return g_padJump != PADBUTTON_RB && g_padSpecial != PADBUTTON_RB; }

void MeatBoyCharactor::BindKeys()
{
    if (g_menu && g_menu->m_unk1038 == 1)   // 0x004c25b0
        return;
    if (g_keyboard) {
        g_keyboard->SetCallback(g_keyJump, JumpKeyCallback, this);
        g_keyboard->SetCallback(g_keySpecial, SpecialKeyCallback, this);
        g_keyboard->SetCallback(g_keyLeft, LeftKeyCallback, this);
        g_keyboard->SetCallback(g_keyRight, RightKeyCallback, this);
    }
    Joystick* pad = PlayerPad();   // 0x00505010
    pad->SetButtonCallback(PADBUTTON_Y, nullptr, nullptr);
    if (SecondJumpIsFree())
        pad->SetMoveCallback(g_padJump, PADBUTTON_B, JumpKeyCallback, this);
    else
        pad->SetMoveCallback(g_padJump, JumpKeyCallback, this);
    pad->SetMoveCallback(g_padSpecial, SpecialKeyCallback, this);
    if (SecondRunIsFree())
        pad->SetMoveCallback(PADBUTTON_RB, SpecialKeyCallback, this);
    pad->SetPovCallback(PADPOV_LEFT, LeftKeyCallback, this);
    pad->SetPovCallback(PADPOV_RIGHT, RightKeyCallback, this);
    pad->SetButtonCallback(PADBUTTON_LT, SpecialKeyCallback, this);
    pad->SetButtonCallback(PADBUTTON_RT, SpecialKeyCallback, this);
    pad->m_leftStickAsPov = g_padUseAnalog;
}

// 0x004e1be0
void MeatBoyCharactor::UnbindKeys()
{
    if (g_keyboard) {
        g_keyboard->SetCallback(g_keyJump, nullptr, nullptr);
        g_keyboard->SetCallback(g_keySpecial, nullptr, nullptr);
        g_keyboard->SetCallback(g_keyLeft, nullptr, nullptr);
        g_keyboard->SetCallback(g_keyRight, nullptr, nullptr);
    }
    Joystick* pad = PlayerPad();
    pad->SetButtonCallback(PADBUTTON_Y, nullptr, nullptr);
    pad->SetPovCallback(PADPOV_LEFT, nullptr, nullptr);
    pad->SetPovCallback(PADPOV_RIGHT, nullptr, nullptr);
    pad->SetButtonCallback(g_padJump, nullptr, nullptr);
    pad->SetButtonCallback(g_padSpecial, nullptr, nullptr);
    if (SecondJumpIsFree())
        pad->SetButtonCallback(PADBUTTON_B, nullptr, nullptr);
    if (SecondRunIsFree())
        pad->SetButtonCallback(PADBUTTON_RB, nullptr, nullptr);
    pad->SetButtonCallback(PADBUTTON_LT, nullptr, nullptr);
    pad->SetButtonCallback(PADBUTTON_RT, nullptr, nullptr);
    pad->m_leftStickAsPov = g_padUseAnalog;
}

// 0x004e17c0
void MeatBoyCharactor::ShowLevelEnd()
{
    SetAnim(ANIM_LEVELEND);
}

// 0x004e2d50
void MeatBoyCharactor::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED || key->state == KEYSTATE_HELD)
        m_flags |= CHARF_RUN;
}

// 0x004e1720
void MeatBoyCharactor::OnJumpKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED)
        m_flags |= CHARF_JUMP_HELD | CHARF_JUMP_FRESH;
    else if (key->state == KEYSTATE_HELD)
        m_flags = (m_flags & ~CHARF_JUMP_FRESH) | CHARF_JUMP_HELD;
    else
        m_flags = (m_flags & ~CHARF_JUMP_HELD) | CHARF_JUMP_FRESH;
}

// 0x004e1770: on a wall the key only counts once it has been held for a
// quarter of a second, so pushing away does not drop the character at once.
void MeatBoyCharactor::OnLeftKey(const KeyState* key)
{
    if ((!(m_flags & CHARF_ON_WALL) || (uint32_t)key->heldMs > 250) &&
        (key->state == KEYSTATE_PRESSED || key->state == KEYSTATE_HELD))
        m_flags |= CHARF_LEFT;
    else
        m_flags &= ~CHARF_LEFT;
}

// 0x004e2b80
void MeatBoyCharactor::OnRightKey(const KeyState* key)
{
    if ((!(m_flags & CHARF_ON_WALL) || (uint32_t)key->heldMs > 250) &&
        (key->state == KEYSTATE_PRESSED || key->state == KEYSTATE_HELD))
        m_flags |= CHARF_RIGHT;
    else
        m_flags &= ~CHARF_RIGHT;
}

// 0x004e0ab0
bool MeatBoyCharactor::CanJump() const
{
    return !(m_flags & CHARF_AIRBORNE) && (m_flags & CHARF_JUMP_HELD) && (m_flags & CHARF_JUMP_FRESH);
}

// 0x004e0ad0
bool MeatBoyCharactor::CanWallJump() const
{
    return (m_flags & CHARF_ON_WALL) && (m_flags & CHARF_JUMP_FRESH) && (m_flags & CHARF_JUMP_HELD);
}

// 0x004e16a0. TODO: its sound.
void MeatBoyCharactor::Jump()
{
    if (!CanJump())
        return;
    m_flags |= CHARF_AIRBORNE;
    SetAnim(ANIM_JUMP);
    static const float kOne[2] = { 1.0f, 1.0f };
    StartEffect(EFFECT_JUMP, kOne, kOne);
    m_flags |= CHARF_JUMPING;
    m_velocity[1] = m_props.values[2];
    m_jumpHeight = 0.0f;
    m_jumpStartY = m_position[1];
}

// 0x004e47c0: off the wall, up and away from it.
void MeatBoyCharactor::WallJump()
{
    if (!CanWallJump())
        return;
    m_velocity[1] = m_props.values[3];
    m_velocity[0] += m_props.values[4] * m_away;
    SetAnim(ANIM_JUMP);
    m_flags ^= CHARF_FACING_LEFT;
    {
        // The puff faces away from the wall.
        float side = (m_flags & CHARF_FACING_LEFT) ? -1.0f : 1.0f;
        float dir[2] = { side, 1.0f };
        StartEffect(EFFECT_WALL_JUMP, dir, dir);
    }
    m_flags = (m_flags & ~CHARF_ON_WALL) | CHARF_JUMPING;
}

// 0x004e0e90
void MeatBoyCharactor::ChooseAcceleration()
{
    m_accel = (m_flags & CHARF_RUN) ? m_props.values[0] : m_props.values[1];
}

// 0x004e2c40: faces the way the keys go, and leaves a puff behind every
// so often.
void MeatBoyCharactor::UpdateRunning()
{
    m_dustTimer += StepSeconds();
    uint32_t flags = m_flags;
    float interval = (flags & CHARF_RUN) ? m_props.extra[1] : m_props.extra[2];
    bool puff = interval <= m_dustTimer;
    if (puff)
        m_dustTimer = 0.0f;
    float side;
    if (flags & CHARF_LEFT) {
        m_flags |= CHARF_FACING_LEFT;
        side = 1.0f;
    } else if (flags & CHARF_RIGHT) {
        m_flags &= ~CHARF_FACING_LEFT;
        side = -1.0f;
    } else {
        return;
    }
    if (!puff)
        return;
    float dir[2] = { side, 1.0f };
    StartEffect((flags & CHARF_RUN) ? EFFECT_RUN_DUST : EFFECT_WALK_DUST, dir, dir);
}

// 0x004e46f0
void MeatBoyCharactor::GrabWall(int side)
{
    if (!(m_flags & CHARF_ON_WALL) && m_anim != ANIM_WALLSLIDE) {
        // Just reached the wall: a splat against it.
        float dir[2] = { side == 4 ? 1.0f : -1.0f, 1.0f };
        StartEffect(EFFECT_WALL_LAND, dir, dir);
    }
    if (m_anim != ANIM_WALLSLIDE) {
        m_flags |= CHARF_CLIP_CHANGED;
        std::vector<FlashLibraryInstance*>& variants = m_clips->states[ANIM_WALLSLIDE];
        m_clipVariant = RandomInt(0, (int)variants.size() - 1);
        m_clipTime = 0.0f;
    }
    m_flags |= CHARF_ON_WALL;
    m_anim = ANIM_WALLSLIDE;
}

// 0x004e0f60
void MeatBoyCharactor::Land()
{
    if (m_anim != ANIM_LAND) {
        m_flags |= CHARF_CLIP_CHANGED;
        std::vector<FlashLibraryInstance*>& variants = m_clips->states[ANIM_LAND];
        m_clipVariant = RandomInt(0, (int)variants.size() - 1);
        m_clipTime = 0.0f;
    }
    m_anim = ANIM_LAND;
    if (FlashLibraryInstance* clip = CurrentClip())
        clip->Restart();
    static const float kOne[2] = { 1.0f, 1.0f };
    StartEffect(EFFECT_LAND, kOne, kOne);
    if ((m_flags & (CHARF_LEFT | CHARF_RIGHT)) == 0)
        m_velocity[0] = 0.0f;
    m_flags &= ~CHARF_JUMPING;
}

// 0x004e2bd0
void MeatBoyCharactor::SetAnim(int state)
{
    if (state != m_anim) {
        m_flags |= CHARF_CLIP_CHANGED;
        std::vector<FlashLibraryInstance*>& variants = m_clips->states[state];
        m_clipVariant = RandomInt(0, (int)variants.size() - 1);
        m_clipTime = 0.0f;
    }
    m_anim = state;
}

FlashLibraryInstance* MeatBoyCharactor::CurrentClip() const
{
    if (!m_clips)
        return nullptr;
    const std::vector<FlashLibraryInstance*>& variants = m_clips->states[m_anim];
    if (variants.empty())
        return nullptr;
    size_t index = (size_t)m_clipVariant < variants.size() ? (size_t)m_clipVariant : 0;
    return variants[index];
}

// 0x004e0ec0
void MeatBoyCharactor::Appear()
{
    SetAnim(ANIM_APPEAR);
    if (FlashLibraryInstance* clip = CurrentClip())
        clip->Restart();
    g_hud->ResetTime();    // 0x00461560
    g_hud->StopTimer(1);   // 0x004609f0
}

// 0x004e2420. TODO: the replay recorder's record of the death (0x0046a000); the rest of the
// level reset after a death (0x00462830, 0x0050da60, 0x004d69b0,
// 0x004f1a70); the light (0x004693f0); the death achievements
// (0x004cbc70 at 20).
void MeatBoyCharactor::Reset()
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (!level)
        return;
    m_velocity[0] = m_velocity[1] = 0.0f;
    m_dirty = 1;
    m_position[0] = level->m_start[0];
    m_position[1] = level->m_start[1];
    if (m_flags & CHARF_SECOND_PLAYER) {
        // Only put at the start: the level is the first player's.
        float size[2] = { m_props.values[10], m_props.values[10] };
        m_hazardBox.SetBox(m_position, 0.0f, size);
        m_contacts = TileContacts();
        return;
    }
    m_acceleration[0] = m_acceleration[1] = 0.0f;
    float half[2] = { m_props.values[10], m_props.values[10] };
    m_hazardBox.SetBox(m_position, 0.0f, half);
    m_contacts = TileContacts();
    for (CharacterEffectSlot& slot : m_effects)
        slot.clip = nullptr;
    g_hud->ResetTime();   // 0x00461560
    m_flags &= ~CHARF_NO_BLOOD;
    if (!m_isClone && (m_flags & CHARF_DEAD)) {
        // Back from a death: out of black, the appear clip, the timer
        // from 0.
        static const float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };   // DAT_006f83e8
        g_screenFade.Start(0.01f, 0.25f, kBlack);   // 0x004693f0
        SetAnim(ANIM_APPEAR);
        if (FlashLibraryInstance* clip = CurrentClip())
            clip->Restart();
        g_hud->ResetTime();
        g_hud->StopTimer(1);
        ++m_deaths;
        // In a warp zone: the lives left, or after the third death the
        // game over.
        int side = g_chapter->m_side;
        if (side > 1 && side != 10 && side != 3) {
            if ((uint32_t)m_deaths < 3)
                g_chapter->ShowWarpLives(m_deaths);   // 0x00477060
            else
                g_chapter->WarpGameOver();   // 0x00476f70
        }
    }
    if (!m_isClone && m_recorder && m_recorder->Recording()) {
        // The camera back at the start.
        LevelCamera().Snap();   // 0x00462830
        // The level as it started: the palette's special tiles.
        if (SMBPalette* palette = SMBPalette_Current())
            palette->ResetLevel();   // 0x00493270
        // The animals back where they started.
        if (SMBAnimals* animals = Animals_Current())
            animals->ResetAll();     // 0x004d69b0
        Boss_Reset();                // 0x004f1a70
    }
    if (!m_isClone && m_recorder) {
        // A saved replay's attempts (0x004c25b0) are left as they are.
        const bool saved = g_menu && g_menu->m_unk1038 != 0;
        if (!saved)
            m_recorder->NextAttempt();   // 0x004baf60
        m_flags = (m_flags & ~(CHARF_RIGHT | CHARF_LEFT | CHARF_JUMP_HELD)) | CHARF_JUMP_FRESH;
        if (!saved)
            m_recorder->ClearAttempt();  // 0x004bb610
    }
    m_flags &= ~CHARF_DEAD;
    m_cameraTarget[0] = m_position[0];
    m_cameraTarget[1] = m_position[1];
}

// 0x004e0e60 (DefaultMeatBoy 0x004dbf50 then bursts into meat chunks):
// the death counts in the save (0x00477ec0) when the level is played
// normally: not in the race mode, not a replay clone, and recording.
void MeatBoyCharactor::Die()
{
    if (g_menuStartsLevel == 0 && m_isClone == 0 && m_recorder && m_recorder->Recording())
        g_chapterData->CountDeath();
    if (m_chunks && !m_isClone)
        m_chunks->Spawn(m_position);   // 0x004d92f0
}

// 0x004e1830. TODO: the online chapter's ghost (game +0x240 == 10).
void MeatBoyCharactor::PlayBack()
{
    if (m_anim == ANIM_APPEAR || m_anim == ANIM_DEATH || m_isClone != 1 || !m_recorder)
        return;
    int index = m_playIndex;
    const ReplayFrame* frame = m_recorder->Next(m_cloneIndex, &m_playTime, &m_playIndex);
    int nextTime = 0;
    int nextIndex = index + 1;
    const ReplayFrame* next = m_recorder->Next(m_cloneIndex, &nextTime, &nextIndex);
    if (!frame) {
        // Played to the end: the winning attempt takes Bandage Girl again.
        if (m_cloneIndex == m_recorder->LastAttempt()) {
            if (SMBPalette* palette = SMBPalette_Current())
                palette->ReachGoal(nullptr);   // 0x00482b10(-1)
        }
        return;
    }
    if (frame != m_recordFrame) {
        // A new keyframe: its state, as it was recorded.
        m_recordFrame = const_cast<ReplayFrame*>(frame);
        uint32_t bits = frame->bits;
        m_flags = (((bits >> 15) & 7) << 16) | (m_flags & 0xf800ffff);
        m_flags = (m_flags & ~0x200u) | ((bits >> 5) & 0x200);
        m_flags = (m_flags & ~0x1u) | ((bits >> 13) & 1);
        uint32_t top = bits >> 24;
        m_flags = (m_flags & ~0x4u) | (top & 4);
        m_flags = (m_flags & ~0x2u) | (top & 2);
        m_flags = (m_flags & ~0x40u) | (top & 0x40);
        SetAnim(frame->Anim());   // 0x004e2bd0
        m_position[0] = frame->position[0];
        if (!(m_flags & CHARF_PLAY_X_ONLY))
            m_position[1] = frame->position[1];
        m_prevPosition[0] = m_position[0];
        m_prevPosition[1] = m_position[1];
        m_cameraTarget[0] = m_position[0];
        m_cameraTarget[1] = m_position[1];
        m_clipVariant = frame->Variant();
        // The effect started on this keyframe.
        int effect = (int)((bits >> 7) & 0xf);
        if (effect != 0) {
            float dir[2] = { (bits & 0x800) ? -1.0f : 1.0f, 1.0f };
            float scale[2] = { (bits & 0x1000) ? -1.0f : 1.0f, 1.0f };
            StartEffect(effect - 1 < 0 ? 0 : effect - 1, dir, scale);   // 0x004e07b0
        }
        PlayFrame();   // vtable +0x18
        return;
    }
    if (!next)
        return;
    if (m_flags & CHARF_PLAY_X_ONLY) {
        // Sideways as recorded, down by his own weight.
        float t = (float)(m_playTime - 1) / ((float)frame->Hold() + 0.0f);
        m_position[0] = (1.0f - t) * frame->position[0] + next->position[0] * t;
        m_prevPosition[0] = m_position[0];
        m_prevPosition[1] = m_position[1];
        m_cameraTarget[0] = m_position[0];
        m_cameraTarget[1] = m_position[1];
        m_acceleration[1] += m_props.values[7];
        Integrate(StepSeconds());   // 0x005177b0
        m_velocity[0] = m_moveVelocity[0];
        m_velocity[1] = m_moveVelocity[1];
        g_game->m_level->Collide(this, &m_contacts);   // 0x0050e230
        return;
    }
    // Between keyframes: slide from this one to the next, unless it is
    // a jump (a respawn) of 100 or more.
    float dx = frame->position[0] - next->position[0];
    float dy = frame->position[1] - next->position[1];
    if (10000.0f <= dx * dx + dy * dy) {
        m_position[0] = frame->position[0];
        m_position[1] = frame->position[1];
        return;
    }
    float t = (float)(m_playTime - 1) / ((float)frame->Hold() + 0.0f);
    m_position[0] = frame->position[0] * (1.0f - t) + next->position[0] * t;   // 0x00462310
    m_position[1] = frame->position[1] * (1.0f - t) + next->position[1] * t;
    m_prevPosition[0] = m_position[0];
    m_prevPosition[1] = m_position[1];
    m_cameraTarget[0] = m_position[0];
    m_cameraTarget[1] = m_position[1];
}

// 0x004e5300
const float* MeatBoyCharactor::CameraTarget() const
{
    if (m_recorder && !m_recorder->Recording()) {
        // (The original does not check the attempt, which a saved replay's
        // file gives.)
        int last = m_recorder->LastAttempt();
        if (last >= 0 && last < NUM_CLONES && m_clones[last])
            return m_clones[last]->m_cameraTarget;
    }
    return m_cameraTarget;
}

// 0x004e2e00. TODO: the palette's ghost records (0x00494040) unless the
// second player.
void MeatBoyCharactor::StartGhosts()
{
    if (!m_recorder)
        return;
    m_recorder->SetRecording(0);   // 0x004bb5e0
    for (int i = 0; i < NUM_CLONES; ++i) {
        MeatBoyCharactor* ghost = m_clones[i];
        if (!ghost)
            continue;
        ghost->Reset();   // vtable +0x30
        ghost->m_recorder = m_recorder;
        if (i < m_recorder->NumAttempts()) {
            ghost->SetAnim(ANIM_APPEAR);
            if (FlashLibraryInstance* clip = ghost->CurrentClip())
                clip->Restart();   // 0x00503900
        } else {
            ghost->SetAnim(ANIM_DEATH);
        }
        ghost->m_playTime = 0;
        ghost->m_playIndex = 0;
    }
}

// The update (vtable +0x1c): DefaultMeatBoy's (0x004dc010) also moves its
// meat chunks.
void MeatBoyCharactor::Update()
{
    PlayBack();
    UpdateMovement();
    if (m_chunks && !m_isClone)
        m_chunks->Update(this);   // 0x004d9420
}

// 0x004e3000 (each class's update runs 0x004e1830, PlayBack, first)
void MeatBoyCharactor::UpdateMovement()
{
    m_flags &= ~CHARF_CLIP_CHANGED;
    if (SMBPalette* palette = SMBPalette_Current())
        palette->AddChecks(0x3f);   // 0x00489d10
    if (m_flags & CHARF_RESPAWN) {
        m_flags &= ~CHARF_RESPAWN;
        Reset();
    }
    m_flags = ((m_flags * 2) ^ m_flags) & 0x8000 ^ m_flags;
    if (m_anim == ANIM_DEATH) {
        m_recordFrame = nullptr;
    } else if (m_anim == ANIM_APPEAR) {
        FlashLibraryInstance* clip = CurrentClip();
        if (clip && clip->IsPlaying()) {
            m_recordFrame = nullptr;
        } else {
            g_hud->StopTimer(0);   // 0x004609f0: the timer starts
            SetAnim(ANIM_IDLE);
            m_recordFrame = m_recorder ? m_recorder->BeginFrame() : nullptr;   // 0x004bb640
        }
    } else {
        if (m_isClone)
            return;   // a ghost only plays its keyframes back
        m_recordFrame = m_recorder ? m_recorder->BeginFrame() : nullptr;
        if (m_recorder && !m_recorder->Recording()) {
            // The replay: the ghosts move instead.
            for (int i = 0; i < m_recorder->NumAttempts() && i < NUM_CLONES; ++i) {
                MeatBoyCharactor* ghost = m_clones[i];
                ghost->m_flags = (ghost->m_flags & ~(uint32_t)CHARF_PLAY_X_ONLY) | (m_flags & CHARF_PLAY_X_ONLY);
                ghost->Update();   // vtable +0x1c
            }
        }
        if (m_recorder) {
            if (m_flags & CHARF_RUN)
                m_recorder->AddKeys(1);   // 0x004bb550
            if (m_flags & CHARF_JUMP_HELD)
                m_recorder->AddKeys(2);
        }
        if (m_recorder && !m_recorder->Recording()) {
            ChooseAcceleration();   // vtable +0x58
            m_timeAlive += StepSeconds();
            return;
        }
        if (!Move())
            return;
    }

    if (m_recordFrame && !m_isClone && m_recorder) {
        // This step's keyframe: the class's own state first.
        RecordFrame();   // vtable +0x14
        uint32_t bits = m_recordFrame->bits;
        bits = (bits & ~0x2000u) | ((m_flags << 13) & 0x2000);            // facing
        bits = (bits & ~0x4000u) | ((m_flags << 5) & 0x4000);             // on a slope
        bits = (bits & ~0x38000u) | (((m_flags >> 16) << 15) & 0x38000);
        bits = (bits & ~0x7cu) | (((uint32_t)m_anim << 2) & 0x7c);
        bits = (bits & ~0x1c0000u) | (((uint32_t)m_clipVariant << 18) & 0x1c0000);
        bits = (bits & ~0x4000000u) | ((m_flags << 24) & 0x4000000);      // on a wall
        bits = (bits & ~0x2000000u) | ((m_flags << 24) & 0x2000000);      // airborne
        m_recordFrame->bits = bits;
        m_recordFrame->position[0] = m_position[0];
        m_recordFrame->position[1] = m_position[1];
        m_recorder->Commit((m_flags >> 27) & 1);   // 0x004bafb0
    }

    m_flags = (m_flags & 0xffffefa7) | CHARF_JUMP_FRESH;
    m_cameraTarget[0] = m_position[0];
    m_cameraTarget[1] = m_position[1];
    m_cameraTarget[2] = 0.0f;
    m_cameraTarget[3] = 0.0f;
    if (g_audio) {
        g_audio->SetListener(m_cameraTarget);   // 0x004fc8e0
        g_audio->SetMaxDistance(400.0f);        // 0x004fc8c0
    }
}

// The movement part of 0x004e3000. Returns false where the original leaves
// the step early (a clone, a frozen character).
bool MeatBoyCharactor::Move()
{
    if (m_isClone)
        return false;
    ChooseAcceleration();
    float dt = StepSeconds();
    m_timeAlive += dt;
    if (m_flags & CHARF_FROZEN)
        return false;

    uint32_t wasFacingLeft = m_flags & CHARF_FACING_LEFT;
    m_away = wasFacingLeft ? 1.0f : -1.0f;

    // Leaving the camera's view (grown by 15%) kills. TODO: only when the
    // level is played normally (+0x9dc +0x17c), not by the recorder.
    {
        const Camera& camera = GameCamera();
        float centre[2] = { camera.m_eye[0], camera.m_eye[1] };
        float half[2] = { camera.m_viewHalfSize[0] * 1.15f, camera.m_viewHalfSize[1] * 1.15f };
        Bounds2D view;
        view.SetBox(centre, 0.0f, half);
        if (g_game && g_game->m_level && !BoxContains(view, m_position)) {   // 0x0051a270
            m_flags |= CHARF_DEAD;
            Die();
            Reset();
            // TODO: 0x0050da60 (the level's objects back to their start).
            return false;
        }
    }

    // The ground direction: along a slope the last step touched.
    float ground[2] = { 1.0f, 0.0f };   // DAT_0070b218
    uint32_t wasOnSlope = (m_flags >> 9) & 1;
    m_flags = (m_flags & 0xf805f5ff) | 0x50000;
    uint32_t wasAirborne = (m_flags & CHARF_AIRBORNE) >> 1;
    int slope = SlopeField(m_flags);
    const TileContacts& c = m_contacts;
    if (c.wallTile && ShapeOf(c.wallTile) == TILESHAPE_SLOPE) {
        int on = OnSlope(c.wallTile, c.wallPoint, c.xSide, &slope);
        m_flags = (m_flags & ~CHARF_ON_SLOPE) | (on << 9);
        if (on) {
            ground[0] = 1.0f;   // DAT_0070b224
            ground[1] = 1.0f;
        }
        m_flags |= CHARF_SLOPE_WALL;
    } else if (c.wallTile2 && ShapeOf(c.wallTile2) == TILESHAPE_SLOPE) {
        int on = OnSlope(c.wallTile2, c.wallPoint2, c.xSide, &slope);
        m_flags = (m_flags & ~CHARF_ON_SLOPE) | (on << 9);
        if (on) {
            ground[0] = 1.0f;
            ground[1] = 1.0f;
        }
        m_flags |= CHARF_SLOPE_WALL;
    } else if (c.floorTile && ShapeOf(c.floorTile) == TILESHAPE_SLOPE) {
        int on = OnSlope(c.floorTile, c.floorPoint, c.ySide, &slope);
        m_flags = (m_flags & ~CHARF_ON_SLOPE) | (on << 9);
        if (on) {
            ground[0] = 1.0f;
            ground[1] = -1.0f;
        }
    } else if (c.floorTile2 && ShapeOf(c.floorTile2) == TILESHAPE_SLOPE) {
        int on = OnSlope(c.floorTile2, c.floorPoint2, c.ySide, &slope);
        m_flags = (m_flags & ~CHARF_ON_SLOPE) | (on << 9);
        if (on) {
            ground[0] = 1.0f;
            ground[1] = -1.0f;
        }
    }
    m_flags ^= (((uint32_t)slope << 16) ^ m_flags) & 0x7ff0000;
    slope = SlopeField(m_flags);
    if (!(m_flags & CHARF_ON_SLOPE))
        m_flags = (m_flags & 0xf805ffff) | 0x50000;
    if (m_flags & CHARF_FACING_LEFT)
        ground[0] *= -1.0f;
    // The fans' and orbs' pushes (0x004852e0) count as a push.
    if (SMBPalette* palette = SMBPalette_Current())
        if (palette->ApplyForces(this))
            m_flags |= CHARF_CONVEYOR;
    if (m_acceleration[1] > 0.0f)
        m_flags &= ~CHARF_JUMPING;

    float maxSpeed = m_accel * 30.0f;
    float frames = dt * 60.0f;
    // A push (a conveyor, Josef's kick, Spelunky's launch) raises the
    // speed limit by this step's sideways push.
    if (m_flags & CHARF_CONVEYOR)
        maxSpeed += fabsf(m_acceleration[0]) * StepSeconds();
    int field = SlopeField(m_flags);
    if (((field == 0 && m_velocity[0] < 0.0f) || (field == 1 && m_velocity[0] > 0.0f)) &&
        (m_flags & CHARF_ON_SLOPE))
        maxSpeed *= m_props.extra[3];

    if (!(m_flags & CHARF_AIRBORNE)) {
        int runAnim = (int)(((m_flags & CHARF_RUN) | 0x100) >> 6);
        UpdateRunning();
        if (m_flags & CHARF_LEFT) {
            float a = m_accel * (m_velocity[0] > 0.0f ? m_props.extra[4] : 1.0f) * frames;
            m_velocity[0] += ground[0] * a;
            m_velocity[1] += ground[1] * a;
            if (m_anim != ANIM_TURN)
                SetAnim(runAnim);
            m_flags |= CHARF_FACING_LEFT;
        } else if (m_flags & CHARF_RIGHT) {
            float a = m_accel * (m_velocity[0] < 0.0f ? m_props.extra[4] : 1.0f) * frames;
            m_velocity[0] += ground[0] * a;
            m_velocity[1] += ground[1] * a;
            if (m_anim != ANIM_TURN)
                SetAnim(runAnim);
            m_flags &= ~CHARF_FACING_LEFT;
        } else if (m_anim != ANIM_TURN && m_anim != ANIM_LAND) {
            m_velocity[0] = 0.0f;
            int idle;
            if (slope == 0)
                idle = (m_flags & CHARF_FACING_LEFT) ? ANIM_SLANTUP : ANIM_SLANTDOWN;
            else if (slope == 1)
                idle = (m_flags & CHARF_FACING_LEFT) ? ANIM_SLANTDOWN : ANIM_SLANTUP;
            else
                idle = ANIM_IDLE;
            SetAnim(idle);
        }
    } else {
        // Letting go of jump stops the rise once it is a tile high.
        if (m_flags & CHARF_JUMPING) {
            float h = fabsf(m_position[1] - m_jumpStartY);
            if (m_jumpHeight < h)
                m_jumpHeight = h;
            if (!(m_flags & CHARF_JUMP_HELD) && m_velocity[1] > 0.0f && kTileSize <= m_jumpHeight)
                m_velocity[1] = 0.0f;
        }
        if (m_flags & CHARF_LEFT) {
            float a = m_velocity[0] > 0.0f ? m_props.extra[4] * m_accel : m_accel;
            m_velocity[0] -= a * frames;
            if (!(m_flags & CHARF_FACING_LEFT)) {
                SetAnim(m_velocity[1] < 0.0f ? ANIM_DOWNTURN : ANIM_UPTURN);
                if (FlashLibraryInstance* clip = CurrentClip())
                    clip->Restart();
            }
            m_flags |= CHARF_FACING_LEFT;
        } else if (m_flags & CHARF_RIGHT) {
            float a = m_velocity[0] < 0.0f ? m_props.extra[4] * m_accel : m_accel;
            m_velocity[0] += a * frames;
            if (m_flags & CHARF_FACING_LEFT) {
                SetAnim(m_velocity[1] < 0.0f ? ANIM_DOWNTURN : ANIM_UPTURN);
                if (FlashLibraryInstance* clip = CurrentClip())
                    clip->Restart();
            }
            m_flags &= ~CHARF_FACING_LEFT;
        }
        WallJump();
    }
    Jump();

    if (m_velocity[0] < -maxSpeed)
        m_velocity[0] = -maxSpeed;
    else if (m_velocity[0] > maxSpeed)
        m_velocity[0] = maxSpeed;
    if (!(m_flags & CHARF_AIRBORNE) && (m_flags & CHARF_ON_SLOPE))
        m_velocity[1] = fabsf(m_velocity[0]) * ground[1];

    if (wasFacingLeft != (m_flags & CHARF_FACING_LEFT)) {
        bool restart = true;
        if (!(m_flags & CHARF_AIRBORNE))
            SetAnim(ANIM_TURN);
        else if (!(m_flags & CHARF_ON_WALL))
            SetAnim(m_velocity[1] <= 0.0f ? ANIM_DOWNTURN : ANIM_UPTURN);
        else
            restart = false;
        if (restart) {
            if (FlashLibraryInstance* clip = CurrentClip())
                clip->Restart();
        }
    }

    m_drag = m_props.values[6];
    m_halfSize[0] = m_halfSize[1] = m_props.values[8];
    if (!(m_flags & CHARF_ON_SLOPE) && wasOnSlope == 1 && !(m_flags & CHARF_JUMP_HELD))
        m_velocity[1] = 0.0f;

    Integrate(dt);
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (level)
        level->Collide(this, &m_contacts);

    // The hazard box follows the character (0x00518370).
    {
        float half[2] = { m_props.values[10], m_props.values[10] };
        m_hazardBox.SetBox(m_position, 0.0f, half);
    }
    // The palette's hazards, then the animals (0x004d5470) and the boss
    // (0x004f1a80). TODO: the debug switch DAT_0070a19c (no deaths); the replay's
    // own rules (+0x9e0 / +0x9dc +0x34).
    SMBPalette* palette = SMBPalette_Current();
    SMBAnimals* animals = Animals_Current();
    bool hit = (palette && palette->CheckHazards(this, m_hazardBox)) ||
               (animals && animals->HitsPlayer(m_hazardBox)) || Boss_HitTest(m_hazardBox);
    if (hit && CanDie()) {
        SetAnim(ANIM_DEATH);
        if (FlashLibraryInstance* clip = CurrentClip())
            clip->Restart();
        Die();
        LevelCamera().Shake(2.0f, 0.5f);   // 0x00462980
        m_flags |= CHARF_DEAD;
    }
    // The moving platforms; no blood while one carries the character.
    TileContacts platformContacts;   // 0x00480860
    platformContacts.skipWallTiles = 1;
    int carried = palette ? palette->CollidePlatforms(this, &platformContacts, &m_contacts) : 0;   // 0x0048f000
    m_flags = (m_flags & ~CHARF_NO_BLOOD) | (carried == 1 ? CHARF_NO_BLOOD : 0);
    // Blood on the tiles touched.
    if ((m_flags & (CHARF_NO_BLOOD | 0x8000)) == 0) {
        BloodyTiles& blood = g_game->m_bloodyTiles;
        FlashLibraryInstance* splat = m_clips->effects[7];   // "splat" (+0x560)
        const TileContacts& c = m_contacts;
        int slope = SlopeField(m_flags);
        if (c.floorTile2)
            blood.Mark(c.floorTile2, c.ySide, c.floorPoint2, slope, splat);   // 0x0046b760
        if (c.floorTile)
            blood.Mark(c.floorTile, c.ySide, c.floorPoint, slope, splat);
        if (c.wallTile)
            blood.Mark(c.wallTile, c.xSide, c.wallPoint, slope, splat);
        if (c.wallTile2)
            blood.Mark(c.wallTile2, c.xSide, c.wallPoint2, slope, splat);
    }

    float gravity = m_props.values[7];
    if (m_flags & CHARF_ON_WALL)
        gravity *= 1.0f - m_props.values[5];
    m_acceleration[1] += gravity;

    // What the platforms hit counts as the tiles' (0x004e0df0). TODO: the
    // replay's ghost part before it (+0x9e0: 0x00494020, 0x00492110).
    if (platformContacts.ySide != 0) {
        m_contacts.ySide = platformContacts.ySide;
        m_contacts.floorTile2 = platformContacts.floorTile2;
        m_contacts.floorTile = platformContacts.floorTile;
    }
    if (platformContacts.xSide != 0) {
        m_contacts.xSide = platformContacts.xSide;
        m_contacts.wallTile = platformContacts.wallTile;
        m_contacts.wallTile2 = platformContacts.wallTile2;
    }
    // The conveyor belts touched (0x00485820): one of the two side tiles,
    // then one of the two below or above.
    if (SMBPalette* palette = SMBPalette_Current()) {
        bool pushed = m_contacts.wallTile && palette->PushFromConveyor(m_contacts.wallTile, this);
        if (m_contacts.wallTile2 && !pushed)
            palette->PushFromConveyor(m_contacts.wallTile2, this);
        pushed = m_contacts.floorTile2 && palette->PushFromConveyor(m_contacts.floorTile2, this);
        if (m_contacts.floorTile && !pushed)
            palette->PushFromConveyor(m_contacts.floorTile, this);
    }

    // Dead: the clips below are not picked.
    if (m_anim == ANIM_DEATH)
        return true;
    {
        const LevelTile* floor1 = m_contacts.floorTile;
        const LevelTile* floor2 = m_contacts.floorTile2;
        if ((m_flags & CHARF_AIRBORNE) && wasAirborne == 1) {
            // Landed on a floor (or, with gravity reversed, a ceiling)?
            bool hitFlat = (floor2 && ShapeOf(floor2) != TILESHAPE_SLOPE) ||
                           (floor1 && ShapeOf(floor1) != TILESHAPE_SLOPE);
            int landSide = 0.0f < m_props.values[7] ? 1 : 2;
            if ((hitFlat && m_contacts.ySide == landSide) || (m_flags & CHARF_ON_SLOPE))
                m_flags &= ~(CHARF_AIRBORNE | CHARF_ON_WALL);

            if (m_flags & CHARF_AIRBORNE)
                UpdateAirborne();
        }

        if ((!(m_flags & CHARF_AIRBORNE) && wasAirborne == 1) ||
            (wasOnSlope == 0 && (m_flags & CHARF_ON_SLOPE))) {
            Land();
            if ((m_flags & CHARF_ON_SLOPE) && (m_flags & (CHARF_LEFT | CHARF_RIGHT)) == 0)
                m_velocity[0] = 0.0f;
        }
        if (!m_contacts.floorTile2 && !m_contacts.floorTile && !(m_flags & CHARF_ON_SLOPE))
            m_flags |= CHARF_AIRBORNE;
        if (m_anim != ANIM_FALLSTART && m_anim != ANIM_WALLSLIDE && m_anim != ANIM_LAND &&
            m_anim != ANIM_FALLSTOP && !m_contacts.floorTile2 && !m_contacts.floorTile &&
            m_velocity[1] < 0.0f && !(m_flags & CHARF_ON_SLOPE)) {
            SetAnim(ANIM_FALL);
            m_flags = (m_flags & ~CHARF_ON_WALL) | CHARF_AIRBORNE;
        }
    }
    return true;
}

// The airborne part of 0x004e3000 after the collision: the falling clip,
// and holding on to a wall the character touches.
void MeatBoyCharactor::UpdateAirborne()
{
    if (m_velocity[1] < 0.0f && m_anim != ANIM_FALL && m_anim != ANIM_FALLSTOP &&
        m_anim != ANIM_WALLSLIDE)
        SetAnim(ANIM_FALLSTART);

    // A moving platform just beside the box is held on to first. (The
    // original passes side 8 for one on the left and 4 for one on the
    // right, the other way round from the tiles below.)
    if (SMBPalette* palette = SMBPalette_Current()) {
        float reach = m_props.values[9];
        float rightAt[2] = { m_position[0] + (reach + 1.0f), m_position[1] };
        float leftAt[2] = { m_position[0] - (reach + 1.0f), m_position[1] };
        float rightCentre[2] = {}, leftCentre[2] = {};
        int right = palette->PlatformAt(rightAt, rightCentre);   // 0x0048fc00
        int left = palette->PlatformAt(leftAt, leftCentre);
        if (left == 1 || right == 1) {
            SetAnim(ANIM_WALLSLIDE);
            GrabWall(left == 1 ? 8 : 4);
            if (left == 1) {
                m_flags |= CHARF_FACING_LEFT;
                m_position[0] = reach + 0.1f + kTileSize * 0.5f + leftCentre[0];   // DAT_00681608
            } else {
                m_position[0] = (rightCentre[0] - kTileSize * 0.5f) - (reach + 0.1f);
                m_flags &= ~CHARF_FACING_LEFT;
            }
            return;
        }
    }
    const LevelTile* wall2 = m_contacts.wallTile2;
    const LevelTile* wall1 = m_contacts.wallTile;
    if (!(m_flags & CHARF_ON_SLOPE) && (wall2 || wall1)) {
        // Ran into a wall this step.
        int corner1 = 0, corner2;
        if (!wall1) {
            corner2 = SlopeCorner(wall2, m_contacts.wallPoint2);
        } else {
            corner1 = SlopeCorner(wall1, m_contacts.wallPoint);
            corner2 = 0;
        }
        int side = m_contacts.xSide;
        if ((wall2 && ((side == 4 && corner1 != 2) || (side == 8 && corner1 != 3))) ||
            (wall1 && ((side == 4 && corner2 != 2) || (side == 8 && corner2 != 3)))) {
            GrabWall(side);
            if (m_contacts.xSide == 8)
                m_flags &= ~CHARF_FACING_LEFT;
            else
                m_flags |= CHARF_FACING_LEFT;
        }
        return;
    }
    if (wall2 || wall1)
        return;

    // Touching a wall without running into it: the tiles just beside the
    // box.
    TileLevel* level = g_game->m_level;
    float reach = m_props.values[9] + 1.0f;
    float leftAt[2] = { m_position[0] - reach, m_position[1] };
    float rightAt[2] = { m_position[0] + reach, m_position[1] };
    float leftCentre[2], rightCentre[2];
    int column, row;
    level->TileAt(leftAt, leftCentre, &column, &row);
    LevelTile* left = level->TileAtCell(column, row);
    level->TileAt(rightAt, rightCentre, &column, &row);
    LevelTile* right = level->TileAtCell(column, row);
    int leftCorner = SlopeCorner(left, leftCentre);
    int rightCorner = SlopeCorner(right, rightCentre);
    uint16_t leftWord = ((const uint16_t*)left)[1];
    uint16_t rightWord = ((const uint16_t*)right)[1];

    bool onLeft = false;
    // Bit 8 of the second word: the tile's right face is open; bit 9 its left.
    if (IsWallTile(left) && (leftWord & 0x100) && (*left & 0xff) != 0 && (leftWord & 0xc) != 0xc &&
        (leftCorner == 3 || leftCorner == 1 || leftCorner == 5)) {
        onLeft = true;
        m_flags |= CHARF_FACING_LEFT;
        if ((m_flags & (CHARF_NO_BLOOD | 0x8000)) == 0)
            g_game->m_bloodyTiles.Mark(left, 4, leftCentre, leftCorner, m_clips->effects[7]);   // 0x0046b760
        if (SMBPalette* palette = SMBPalette_Current()) {
            if ((leftWord & 0xc) == 0)
                palette->TouchTile(left);            // 0x00486160
            palette->PushFromConveyor(left, this);   // 0x00485820
        }
        GrabWall(4);
    }
    if (IsWallTile(right) && (rightWord & 0x200) && (*right & 0xff) != 0 && (rightWord & 0xc) != 0xc &&
        (rightCorner == 2 || rightCorner == 0 || rightCorner == 5)) {
        m_flags &= ~CHARF_FACING_LEFT;
        if ((m_flags & (CHARF_NO_BLOOD | 0x8000)) == 0)
            g_game->m_bloodyTiles.Mark(right, 8, rightCentre, rightCorner, m_clips->effects[7]);
        if (SMBPalette* palette = SMBPalette_Current()) {
            if ((rightWord & 0xc) == 0)
                palette->TouchTile(right);            // 0x00486160
            palette->PushFromConveyor(right, this);   // 0x00485820
        }
        GrabWall(8);
    } else if (!onLeft) {
        m_flags &= ~CHARF_ON_WALL;
        if (m_velocity[1] <= 0.0f || m_anim == ANIM_JUMP || m_anim == ANIM_JUMPSTOP) {
            if (m_velocity[1] < 0.0f && m_anim != ANIM_FALL && m_anim != ANIM_FALLSTOP &&
                m_anim != ANIM_FALLSTART)
                SetAnim(ANIM_FALLSTART);
        } else {
            SetAnim(ANIM_JUMP);
        }
        return;
    }
    m_flags |= CHARF_ON_WALL;
    SetAnim(ANIM_WALLSLIDE);
}

// 0x004e2260. TODO: the shadow (0x004d90a0).
void MeatBoyCharactor::Render()
{
    RenderGhosts();   // vtable +0x24
    if (!m_recorder || m_recorder->Recording())
        Draw();   // 0x004e1db0(this, NULL, 0)
    // DefaultMeatBoy (0x004dbfb0): its meat chunks.
    if (m_chunks && !m_isClone)
        m_chunks->Render();   // 0x004d90a0
}

// 0x004e22f0. Only the winning attempt's ghost plays the character's
// sounds: the library's LIBRARY_SOUNDS flag is set for it and cleared for
// the others (0x005009e0 / 0x005009d0).
void MeatBoyCharactor::RenderGhosts()
{
    if (m_isClone || !m_recorder)
        return;
    FlashLibrary* library = m_clips ? m_clips->library : nullptr;
    if (library)
        library->SetFlags(FlashLibrary::LIBRARY_SOUNDS);
    if (m_recorder->Recording())
        return;
    for (int i = 0; i < m_recorder->NumAttempts() && i < NUM_CLONES; ++i) {
        if (library) {
            if (i == m_recorder->LastAttempt() && m_clones[i]->m_cloneIndex == i)
                library->SetFlags(FlashLibrary::LIBRARY_SOUNDS);
            else
                library->ClearFlags(FlashLibrary::LIBRARY_SOUNDS);
        }
        m_clones[i]->DrawAsGhost(*this);
    }
}

// 0x004e1db0. TODO: the replay ghost's alpha (+0xa40: 0.35).
void MeatBoyCharactor::Draw(FlashLibraryInstance* special, bool noEffects)
{
    FlashLibraryInstance* clip = special;
    if (!clip) {
        clip = CurrentClip();
        if (!clip)
            return;
        clip->m_time = m_clipTime;
        if (m_anim == ANIM_DEATH && !clip->IsPlaying()) {
            if (m_isClone)
                return;
            m_flags |= CHARF_RESPAWN;
        }
        if (m_anim == ANIM_APPEAR && !clip->IsPlaying()) {
            SetAnim(ANIM_IDLE);
            clip = CurrentClip();
            if (!clip)
                return;
            clip->m_time = m_clipTime;
        }
    }
    clip->m_colorMult[3] = 1.0f;

    float sx = (m_flags & CHARF_FACING_LEFT) ? 1.0f : -1.0f;
    if (m_anim == ANIM_TURN)
        sx = -sx;
    if (m_anim == ANIM_FALLSTOP || m_anim == ANIM_JUMPSTOP)
        sx *= -1.0f;
    const float* offset = m_props.vec2[m_anim < 24 ? m_anim : 0];
    float at[2] = { sx * offset[0], offset[1] };
    float scaleX = sx;
    if (m_anim == ANIM_SLANTDOWN || m_anim == ANIM_SLANTUP) {
        // Standing on a slope: the slant clips face along it.
        uint32_t field = m_flags & 0x7ff0000;
        if (m_flags & CHARF_FACING_LEFT)
            scaleX = field != 0 ? 1.0f : -1.0f;
        else
            scaleX = field == 0x10000 ? 1.0f : -1.0f;
    }
    float lean = 0.0f;   // +0xbc
    if ((m_flags & CHARF_ON_SLOPE) && m_anim != ANIM_SLANTDOWN && m_anim != ANIM_SLANTUP) {
        // Running on a slope: the clip leans 45 degrees with it, and its
        // offset turns the other way (0x00451a40 / 0x00452520).
        float turn = (m_flags & 0x7ff0000) == 0 ? 0.7853982f : -0.7853982f;
        float cs = cosf(turn), sn = sinf(turn);
        at[0] = offset[0] * cs - offset[1] * sn;
        at[1] = offset[0] * sn + offset[1] * cs;
        lean = -turn;
    }
    if (0.0f < m_props.values[7])
        at[1] = -at[1];
    clip->m_position[0] = m_position[0] + at[0];
    clip->m_position[1] = m_position[1] + at[1];
    clip->m_scale[0] = m_halfSize[0] * scaleX;
    clip->m_scale[1] = 0.0f < m_props.values[7] ? -m_halfSize[1] : m_halfSize[1];
    clip->m_skew[0] = clip->m_skew[1] = lean;
    Flash_SetSoundPosition(m_cameraTarget);   // 0x00502d70(+0x824)
    clip->Render();
    m_clipTime = clip->m_time;   // the given clip's time too

    // One-shot clips lead on to the next state when they end.
    if (!special && !clip->IsPlaying())
        NextAnim(clip);
    if (!noEffects)
        DrawEffects();   // 0x004e2390
}

// The rest of 0x004e1db0: the state after a one-shot clip.
void MeatBoyCharactor::NextAnim(FlashLibraryInstance* clip)
{
    int next;
    switch (m_anim) {
    case ANIM_TURN:
        next = (int)(((m_flags & CHARF_RUN) | 0x100) >> 6);
        break;
    case ANIM_UPTURN:
    case ANIM_DOWNTURN:
        next = m_velocity[1] <= 0.0f ? ANIM_FALL : ANIM_JUMP;
        break;
    case ANIM_FALLSTART:
        next = ANIM_FALL;
        break;
    case ANIM_LAND:
        next = ANIM_IDLE;
        break;
    default:
        return;
    }
    clip->Restart();
    SetAnim(next);
}

// 0x004e07b0
void MeatBoyCharactor::StartEffect(int type, const float* dir, const float* scale)
{
    if (m_flags & CHARF_NO_BLOOD)
        return;
    if (m_recordFrame && !m_isClone) {
        // For the replay: the effect and which way it faced.
        uint32_t& bits = m_recordFrame->bits;
        bits ^= (((uint32_t)(type + 1) << 7) ^ bits) & 0x780;
        if (dir[0] == -1.0f)
            bits |= 0x800;
        else
            bits &= ~0x800u;
        if (scale[0] == -1.0f)
            bits |= 0x1000;
        else
            bits &= ~0x1000u;
    }
    CharacterEffectSlot* slot = nullptr;
    for (CharacterEffectSlot& s : m_effects) {
        if (!s.clip) {
            slot = &s;
            break;
        }
    }
    if (!slot)
        return;
    slot->clip = m_clips->effects[type];
    slot->type = type;
    const float* table = m_props.vec4[type];   // +0x938
    float offset[2] = { table[0] * dir[0], table[1] * dir[1] };
    float size = table[2];
    if (m_flags & CHARF_ON_SLOPE) {
        // On a slope the offset turns with it (0x00451a40 / 0x004525a0).
        float turn = (m_flags & 0x7ff0000) == 0 ? -0.7853982f : 0.7853982f;
        float cs = cosf(turn), sn = sinf(turn);
        float x = offset[0], y = offset[1];
        offset[0] = x * cs - y * sn;
        offset[1] = x * sn + y * cs;
    }
    // (Off a slope the original also clears the clip's lean, +0xbc, which
    // Draw works out each frame here.)
    slot->position[0] = m_position[0] + offset[0];
    slot->position[1] = m_position[1] + offset[1];
    slot->position[2] = 0.0f;
    slot->scale[0] = scale[0] * size;
    slot->scale[1] = scale[1] * size;
    if (m_flags & CHARF_ON_SLOPE)
        slot->rotation = (m_flags & 0x7ff0000) == 0 ? -0.7853982f : 0.7853982f;
    else
        slot->rotation = 0.0f;
    slot->time = 0.0f;
}

// 0x004e2390
void MeatBoyCharactor::DrawEffects()
{
    for (CharacterEffectSlot& slot : m_effects) {
        Flash_SetSoundPosition(m_cameraTarget);   // 0x00502d70(+0x824)
        FlashLibraryInstance* clip = slot.clip;
        if (!clip)
            continue;
        clip->m_time = slot.time;
        clip->m_position[0] = slot.position[0];
        clip->m_position[1] = slot.position[1];
        clip->m_skew[0] = slot.rotation;
        clip->m_skew[1] = slot.rotation;
        clip->m_scale[0] = slot.scale[0];
        clip->m_scale[1] = slot.scale[1];
        clip->Render();
        slot.time = clip->m_time;
        if (!clip->IsPlaying())   // 0x005028e0
            slot.clip = nullptr;
    }
}

} // namespace SMB_1
