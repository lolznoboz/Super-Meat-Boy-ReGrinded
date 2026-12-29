// The character classes with abilities of their own (the subclasses of
// MeatBoyCharactor in SuperMeatBoy\Src\SMBCharacters.cpp, Jill.cpp, ...).
// Each overrides some of MeatBoyCharactor's virtual functions; the
// comments give each override's address in its class's vtable.
#pragma once

#include "MeatBoyCharactor.h"
#include "../engine/LevelBase.h"
#include "../engine/SceneObject2D.h"
#include "RibbonEmitter.h"
#include <memory>
#include <utility>
#include <vector>

namespace SMB_1 {

// 0x004e9460 / 0x004ea1b0: a character of `type`, of its own class.
MeatBoyCharactor* NewCharacterOfType(int type, const std::string& libraryPath);

// The Kid, Ogmo (and, with its kick, Josef of Machinarium): a second jump
// in the air. +0xa48 counts the jumps since the last landing, +0xa4c is
// the second jump's clip, +0xa50 is set while it plays, +0xa54 its time.
class DoubleJumpCharactor : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;

    void Jump() override;
    bool CanJump() const override;
    void GrabWall(int side) override;
    void Land() override;
    void Die() override;
    void Render() override;
    void DrawAsGhost(const MeatBoyCharactor& owner) override;

protected:
    // The second jump has just begun.
    virtual void SecondJump(float velocityBefore);
    // Draws the second jump's clip; false once it has ended.
    void DrawSecondJump(MeatBoyCharactor* who);

    int   m_jumps = 0;          // +0xa48
    int   m_secondJump = 0;     // +0xa50
    float m_secondJumpTime = 0.0f;   // +0xa54
};

// The Kid (vtable 0x006870dc, from 0x004eb5c0).
class TheKid : public DoubleJumpCharactor
{
public:
    using DoubleJumpCharactor::DoubleJumpCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;
    void Reset() override;   // 0x004eb960
    void Die() override;     // 0x004eb760
};

// Ogmo (vtable 0x00686f3c, from 0x004e7810): the second jump is kept in
// the replay.
class Ogmo : public DoubleJumpCharactor
{
public:
    using DoubleJumpCharactor::DoubleJumpCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;
    void RecordFrame() override;   // 0x004e7a70
    void PlayFrame() override;     // 0x004e7a40
};

// Josef (Machinarium, vtable 0x006869dc, from 0x004ddd50): the second
// jump keeps the velocity he had and pushes him up while its kick plays.
class Machinarium : public DoubleJumpCharactor
{
public:
    using DoubleJumpCharactor::DoubleJumpCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;
    void Update() override;        // 0x004de170
    void Render() override;        // 0x004ddff0
    void Die() override;           // 0x004ddef0
    void RecordFrame() override;   // 0x004ddfd0
    void PlayFrame() override;     // 0x004ddfa0

protected:
    void SecondJump(float velocityBefore) override;
};

// Flywrench (vtable 0x00686770, from 0x004dcf00): three flaps in the air,
// each with 0.6 of the last one's speed, and no wall jump.
class FlyWrench : public MeatBoyCharactor
{
public:
    FlyWrench(const std::string& libraryPath, int type);
    FlyWrench(const FlyWrench& source, int cloneIndex);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void OnLeftKey(const KeyState* key) override;    // 0x004dd040
    void OnRightKey(const KeyState* key) override;   // 0x004dd090
    void Jump() override;                // 0x004dcff0
    bool CanJump() const override;       // 0x004dcf90
    bool CanWallJump() const override { return false; }   // 0x004dcfb0
    void GrabWall(int side) override;    // 0x004dd0d0
    void Land() override;                // 0x004dcfd0

private:
    int   m_flaps = 0;          // +0xa48
    float m_jumpSpeed = 0.0f;   // +0xa4c the props' jump speed
};

// Jill (vtable 0x00686924, from 0x004dd7f0, Jill.cpp): pressing jump while
// falling slows her to 10, and the slow fall clip plays while it is held.
// A thin black ribbon follows her.
class Jill : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    Jill(const std::string& libraryPath, int type);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                        // 0x004ddc20
    void Render() override;                        // 0x004ddae0
    void DrawAsGhost(const MeatBoyCharactor& owner) override;                   // in 0x004ddb50
    void Reset() override;                         // 0x004ddc10
    void OnJumpKey(const KeyState* key) override;  // 0x004dda30
    void Die() override;                           // 0x004dda20
    void RecordFrame() override;                   // 0x004ddac0
    void PlayFrame() override;                     // 0x004ddaa0

