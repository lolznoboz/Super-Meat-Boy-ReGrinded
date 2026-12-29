// The playable characters (SuperMeatBoy\Src\MeatBoyCharactor.cpp,
// SMBCharacters.cpp and one file per character).
//
// SMB_1::MeatBoyCharactor (0xa48 bytes) is a SceneObject2D. Every
// character type is a subclass that passes its own animation library to
// the base constructor. Rebuilt: loading (the library and its clips, the
// CharProps/<name>.props tuning file, the 40 clones made when a character
// is initialised), the keys, running, jumping, wall sliding and wall
// jumping against full tiles, and drawing. The hazards, death, the
// special tiles, slopes, blood and the replay recorder are TODO.
#pragma once

#include "engine/Bounds.h"
#include "engine/LevelBase.h"
#include "engine/SceneObject2D.h"
#include "engine/Keyboard.h"

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class ReplayRecorder;
struct ReplayFrame;
class MeatChunks;

// Character types (the switch in 0x004ea1b0). Types with no case of
// their own are DefaultMeatBoy.
enum CharacterType
{
    CHAR_MEATBOY         = 0,    // DefaultMeatBoy     meatboyanim
    CHAR_MEATBOY_8BIT    = 1,    // MeatBoy8Bit        retromeatboyfinal
    CHAR_MEATBOY_4COLOR  = 2,    // MeatBoy4Color      gameboy
    CHAR_MEATBOY_4BIT    = 3,    // MeatBoy4Bit        4bitmeatboyfinal
    CHAR_DRFETUS         = 4,    // DrFetus            drfetus
    CHAR_BROWNIE         = 5,    // Brownie            brownie
    CHAR_BANDAGEGIRL     = 6,    // BandageGirl        bandagegirl
    CHAR_MEATNINJA       = 7,    // MeatNinja          meatninja
    // The console characters, left out of the PC build: their art,
    // props and menu text are still in the PC data. Their code is taken
    // from the Xbox 360 build (where they have other numbers: 0x17, 0xc,
    // 0xe and 0x13); these PC slots are the ones the PC build leaves
    // empty.
    CHAR_GISH            = 8,    // (Gish, 360 0x17)   gish
    CHAR_SPELUNKY        = 9,    // (Spelunky, 360 0xc) spelunky
    CHAR_NAIJA           = 10,   // Naija              naija
    CHAR_COMMANDERVIDEO  = 11,   // CommanderVideo     commander_video
    CHAR_RUNMAN          = 12,   // Runman             runman
    CHAR_GOOBALL         = 13,   // GooBall            wog
    CHAR_MRMINECRAFT     = 14,   // MrMinecraft        mrmine
    CHAR_PINKKNIGHT      = 15,   // (Pink Knight, 360 0xe) cc
    CHAR_FLYWRENCH       = 16,   // FlyWrench          flywrench
    CHAR_THENINJA        = 17,   // (The Ninja, 360 0x13) N
    CHAR_JILL            = 18,   // Jill               jill
    CHAR_VVVVVV          = 19,   // VVVVVV             vvvvvv
    CHAR_TOFUBOY         = 20,   // TofuBoy            tofuboy
    CHAR_MACHINARIUM     = 21,   // Machinarium        mech
    CHAR_THEKID          = 22,   // TheKid             kid
    CHAR_HEADCRAB        = 23,   // HeadCrab           headcrab
    CHAR_OGMO            = 24,   // Ogmo               ogmo
    CHAR_POTATOBOY       = 25,   // PotatoBoy          potatoboy
    CHAR_MEATBOY_ENDING  = 26,   // MeatboyEnding      meatboyend
    CHAR_ALIENHOMINID    = 27,   // AlienHominid       ah
    CHAR_SPRINTMEATBOY   = 28,   // SprintMeatBoy      meatboyanim
    CHAR_TIM             = 29,   // Tim                Tim
    NUM_CHARACTER_SLOTS  = 31,
};

