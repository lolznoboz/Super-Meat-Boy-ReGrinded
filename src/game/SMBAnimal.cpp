// SMBAnimal (SuperMeatBoy\Src\SMBAnimal.cpp)
#include "SMBAnimal.h"

#include "MeatBoyCharactor.h"
#include "SMBBoss.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/LevelBase.h"

#include <math.h>
#include <stdio.h>

namespace SMB_1 {

// PTR_s_groundcritter1_006f7dc8
static const char* const kAnimalTypeNames[NUM_ANIMAL_TYPES] = {
    "groundcritter1", "groundcritter2", "groundcritter3", "groundcritter4",
    "aircritter1", "aircritter2", "aircritter3", "aircritter4",
    "groundenemy1", "groundenemy2", "groundenemy3", "groundenemy4",
    "airenemy1", "airenemy2", "airenemy3", "airenemy4",
    "bosscritter1", "charger", "boo", "hellbossboy",
};

// PTR_DAT_006f7e18
static const char* const kAnimalAnimNames[NUM_ANIMAL_ANIMS] = {
    "idle", "run", "jump", "fly", "fall", "death", "alert", "move", "move2", "attack",
};

static const float kPi = 3.1415927f;        // 0x40490fdb
static const float kHalfPi = 1.5707964f;    // 0x3fc90fdb
static const float kCrawlerPull = 550.0f;   // DAT_0070b058 ... DAT_0070b074

static float StepSeconds()
{
    return g_engine ? (float)g_engine->TimeStep() : 0.0f;   // 0x004f9950
}

static bool IsEnemy(int type)
{
    return (type >= ANIMAL_GROUNDENEMY1 && type < ANIMAL_BOSSCRITTER1) ||
           type == ANIMAL_CHARGER || type == ANIMAL_BOO || type == ANIMAL_HELLBOSSBOY;
}

static uint32_t TileByte(const LevelTile* tile, int byte)
{
    return (*tile >> (byte * 8)) & 0xff;
}

// The tile's bits 22.. (the slope a critter runs down).
static uint32_t TileSlopeBits(const LevelTile* tile)
{
    return ((*tile >> 16) & 0xffff) >> 6;
}

// 0x004d55e0: a critter walking to a way point turns down a slope one time
// in 501; fleeing, never.
static bool KeepsDirection(int state)
{
    if (state == ANIMAL_STATE_ALERT)
        return true;
    if (state == ANIMAL_STATE_WALK)
        return RandomInt(0, 500) == 150;   // 0x00452f00
    return false;
}

// 0x004d5620: a wall a critter can jump: one of the two cells two and
// three above it is empty.
static bool CanJumpWall(const LevelTile* tile)
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (!tile || !level)
        return false;
    int column = 0, row = 0;
    level->CellOf(tile, &column, &row);   // 0x0050c4e0
    const LevelTile* two = level->TileAtCell(column, row + 2, 0);   // 0x0050c370
    const LevelTile* three = level->TileAtCell(column, row + 3, 0);
    return (three && TileByte(three, 0) == 0) || (two && TileByte(two, 0) == 0);
}

// 0x004d8b50: a way point a critter can walk to: an empty cell over a
// filled one. (The original then tests the cells between, but always the
// way point's own column, so the walk itself is never refused.)
static bool CanWalkTo(const float* from, const float* to)
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (!level)
        return false;
    float centre[2];
    int column = 0, row = 0;
    level->TileAt(to, centre, &column, &row);   // 0x0050c560
    const LevelTile* cell = level->TileAtCell(column, row, 0);
    const LevelTile* below = level->TileAtCell(column, row - 1, 0);
    if (!cell || !below || TileByte(cell, 0) != 0 || TileByte(below, 0) == 0)
        return false;
    int fromColumn = 0, fromRow = 0;
    level->TileAt(from, centre, &fromColumn, &fromRow);
    int c = fromColumn;
    if (c < column) {
        do {
            if (TileByte(below, 0) == 0 && TileByte(cell, 0) == 0)
                return false;
            ++c;
        } while (c < column);
    } else if (column < c) {
        for (;;) {
            if (TileByte(below, 0) == 0 && TileByte(cell, 0) == 0)
                return false;
            if (--c <= column)
                return true;
        }
    }
    return true;
}

// 0x004d6080: whether a crawler holding on to side `side` (1 a ceiling,
// 2 a floor, 4 a wall on its left, 8 one on its right) may go on at
// `speed`: the tiles it touches across its way and the one round the
// corner ahead must not carry the flags 0xc in their third byte.
static bool CrawlerCanGo(float speed, const float* pos, int side, const TileContacts& c)
{
    TileLevel* level = g_game ? g_game->m_level : nullptr;
    if (!level)
        return true;
    auto blocked = [](const LevelTile* tile) { return tile && (TileByte(tile, 2) & 0xc) != 0; };
    float centre[2];
    int column = 0, row = 0;
    level->TileAt(pos, centre, &column, &row);
    if (speed == 0.0f)
        return true;
    switch (side) {
    case 2:
        if (blocked(c.wallTile) || blocked(c.wallTile2))
            return false;
        row -= 1;
        column += speed > 0.0f ? 1 : -1;
        break;
    case 1:
        if (blocked(c.wallTile) || blocked(c.wallTile2))
            return false;
        row += 1;
        column += speed > 0.0f ? -1 : 1;
        break;
    case 4:
        if (blocked(c.floorTile2) || blocked(c.floorTile))
            return false;
        column -= 1;
        row += speed > 0.0f ? -1 : 1;
        break;
    case 8:
        if (blocked(c.floorTile2) || blocked(c.floorTile))
            return false;
        column += 1;
        row += speed > 0.0f ? 1 : -1;
        break;
    default:
        return true;
    }
    const LevelTile* ahead = level->TileAtCell(column, row, 0);
    return !ahead || (TileByte(ahead, 2) & 0xc) == 0;
}

