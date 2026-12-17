// The character classes with abilities of their own. See SMBCharacters.h.
#include "SMBCharacters.h"
#include "MeatChunks.h"
#include "ReplayRecorder.h"
#include "SuperMeatBoy.h"
#include "SMBPalette.h"
#include "Lighting2D.h"
#include "../engine/LevelBase.h"
#include "../engine/Animation.h"
#include "../engine/Engine.h"
#include "../engine/Keyboard.h"
#include <math.h>
#include <stdlib.h>

namespace SMB_1 {

namespace {

float StepSeconds()
{
    return g_engine ? (float)g_engine->TimeStep() : 0.0f;   // 0x004f9950
}

bool KeyDown(const KeyState* key)
{
    return key->state == KEYSTATE_PRESSED || key->state == KEYSTATE_HELD;
}

// The class's own state in bit 30 of a keyframe's bits.
const uint32_t kFrameBit = 0x40000000;

} // namespace

// 0x004ea1b0: the subclass constructors of each type.
MeatBoyCharactor* NewCharacterOfType(int type, const std::string& libraryPath)
{
    switch (type) {
    case CHAR_THEKID:          return new TheKid(libraryPath, type);           // 0x004eb5c0
    case CHAR_OGMO:            return new Ogmo(libraryPath, type);             // 0x004e7810
    case CHAR_MACHINARIUM:     return new Machinarium(libraryPath, type);      // 0x004ddd50
    case CHAR_FLYWRENCH:       return new FlyWrench(libraryPath, type);        // 0x004dcf00
    case CHAR_JILL:            return new Jill(libraryPath, type);             // 0x004dd7f0
    case CHAR_COMMANDERVIDEO:  return new CommanderVideo(libraryPath, type);   // 0x004da810
    case CHAR_VVVVVV:          return new VVVVVV(libraryPath, type);           // 0x004ec2d0
    case CHAR_RUNMAN:          return new Runman(libraryPath, type);           // 0x004e7cf0
    case CHAR_NAIJA:           return new Naija(libraryPath, type);            // 0x004e6f10
    case CHAR_GOOBALL:         return new StickyCharactor(libraryPath, type);  // 0x004dd190
    case CHAR_HEADCRAB:        return new StickyCharactor(libraryPath, type);  // 0x004dd4c0
    case CHAR_MEATNINJA:       return new MeatNinja(libraryPath, type);        // 0x004e5980
    case CHAR_TIM:             return new Tim(libraryPath, type);              // 0x004ebab0
    case CHAR_ALIENHOMINID:    return new AlienHominid(libraryPath, type);     // 0x004da150
    case CHAR_DRFETUS:         return new DrFetus(libraryPath, type);          // 0x004dc210
    case CHAR_SPRINTMEATBOY:   return new SprintMeatBoy(libraryPath, type);    // 0x004db9a0
    case CHAR_MRMINECRAFT:     return new MrMinecraft(libraryPath, type);      // 0x004e6100
    default:                   return new MeatBoyCharactor(libraryPath, type);
    }
}

// ---------------------------------------------------------------------------
// DoubleJumpCharactor (The Kid 0x004eb7a0.., Ogmo 0x004e79f0..,
// Machinarium 0x004ddf30..)

// vtable +0x48 (0x004eb7a0 / 0x004e79f0)
void DoubleJumpCharactor::Jump()
{
    float velocityBefore = m_velocity[1];
    MeatBoyCharactor::Jump();
    if (CanJump()) {
        ++m_jumps;
        if (m_jumps == 2)
            SecondJump(velocityBefore);
    }
}

void DoubleJumpCharactor::SecondJump(float)
{
    m_secondJumpTime = 0.0f;
    m_secondJump = 1;
}

// vtable +0x50 (0x004eb710 / 0x004e7960 / 0x004ddea0): the key pressed
// afresh, on the ground or not, at most twice.
bool DoubleJumpCharactor::CanJump() const
{
    return (m_flags & CHARF_JUMP_HELD) && (m_flags & CHARF_JUMP_FRESH) && m_jumps <= 1;
}

// vtable +0x60 (0x004eb990 / 0x004e7c20 / 0x004de1b0)
void DoubleJumpCharactor::GrabWall(int side)
{
    MeatBoyCharactor::GrabWall(side);
    m_jumps = 0;
    m_secondJump = 0;
}

// vtable +0x64 (0x004eb780 / 0x004e79d0 / 0x004ddf10)
void DoubleJumpCharactor::Land()
{
    m_jumps = 0;
    m_secondJump = 0;
}

// vtable +0x6c (Ogmo 0x004e79b0)
void DoubleJumpCharactor::Die()
{
    MeatBoyCharactor::Die();
    m_secondJump = 0;
}

// vtable +0x20 (0x004eb7f0 / 0x004e7a90)
void DoubleJumpCharactor::Render()
{
    if (m_secondJump != 1)
        return MeatBoyCharactor::Render();
    RenderGhosts();   // vtable +0x24
    DrawSecondJump(this);
}

// The loop of vtable +0x24 (0x004eb860 / 0x004e7b00 / 0x004de060)
void DoubleJumpCharactor::DrawAsGhost(const MeatBoyCharactor&)
{
    if (m_secondJump == 1)
        DrawSecondJump(this);
    else
        Draw();
}

void DoubleJumpCharactor::DrawSecondJump(MeatBoyCharactor*)
{
    FlashLibraryInstance* clip = m_extraClips.empty() ? nullptr : m_extraClips[0];
    if (!clip)
        return Draw();
    clip->m_time = m_secondJumpTime;
    Draw(clip);
    m_secondJumpTime = clip->m_time;
    if (!clip->IsPlaying()) {   // 0x005028e0
        m_secondJump = 0;
        m_secondJumpTime = 0.0f;
    }
}

// The Kid
MeatBoyCharactor* TheKid::MakeClone(int cloneIndex) const
{
    return new TheKid(*this, cloneIndex);
}

void TheKid::Reset()
{
    MeatBoyCharactor::Reset();
    m_secondJump = 0;
    m_jumps = 0;
}

void TheKid::Die()
{
    MeatBoyCharactor::Die();
    m_secondJump = 0;
    m_jumps = 0;
}

// Ogmo
MeatBoyCharactor* Ogmo::MakeClone(int cloneIndex) const
{
    return new Ogmo(*this, cloneIndex);
}

void Ogmo::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_secondJump << 30 & kFrameBit);
}