private:
    int m_slowFall = 0;         // +0xa4c
    std::unique_ptr<RibbonEmitter> m_ribbon;   // +0xa50 (none on a clone)
};

// Commander Video (vtable 0x00685fe0, from 0x004da810): at the top of a
// jump with the key held, or when it is pressed again in the air, he
// floats for half a second (once until he lands or holds a wall).
// A rainbow of five stripes trails him (not his ghosts).
class CommanderVideo : public MeatBoyCharactor
{
public:
    CommanderVideo(const std::string& libraryPath, int type);
    CommanderVideo(const CommanderVideo& source, int cloneIndex);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                        // 0x004db2d0
    void Render() override;                        // 0x004dad60
    void DrawAsGhost(const MeatBoyCharactor& owner) override;                   // in 0x004db1a0
    void Reset() override;                         // 0x004db2a0
    void OnJumpKey(const KeyState* key) override;  // 0x004dac10
    void GrabWall(int side) override;              // 0x004db370
    void Die() override;                           // 0x004dab90
    void RecordFrame() override;                   // 0x004dad40
    void PlayFrame() override;                     // 0x004dad00

private:
    // The float clip, "float move" when moving at 200 or more.
    FlashLibraryInstance* FloatClip(const MeatBoyCharactor* who) const;

    int   m_floating = 0;       // +0xa48
    float m_floatTime = 0.0f;   // +0xa4c seconds of float left
    float m_gravity = 0.0f;     // +0xa50 the props' gravity
    float m_lastVelocity = 0.0f;   // +0xa54 the last step's vertical velocity
    int   m_canFloat = 0;       // +0xa58
    float m_floatClipTime = 0.0f;  // +0xa78

    // The rainbow: his last 100 positions as one strip, 4 high, drawn
    // five times a stripe apart.
    class Trail
    {
    public:
        Trail();    // 0x004daac0 and the points (malloc(800))
        ~Trail();   // 0x004dabb0
        void AddPoint(const float* point);   // 0x004daa10
        void Clear() { m_next = 0; m_count = 0; }
        void Draw();                         // the first part of 0x004dad60
    private:
        enum { NUM_POINTS = 100 };
        VertexBuffer* m_buffer = nullptr;   // (held by the stream)
        VertexStream* m_stream = nullptr;   // +0xa64
        float m_points[NUM_POINTS][2] = {}; // +0xa68
        int   m_next = 0;                   // +0xa70
        int   m_count = 0;                  // +0xa74
    };
    std::unique_ptr<Trail> m_trail;   // none on a clone
};

// VVVVVV (vtable 0x006871fc, from 0x004ec2d0): the special key on the
// ground turns gravity (and his jumps) upside down, or back.
class VVVVVV : public MeatBoyCharactor
{
public:
    VVVVVV(const std::string& libraryPath, int type);
    VVVVVV(const VVVVVV& source, int cloneIndex);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void CreateClones() override;                      // 0x004ec380
    void Render() override;                            // 0x004ec450
    void Reset() override;                             // 0x004ec550
    void OnSpecialKey(const KeyState* key) override;   // 0x004ec590
    void Die() override;                               // 0x004ec3e0

private:
    // 0x004ec5c0: gravity and the jumps upside down, or as in the props.
    void SetFlipped(bool flipped);

    float m_gravity = 0.0f;       // +0xa48 the props' values 7, 2 and 3
    float m_jumpSpeed = 0.0f;     // +0xa4c
    float m_wallJumpUp = 0.0f;    // +0xa50
};

// Runman (vtable 0x00686fd4, from 0x004e7cf0, Runman.cpp): the special
// key is a sprint of at most four seconds; the next can start once those
// four seconds have passed. A fading red ribbon follows him while he
// sprints, then shrinks to where the sprint ended.
class Runman : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    Runman(const std::string& libraryPath, int type);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004e80c0
    void Render() override;                            // 0x004e7f80
    void OnSpecialKey(const KeyState* key) override;   // 0x004e8050

private:
    std::unique_ptr<RibbonEmitter> m_ribbon;   // +0xa4c (none on a clone)
    float m_sprintEnd[2] = {};                 // +0xa50 where the last sprint ended
    // +0xa48: bit 0 a sprint can start, bit 1 sprinting, the rest the
    // milliseconds since the last start (times 4).
    uint32_t m_sprint = 1;
};