// ---------------------------------------------------------------------------
// SMBAnimal

// 0x004d4c40
SMBAnimal::SMBAnimal(SMBAnimals* owner)
    : m_owner(owner)
{
    m_halfSize[0] = m_halfSize[1] = 1.0f;   // drawn at its own size
    const float zero[2] = { 0.0f, 0.0f };
    const float half[2] = { 9.0f, 9.0f };
    m_box.SetBox(zero, 0.0f, half);   // 0x00517c80
    m_ownerHalfSize = m_box.half;
    m_hitCircle.SetCircle(zero, 10.0f);
    m_contacts.skipWallTiles = 1;
    m_prevContacts.skipWallTiles = 1;
    // The type is not known yet: a critter's distance.
    int d = RandomInt(100, 200);
    m_alertDistanceSq = (float)d * (float)d;
    RandomizeSpeed();
    SetAnim(ANIMAL_ANIM_IDLE);
}

// 0x004d5af0: a charger's pull towards Meat Boy and top speed, or a
// critter's run.
void SMBAnimal::RandomizeSpeed()
{
    if (m_type == ANIMAL_CHARGER) {
        m_runSpeed = -(float)RandomInt(20, 25);
        m_maxSpeed = (float)RandomInt(200, 250);
        return;
    }
    m_runSpeed = (float)RandomInt(150, 250);
    if (m_type == 6 || m_type == 7)
        m_runSpeed *= 0.25f;
}

// 0x004d5bb0
void SMBAnimal::RandomizeAlertDistance()
{
    if (m_type == ANIMAL_CHARGER) {
        m_alertDistanceSq = 62500.0f;
        return;
    }
    int d = RandomInt(100, 200);
    m_alertDistanceSq = (float)d * (float)d;
}

void SMBAnimal::SetAnim(int anim)
{
    if (m_anim == anim || !m_owner)
        return;
    SMBAnimals::ClipSet& set = m_owner->m_clips[m_type][anim];
    set.current = RandomInt(0, (int)set.clips.size() - 1);
    m_animTime = 0.0f;
    m_clip = set.current;
    m_anim = anim;
    m_animPlaying = 1;
}

void SMBAnimal::SetState(int state)
{
    if (m_state == state)
        return;
    m_state = state;
    m_stateTime = 0.0f;
    if (state == ANIMAL_STATE_WAIT) {
        m_stateLength = (float)RandomInt(3, 5);
        return;
    }
    if (state != ANIMAL_STATE_WALK) {
        m_stateLength = 0.0f;
        return;
    }
    // A way point up to 200 to either side, brought back a tile at a time
    // (five times at most) until it can be walked to.
    m_stateLength = (float)RandomInt(2, 5);
    int offset = RandomInt(-200, 200);
    float* point = m_waypoints[0];
    point[0] = m_position[0] + (float)offset;
    point[1] = m_position[1];
    int tries = 0;
    if (!CanWalkTo(m_position, point)) {
        do {
            if (tries > 4) {
                m_state = ANIMAL_STATE_WAIT;
                return;
            }
            point[0] += (float)offset >= 0.0f ? -kTileSize : kTileSize;
            ++tries;
        } while (!CanWalkTo(m_position, point));
        if (tries > 4)
            m_state = ANIMAL_STATE_WAIT;
    }
}

void SMBAnimal::Reset()
{
    if (m_type >= ANIMAL_GROUNDENEMY1 && m_type < ANIMAL_AIRENEMY1) {
        m_velocity[0] = m_velocity[1] = 0.0f;
    } else {
        m_velocity[0] = m_spawnVelocity[0];
        m_velocity[1] = m_spawnVelocity[1];
    }
    m_gravity[0] = m_spawnGravity[0];
    m_gravity[1] = m_spawnGravity[1];
    m_runSpeed = m_spawnVelocity[0];
    m_position[0] = m_prevPosition[0] = m_spawn[0];
    m_position[1] = m_prevPosition[1] = m_spawn[1];
    m_rotation = 0.0f;
    m_contacts = TileContacts();
    m_contacts.skipWallTiles = 0;
    m_prevContacts = m_contacts;
    SetState(ANIMAL_STATE_WALK);
    SetAnim(m_type == ANIMAL_GROUNDENEMY1 ? ANIMAL_ANIM_FALL : ANIMAL_ANIM_IDLE);
    m_waypoint = 0;
}