// The character's flags (+0x7b4).
enum CharacterFlag : uint32_t
{
    CHARF_FACING_LEFT  = 0x1,        // the sprite is drawn unflipped (its art faces left)
    CHARF_AIRBORNE     = 0x2,
    CHARF_ON_WALL      = 0x4,
    CHARF_RIGHT        = 0x8,        // the right key this poll
    CHARF_LEFT         = 0x10,       // the left key this poll
    CHARF_JUMP_HELD    = 0x20,
    CHARF_RUN          = 0x40,       // the special (run) key this poll
    CHARF_JUMP_FRESH   = 0x80,       // the jump key has not been held since the last jump
    CHARF_DEAD         = 0x100,
    CHARF_ON_SLOPE     = 0x200,
    CHARF_SLOPE_WALL   = 0x800,
    CHARF_CONVEYOR     = 0x1000,
    CHARF_JUMPING      = 0x2000,     // rising from a jump: the height is tracked
    CHARF_NO_BLOOD     = 0x4000,
    CHARF_CLIP_CHANGED = 0x8000000,
    CHARF_SECOND_PLAYER = 0x10000000,
    CHARF_PLAY_X_ONLY  = 0x20000000,   // a replay gives only x: he falls by himself
    CHARF_FROZEN       = 0x40000000,
    CHARF_RESPAWN      = 0x80000000,  // the death clip has ended: Reset on the next step
};

// The animation states (+0x7b0); each plays the clip of the same index.
enum CharacterAnim
{
    ANIM_IDLE = 0, ANIM_WALK = 3, ANIM_RUN = 4, ANIM_RUNFAST = 5, ANIM_JUMP = 6,
    ANIM_FALLSTART = 7, ANIM_FALL = 8, ANIM_WALLSLIDE = 9, ANIM_TURN = 10,
    ANIM_UPTURN = 11, ANIM_DOWNTURN = 12, ANIM_RUNTURN = 13, ANIM_DEATH = 14,
    ANIM_LAND = 15, ANIM_APPEAR = 16, ANIM_SHOCK = 17, ANIM_JUMPSTOP = 18,
    ANIM_FALLSTOP = 19, ANIM_SLANTUP = 20, ANIM_SLANTDOWN = 21,
    ANIM_LEVELEND = 22,   // "shock" again: Dr. Fetus has taken Bandage Girl
};

// The movement tuning read from CharProps/<name>.props (+0x84c..+0x9d8).
struct CharacterProps
{
    // +0x84c (0x213): [0] run acceleration, [1] walk acceleration, [2] jump
    // speed, [3] / [4] wall jump speed up / away, [5] wall friction, [6]
    // drag, [7] gravity, [8] sprite scale, [9] half size of the box that
    // hits tiles, [10] of the box that hits hazards.
    float values[11];
    float vec2[24][2];       // +0x878 (0x21e) 16, 22 or 24 used by file version
    float vec4[9][4];        // +0x938 (0x24e) 8 or 9 used, xyz read
    // +0x9c8 (0x272): [0] ?, [1] / [2] the dust interval running /
    // walking, [3] uphill speed factor, [4] turning acceleration factor.
    float extra[5];
};

// The clips a character plays (0x568 bytes at +0xd8). Each state has its
// clip and any "<name>_alt<n>" variants.
struct CharacterClips
{
    enum { NUM_STATES = 0x18, NUM_EFFECTS = 9 };
    FlashLibrary* library = nullptr;                            // +0x000
    std::vector<FlashLibraryInstance*> states[NUM_STATES];      // +0x004 0x38 each
    FlashLibraryInstance* effects[NUM_EFFECTS] = {};            // +0x544
};