// Naija (vtable 0x00686e7c, from 0x004e6f10): holding the special key in
// the air charges (slow fall, half the steering); letting go dashes the
// way she faces for 0.16 seconds. One dash until she touches a tile.
// A fading orange ribbon follows her dash, then shrinks to where it
// ended.
class Naija : public MeatBoyCharactor
{
public:
    Naija(const std::string& libraryPath, int type);
    Naija(const Naija& source, int cloneIndex);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004e7570
    void Render() override;                            // 0x004e72c0
    void Reset() override;                             // 0x004e7410
    void OnSpecialKey(const KeyState* key) override;   // 0x004e74a0
    void Die() override;                               // 0x004e7200

private:
    void ClearDash();
    FlashLibraryInstance* AttackClip() const { return m_extraClips.size() > 0 ? m_extraClips[0] : nullptr; }
    FlashLibraryInstance* ChargeClip() const { return m_extraClips.size() > 1 ? m_extraClips[1] : nullptr; }

    int   m_charging = 0;       // +0xa48
    float m_gravity = 0.0f;     // +0xa4c the props' gravity
    float m_walkAccel = 0.0f;   // +0xa50 the props' walk acceleration
    float m_dashTime = 0.0f;    // +0xa54 seconds of dash left
    int   m_dashing = 0;        // +0xa58
    int   m_attackPose = 0;     // +0xa5c
    float m_dashEnd[2] = {};    // +0xa60 where the ribbon shrinks to
    float m_chargeTime = 0.0f;  // +0xa70 the charge clip's time
    float m_attackTime = 0.0f;  // +0xa74 the attack clip's time
    int   m_dashReady = 1;      // +0xa7c
    std::unique_ptr<RibbonEmitter> m_ribbon;   // +0xa80 (none on a clone)
};

// Goo Ball (vtable 0x00686808, from 0x004dd190) and Headcrab (the same
// code, vtable 0x00686894, from 0x004dd4c0): with the special key held
// they stick to ceilings and walls. Running accelerates no faster than
// walking.
class StickyCharactor : public MeatBoyCharactor
{
public:
    StickyCharactor(const std::string& libraryPath, int type);
    StickyCharactor(const StickyCharactor& source, int cloneIndex);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004dd350 / 0x004dd680
    void Reset() override;                             // 0x004dd2f0 / 0x004dd620
    void OnSpecialKey(const KeyState* key) override;   // 0x004dd310 / 0x004dd640

private:
    float m_gravity = 0.0f;     // +0xa50 the props' gravity
    int   m_sticky = 0;         // +0xa54 the special key is held
    int   m_stuck = 0;          // +0xa58
};

// Meat Ninja (vtable 0x00686d34, from 0x004e5980): always running. A
// hazard met within 5 steps of pressing the special key does not kill
// him: he vanishes in a puff for 0.2 seconds; half a second later the
// trick is ready again.
class MeatNinja : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004e5f00
    void Render() override;                            // 0x004e5cb0
    void DrawAsGhost(const MeatBoyCharactor& owner) override;   // in 0x004e5cd0
    void Reset() override;                             // 0x004e5e80
    void OnSpecialKey(const KeyState* key) override;   // 0x004e5ec0
    bool CanDie() override;                            // 0x004e5be0
    void RecordFrame() override;                       // 0x004e5c90
    void PlayFrame() override;                         // 0x004e5c60

private:
    // 0x004e5b90: a puff where he stands, in the first free slot.
    void StartPuff();
    // 0x004e5e10: draws the puffs playing.
    void DrawPuffs();

    struct Puff { float time; float position[2]; int playing; };   // 0x10 bytes

    int   m_sincePress = 9999;  // +0xa4c steps since the special key
    int   m_vanished = 0;       // +0xa50
    int   m_ready = 1;          // +0xa54
    int   m_unkA58 = 0;         // +0xa58
    float m_vanishTime = 0.0f;  // +0xa5c
    Puff  m_puffs[3] = {};      // +0xa64
};