void Ogmo::PlayFrame()
{
    int was = m_secondJump;
    m_secondJump = (m_recordFrame->bits >> 30) & 1;
    if (was == 0 && m_secondJump == 1)
        m_secondJumpTime = 0.0f;
}

// Machinarium
MeatBoyCharactor* Machinarium::MakeClone(int cloneIndex) const
{
    return new Machinarium(*this, cloneIndex);
}

// 0x004ddf30: the kick keeps the velocity he had.
void Machinarium::SecondJump(float velocityBefore)
{
    m_velocity[1] = velocityBefore;
    DoubleJumpCharactor::SecondJump(velocityBefore);
}

void Machinarium::Update()
{
    PlayBack();   // 0x004e1830
    if (m_secondJump == 1) {
        m_flags |= CHARF_CONVEYOR;
        m_acceleration[1] += 800.0f;
    }
    UpdateMovement();   // 0x004e3000
}

// The ghosts come first; drawn again by the base Render when he is not
// kicking, as in the original.
void Machinarium::Render()
{
    RenderGhosts();   // vtable +0x24
    if (m_secondJump != 1)
        return MeatBoyCharactor::Render();
    DrawSecondJump(this);
}

void Machinarium::Die()
{
    MeatBoyCharactor::Die();
    m_secondJump = 0;
}

void Machinarium::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_secondJump << 30 & kFrameBit);
}

void Machinarium::PlayFrame()
{
    int was = m_secondJump;
    m_secondJump = (m_recordFrame->bits >> 30) & 1;
    if (was == 0 && m_secondJump == 1)
        m_secondJumpTime = 0.0f;
}

// ---------------------------------------------------------------------------
// FlyWrench

FlyWrench::FlyWrench(const std::string& libraryPath, int type)
    : MeatBoyCharactor(libraryPath, type)
{
    m_jumpSpeed = m_props.values[2];
}

FlyWrench::FlyWrench(const FlyWrench& source, int cloneIndex)
    : MeatBoyCharactor(source, cloneIndex), m_jumpSpeed(source.m_jumpSpeed)
{
}

MeatBoyCharactor* FlyWrench::MakeClone(int cloneIndex) const
{
    return new FlyWrench(*this, cloneIndex);
}

// No quarter second wait on a wall: he has no wall jump.
void FlyWrench::OnLeftKey(const KeyState* key)
{
    if (KeyDown(key))
        m_flags |= CHARF_LEFT;
    else
        m_flags &= ~CHARF_LEFT;
}

void FlyWrench::OnRightKey(const KeyState* key)
{
    if (KeyDown(key))
        m_flags |= CHARF_RIGHT;
    else
        m_flags &= ~CHARF_RIGHT;
}

void FlyWrench::Jump()
{
    MeatBoyCharactor::Jump();
    if (CanJump()) {
        ++m_flaps;
        m_props.values[2] *= 0.6f;
    }
}

bool FlyWrench::CanJump() const
{
    return (m_flags & CHARF_JUMP_HELD) && (m_flags & CHARF_JUMP_FRESH) && m_flaps <= 2;
}

void FlyWrench::GrabWall(int side)
{
    MeatBoyCharactor::GrabWall(side);
    m_flaps = 0;
    m_props.values[2] = m_jumpSpeed;
}

void FlyWrench::Land()
{
    m_flaps = 0;
    m_props.values[2] = m_jumpSpeed;
}

// ---------------------------------------------------------------------------
// Jill

MeatBoyCharactor* Jill::MakeClone(int cloneIndex) const
{
    return new Jill(*this, cloneIndex);
}

// The slow fall ends on the ground, rising, or falling faster than 100.
void Jill::Update()
{
    PlayBack();   // 0x004e1830
    if (!m_isClone) {
        bool airborne = (m_flags & CHARF_AIRBORNE) != 0;
        if (!airborne || 0.0f <= m_velocity[1])
            m_slowFall = 0;
        if (airborne && m_velocity[1] < -100.0f)
            m_slowFall = 0;
        // TODO: the ribbon follows her (0x0051c330, its vtable +8).
    }
    UpdateMovement();   // 0x004e3000
}

void Jill::Render()
{
    FlashLibraryInstance* clip = m_extraClips.empty() ? nullptr : m_extraClips[0];
    if (m_slowFall == 1 && m_anim != ANIM_DEATH && clip) {
        RenderGhosts();   // vtable +0x24
        // TODO: the ribbon (its vtable +4) unless a clone.
        Draw(clip);
        return;
    }
    // TODO: the ribbon unless a clone.
    MeatBoyCharactor::Render();
}

// A ghost is drawn twice: with its state's clip, then with the slow fall
// clip (or its state's again).
void Jill::DrawAsGhost(const MeatBoyCharactor&)
{
    Draw();
    FlashLibraryInstance* clip = m_extraClips.empty() ? nullptr : m_extraClips[0];
    Draw(m_slowFall == 1 ? clip : nullptr);
}

void Jill::Reset()
{
    m_slowFall = 0;
    MeatBoyCharactor::Reset();
}

void Jill::OnJumpKey(const KeyState* key)
{
    if (!(m_flags & CHARF_AIRBORNE) || 0.0f <= m_velocity[1]) {
        m_slowFall = 0;
    } else if (key->state == KEYSTATE_PRESSED) {
        m_velocity[1] = -10.0f;
        m_slowFall = 1;
    } else if (key->state == KEYSTATE_HELD) {
        m_slowFall = 1;
    }
    MeatBoyCharactor::OnJumpKey(key);
}