// The box at the animal, then the palette's hazards (0x0048e550 with no
// box: the mover's own).
bool SMBAnimal::HitByHazard()
{
    m_box.centre[0] = m_position[0];
    m_box.centre[1] = m_position[1];
    SMBPalette* palette = SMBPalette_Current();
    if (!palette || !palette->CheckHazards(this, m_box))
        return false;
    SetAnim(ANIMAL_ANIM_DEATH);
    if (m_state != ANIMAL_STATE_DEAD) {
        m_state = ANIMAL_STATE_DEAD;
        m_stateTime = 0.0f;
        m_stateLength = 0.0f;
    }
    return true;
}

// Standing still, a critter looks at Meat Boy.
void SMBAnimal::FacePlayer()
{
    if (m_anim != ANIMAL_ANIM_IDLE || !g_game->m_player)
        return;
    float x = g_game->m_player->m_position[0];
    float s = fabsf(m_halfSize[0]);
    m_halfSize[0] = (x <= m_position[0] && m_position[0] != x) ? -s : s;
}

static void PrepareHazardChecks()
{
    if (SMBPalette* palette = SMBPalette_Current()) {
        palette->AddChecks(PALCHECK_HAZARDS);   // 0x00489d10
        palette->ClearChecks(0x1b);             // 0x00489cf0
    }
}

static const float* PlayerPosition(const SceneObject2D* self)
{
    if (g_game && g_game->m_player)
        return g_game->m_player->m_position;   // 0x0046b3a0(0)
    return self->m_position;
}

void SMBAnimal::UpdateGroundCritter(float dt)
{
    PrepareHazardChecks();
    Integrate(dt);
    m_acceleration[1] -= 550.0f;
    const float* player = PlayerPosition(this);
    float dx = m_position[0] - player[0], dy = m_position[1] - player[1];
    float distanceSq = dx * dx + dy * dy;   // 0x004552a0
    int wasOn = m_contacts.ySide;
    g_game->m_level->Collide(this, &m_contacts);   // 0x0050e230
    float& vx = m_velocity[0];
    float& vy = m_velocity[1];
    if (distanceSq < m_alertDistanceSq) {
        if (vx == 0.0f) {
            RandomizeSpeed();
            RandomizeAlertDistance();
        }
        if (wasOn == 2)
            vx = player[0] <= m_position[0] ? m_runSpeed : -m_runSpeed;
        if (m_state != ANIMAL_STATE_ALERT) {
            m_state = ANIMAL_STATE_ALERT;
            m_stateTime = 0.0f;
            m_stateLength = 0.0f;
        }
    } else {
        if (wasOn != 0)
            vx = 0.0f;
        if (m_state == ANIMAL_STATE_ALERT) {
            m_state = ANIMAL_STATE_WAIT;
            m_stateTime = 0.0f;
            m_stateLength = (float)RandomInt(3, 5);
        }
        if (m_state == ANIMAL_STATE_WAIT && m_stateTime > m_stateLength)
            SetState(ANIMAL_STATE_WALK);
    }
    if (m_contacts.ySide == 2) {
        if (m_state == ANIMAL_STATE_ALERT) {
            // Down a slope the way it slopes.
            const LevelTile* tile = nullptr;
            if (m_contacts.floorTile && vx < 0.0f) {
                if (!KeepsDirection(m_state))
                    tile = m_contacts.floorTile;
            } else if (m_contacts.floorTile2 && vx > 0.0f && !KeepsDirection(m_state)) {
                tile = m_contacts.floorTile2;
            }
            if (tile) {
                uint32_t bits = TileSlopeBits(tile);
                if (bits & 4)
                    vx = -m_runSpeed;
                else if (bits & 8)
                    vx = m_runSpeed;
            }
        } else if (m_state == ANIMAL_STATE_WALK) {
            const float* point = m_waypoints[0];
            if (point[1] == m_position[1]) {
                vx = point[0] <= m_position[0] ? m_runSpeed * -0.5f : m_runSpeed * 0.5f;
                float px = m_position[0] - point[0], py = m_position[1] - point[1];
                if (px * px + py * py < 100.0f) {
                    if (m_state != ANIMAL_STATE_WAIT) {
                        m_state = ANIMAL_STATE_WAIT;
                        m_stateTime = 0.0f;
                        m_stateLength = (float)RandomInt(3, 5);
                    }
                    vx = 0.0f;
                    SetAnim(ANIMAL_ANIM_IDLE);
                }
            } else {
                m_state = ANIMAL_STATE_ALERT;
                m_stateTime = 0.0f;
                m_stateLength = 0.0f;
            }
        }
    }
    // A wall: jumped when the cells over it are free, else turned from.
    if (m_contacts.xSide != 0 && (m_contacts.wallTile || m_contacts.wallTile2)) {
        bool right = (m_contacts.xSide & 8) != 0;
        if (!CanJumpWall(m_contacts.wallTile2) && !CanJumpWall(m_contacts.wallTile)) {
            vx = right ? -m_runSpeed : m_runSpeed;
        } else {
            vx = right ? m_runSpeed : -m_runSpeed;
            if (vy <= 0.0f && m_contacts.ySide == 2)
                vy = 300.0f;
        }
    }
    if (m_contacts.ySide == 2)
        SetAnim(vx == 0.0f ? ANIMAL_ANIM_IDLE : ANIMAL_ANIM_RUN);
    else if (vy > 0.0f)
        SetAnim(ANIMAL_ANIM_JUMP);
    else if (vy < 0.0f)
        SetAnim(ANIMAL_ANIM_FALL);
    HitByHazard();
    if (vx > 0.0f)
        m_halfSize[0] = fabsf(m_halfSize[0]);
    else if (vx < 0.0f)
        m_halfSize[0] = -fabsf(m_halfSize[0]);
    FacePlayer();
}

