// SMBAnimal (SuperMeatBoy\Src\SMBAnimal.cpp): the level's animals. Both
// the harmless critters (the forest's squirrels and birds, the flies) and
// the enemies that kill Meat Boy (the hospital's crawlers and bouncers,
// Rapture's chargers and Oobs) are "animals": a level file lists them after
// its camera points, and the palette's "animals" block names the clip
// library they are drawn from (/Animals/<package>).
//
// An animal is a SceneObject2D (0x1e8 bytes, vtable 0x00685c5c). The
// palette keeps one SMBAnimals (0x2bf8 bytes, palette +0x2e48) with the
// clips of every type and state and the level's animals.
#pragma once

#include "engine/Bounds.h"
#include "engine/SceneObject2D.h"

#include <stdint.h>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class SMBAnimals;

// The types (the names at PTR_s_groundcritter1_006f7dc8 start the clip
// names).
enum AnimalType
{
    ANIMAL_GROUNDCRITTER1 = 0,   // 0..3: walk about, run from Meat Boy
    ANIMAL_AIRCRITTER1 = 4,      // 4..7: sit, then fly away from him
    ANIMAL_GROUNDENEMY1 = 8,     // 8..11: crawl round the tiles they hold on to
    ANIMAL_AIRENEMY1 = 12,       // 12..15: fly straight, bouncing off the tiles
    ANIMAL_BOSSCRITTER1 = 16,    // the forest's critters that throw themselves at the first boss
    ANIMAL_CHARGER = 17,
    ANIMAL_BOO = 18,             // the Oob
    ANIMAL_HELLBOSSBOY = 19,
    NUM_ANIMAL_TYPES = 20
};

// The clip states (the names at PTR_DAT_006f7e18 end the clip names).
enum AnimalAnim
{
    ANIMAL_ANIM_IDLE = 0,
    ANIMAL_ANIM_RUN,
    ANIMAL_ANIM_JUMP,
    ANIMAL_ANIM_FLY,
    ANIMAL_ANIM_FALL,
    ANIMAL_ANIM_DEATH,
    ANIMAL_ANIM_ALERT,
    ANIMAL_ANIM_MOVE,
    ANIMAL_ANIM_MOVE2,
    ANIMAL_ANIM_ATTACK,
    NUM_ANIMAL_ANIMS
};

// What an animal is doing (+0x1c8).
enum AnimalState
{
    ANIMAL_STATE_ALERT = 0,   // Meat Boy came near: away from him (or at him)
    ANIMAL_STATE_WALK = 1,    // to a way point
    ANIMAL_STATE_WAIT = 2,    // for +0x100 seconds
    ANIMAL_STATE_DEAD = 3,    // no longer updated
    ANIMAL_STATE_CHASE = 5,
};

// One animal as the level file lists it (0x1c bytes on the stack of
// 0x0047bbd0).
struct AnimalRecord
{
    uint32_t type = 0;
    float position[2] = {};
    float gravity[2] = { 0.0f, -550.0f };   // from level version 6
    float velocity[2] = {};                 // from level version 6
};

class SMBAnimal : public SceneObject2D
{
public:
    explicit SMBAnimal(SMBAnimals* owner);   // 0x004d4c40

    void Reset();    // 0x004d68b0: back to where the level put it
    void Update();   // 0x004d8a20
    void Draw();     // 0x004d6640
    // 0x004d8950: a new clip state, one of its clips picked at random.
    void SetAnim(int anim);
    // 0x004d8800: a new state; a walk picks a way point first.
    void SetState(int state);

    // Where the level puts it, and its pull and speed there (the editor).
    const float* Spawn() const { return m_spawn; }
    float* SpawnGravity() { return m_spawnGravity; }
    float* SpawnVelocity() { return m_spawnVelocity; }

    int  Type() const { return m_type; }
    int  Anim() const { return m_anim; }
    int  State() const { return m_state; }          // 0x004d59f0
    const Bounds2D& Box() const { return m_box; }   // +0x44
    // 0x004d89e0: way point `index`.
    void SetWaypoint(int index, const float* point)
    {
        m_waypoints[index][0] = point[0];
        m_waypoints[index][1] = point[1];
    }

private:
    void UpdateGroundCritter(float dt);   // 0x004d6e00
    void UpdateAirCritter(float dt);      // 0x004d6a70
    void UpdateCrawler(float dt);         // 0x004d73a0
    void UpdateAirEnemy(float dt);        // 0x004d6da0
    void UpdateCharger(float dt);         // 0x004d7fd0
    void UpdateBoo(float dt);             // 0x004d7b70
    void UpdateBossCritter(float dt);     // 0x004d7dd0
    void UpdateHellBossBoy(float dt);     // 0x004d8720
    void RandomizeSpeed();                // 0x004d5af0
    void RandomizeAlertDistance();        // 0x004d5bb0
    bool HitByHazard();                   // the box at the animal, then 0x0048e550
    void FacePlayer();                    // the end of the critters' and charger's updates