void Jill::Die()
{
    m_slowFall = 0;
    MeatBoyCharactor::Die();
}

void Jill::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_slowFall << 30 & kFrameBit);
}

void Jill::PlayFrame()
{
    m_slowFall = (m_recordFrame->bits >> 30) & 1;
}

// ---------------------------------------------------------------------------
// CommanderVideo

CommanderVideo::CommanderVideo(const std::string& libraryPath, int type)
    : MeatBoyCharactor(libraryPath, type)
{
    m_gravity = m_props.values[7];
}

CommanderVideo::CommanderVideo(const CommanderVideo& source, int cloneIndex)
    : MeatBoyCharactor(source, cloneIndex), m_gravity(source.m_gravity)
{
}

MeatBoyCharactor* CommanderVideo::MakeClone(int cloneIndex) const
{
    return new CommanderVideo(*this, cloneIndex);
}

void CommanderVideo::Update()
{
    PlayBack();   // 0x004e1830
    if (m_floating == 1) {
        m_props.values[7] = 0.0f;
        m_velocity[1] = 0.0f;
        m_floatTime -= StepSeconds();
        if (m_floatTime <= 0.0f)
            m_floating = 0;
    } else {
        m_props.values[7] = m_gravity;
    }
    // TODO: the trail's next point (0x004daa10).
    m_lastVelocity = m_velocity[1];
    UpdateMovement();   // 0x004e3000
}

FlashLibraryInstance* CommanderVideo::FloatClip(const MeatBoyCharactor*) const
{
    if (m_extraClips.size() < 2)
        return nullptr;
    return fabsf(m_velocity[0]) < 200.0f ? m_extraClips[0] : m_extraClips[1];
}

void CommanderVideo::Render()
{
    // TODO: the rainbow trail first.
    FlashLibraryInstance* clip = FloatClip(this);
    if (m_floating != 1 || !clip)
        return MeatBoyCharactor::Render();
    RenderGhosts();   // vtable +0x24
    clip->m_time = m_floatClipTime;
    Draw(clip);
}

void CommanderVideo::DrawAsGhost(const MeatBoyCharactor&)
{
    FlashLibraryInstance* clip = m_floating == 1 ? FloatClip(this) : nullptr;
    if (clip)
        clip->m_time = m_floatClipTime;
    Draw(clip);
}

void CommanderVideo::Reset()
{
    // TODO: the trail's points (+0xa70, +0xa74).
    m_floatClipTime = 0.0f;
    MeatBoyCharactor::Reset();
}

// On the ground a press makes the float ready; in the air a fresh press,
// or the top of a jump with the key held, starts it; letting go ends it.
void CommanderVideo::OnJumpKey(const KeyState* key)
{
    if (!(m_flags & CHARF_AIRBORNE)) {
        if (key->state == KEYSTATE_PRESSED)
            m_canFloat = 1;
    } else if (key->state == KEYSTATE_PRESSED && !(m_flags & CHARF_ON_WALL)) {
        m_floatTime = 0.5f;
        m_floating = m_canFloat != 0;
        m_canFloat = 0;
    } else if (key->state == KEYSTATE_RELEASED) {
        m_floatTime = 0.0f;
        m_floating = 0;
    } else if (key->state == KEYSTATE_HELD && 0.0f < m_lastVelocity && m_velocity[1] <= 0.0f) {
        m_floatTime = 0.5f;
        m_floatClipTime = 0.0f;
        m_floating = m_canFloat != 0;
        m_canFloat = 0;
    }
    MeatBoyCharactor::OnJumpKey(key);
}

void CommanderVideo::GrabWall(int side)
{
    MeatBoyCharactor::GrabWall(side);
    m_floating = 0;
    m_floatTime = 0.0f;
    m_floatClipTime = 0.0f;
    m_canFloat = 1;
}

void CommanderVideo::Die()
{
    MeatBoyCharactor::Die();
    m_floating = 0;
}

void CommanderVideo::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_floating << 30 & kFrameBit);
}

// A ghost starts its float with 10000 seconds of it: it ends with the
// keyframes.
void CommanderVideo::PlayFrame()
{
    int was = m_floating;
    m_floating = (m_recordFrame->bits >> 30) & 1;
    if (was == 0 && m_floating == 1) {
        m_floatClipTime = 0.0f;
        m_floatTime = 10000.0f;
    }
}

// ---------------------------------------------------------------------------
// VVVVVV

VVVVVV::VVVVVV(const std::string& libraryPath, int type)
    : MeatBoyCharactor(libraryPath, type)
{
    m_gravity = m_props.values[7];
    m_jumpSpeed = m_props.values[2];
    m_wallJumpUp = m_props.values[3];
}

VVVVVV::VVVVVV(const VVVVVV& source, int cloneIndex)
    : MeatBoyCharactor(source, cloneIndex), m_gravity(source.m_gravity),
      m_jumpSpeed(source.m_jumpSpeed), m_wallJumpUp(source.m_wallJumpUp)
{
}

MeatBoyCharactor* VVVVVV::MakeClone(int cloneIndex) const
{
    return new VVVVVV(*this, cloneIndex);
}

// The "up" and "down" clips start at their end (9999.9 seconds).
void VVVVVV::CreateClones()
{
    MeatBoyCharactor::CreateClones();   // finds "up" and "down" (kExtraClips)
    for (FlashLibraryInstance* clip : m_extraClips)
        if (clip)
            clip->m_time = 9999.9f;
}

// The "up" and "down" clips at him, then the character.
void VVVVVV::Render()
{
    for (FlashLibraryInstance* clip : m_extraClips) {
        if (!clip)
            continue;
        clip->m_position[0] = m_position[0];
        clip->m_position[1] = m_position[1];
        clip->Render();
    }
    MeatBoyCharactor::Render();
}