void SMBAnimal::UpdateAirCritter(float dt)
{
    PrepareHazardChecks();
    Integrate(dt);
    m_acceleration[1] -= 550.0f;
    const float* player = PlayerPosition(this);
    float dx = m_position[0] - player[0], dy = m_position[1] - player[1];
    float distanceSq = dx * dx + dy * dy;
    int wasOn = m_contacts.ySide;
    g_game->m_level->Collide(this, &m_contacts);
    float& vx = m_velocity[0];
    float& vy = m_velocity[1];
    if (distanceSq < m_alertDistanceSq) {
        if (vx == 0.0f) {
            RandomizeSpeed();
            RandomizeAlertDistance();
        }
        if (wasOn == 2)
            vx = player[0] <= m_position[0] ? m_runSpeed : -m_runSpeed;
        if (m_state != ANIMAL_STATE_ALERT) {
            m_state = ANIMAL_STATE_ALERT;
            m_stateTime = 0.0f;
            m_stateLength = 0.0f;
        }
    } else if (wasOn != 0) {
        vx = 0.0f;
    }
    // Once startled it flies off and away for good.
    if (m_state == ANIMAL_STATE_ALERT) {
        vy = m_runSpeed + 5.0f;
        vx = player[0] <= m_position[0] ? m_runSpeed : -m_runSpeed;
    }
    if (m_contacts.ySide == 2)
        SetAnim(ANIMAL_ANIM_IDLE);
    else if (vy > 0.0f)
        SetAnim(ANIMAL_ANIM_FLY);
    else if (vy < 0.0f)
        SetAnim(ANIMAL_ANIM_FALL);
    HitByHazard();
    if (vx > 0.0f)
        m_halfSize[0] = fabsf(m_halfSize[0]);
    else if (vx < 0.0f)
        m_halfSize[0] = -fabsf(m_halfSize[0]);
    FacePlayer();
}

// The crawlers hold on to the tiles: their own pull (+0x12c) points at
// the side they hold, and they run round the corners.
void SMBAnimal::UpdateCrawler(float dt)
{
    const float halfX = m_box.half[0], halfY = m_box.half[1];
    const float speed = m_runSpeed;
    Integrate(dt);
    m_contacts.skipWallTiles = 0;
    g_game->m_level->Collide(this, &m_contacts);
    const bool loose = m_contacts.ySide == 0 && m_contacts.xSide == 0;
    float pos[2] = { m_position[0], m_position[1] };
    if (!loose) {
        SetAnim(ANIMAL_ANIM_RUN);
        m_velocity[0] = m_velocity[1] = 0.0f;
        int side = 0;
        if (m_gravity[0] == 0.0f && m_gravity[1] == kCrawlerPull)
            side = 1;
        else if (m_gravity[0] == 0.0f && m_gravity[1] == -kCrawlerPull)
            side = 2;
        else if (m_gravity[0] == -kCrawlerPull && m_gravity[1] == 0.0f)
            side = 4;
        else if (m_gravity[0] == kCrawlerPull && m_gravity[1] == 0.0f)
            side = 8;
        if (!CrawlerCanGo(speed, m_position, side, m_contacts)) {
            m_runSpeed *= -1.0f;
        } else {
            if (m_contacts.ySide == 2) {
                m_gravity[0] = 0.0f;
                m_gravity[1] = -kCrawlerPull;
                m_rotation = 0.0f;
                m_velocity[0] = speed;
            } else if (m_contacts.ySide == 1) {
                m_gravity[0] = 0.0f;
                m_gravity[1] = kCrawlerPull;
                m_rotation = kPi;
                m_velocity[0] = -speed;
            }
            if (m_contacts.xSide == 4) {
                m_gravity[0] = -kCrawlerPull;
                m_gravity[1] = 0.0f;
                m_rotation = -kHalfPi;
                m_velocity[1] = -speed;
            } else if (m_contacts.xSide == 8) {
                m_gravity[0] = kCrawlerPull;
                m_gravity[1] = 0.0f;
                m_rotation = kHalfPi;
                m_velocity[1] = speed;
            }
        }
    } else {
        // Off the edge of what it held: round the corner, onto the tile's
        // next side.
        const TileContacts& p = m_prevContacts;
        const float t = kTileSize * 0.5f;
        int wrap = 0;
        if (p.ySide == 2 || p.ySide == 1) {
            float up = p.ySide == 2 ? 1.0f : -1.0f;
            if (m_velocity[0] > 0.0f) {
                wrap = 4;
                pos[0] = p.floorPoint2[0] + t + halfX;
                pos[1] = p.ySide == 2 ? p.floorPoint2[1] + t - 0.01f : p.floorPoint2[1] - t - 0.01f;
            } else if (m_velocity[0] < 0.0f) {
                wrap = 8;
                pos[0] = p.floorPoint[0] - t - halfX;
                pos[1] = p.floorPoint[1] + up * t - up * 0.01f;
            }
            m_velocity[0] = m_velocity[1] = 0.0f;
        }
        if (p.xSide == 4 || p.xSide == 8) {
            float in = p.xSide == 4 ? 1.0f : -1.0f;
            if (m_velocity[1] > 0.0f) {
                wrap = 2;
                pos[1] = p.wallPoint[1] + t + halfY;
                pos[0] = p.wallPoint[0] + in * t - in * 0.01f;
            } else if (m_velocity[1] < 0.0f) {
                wrap = 1;
                pos[1] = p.wallPoint2[1] - t - halfY;
                pos[0] = p.wallPoint2[0] + in * t - in * 0.01f;
            }
            m_velocity[0] = m_velocity[1] = 0.0f;
        }
        if (wrap == 2) {
            m_gravity[0] = 0.0f;
            m_gravity[1] = -kCrawlerPull;
        } else if (wrap == 1) {
            m_gravity[0] = 0.0f;
            m_gravity[1] = kCrawlerPull;
        } else if (wrap == 8) {
            m_gravity[0] = kCrawlerPull;
            m_gravity[1] = 0.0f;
        } else if (wrap == 4) {
            m_gravity[0] = -kCrawlerPull;
            m_gravity[1] = 0.0f;
        }
    }
    m_acceleration[0] += m_gravity[0];   // 0x004553c0
    m_acceleration[1] += m_gravity[1];
    m_position[0] = pos[0];
    m_position[1] = pos[1];
    if (m_runSpeed > 0.0f)
        m_halfSize[0] = fabsf(m_halfSize[0]);
    else if (m_runSpeed < 0.0f)
        m_halfSize[0] = -fabsf(m_halfSize[0]);
    m_prevContacts = m_contacts;
}