    friend class SMBAnimals;

    Bounds2D m_box;                    // +0x44 a 9 x 9 box (0x00517c80), the tiles' and hazards'
    int      m_visible = 1;            // +0x48 inside the camera's view (0x0051a270)
    float    m_rotation = 0.0f;        // +0xbc the crawlers turn with the surface
    float    m_spawn[2] = {};          // +0xd8
    float    m_spawnGravity[2] = {};   // +0xe0
    float    m_spawnVelocity[2] = {};  // +0xe8
    float    m_runSpeed = 100.0f;      // +0xf0
    float    m_maxSpeed = 200.0f;      // +0xf4
    float    m_alertDistanceSq = 10000.0f;   // +0xf8
    float    m_stateTime = 0.0f;       // +0xfc
    float    m_stateLength = 0.0f;     // +0x100
    float    m_waypoints[5][2] = {};   // +0x104 (a boss critter uses the first two)
    float    m_gravity[2] = { 0.0f, -500.0f };   // +0x12c the crawlers' pull
    Bounds2D m_hitCircle;              // +0x13c radius 10: what kills Meat Boy
    TileContacts m_contacts;           // +0x150
    TileContacts m_prevContacts;       // +0x18c
    int      m_state = ANIMAL_STATE_WALK;   // +0x1c8
    int      m_type = 0;               // +0x1cc
    int      m_anim = 0;               // +0x1d0
    int      m_clip = 0;               // +0x1d4 which of the state's clips
    float    m_animTime = 0.0f;        // +0x1d8
    int      m_waypoint = 0;           // +0x1dc
    int      m_animPlaying = 0;        // +0x1e0
    SMBAnimals* m_owner = nullptr;     // +0x1e4
};

class SMBAnimals
{
public:
    SMBAnimals() {}   // 0x004d4f50
    ~SMBAnimals();    // 0x004d5110

    // 0x004d5cc0: the library (once) and, for every type and state, the
    // clip "<type><state>" and its alternatives "<type><state>alt1" ...
    void LoadClips(const char* path);
    void Add(const AnimalRecord& record);   // 0x004d56a0
    void Clear();                           // 0x004d6400
    void ResetAll();                        // 0x004d69b0
    void UpdateAll();                       // 0x004d8b00
    void DrawAll();                         // 0x004d6700
    // 0x004d5470: whether an enemy touches `box` (the player's hazard
    // box). An Oob that does attacks, a charger that does goes off.
    bool HitsPlayer(const Bounds2D& box);

    size_t Count() const { return m_animals.size(); }             // 0x004d5b90
    SMBAnimal* At(int index) const { return m_animals[index]; }   // 0x004d59b0

    // The editor's part.
    void Remove(SMBAnimal* animal);              // 0x004d63d0
    SMBAnimal* Nearest(const float* point);      // 0x004d5a10
    bool HasType(int type) const;                // 0x004d62d0: the palette has clips of it
    void DrawType(int type, const float* at);    // 0x004d5950: its first idle clip

private:
    friend class SMBAnimal;

    // One state's clips (0x38 bytes): a ResizeableArray and the one picked
    // last (+0x34).
    struct ClipSet
    {
        std::vector<FlashLibraryInstance*> clips;
        int current = 0;
    };
    // 0x004d8c90: clip `index` of `set` (-1: the one picked last).
    FlashLibraryInstance* Clip(ClipSet& set, int index);

    std::vector<SMBAnimal*> m_animals;                 // +0x18
    ClipSet m_clips[NUM_ANIMAL_TYPES][NUM_ANIMAL_ANIMS];   // +0x34
    FlashLibrary* m_library = nullptr;                 // +0x2bf4
};

// The current palette's animals (palette +0x2e48), or NULL.
SMBAnimals* Animals_Current();

} // namespace SMB_1