void VVVVVV::SetFlipped(bool flipped)
{
    float sign = flipped ? -1.0f : 1.0f;
    m_props.values[7] = sign * m_gravity;
    m_props.values[2] = sign * m_jumpSpeed;
    m_props.values[3] = sign * m_wallJumpUp;
    if (FlashLibraryInstance* clip = CurrentClip())
        clip->Restart();   // 0x00503900
}

void VVVVVV::Reset()
{
    MeatBoyCharactor::Reset();
    SetFlipped(false);
}

void VVVVVV::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED && !(m_flags & CHARF_AIRBORNE))
        SetFlipped(m_props.values[7] <= 0.0f);
}

void VVVVVV::Die()
{
    MeatBoyCharactor::Die();
    SetFlipped(false);
}

// ---------------------------------------------------------------------------
// Runman

MeatBoyCharactor* Runman::MakeClone(int cloneIndex) const
{
    return new Runman(*this, cloneIndex);
}

void Runman::Update()
{
    PlayBack();   // 0x004e1830
    int ms = g_engine ? g_engine->TimeStepMs() : 0;   // 0x004f99b0
    m_sprint = (((m_sprint >> 2) + ms) << 2) | (m_sprint & 3);
    if (4000 < (int)(m_sprint & ~3u)) {
        // TODO: the ribbon's last point (+0xa50) when he was sprinting.
        m_sprint = 1;
    }
    if (m_sprint & 2)
        m_flags |= CHARF_RUN;
    // TODO: the ribbon follows him (0x0051c330, its vtable +8).
    UpdateMovement();   // 0x004e3000
}

void Runman::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED && (m_sprint & 1)) {
        m_flags |= CHARF_RUN;
        m_sprint = 2;
        // TODO: the ribbon starts (its vtable +0xc).
    } else if (key->state == KEYSTATE_RELEASED) {
        m_flags &= ~CHARF_RUN;
        m_sprint &= ~2u;
    }
}

// ---------------------------------------------------------------------------
// Naija

Naija::Naija(const std::string& libraryPath, int type)
    : MeatBoyCharactor(libraryPath, type)
{
    m_flags &= ~CHARF_FACING_LEFT;
    m_gravity = m_props.values[7];
    m_walkAccel = m_props.values[1];
}

Naija::Naija(const Naija& source, int cloneIndex)
    : MeatBoyCharactor(source, cloneIndex), m_gravity(source.m_gravity),
      m_walkAccel(source.m_walkAccel)
{
}

MeatBoyCharactor* Naija::MakeClone(int cloneIndex) const
{
    return new Naija(*this, cloneIndex);
}

void Naija::Update()
{
    PlayBack();   // 0x004e1830
    if (m_charging == 1 && (m_flags & CHARF_AIRBORNE)) {
        m_props.values[7] = m_gravity * 0.1f;
        m_props.values[1] = m_walkAccel * 0.5f;
    } else {
        m_props.values[7] = m_gravity;
        m_charging = 0;
        m_props.values[1] = m_walkAccel;
    }
    if (m_dashTime <= 0.0f) {
        m_dashing = 0;
    } else {
        float push = (m_flags & CHARF_FACING_LEFT) ? -25000.0f : 25000.0f;
        m_flags |= CHARF_CONVEYOR;
        m_acceleration[0] += push;
        m_acceleration[1] += 7000.0f;
        m_dashTime -= StepSeconds();
        if (m_dashTime < 0.0f) {
            if (0.0f < m_velocity[1])
                m_velocity[1] *= 0.1f;
            // TODO: the ribbon's last point (+0xa60).
        }
        m_dashReady = 0;
        m_dashing = 1;
    }
    UpdateMovement();   // 0x004e3000
    // Touching any tile gives the dash back.
    if (m_contacts.xSide != 0 || m_contacts.ySide != 0)
        m_dashReady = 1;   // TODO: and the ribbon's point
    m_attackPose = (m_dashing == 1 || m_dashReady == 0) ? 1 : 0;
    // TODO: the ribbon follows her (0x0051c330, its vtable +8).
}

void Naija::Render()
{
    // TODO: the ribbon first (its vtable +4).
    FlashLibraryInstance* clip = nullptr;
    float* time = nullptr;
    if (m_charging == 1) {
        clip = ChargeClip();
        time = &m_chargeTime;
    } else if (m_attackPose == 1) {
        clip = AttackClip();
        time = &m_attackTime;
    }
    if (!clip)
        return MeatBoyCharactor::Render();
    clip->m_time = *time;
    Draw(clip);
    *time = clip->m_time;
    if (m_charging == 1 && !clip->IsPlaying())   // 0x005028e0
        m_chargeTime = 0.0f;
}

void Naija::ClearDash()
{
    m_flags &= ~CHARF_FACING_LEFT;
    m_charging = 0;
    m_dashTime = 0.0f;
    m_dashReady = 1;
    m_dashing = 0;
    m_attackPose = 0;
    m_chargeTime = 0.0f;
    m_attackTime = 0.0f;
    // TODO: the ribbon's point to (0, 0) and the ribbon restarts (its
    // vtable +0xc).
}

void Naija::Reset()
{
    MeatBoyCharactor::Reset();
    ClearDash();
}

// Held in the air: the charge (rising stops); let go: the dash.
void Naija::OnSpecialKey(const KeyState* key)
{
    if ((m_flags & CHARF_ON_WALL) || m_anim == ANIM_DEATH || m_anim == ANIM_APPEAR) {
        m_charging = 0;
        return;
    }
    if (key->state == KEYSTATE_HELD && (m_flags & CHARF_AIRBORNE) && m_dashReady == 1) {
        m_charging = 1;
        if (0.0f < m_velocity[1])
            m_velocity[1] = 0.0f;
    } else if (key->state == KEYSTATE_RELEASED && m_dashReady == 1) {
        if (m_flags & CHARF_AIRBORNE) {
            m_charging = 0;
            m_dashTime = 0.16f;
            m_dashReady = 0;
            m_attackTime = 0.0f;
        }
        // TODO: the ribbon restarts (its vtable +0xc).
    }
}

void Naija::Die()
{
    ClearDash();
    MeatBoyCharactor::Die();
}