// Straight on, bouncing off the tiles with nothing lost.
void SMBAnimal::UpdateAirEnemy(float dt)
{
    TileContacts contacts;
    m_restitution = 1.0f;
    g_game->m_level->Collide(this, &contacts);
    Integrate(dt);
}

void SMBAnimal::UpdateCharger(float dt)
{
    if (m_anim == ANIMAL_ANIM_DEATH)
        return;
    PrepareHazardChecks();
    Integrate(dt);
    m_acceleration[1] -= 550.0f;
    const MeatBoyCharactor* playerObj = g_game->m_player;
    const float* player = PlayerPosition(this);
    float playerVy = playerObj ? playerObj->m_velocity[1] : 0.0f;
    float dx = m_position[0] - player[0], dy = m_position[1] - player[1];
    float distanceSq = dx * dx + dy * dy;
    int wasOn = m_contacts.ySide;
    g_game->m_level->Collide(this, &m_contacts);
    float& vx = m_velocity[0];
    float& vy = m_velocity[1];
    bool isNear = false;
    if (distanceSq < m_alertDistanceSq) {
        isNear = true;
        if (vx == 0.0f) {
            RandomizeSpeed();
            RandomizeAlertDistance();
        }
        // The pull (negative) is towards Meat Boy.
        if (wasOn == 2)
            vx = player[0] <= m_position[0] ? m_runSpeed + vx : vx - m_runSpeed;
        if (m_state != ANIMAL_STATE_ALERT) {
            m_state = ANIMAL_STATE_ALERT;
            m_stateTime = 0.0f;
            m_stateLength = 0.0f;
        }
    } else if (wasOn != 0) {
        vx = 0.0f;
    }
    if (m_contacts.ySide == 2) {
        if (m_state == ANIMAL_STATE_ALERT) {
            const LevelTile* tile = nullptr;
            if (m_contacts.floorTile && vx < 0.0f) {
                if (!KeepsDirection(m_state))
                    tile = m_contacts.floorTile;
            } else if (m_contacts.floorTile2 && vx > 0.0f && !KeepsDirection(m_state)) {
                tile = m_contacts.floorTile2;
            }
            if (tile) {
                uint32_t bits = TileSlopeBits(tile);
                if (bits & 4)
                    vx -= m_runSpeed;
                else if (bits & 8)
                    vx += m_runSpeed;
            }
            // It jumps with Meat Boy now and then.
            if (playerVy > 150.0f && playerVy < 200.0f && RandomInt(0, 100) > 75)
                vy = (float)RandomInt(200, 250);
        } else if (m_state == ANIMAL_STATE_WALK) {
            const float* point = m_waypoints[0];
            if (point[1] == m_position[1]) {
                vx = point[0] <= m_position[0] ? vx - m_runSpeed * 0.5f : m_runSpeed * 0.5f + vx;
                float px = m_position[0] - point[0], py = m_position[1] - point[1];
                if (px * px + py * py < 100.0f) {
                    if (m_state != ANIMAL_STATE_WAIT) {
                        m_state = ANIMAL_STATE_WAIT;
                        m_stateTime = 0.0f;
                        m_stateLength = (float)RandomInt(3, 5);
                    }
                    vx = 0.0f;
                    SetAnim(ANIMAL_ANIM_IDLE);
                }
            } else {
                m_state = ANIMAL_STATE_ALERT;
                m_stateTime = 0.0f;
                m_stateLength = 0.0f;
            }
        }
    } else if (m_contacts.ySide == 0 && vy > 0.0f && player[1] + 20.0f < m_position[1] &&
               fabsf(m_position[0] - player[0]) < 100.0f) {
        // Over Meat Boy: down onto him.
        vy -= 10.0f;
    }
    // In the air it steers to him.
    if (m_contacts.ySide == 0) {
        if (m_position[0] < player[0])
            vx -= m_runSpeed * 0.5f;
        else if (player[0] < m_position[0])
            vx += m_runSpeed * 0.5f;
    }
    if (m_contacts.xSide != 0 && isNear && (m_contacts.wallTile || m_contacts.wallTile2)) {
        bool right = (m_contacts.xSide & 8) != 0;
        if (!CanJumpWall(m_contacts.wallTile2) && !CanJumpWall(m_contacts.wallTile)) {
            vx = right ? vx + m_runSpeed : vx - m_runSpeed;
        } else {
            vx = right ? vx - m_runSpeed : vx + m_runSpeed;
            if (vy <= 0.0f && m_contacts.ySide == 2)
                vy = (float)RandomInt(200, 250);
        }
    }
    if (vx > m_maxSpeed)
        vx = m_maxSpeed;
    else if (vx < -m_maxSpeed)
        vx = -m_maxSpeed;
    if (m_contacts.ySide == 2)
        SetAnim(vx == 0.0f ? ANIMAL_ANIM_IDLE : ANIMAL_ANIM_RUN);
    else if (vy > 0.0f)
        SetAnim(ANIMAL_ANIM_JUMP);
    else if (vy < 0.0f)
        SetAnim(ANIMAL_ANIM_FALL);
    HitByHazard();
    // Its clips face the other way.
    if (vx > 0.0f)
        m_halfSize[0] = -fabsf(m_halfSize[0]);
    else if (vx < 0.0f)
        m_halfSize[0] = fabsf(m_halfSize[0]);
    FacePlayer();
}