// Tim (vtable 0x00687168, from 0x004ebab0): his last 100 steps are kept;
// holding the special key plays them backwards (glowing), letting go
// forgets them. Running accelerates no faster than walking.
class Tim : public MeatBoyCharactor
{
public:
    Tim(const std::string& libraryPath, int type);
    Tim(const Tim& source, int cloneIndex);
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004ec190
    void Render() override;                            // 0x004ebe00
    void DrawAsGhost(const MeatBoyCharactor& owner) override;   // in 0x004ebe60
    void Reset() override;                             // 0x004ebf80
    void OnSpecialKey(const KeyState* key) override;   // 0x004ec0d0
    void RecordFrame() override;                       // 0x004ebdd0
    void PlayFrame() override;                         // 0x004ebdb0

private:
    // 0x004ebcd0: keeps this step.
    void Remember();
    // 0x004ec010: goes back one step.
    void Rewind();
    // Forgets the steps and stops (the special key let go, a reset).
    void Stop();
    FlashLibraryInstance* GlowClip() const { return m_extraClips.empty() ? nullptr : m_extraClips[0]; }

    struct Step                 // 0x10 bytes, 100 of them at +0xa4c
    {
        float    position[2];
        int      anim;
        uint32_t variant;       // bit 31: facing left
    };
    enum { NUM_STEPS = 100 };

    Step     m_steps[NUM_STEPS] = {};
    int8_t   m_next = 0;        // +0x108c the slot the next step goes in
    int8_t   m_unk108d = 0;
    int8_t   m_count = 0;       // +0x108e steps kept
    int8_t   m_back = 0;        // +0x108f the slot rewinding reads
    uint32_t m_rewinding = 0;   // +0x1090 bit 0
    float    m_gravity = 0.0f;  // +0x1094 the props' gravity
    float    m_glowTime = 0.0f; // +0x1098
};

// Alien Hominid (vtable 0x00685f44, from 0x004da150): the special key in
// the air shoots down, which lifts him by 75; the bullets fall at 500 and
// break on the first tile. Running accelerates no faster than walking.
class AlienHominid : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004da680
    void Render() override;                            // 0x004da400
    void DrawAsGhost(const MeatBoyCharactor& owner) override;   // in 0x004da460
    void Reset() override;                             // 0x004da5d0
    void OnSpecialKey(const KeyState* key) override;   // 0x004da5e0
    void Die() override;                               // 0x004da380
    void RecordFrame() override;                       // 0x004da3e0
    void PlayFrame() override;                         // 0x004da3a0

private:
    // 0x004da2e0: a bullet where he is, in the first free slot.
    void Fire();
    // 0x004da550: draws the bullets.
    void DrawBullets();
    FlashLibraryInstance* ShootClip() const  { return m_extraClips.size() > 0 ? m_extraClips[0] : nullptr; }
    FlashLibraryInstance* BulletClip() const { return m_extraClips.size() > 1 ? m_extraClips[1] : nullptr; }
    FlashLibraryInstance* BreakClip() const  { return m_extraClips.size() > 2 ? m_extraClips[2] : nullptr; }

    enum { BULLET_FLYING = 0, BULLET_BREAKING = 1, BULLET_FREE = 2 };
    struct Bullet { int state; float position[2]; float time; };   // 0x10 bytes

    int    m_shooting = 0;      // +0xa54
    float  m_shootTime = 0.0f;  // +0xa58
    Bullet m_bullets[10] = {    // +0xa5c (0x004da090 makes them free)
        { BULLET_FREE }, { BULLET_FREE }, { BULLET_FREE }, { BULLET_FREE }, { BULLET_FREE },
        { BULLET_FREE }, { BULLET_FREE }, { BULLET_FREE }, { BULLET_FREE }, { BULLET_FREE } };
};

// Dr. Fetus (vtable 0x006866d4, from 0x004dc210): nothing kills him, and
// he walks as fast as he runs. The special key fires a missile ahead of
// him (ten at most). A missile flies straight, or homes in on the player
// when it is a replay ghost's, and explodes on the first tile it reaches.
class DrFetus : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                // 0x004dcbd0
    void Render() override;                // 0x004dc5d0
    void DrawAsGhost(const MeatBoyCharactor& owner) override;   // in 0x004dc630
    void Reset() override;                 // 0x004dc7f0
    void OnSpecialKey(const KeyState* key) override;   // 0x004dcb90
    bool CanDie() override { return false; }   // 0x004dc430
    void RecordFrame() override;           // 0x004dc5b0
    void PlayFrame() override;             // 0x004dc560

    // For the final boss, who is played by the first ghost:
    // 0x004dc4a0: where that is.
    const float* RunnerPosition() const { return Clone(0)->m_position; }
    // 0x004dc4b0: one of its missiles (radius 10) touches `box`.
    bool MissileHits(const Bounds2D& box) const;