// ---------------------------------------------------------------------------
// StickyCharactor (Goo Ball, Headcrab)

StickyCharactor::StickyCharactor(const std::string& libraryPath, int type)
    : MeatBoyCharactor(libraryPath, type)
{
    m_gravity = m_props.values[7];
}

StickyCharactor::StickyCharactor(const StickyCharactor& source, int cloneIndex)
    : MeatBoyCharactor(source, cloneIndex), m_gravity(source.m_gravity)
{
}

MeatBoyCharactor* StickyCharactor::MakeClone(int cloneIndex) const
{
    return new StickyCharactor(*this, cloneIndex);
}

void StickyCharactor::Update()
{
    PlayBack();   // 0x004e1830
    m_props.values[0] = m_props.values[1];
    if (m_contacts.xSide == 0 && m_contacts.ySide == 0) {
        m_stuck = 0;
        m_props.values[7] = m_gravity;
    }
    UpdateMovement();   // 0x004e3000
    if (m_sticky != 1)
        return;
    // Against a ceiling: held there with no gravity.
    if (m_contacts.ySide == 1) {
        m_velocity[1] = 10.0f;
        m_props.values[7] = 0.0f;
        m_stuck = 1;
    }
    // Against a wall: pushed into it, not sliding.
    float vx;
    if (m_contacts.xSide == 4)
        vx = m_velocity[0] - 10.0f;
    else if (m_contacts.xSide == 8)
        vx = m_velocity[0] + 10.0f;
    else
        return;
    m_stuck = 1;
    m_velocity[1] = 0.0f;
    m_velocity[0] = vx;
}

void StickyCharactor::Reset()
{
    m_props.values[7] = m_gravity;
    m_sticky = 0;
    MeatBoyCharactor::Reset();
}

void StickyCharactor::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_HELD || key->state == KEYSTATE_PRESSED) {
        m_flags |= CHARF_RUN;
        m_sticky = 1;
    } else if (key->state == KEYSTATE_RELEASED) {
        m_sticky = 0;
    }
}

// ---------------------------------------------------------------------------
// MeatNinja

MeatBoyCharactor* MeatNinja::MakeClone(int cloneIndex) const
{
    return new MeatNinja(*this, cloneIndex);
}

void MeatNinja::StartPuff()
{
    for (Puff& puff : m_puffs) {
        if (puff.playing == 0) {
            puff.time = 0.0f;
            puff.position[0] = m_position[0];
            puff.position[1] = m_position[1];
            puff.playing = 1;
            return;
        }
    }
}

void MeatNinja::DrawPuffs()
{
    FlashLibraryInstance* clip = m_extraClips.empty() ? nullptr : m_extraClips[0];
    if (!clip)
        return;
    for (Puff& puff : m_puffs) {
        if (puff.playing != 1)
            continue;
        clip->m_time = puff.time;
        clip->m_position[0] = puff.position[0];
        clip->m_position[1] = puff.position[1];
        clip->Render();
        puff.time = clip->m_time;
        if (!clip->IsPlaying())   // 0x005028e0
            puff.playing = 0;
    }
}

void MeatNinja::Update()
{
    PlayBack();   // 0x004e1830
    ++m_sincePress;
    m_vanishTime -= StepSeconds();
    if (m_vanishTime < -0.5f) {
        m_vanishTime = 0.0f;
        m_vanished = 0;
        m_ready = 1;
    }
    if (m_vanishTime < 0.0f) {
        if (m_vanished == 1)
            StartPuff();
        m_vanished = 0;
        m_unkA58 = 1;
    }
    m_flags |= CHARF_RUN;
    UpdateMovement();   // 0x004e3000
}

void MeatNinja::Render()
{
    if (m_vanished == 0)
        MeatBoyCharactor::Render();
    DrawPuffs();
}

// The ghosts are hidden while the player himself has vanished.
void MeatNinja::DrawAsGhost(const MeatBoyCharactor& owner)
{
    if (static_cast<const MeatNinja&>(owner).m_vanished == 0)
        Draw();
    DrawPuffs();
}

void MeatNinja::Reset()
{
    MeatBoyCharactor::Reset();
    m_type = CHAR_MEATNINJA;
    m_vanished = 0;
    m_ready = 1;
    m_sincePress = 9999;
    m_vanishTime = 0.0f;
}

void MeatNinja::OnSpecialKey(const KeyState* key)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    if (m_vanished == 0 && m_ready == 1) {
        m_sincePress = 0;
        m_ready = 0;
    }
    m_flags |= CHARF_RUN;
}

bool MeatNinja::CanDie()
{
    if (m_vanished == 0 && m_sincePress < 5) {
        m_vanished = 1;
        m_unkA58 = 1;
        m_vanishTime = 0.2f;
        // +0xa60 = 0
        StartPuff();
    }
    return m_vanished == 0;
}

void MeatNinja::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_vanished << 30 & kFrameBit);
}

void MeatNinja::PlayFrame()
{
    int was = m_vanished;
    m_vanished = (m_recordFrame->bits >> 30) & 1;
    if (was == m_vanished)
        return;
    m_vanishTime = 0.2f;
    StartPuff();
}

// ---------------------------------------------------------------------------
// Tim

Tim::Tim(const std::string& libraryPath, int type)
    : MeatBoyCharactor(libraryPath, type)
{
    m_gravity = m_props.values[7];
    m_velocity[0] = m_velocity[1] = 0.0f;
    m_acceleration[0] = m_acceleration[1] = 0.0f;
}

Tim::Tim(const Tim& source, int cloneIndex)
    : MeatBoyCharactor(source, cloneIndex), m_gravity(source.m_gravity)
{
}

MeatBoyCharactor* Tim::MakeClone(int cloneIndex) const
{
    return new Tim(*this, cloneIndex);
}