// The Oob drifts through the tiles; near Meat Boy it hurries at him.
void SMBAnimal::UpdateBoo(float dt)
{
    if (m_anim == ANIMAL_ANIM_ATTACK)
        return;
    PrepareHazardChecks();
    Integrate(dt);
    m_halfSize[0] = m_velocity[0] >= 0.0f ? -1.0f : 1.0f;
    const float* player = PlayerPosition(this);
    float d[2] = { player[0] - m_position[0], player[1] - m_position[1] };
    float distanceSq = d[0] * d[0] + d[1] * d[1];
    if (distanceSq > 160000.0f) {
        if (m_state == ANIMAL_STATE_CHASE)
            m_state = ANIMAL_STATE_WAIT;
        if (m_state == ANIMAL_STATE_WAIT) {
            m_velocity[0] *= 0.9f;   // 0x00455480
            m_velocity[1] *= 0.9f;
            if (m_speed <= 5.0f)
                m_state = ANIMAL_STATE_WALK;
        }
        if (m_state == ANIMAL_STATE_WALK) {
            m_acceleration[0] += d[0] * 0.1f;
            m_acceleration[1] += d[1] * 0.1f;
            if (m_speed > 10.0f)
                m_state = ANIMAL_STATE_WAIT;
        }
        SetAnim(ANIMAL_ANIM_IDLE);
    } else {
        if (distanceSq > 0.0f) {
            float length = sqrtf(distanceSq);
            d[0] /= length;   // 0x00455550
            d[1] /= length;
        }
        float pull;
        if (distanceSq > 22500.0f) {
            SetAnim(ANIMAL_ANIM_MOVE);
            pull = 100.0f;
        } else {
            SetAnim(ANIMAL_ANIM_MOVE2);
            pull = 200.0f;
        }
        m_acceleration[0] += d[0] * pull;
        m_acceleration[1] += d[1] * pull;
        m_state = ANIMAL_STATE_CHASE;
    }
    // Turning round is quicker.
    if ((d[0] > 0.0f && m_velocity[0] < 0.0f) || (d[0] < 0.0f && m_velocity[0] > 0.0f))
        m_acceleration[0] *= 4.0f;
    if ((d[1] > 0.0f && m_velocity[1] < 0.0f) || (d[1] < 0.0f && m_velocity[1] > 0.0f))
        m_acceleration[1] *= 4.0f;
}