// The effects a character leaves behind (the index of its clip in
// CharacterClips::effects and of its offset in CharacterProps::vec4).
enum CharacterEffect
{
    EFFECT_LAND = 0,        // "land splat"
    EFFECT_JUMP = 1,        // "Jumping blood1"
    EFFECT_WALL_LAND = 2,   // "wall land"
    EFFECT_WALL_JUMP = 3,   // "wall blood poof"
    EFFECT_WALK_DUST = 5,   // "blood gush 3"
    EFFECT_RUN_DUST = 6,    // "bloodgush1"
};

// One effect playing (0x28 bytes, 40 of them at +0xdc).
struct CharacterEffectSlot
{
    int                   type = 0;            // +0x00
    FlashLibraryInstance* clip = nullptr;      // +0x04 NULL: a free slot
    float                 time = 0.0f;         // +0x08
    float                 position[3] = {};    // +0x0c
    float                 unused = 0.0f;       // +0x18
    float                 scale[2] = {};       // +0x1c
    float                 rotation = 0.0f;     // +0x24
};

class MeatBoyCharactor : public SceneObject2D
{
public:
    // 0x004dee80: logs "Loading Character: %s" ... "Finished Loading
    // Character: %s".
    MeatBoyCharactor(const std::string& libraryPath, int type);
    // Clone constructor (0x004e0c20 through each type's clone ctor): logs
    // "Cloning Charactor" ... "Finished Charactor".
    MeatBoyCharactor(const MeatBoyCharactor& source, int cloneIndex);
    virtual ~MeatBoyCharactor();

    // vtable +0x28, 0x004e15d0: logs "Initialize Character" and runs
    // CreateClones.
    void Initialize();
    // vtable +0x2c, 0x004e0e30: makes the 40 clones (0x004e9460).
    virtual void CreateClones();
    // 0x004e9460: a clone of this character's own class (each class has
    // its clone constructor, e.g. 0x004db3c0).
    virtual MeatBoyCharactor* MakeClone(int cloneIndex) const;

    // vtable +0x1c, 0x004e3000 after 0x004e1830 (each type's update, e.g.
    // DefaultMeatBoy 0x004dc040, plays a ghost back first): one step of
    // movement, recorded for the replay.
    virtual void Update();
    // 0x004e3000: the step after the playback.
    void UpdateMovement();
    // vtable +0x14: adds the class's own state to this step's keyframe
    // (bit 30 of its bits; empty in the base class, 0x004e1bd0).
    virtual void RecordFrame() {}
    // vtable +0x18: a ghost reads it back from a new keyframe (0x004e1bc0).
    virtual void PlayFrame() {}
    // vtable +0x20, 0x004e2260 (DefaultMeatBoy 0x004dbfb0 adds its meat
    // chunks, 0x004d90a0): the replay's ghosts (vtable +0x24, 0x004e22f0), then the
    // character (0x004e1db0) unless the replay is playing.
    virtual void Render();
    // vtable +0x34, 0x004e0ec0: plays the appear clip.
    virtual void Appear();
    // vtable +0x30, 0x004e2420: back to the level start, standing still.
    virtual void Reset();
    // Not in the original: the level's tiles are about to be deleted.
    virtual void LevelGoes();
    // vtable +0x38 .. +0x44 (0x004e2d50, 0x004e1720, 0x004e1770,
    // 0x004e2b80): the key callbacks.
    virtual void OnSpecialKey(const KeyState* key);
    virtual void OnJumpKey(const KeyState* key);
    virtual void OnLeftKey(const KeyState* key);
    virtual void OnRightKey(const KeyState* key);
    // vtable +0x48, 0x004e16a0 / +0x4c, 0x004e47c0
    virtual void Jump();
    virtual void WallJump();
    // vtable +0x50, 0x004e0ab0 / +0x54, 0x004e0ad0
    virtual bool CanJump() const;
    virtual bool CanWallJump() const;
    // vtable +0x58, 0x004e0e90: the acceleration of this step, running or
    // walking.
    virtual void ChooseAcceleration();
    // vtable +0x5c, 0x004e2c40: the dust timer while running and the
    // facing from the keys.
    virtual void UpdateRunning();
    // vtable +0x60, 0x004e46f0: holds on to the wall on `side` (4 / 8).
    virtual void GrabWall(int side);
    // vtable +0x64, 0x004e0f60: touches down.
    virtual void Land();
    // vtable +0x6c, 0x004e0e60: counts the death in the save (0x00477ec0)
    // when the level is played normally.
    virtual void Die();
    // vtable +0x70, 0x004e0aa0
    virtual bool CanDie() { return true; }