void Tim::Remember()
{
    Step& step = m_steps[m_next];
    step.position[0] = m_position[0];
    step.position[1] = m_position[1];
    step.anim = m_anim;
    step.variant = ((uint32_t)m_clipVariant & 0x7fffffffu) | (m_flags << 31);
    if (++m_next == NUM_STEPS)
        m_next = 0;
    m_count = (int8_t)(m_count + 1 < NUM_STEPS ? m_count + 1 : NUM_STEPS);
}

void Tim::Rewind()
{
    const Step& step = m_steps[m_back];
    m_position[0] = step.position[0];
    m_position[1] = step.position[1];
    SetAnim(step.anim);   // 0x004e2bd0
    m_clipVariant = (int)(step.variant << 1) >> 1;
    m_flags = (m_flags & ~CHARF_FACING_LEFT) | (step.variant >> 31);
    m_prevPosition[0] = m_position[0];
    m_prevPosition[1] = m_position[1];
    if (0 < m_count)
        --m_count;
    if (0 < m_count) {
        --m_back;
        if (m_back < 0)   // the original tests the sign of the dword at +0x108c
            m_back = NUM_STEPS - 1;
    }
}

void Tim::Stop()
{
    m_next = m_unk108d = m_count = m_back = 0;
    m_rewinding = 0;
    m_velocity[0] = m_velocity[1] = 0.0f;
    m_acceleration[0] = m_acceleration[1] = 0.0f;
}

void Tim::Update()
{
    PlayBack();   // 0x004e1830
    m_props.values[0] = m_props.values[1];
    if (m_isClone) {
        UpdateMovement();   // 0x004e3000
        return;
    }
    if ((m_rewinding & 1) && m_anim != ANIM_DEATH) {
        m_props.values[7] = 0.0f;
        UpdateMovement();
        Rewind();
        return;
    }
    m_props.values[7] = m_gravity;
    UpdateMovement();
    if (m_anim != ANIM_DEATH)
        Remember();
}

void Tim::Render()
{
    MeatBoyCharactor::Render();
    FlashLibraryInstance* glow = GlowClip();
    if ((m_rewinding & 1) && glow) {
        glow->m_position[0] = m_position[0];
        glow->m_position[1] = m_position[1];
        glow->Render();
    }
}

// The ghosts' glow plays with the player's glow time.
void Tim::DrawAsGhost(const MeatBoyCharactor& owner)
{
    Draw();
    FlashLibraryInstance* glow = GlowClip();
    if (!(m_rewinding & 1) || !glow)
        return;
    Tim& player = const_cast<Tim&>(static_cast<const Tim&>(owner));
    glow->m_time = player.m_glowTime;
    glow->m_position[0] = m_position[0];
    glow->m_position[1] = m_position[1];
    glow->Render();
    player.m_glowTime = glow->m_time;
}

void Tim::Reset()
{
    MeatBoyCharactor::Reset();
    Stop();
}

void Tim::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED || key->state == KEYSTATE_HELD)
        m_flags |= CHARF_RUN;
    if (key->state == KEYSTATE_PRESSED) {
        m_rewinding |= 1;
        if (FlashLibraryInstance* clip = CurrentClip())
            clip->Restart();   // 0x00503900
        m_glowTime = 0.0f;
        m_back = (int8_t)(m_next - 1);
        if (m_back == -1)
            m_back = NUM_STEPS - 1;
    } else if (key->state == KEYSTATE_RELEASED) {
        m_flags &= ~CHARF_RUN;
        Stop();
    }
}

// A rewinding step's keyframe also restarts the ghost's clip.
void Tim::RecordFrame()
{
    m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((m_rewinding << 30) & kFrameBit);
    if (m_rewinding & 1)
        m_flags |= CHARF_CLIP_CHANGED;
}

void Tim::PlayFrame()
{
    m_rewinding = (m_rewinding & ~1u) | ((m_recordFrame->bits >> 30) & 1);
}

// ---------------------------------------------------------------------------
// AlienHominid

MeatBoyCharactor* AlienHominid::MakeClone(int cloneIndex) const
{
    return new AlienHominid(*this, cloneIndex);
}

void AlienHominid::Fire()
{
    for (Bullet& bullet : m_bullets) {
        if (bullet.state == BULLET_FREE) {
            bullet.position[0] = m_position[0];
            bullet.position[1] = m_position[1];
            bullet.state = BULLET_FLYING;
            return;
        }
    }
}

void AlienHominid::DrawBullets()
{
    for (Bullet& bullet : m_bullets) {
        if (bullet.state == BULLET_FREE)
            continue;
        FlashLibraryInstance* clip = bullet.state == BULLET_FLYING ? BulletClip() : BreakClip();
        if (!clip)
            continue;
        clip->m_position[0] = bullet.position[0];
        clip->m_position[1] = bullet.position[1];
        clip->m_time = bullet.time;
        clip->Render();
        if (bullet.state == BULLET_BREAKING && !clip->IsPlaying())   // 0x005028e0
            bullet.state = BULLET_FREE;
        bullet.time = clip->m_time;
    }
}

void AlienHominid::Update()
{
    m_props.values[0] = m_props.values[1];
    PlayBack();   // 0x004e1830
    FlashLibraryInstance* shoot = ShootClip();
    if (shoot) {
        shoot->m_time = m_shootTime;
        if (m_shooting == 1 && !shoot->IsPlaying())
            m_shooting = 0;
    }
    UpdateMovement();   // 0x004e3000
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    for (Bullet& bullet : m_bullets) {
        if (bullet.state != BULLET_FLYING)
            continue;
        bullet.position[1] -= StepSeconds() * 500.0f;
        if (!level)
            continue;
        int column, row;
        level->TileAt(bullet.position, &column, &row);   // 0x0050c3e0
        const LevelTile* tile = level->TileAtCell(column, row);
        if (tile && (*tile & 0xff) != 0) {
            bullet.state = BULLET_BREAKING;
            bullet.time = 0.0f;
        }
    }
}