// The squirrels of the first boss's level. The boss alerts them when Meat
// Boy has passed (ForestBoss::Update); then they run to the way point it
// gave them (where they stand), and from there at the boss, jumping at it
// once they are near.
void SMBAnimal::UpdateBossCritter(float dt)
{
    PrepareHazardChecks();
    Integrate(dt);
    m_acceleration[1] -= 550.0f;
    g_game->m_level->Collide(this, &m_contacts);
    m_box.centre[0] = m_position[0];
    m_box.centre[1] = m_position[1];
    if (m_state != ANIMAL_STATE_CHASE) {
        if (m_anim != ANIMAL_ANIM_ALERT || m_animPlaying != 0)
            return;
        SetAnim(ANIMAL_ANIM_RUN);
        m_state = ANIMAL_STATE_CHASE;
        m_stateTime = 0.0f;
        m_stateLength = 0.0f;
        return;
    }
    if (m_contacts.ySide == 0 && m_contacts.xSide == 0)
        return;
    float scale = fabsf(m_halfSize[0]);
    if (m_position[0] > m_waypoints[m_waypoint][0]) {
        m_velocity[0] = -250.0f;
        m_halfSize[0] = -scale;
    } else {
        m_velocity[0] = 250.0f;
        m_halfSize[0] = scale;
    }
    auto distanceTo = [this](const float* point) {   // 0x00455260
        float dx = m_position[0] - point[0], dy = m_position[1] - point[1];
        return sqrtf(dx * dx + dy * dy);
    };
    if (m_waypoint == 0 && distanceTo(m_waypoints[0]) <= 20.0f)
        m_waypoint = 1;
    if (m_waypoint == 1 && g_boss) {
        g_boss->Position(m_waypoints[1]);
        if (distanceTo(m_waypoints[1]) <= 200.0f && m_contacts.ySide == 2)
            m_velocity[1] = 250.0f;
    }
}

// 0x004d8720: it falls, and the boss's blows end it.
void SMBAnimal::UpdateHellBossBoy(float dt)
{
    PrepareHazardChecks();
    Integrate(dt);
    m_acceleration[1] -= 350.0f;
    g_game->m_level->Collide(this, &m_contacts);
    SetAnim(m_contacts.ySide == 2 ? ANIMAL_ANIM_IDLE : ANIMAL_ANIM_FALL);
    m_box.centre[0] = m_position[0];
    m_box.centre[1] = m_position[1];
    if (g_boss && g_boss->HitTest(m_box)) {
        SetAnim(ANIMAL_ANIM_DEATH);
        if (m_state != ANIMAL_STATE_DEAD) {
            m_state = ANIMAL_STATE_DEAD;
            m_stateTime = 0.0f;
            m_stateLength = 0.0f;
        }
    }
}

void SMBAnimal::Update()
{
    // Drawn only inside the camera's view.
    {
        const Camera& camera = GameCamera();
        float centre[2] = { camera.m_eye[0], camera.m_eye[1] };
        Bounds2D view;
        view.SetBox(centre, 0.0f, camera.m_viewHalfSize);
        m_visible = BoxContains(view, m_position) ? 1 : 0;   // 0x0051a270
    }
    if (m_state == ANIMAL_STATE_DEAD || !g_game || !g_game->m_level)
        return;
    float dt = StepSeconds();
    if (m_type < ANIMAL_AIRCRITTER1)
        UpdateGroundCritter(dt);
    else if (m_type < ANIMAL_GROUNDENEMY1)
        UpdateAirCritter(dt);
    else if (m_type >= ANIMAL_AIRENEMY1 && m_type < ANIMAL_BOSSCRITTER1)
        UpdateAirEnemy(dt);
    else if (m_type < ANIMAL_AIRENEMY1)
        UpdateCrawler(dt);
    else if (m_type == ANIMAL_CHARGER)
        UpdateCharger(dt);
    else if (m_type == ANIMAL_BOO)
        UpdateBoo(dt);
    else if (m_type == ANIMAL_BOSSCRITTER1)
        UpdateBossCritter(dt);
    else if (m_type == ANIMAL_HELLBOSSBOY)
        UpdateHellBossBoy(dt);
    m_hitCircle.centre[0] = m_position[0];
    m_hitCircle.centre[1] = m_position[1];
    m_stateTime += dt;
}

void SMBAnimal::Draw()
{
    if (!m_visible || !m_owner)
        return;
    g_graphics->ClearPixelStages();   // 0x004f2af0
    g_graphics->ClearTexGens();       // 0x004f2b10
    SMBAnimals::ClipSet& set = m_owner->m_clips[m_type][m_anim];
    if (set.clips.empty())
        return;
    FlashLibraryInstance* clip = m_owner->Clip(set, m_clip);
    if (!clip)
        return;
    clip->m_position[0] = m_position[0];
    clip->m_position[1] = m_position[1];
    clip->m_scale[0] = m_halfSize[0];
    clip->m_scale[1] = m_halfSize[1];
    clip->m_skew[0] = m_rotation;
    clip->m_skew[1] = m_rotation;
    clip->m_time = m_animTime;
    clip->Render();
    m_animPlaying = clip->IsPlaying() ? 1 : 0;   // 0x005028e0
    m_animTime = clip->m_time;
}

// ---------------------------------------------------------------------------
// SMBAnimals

SMBAnimals::~SMBAnimals()
{
    Clear();
    for (auto& type : m_clips)
        for (ClipSet& set : type)
            for (FlashLibraryInstance* clip : set.clips)
                delete clip;
    delete m_library;
}