private:
    // 0x004dc3a0: a missile at his position in the first free slot, moving
    // at 500 the way he faces.
    void Fire();
    // 0x004dcc20: steers and moves the missiles.
    void UpdateMissiles();
    // 0x004dc750: draws the missiles and explosions.
    void DrawMissiles();
    FlashLibraryInstance* ShootClip() const     { return m_extraClips.size() > 0 ? m_extraClips[0] : nullptr; }
    FlashLibraryInstance* MissileClip() const   { return m_extraClips.size() > 1 ? m_extraClips[1] : nullptr; }
    FlashLibraryInstance* ExplosionClip() const { return m_extraClips.size() > 2 ? m_extraClips[2] : nullptr; }

    enum { MISSILE_FLYING = 0, MISSILE_EXPLODING = 1, MISSILE_FREE = 2 };
    // 0xe0 bytes each (0x004dc0f0); the scene object is at +0x08.
    struct Missile
    {
        int   state = MISSILE_FREE;   // +0x00
        float time = 0.0f;            // +0x04 clip time
        SceneObject2D body;           // +0x08 (position +0x8c, velocity +0xa4)
        float angle = 0.0f;           // +0xc4 radians
    };

    int     m_shooting = 0;       // +0xa54 (nothing sets it on PC)
    float   m_shootTime = 0.0f;   // +0xa58
    int     m_fired = 0;          // +0xa5c the keyframe bit
    Missile m_missiles[10];       // +0xa60
};

// SprintMeatBoy (vtable 0x0068616c, from 0x004db9a0): Meat Boy who
// always runs the way he faces.
class SprintMeatBoy : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;
    void Update() override;   // 0x004dc090
};

// Spelunky (console only, from the Xbox 360 class at 0x821d7018): his
// second jump in the air is a launch: level, pushed at 20000 the way he
// is moving, until he lands or holds a wall; a third is a drop of 1000.
// A puff marks each.
class Spelunky : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;
    void Render() override;
    void DrawAsGhost(const MeatBoyCharactor& owner) override;
    void Reset() override;
    void Jump() override;
    bool CanJump() const override;
    void GrabWall(int side) override;
    void Land() override;
    void Die() override;
    void RecordFrame() override;
    void PlayFrame() override;

private:
    void StartPuff();
    void DrawPuffs();
    FlashLibraryInstance* FlyClip() const       { return m_extraClips.size() > 0 ? m_extraClips[0] : nullptr; }
    FlashLibraryInstance* ExplosionClip() const { return m_extraClips.size() > 1 ? m_extraClips[1] : nullptr; }

    struct Puff { float time; float position[2]; int playing; };   // 0x10 bytes
    int   m_jumps = 0;          // 360 +0x9b0
    Puff  m_puffs[3] = {};      // 360 +0x9bc
    int   m_flying = 0;         // 360 +0x9ec
    float m_flyTime = 0.0f;     // 360 +0x9f0
    float m_launch = 0.0f;      // 360 +0x9f4
};

// Mr. Minecraft (vtable 0x00686de4, from 0x004e6100): the special key
// adds or takes away the block next to him (above or below with up or
// down held, else ahead of him when walking or on the ground). The level
// gets its blocks back when he starts over.
class MrMinecraft : public MeatBoyCharactor
{
public:
    using MeatBoyCharactor::MeatBoyCharactor;
    MeatBoyCharactor* MakeClone(int cloneIndex) const override;

    void Update() override;                            // 0x004e6c40
    void Render() override;                            // 0x004e6900
    void Reset() override;                             // 0x004e6a40
    void LevelGoes() override;
    void OnSpecialKey(const KeyState* key) override;   // 0x004e6c20

private:
    // 0x004e6800: an empty cell gets a block (tile 1 to 10 at random), a
    // block goes.
    void Hack(const float* point);
    // 0x004e6a50: puts every changed tile back.
    void Restore();
    FlashLibraryInstance* HackClip() const { return m_extraClips.empty() ? nullptr : m_extraClips[0]; }

    std::vector<std::pair<LevelTile*, LevelTile>> m_changed;   // +0xa60.. (tile, as it was)
    int   m_hackPending = 0;    // +0xa7c
    int   m_hacking = 0;        // +0xa80
    float m_hackTime = 0.0f;    // +0xa84
};

} // namespace SMB_1