void AlienHominid::Render()
{
    FlashLibraryInstance* shoot = ShootClip();
    if (m_shooting == 1 && shoot) {
        RenderGhosts();   // vtable +0x24
        shoot->m_time = m_shootTime;
        Draw(shoot);
        m_shootTime = shoot->m_time;
    } else {
        MeatBoyCharactor::Render();
    }
    DrawBullets();
}

void AlienHominid::DrawAsGhost(const MeatBoyCharactor&)
{
    FlashLibraryInstance* shoot = ShootClip();
    if (m_shooting == 1 && shoot) {
        shoot->m_time = m_shootTime;
        Draw(shoot);
        m_shootTime = shoot->m_time;
    } else {
        Draw();
    }
    DrawBullets();
}

void AlienHominid::Reset()
{
    m_shooting = 0;
    MeatBoyCharactor::Reset();
}

// Pressed in the air (not dead, not appearing), unless a shot is still
// playing.
void AlienHominid::OnSpecialKey(const KeyState* key)
{
    MeatBoyCharactor::OnSpecialKey(key);   // 0x004e2d50
    if (!(m_flags & CHARF_AIRBORNE) || key->state != KEYSTATE_PRESSED ||
        (m_flags & CHARF_DEAD) || m_anim == ANIM_APPEAR)
        return;
    FlashLibraryInstance* shoot = ShootClip();
    if (shoot) {
        shoot->m_time = m_shootTime;
        if (m_shooting != 0 && shoot->IsPlaying())
            return;
    }
    m_shootTime = 0.0f;
    m_shooting = 1;
    m_velocity[1] += 75.0f;
    Fire();
}

void AlienHominid::Die()
{
    MeatBoyCharactor::Die();
    m_shooting = 0;
}

void AlienHominid::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_shooting << 30 & kFrameBit);
}

void AlienHominid::PlayFrame()
{
    int was = m_shooting;
    m_shooting = (m_recordFrame->bits >> 30) & 1;
    if (was == 0 && m_shooting == 1) {
        Fire();
        m_shootTime = 0.0f;
    }
}

// ---------------------------------------------------------------------------
// DrFetus

MeatBoyCharactor* DrFetus::MakeClone(int cloneIndex) const
{
    return new DrFetus(*this, cloneIndex);
}

void DrFetus::Fire()
{
    for (Missile& missile : m_missiles) {
        if (missile.state != MISSILE_FREE)
            continue;
        missile.body.m_dirty = 1;
        missile.body.m_position[0] = m_position[0];
        missile.body.m_position[1] = m_position[1];
        missile.body.m_velocity[0] = (m_flags & CHARF_FACING_LEFT) ? -500.0f : 500.0f;
        missile.body.m_velocity[1] = 0.0f;
        missile.state = MISSILE_FLYING;
        return;
    }
}

static void NormalizeInPlace(float* v)
{
    float length = sqrtf(v[0] * v[0] + v[1] * v[1]);   // 0x00455260
    if (length > 0.0f) {                                // 0x00455550
        v[0] /= length;
        v[1] /= length;
    }
}

void DrFetus::UpdateMissiles()
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    MeatBoyCharactor* target = g_game ? g_game->m_player : nullptr;   // 0x0046b3a0(1)
    for (Missile& missile : m_missiles) {
        if (missile.state != MISSILE_FLYING)
            continue;
        SceneObject2D& body = missile.body;
        float heading[2] = { body.m_velocity[0], body.m_velocity[1] };
        if (target && target != this) {
            // A ghost's missile turns towards the player, harder the
            // further it points away.
            float toTarget[2] = { target->m_position[0] - body.m_position[0],
                                  target->m_position[1] - body.m_position[1] };
            NormalizeInPlace(toTarget);
            NormalizeInPlace(heading);
            float dot = toTarget[0] * heading[0] + toTarget[1] * heading[1];
            float pull = 750.0f * (fabsf(dot - 1.0f) + 1.0f);
            body.m_acceleration[0] = toTarget[0] * pull;
            body.m_acceleration[1] = toTarget[1] * pull;
        } else {
            NormalizeInPlace(heading);
        }
        body.m_dirty = 1;
        missile.angle = (float)atan2((double)heading[1], (double)heading[0]) - 1.5707964f;
        body.Integrate(StepSeconds());   // 0x005177b0
        if (level) {
            int column, row;
            level->TileAt(body.m_position, &column, &row);   // 0x0050c3e0
            const LevelTile* tile = level->TileAtCell(column, row);
            if (tile && (*tile & 0xff) != 0) {
                missile.state = MISSILE_EXPLODING;
                missile.time = 0.0f;
            }
        }
    }
}

void DrFetus::DrawMissiles()
{
    for (Missile& missile : m_missiles) {
        if (missile.state == MISSILE_FREE)
            continue;
        FlashLibraryInstance* clip = missile.state == MISSILE_FLYING ? MissileClip() : ExplosionClip();
        if (!clip)
            continue;
        clip->m_position[0] = missile.body.m_position[0];
        clip->m_position[1] = missile.body.m_position[1];
        clip->m_time = missile.time;
        clip->m_skew[0] = missile.angle;
        clip->m_skew[1] = missile.angle;
        clip->Render();
        if (missile.state == MISSILE_EXPLODING && !clip->IsPlaying())   // 0x005028e0
            missile.state = MISSILE_FREE;
        missile.time = clip->m_time;
    }
}

void DrFetus::Update()
{
    PlayBack();   // 0x004e1830
    m_props.values[1] = m_props.values[0];
    FlashLibraryInstance* shoot = ShootClip();
    if (shoot) {
        shoot->m_time = m_shootTime;
        if (m_shooting == 1 && !shoot->IsPlaying())
            m_shooting = 0;
    }
    UpdateMovement();   // 0x004e3000
    UpdateMissiles();
}

void DrFetus::Render()
{
    FlashLibraryInstance* shoot = ShootClip();
    if (m_shooting == 1 && shoot) {
        RenderGhosts();   // vtable +0x24
        shoot->m_time = m_shootTime;
        Draw(shoot);
        m_shootTime = shoot->m_time;
    } else {
        MeatBoyCharactor::Render();
    }
    DrawMissiles();
}