void SMBAnimals::LoadClips(const char* path)
{
    if (m_library)
        return;
    m_library = new FlashLibrary(path);   // 0x004fd200
    char name[64], alt[80];
    for (int type = 0; type < NUM_ANIMAL_TYPES; ++type) {
        for (int anim = 0; anim < NUM_ANIMAL_ANIMS; ++anim) {
            snprintf(name, sizeof(name), "%s%s", kAnimalTypeNames[type], kAnimalAnimNames[anim]);
            FlashLibraryInstance* clip = m_library->FindMovieClip(name);   // 0x00501800
            if (!clip)
                continue;
            ClipSet& set = m_clips[type][anim];
            set.clips.push_back(clip);
            for (int i = 1;; ++i) {
                snprintf(alt, sizeof(alt), "%salt%i", name, i);
                FlashLibraryInstance* other = m_library->FindMovieClip(alt);
                if (!other)
                    break;
                set.clips.push_back(other);
            }
        }
    }
}

void SMBAnimals::Add(const AnimalRecord& record)
{
    SMBAnimal* animal = new SMBAnimal(this);
    animal->m_type = record.type < NUM_ANIMAL_TYPES ? (int)record.type : 0;   // the original does not check
    // The original's constructor reads the type before it is set, from
    // memory malloc hands back; in play that is the block a charger had
    // before, so a charger starts with its own 250 (as 5-11's first
    // charger shows, chasing at once). The critters keep their 100-200.
    if (animal->m_type == ANIMAL_CHARGER)
        animal->m_alertDistanceSq = 62500.0f;   // 0x004d5bb0
    animal->m_spawn[0] = animal->m_position[0] = record.position[0];
    animal->m_spawn[1] = animal->m_position[1] = record.position[1];
    animal->m_spawnGravity[0] = record.gravity[0];
    animal->m_spawnGravity[1] = record.gravity[1];
    animal->m_spawnVelocity[0] = record.velocity[0];
    animal->m_spawnVelocity[1] = record.velocity[1];
    m_animals.push_back(animal);
}

void SMBAnimals::Clear()
{
    for (SMBAnimal* animal : m_animals)
        delete animal;
    m_animals.clear();
}

void SMBAnimals::ResetAll()
{
    for (SMBAnimal* animal : m_animals)
        animal->Reset();
}

void SMBAnimals::UpdateAll()
{
    for (SMBAnimal* animal : m_animals)
        animal->Update();
}

// TODO: in the editor (the game's +0x18 == 1) each is drawn at its start
// in its idle clip.
void SMBAnimals::DrawAll()
{
    for (SMBAnimal* animal : m_animals)
        animal->Draw();
}

bool SMBAnimals::HitsPlayer(const Bounds2D& box)
{
    for (SMBAnimal* animal : m_animals) {
        if (animal->m_anim == ANIMAL_ANIM_DEATH || !IsEnemy(animal->m_type))
            continue;
        if (!BoundsIntersect(box, animal->m_hitCircle))   // 0x005197d0
            continue;
        if (animal->m_type == ANIMAL_BOO)
            animal->SetAnim(ANIMAL_ANIM_ATTACK);
        else if (animal->m_type == ANIMAL_CHARGER)
            animal->SetAnim(ANIMAL_ANIM_DEATH);
        return true;
    }
    return false;
}

// 0x004d63d0
void SMBAnimals::Remove(SMBAnimal* animal)
{
    for (size_t i = 0; i < m_animals.size(); ++i) {
        if (m_animals[i] == animal) {
            m_animals.erase(m_animals.begin() + i);
            delete animal;
            return;
        }
    }
}

// 0x004d5a10
SMBAnimal* SMBAnimals::Nearest(const float* point)
{
    SMBAnimal* nearest = nullptr;
    float best = 1e8f;
    for (SMBAnimal* animal : m_animals) {
        float dx = animal->m_spawn[0] - point[0], dy = animal->m_spawn[1] - point[1];
        float distance = dx * dx + dy * dy;
        if (distance < best) {
            best = distance;
            nearest = animal;
        }
    }
    return nearest;
}

// 0x004d62d0
bool SMBAnimals::HasType(int type) const
{
    return !m_clips[type][ANIMAL_ANIM_IDLE].clips.empty();
}

// 0x004d5950
void SMBAnimals::DrawType(int type, const float* at)
{
    FlashLibraryInstance* clip = Clip(m_clips[type][ANIMAL_ANIM_IDLE], 0);
    if (!clip)
        return;
    clip->m_position[0] = at[0];
    clip->m_position[1] = at[1];
    clip->m_scale[0] = clip->m_scale[1] = 1.0f;
    clip->m_skew[0] = clip->m_skew[1] = 0.0f;
    clip->m_time = 0.0f;
    clip->Render();
}

FlashLibraryInstance* SMBAnimals::Clip(ClipSet& set, int index)
{
    if (index == -1)
        index = set.current;
    if (index < 0 || index >= (int)set.clips.size())
        return nullptr;
    return set.clips[index];
}

} // namespace SMB_1