    // 0x004e28e0: binds the keys (and the pad) to this character.
    void BindKeys();
    // 0x004e2e00: the replay: every attempt recorded comes back as a
    // ghost (a clone) appearing at the start; the rest stay dead.
    void StartGhosts();
    // 0x004e1be0: lets go of the keys.
    void UnbindKeys();
    // 0x004e17c0: Bandage Girl is taken: the shocked clip (state 0x16).
    void ShowLevelEnd();
    // 0x004e2bd0: changes the animation state; a new state picks one of
    // its clip's variants at random.
    void SetAnim(int state);

    // 0x004e5300 (+0x81c): where the camera looks: at the one played, or
    // in a replay at the winning attempt's ghost.
    const float* CameraTarget() const;

    int  Type() const       { return m_type; }
    bool IsClone() const    { return m_isClone != 0; }
    // The replay ghost of attempt `i` (+0x7c0).
    MeatBoyCharactor* Clone(int i) const { return m_clones[i]; }
    // 0x004e0f50: the "splat" clip the blood on the tiles uses.
    FlashLibraryInstance* SplatClip() const { return m_clips->effects[7]; }
    int  Anim() const       { return m_anim; }
    int  Deaths() const     { return m_deaths; }
    // 0x004e2870 (part): this level's deaths and time alive back to 0. TODO:
    // the statistic (0x00505030 / 0x00456f50) and 0x004a0740.
    // +0x44: the box that hazards touch.
    const Bounds2D& HazardBox() const { return m_hazardBox; }
    // 0x0049b540
    void SetPosition(const float position[2])
    {
        m_dirty = 1;
        m_position[0] = position[0];
        m_position[1] = position[1];
    }
    // The boss Brownie plays a recorder of his own.
    void SetRecorder(ReplayRecorder* recorder) { m_recorder = recorder; }
    // 0x004e5340: his replay only moves him sideways (Dr. Fetus at the end of
    // the chase).
    void SetPlayXOnly(int on) { m_flags = on ? m_flags | CHARF_PLAY_X_ONLY : m_flags & ~(uint32_t)CHARF_PLAY_X_ONLY; }
    void ResetDeaths()      { m_deaths = 0; m_timeAlive = 0.0f; }
    uint32_t m_flags = 0x50081;   // +0x7b4 bit 28: second player's slot

    enum { NUM_CLONES = 40 };

protected:
    // 0x004e1030: loads (or reuses) the library and finds the clips.
    void LoadClips(const std::string& libraryPath, bool registerLibrary);
    // The boxes and the sprite scale from the props (end of 0x004dee80).
    void SetUpBoxes();
    // The props file part of 0x004dee80.
    void LoadProps(const std::string& libraryPath);

    // The movement part of the step; false to leave the step early.
    bool Move();
    // The airborne part of the step after the collision (falling, walls).
    void UpdateAirborne();
    // 0x004e1830: a ghost (a clone) follows its attempt's keyframes.
    void PlayBack();
    // vtable +0x24, 0x004e22f0: draws the ghosts of the replay.
    void RenderGhosts();
    // 0x004e1db0: draws the character with the clip of its state, or with
    // `clip` (then no state change follows it); its effects unless
    // `noEffects`.
    void Draw(FlashLibraryInstance* clip = nullptr, bool noEffects = false);
    // How a ghost is drawn in 0x004e22f0's loop. The classes with their
    // own clip states override the loop (vtable +0x24) only to draw that
    // clip; here it is their override instead.
    virtual void DrawAsGhost(const MeatBoyCharactor& owner) { (void)owner; Draw(); }
    // 0x004e07b0: starts effect `type` at the character, its offset's x
    // and y times `dir`, its size times `scale`; in the replay too.
    void StartEffect(int type, const float* dir, const float* scale);
    // 0x004e2390: draws the effects playing; each ends with its clip.
    void DrawEffects();
    // The end of 0x004e1db0: a one-shot clip has ended.
    void NextAnim(FlashLibraryInstance* clip);
    // The clip being played (0x004d8c90 on the state's variants).
    FlashLibraryInstance* CurrentClip() const;