void DrFetus::DrawAsGhost(const MeatBoyCharactor&)
{
    Draw();
    DrawMissiles();
}

void DrFetus::Reset()
{
    m_shooting = 0;
    MeatBoyCharactor::Reset();   // 0x004e2420
    for (Missile& missile : m_missiles)   // 0x004dc8a0
        missile.state = MISSILE_FREE;
    // The clones' missiles go too.
    if (!m_isClone)
        for (int i = 0; i < NUM_CLONES; ++i)
            if (DrFetus* clone = static_cast<DrFetus*>(m_clones[i]))
                for (Missile& missile : clone->m_missiles)
                    missile.state = MISSILE_FREE;
}

void DrFetus::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED) {
        if (FlashLibraryInstance* shoot = ShootClip())
            shoot->m_time = m_shootTime;
        Fire();
        m_fired = 1;
    } else {
        m_fired = 0;
    }
}

void DrFetus::RecordFrame()
{
    if (m_recordFrame)
        m_recordFrame->bits = (m_recordFrame->bits & ~kFrameBit) | ((uint32_t)m_fired << 30 & kFrameBit);
}

void DrFetus::PlayFrame()
{
    int was = m_fired;
    m_fired = (m_recordFrame->bits >> 30) & 1;
    if (m_fired && !was) {
        Fire();
        m_shootTime = 0.0f;
        if (FlashLibraryInstance* shoot = ShootClip())
            shoot->m_time = 0.0f;
        m_fired = 0;
    }
}

// ---------------------------------------------------------------------------
// SprintMeatBoy

MeatBoyCharactor* SprintMeatBoy::MakeClone(int cloneIndex) const
{
    return new SprintMeatBoy(*this, cloneIndex);
}

void SprintMeatBoy::Update()
{
    PlayBack();   // 0x004e1830
    m_flags |= CHARF_RUN;
    if (m_flags & CHARF_FACING_LEFT)
        m_flags = (m_flags & ~CHARF_RIGHT) | CHARF_LEFT;
    else
        m_flags = (m_flags & ~CHARF_LEFT) | CHARF_RIGHT;
    UpdateMovement();   // 0x004e3000
    if (m_chunks && !m_isClone)
        m_chunks->Update(this);   // 0x004d9420
}

// ---------------------------------------------------------------------------
// MrMinecraft

MeatBoyCharactor* MrMinecraft::MakeClone(int cloneIndex) const
{
    return new MrMinecraft(*this, cloneIndex);
}

void MrMinecraft::Hack(const float* point)
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (!level)
        return;
    int column, row;
    level->TileAt(point, &column, &row);   // 0x0050c3e0
    LevelTile* tile = level->TileAtCell(column, row);
    if (!tile)
        return;
    m_changed.emplace_back(tile, *tile);   // 0x004e64c0
    if ((*tile & 0xff) == 0) {
        // 0x00452f00(1, 10)
        int id = (int)((float)rand() * 3.0517578e-05f * 10.0f + 1.0f);
        *tile = (*tile & ~0xffu) | (uint32_t)id;
    } else {
        *tile &= ~0xffu;
    }
    if (SMBPalette* palette = SMBPalette_Current())
        palette->PrepareLevel(level, 0);   // 0x0048e000(0)
    // TODO: 0x0050b460 (the tile vertex buffers, not cached yet here).
    if (g_game->m_lighting)
        g_game->m_lighting->MarkDirty();   // 0x0046f080
}

void MrMinecraft::Restore()
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (level && !m_changed.empty()) {
        bool changed = false;
        for (auto& c : m_changed) {
            if (c.first) {
                *c.first = c.second;
                changed = true;
            }
        }
        if (changed) {
            // 0x0050b460 (TODO), 0x0046f080
            if (SMBPalette* palette = SMBPalette_Current())
                palette->PrepareLevel(level, 0);
            if (g_game->m_lighting)
                g_game->m_lighting->MarkDirty();
        }
    }
    m_changed.clear();
    // TODO: +0xa68 / +0xa74 (a list set to 0xffff), unknown.
}

void MrMinecraft::Update()
{
    PlayBack();   // 0x004e1830
    if (m_hackPending == 1) {
        const float reach = kTileSize * 1.1f;
        float point[2] = { m_position[0], m_position[1] };
        bool vertical = false;
        // Up or down held (the keyboard's own up and down keys).
        if (g_keyboard) {
            if (g_keyboard->State(127) == KEYSTATE_HELD) {
                point[1] += reach;
                vertical = true;
            } else if (g_keyboard->State(31) == KEYSTATE_HELD) {
                point[1] -= reach;
                vertical = true;
            }
            if (vertical)
                m_hackPending = 0;
        }
        // TODO: the first pad's d-pad (0x00505010 +0xb8 / +0xd0).
        if (((m_flags & (CHARF_LEFT | CHARF_RIGHT)) || !(m_flags & CHARF_AIRBORNE)) && !vertical) {
            point[0] += (m_flags & CHARF_FACING_LEFT) ? -reach : reach;
            m_hackPending = 0;
        }
        Hack(point);
        m_hackPending = 0;
        m_hacking = 1;
    }
    UpdateMovement();   // 0x004e3000
}

void MrMinecraft::Render()
{
    FlashLibraryInstance* clip = HackClip();
    if (m_hacking != 1 || !clip)
        return MeatBoyCharactor::Render();
    clip->m_time = m_hackTime;
    Draw(clip);
    m_hackTime = clip->m_time;
    if (!clip->IsPlaying()) {   // 0x005028e0
        m_hacking = 0;
        m_hackTime = 0.0f;
    }
}

void MrMinecraft::Reset()
{
    Restore();
    MeatBoyCharactor::Reset();
}

void MrMinecraft::OnSpecialKey(const KeyState* key)
{
    if (key->state == KEYSTATE_PRESSED)
        m_hackPending = 1;
}

} // namespace SMB_1