    CharacterClips*   m_clips = nullptr;          // +0x0d8
    enum { MAX_EFFECTS = 40 };
    CharacterEffectSlot m_effects[MAX_EFFECTS];   // +0x0dc
    float             m_hitHalfSize[2] = {};      // the box at +0x44 (values[9])
    Bounds2D          m_hazardBox;                // +0x71c (values[10])
    int               m_deaths = 0;               // +0x7c4 this level's deaths
    int               m_anim = ANIM_IDLE;         // +0x7b0
    float             m_timeAlive = 0.0f;         // +0x7c8
    float             m_jumpHeight = 0.0f;        // +0x7cc highest point above m_jumpStartY
    float             m_jumpStartY = 0.0f;        // +0x7d0
    float             m_away = -1.0f;             // +0x7d4 +1 facing left, -1 facing right
    float             m_accel = 0.0f;             // +0x7d8
    float             m_dustTimer = 0.0f;         // +0x7dc
    TileContacts      m_contacts;                 // +0x7e0
    // +0x824 x, y, 0, 0: the camera's target, the audio listener (when
    // this is the player) and where the character's clip sounds play.
    float             m_cameraTarget[4] = {};
    int               m_clipVariant = 0;          // +0x9ec
    float             m_clipTime = 0.0f;          // +0x9f0
    std::vector<FlashLibraryInstance*> m_extraClips;  // +0xa48.. per class (see kExtraClips)
    MeatBoyCharactor* m_clones[NUM_CLONES] = {};  // +0x7c0 (0xa0-byte array)
    CharacterProps    m_props = {};               // +0x84c
    std::string       m_propsPath;                // +0x9f8
    ReplayRecorder*   m_recorder = nullptr;       // +0x9dc DAT_0070a230, shared with the clones
    int               m_isClone = 0;              // +0x9e0
    MeatChunks*       m_chunks = nullptr;         // +0xa48 DefaultMeatBoy only (clones share it, unused)
    int               m_type = 0;                 // +0x9f4
    int               m_cloneIndex = 0;           // +0xa44 also the attempt a ghost plays
    ReplayFrame*      m_recordFrame = nullptr;    // +0x7b8 the keyframe this step fills (the last one played by a ghost)
    int               m_playTime = 0;             // +0x9e4 a ghost's step in its keyframe
    int               m_playIndex = 0;            // +0x9e8 a ghost's keyframe
};

// 0x004ea1b0: creates a character of `type`, initialises it and logs
// "Finished Loading Meat Boy Charactor in %i milliseconds". Unless
// `notListed`, adds it to the character list (DAT_0070b298 +0x18).
MeatBoyCharactor* CreateCharacter(int type, int secondPlayer, int notListed);

// 0x004e9b00: (re)creates the character in slot `type` for player
// `secondPlayer` and stores it in that player's slot table.
MeatBoyCharactor* LoadCharacterSlot(int type, int secondPlayer, int notListed);

// 0x004e9cd0: takes `c` off the character list.
void RemoveCharacter(MeatBoyCharactor* c);
// 0x004e9fc0: draws the characters on the list.
void RenderCharacters();

// 0x004e9460: a clone of `source` of the same type.
MeatBoyCharactor* CloneCharacter(const MeatBoyCharactor& source, int cloneIndex);

} // namespace SMB_1
