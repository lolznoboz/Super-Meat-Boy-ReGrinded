// SuperMeatBoy\Src\SMBPalette.cpp: the obstacle clips placed in a level
// (saws, needles, Bandage Girl, bandages ...) and touching them.
#include "SMBPalette.h"
#include "MeatBoyCharactor.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Bounds.h"
#include "engine/Log.h"

#include <stdio.h>
#include <string.h>

namespace SMB_1 {

uint32_t g_levelPickups = 0;   // DAT_006f6ac0: 1 the bandage was collected, 8 ...

void SMBPalette::AddObstacleType(int clip, int next, int base, uint32_t flags)
{
    if (m_obstacleTypes.size() >= 100)
        return;
    ObstacleType type;
    type.clip = clip;
    type.next = next;
    type.base = base;
    type.flags = flags;
    m_obstacleTypes.push_back(type);
}

// The obstacle part of 0x0047dc00. TODO: the clips the entities use
// (platform, breakblock1break, lockbreak, missileblock, the on/off blocks,
// shooters, turrets, launchers, portals' effects, lasers, conveyors,
// signposts, smoke, particles, quake, bosspos%i) beyond their indices, and
// the switch's (0x80) clip times.
void SMBPalette::LoadObstacleTypes()
{
    FlashLibrary* lib = m_obstacleLibrary;
    m_obstacleTypes.clear();
    char name[260];

    m_levelEndClip = lib->FindClipIndex("levelend1");
    AddObstacleType(m_levelEndClip, -1, -1, OBSTACLE_GOAL | OBSTACLE_SOLID);

    m_bandaidClip = lib->FindClipIndex("bandaid");
    m_bandaidPickupClip = lib->FindClipIndex("bandaidpickup");
    AddObstacleType(m_bandaidClip, m_bandaidPickupClip, -1, OBSTACLE_BANDAGE | OBSTACLE_SOLID);

    m_warpClip = lib->FindClipIndex("warp");   // DAT_0068010c
    m_warpCloseClip = lib->FindClipIndex("warp close");
    AddObstacleType(m_warpClip, m_warpCloseClip, -1, OBSTACLE_WARP | OBSTACLE_SOLID);

    // The special tiles' clips.
    m_crumbleBreakClip = lib->FindClipIndex("breakblock1break");
    m_lockBreakClip = lib->FindClipIndex("lockbreak");
    m_missileBlockClip = lib->FindClipIndex("missileblock");
    m_onOffAppearClip = lib->FindClipIndex("onoffappear");
    m_onOffDisappearClip = lib->FindClipIndex("onoffdisappear");

    // The shooters: the length of their shoot and reload clips, and the
    // size of their shot.
    m_shooter1Clip = lib->FindClipIndex("shooter1");
    m_shooter1ShootClip = lib->FindClipIndex("shooter1shoot");
    m_shooter1ReloadClip = lib->FindClipIndex("shooter1reload");
    m_ammo1Clip = lib->FindClipIndex("ammo1");
    m_ammo1BreakClip = lib->FindClipIndex("ammo1break");
    if (m_shooter1ShootClip != -1)
        m_shooter1ShootTime = ClipLength(lib->Entry(m_shooter1ShootClip));
    if (m_shooter1ReloadClip != -1)
        m_shooter1ReloadTime = ClipLength(lib->Entry(m_shooter1ReloadClip));
    if (m_ammo1Clip != -1) {
        if (FlashLibraryInstance* ammo = lib->CreateInstance(m_ammo1Clip)) {
            float halfWidth = 0.0f, halfHeight = 0.0f, centre[2];
            ammo->GetExtents(&halfWidth, &halfHeight, centre);
            m_ammo1Size = halfHeight > halfWidth ? halfHeight : halfWidth;
            delete ammo;
        }
    }
    // TODO: shooter2, turret1, the launchers and the butthole's clips.

    m_keyClip = lib->FindClipIndex("key");     // DAT_006810c8
    m_keyPickupClip = lib->FindClipIndex("keypickup");
    if (m_keyClip != -1 && m_keyPickupClip != -1)
        AddObstacleType(m_keyClip, m_keyPickupClip, -1, OBSTACLE_KEY | OBSTACLE_SOLID);

    int switchIdle = lib->FindClipIndex("switchidle");
    if (switchIdle != -1 && lib->FindClipIndex("switchin") != -1 && lib->FindClipIndex("switchout") != -1 &&
        lib->FindClipIndex("switchontick") != -1 && lib->FindClipIndex("switchon") != -1)
        AddObstacleType(switchIdle, switchIdle, -1, OBSTACLE_SWITCH);

    // Markers placed in the editor and not drawn in the game.
    m_buttholeKillerClip = lib->FindClipIndex("buttholekiller");
    m_particleClip = lib->FindClipIndex("particle");
    m_smokeClip = lib->FindClipIndex("smoke");
    m_quakeClip = lib->FindClipIndex("quake");
    for (int i = 0; i < 10; ++i) {
        snprintf(name, sizeof(name), "bosspos%i", i);
        m_bossPosClips[i] = lib->FindClipIndex(name);
    }

    m_portalEnterClip = lib->FindClipIndex("portalenter");
    m_portalExitClip = lib->FindClipIndex("portalexit");
    m_portalIdleClip = lib->FindClipIndex("portalidle");

    // A hazard drawn in frames: "<name>alt1", "<name>alt2" ... each kill
    // like the clip itself; touching one never matches by its later name.
    for (int i = 0; i < lib->NumClips(); ++i) {
        const char* clipName = lib->Name(i);
        if (strstr(clipName, "alt"))   // 0x0049b990(DAT_006813bc "alt")
            continue;
        int base = lib->FindClipIndex(clipName);
        int previous = i;
        for (int n = 1;; ++n) {
            snprintf(name, sizeof(name), "%salt%i", clipName, n);
            int alt = lib->FindClipIndex(name);
            if (alt == -1)
                break;
            AddObstacleType(previous, alt, base, OBSTACLE_DEADLY | OBSTACLE_ALT | OBSTACLE_ALT2);
            previous = alt;
        }
    }
}

// 0x00489e10 (the obstacle part). An object is an obstacle when its id
// has both 0x2000 and 0x1000 set.
void SMBPalette::BuildObstacles(TileLevel* level)
{
    m_levelEnded = 0;
    m_obstacles.clear();
    m_obstacleRotations.clear();
    m_shooters.clear();
    m_lockBreaks.clear();
    for (KeySlot& key : m_keys)
        key.obj = nullptr;
    if (!level)
        return;
    for (int i = 0; i < level->m_numObjects; ++i) {
        TileLevelSetPiece* obj = &level->m_objects[i];
        if ((obj->m_id & 0x3000) != 0x3000)
            continue;
        // TODO: the entities: the clips matched against +0x2d50 (moving
        // saws and the like, 0x004f1590), the boss's (state 2, 4, 5),
        // the signpost swapped for the pad's (+0x2ef0 / +0x2ef4) and the
        // other shooters' types (shooter2, turrets, launchers, buttholes).
        if (m_obstacles.size() >= 399)
            break;
        m_obstacles.push_back(obj);
        m_obstacleRotations.push_back(obj->m_rotation);

        // A shooter starts idle, at the start of its clip, and gets its
        // list of shots. TODO: the trail emitters at detail 1 and 2
        // (0x0051c8e0) and the other shooters' types.
        int clip = obj->m_id & 0xff;
        if (clip == m_shooter1Clip || clip == m_shooter1ReloadClip || clip == m_shooter1ShootClip) {
            obj->m_timeOffset = 0.0f;
            obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (m_shooter1Clip & 0xff));
            Shooter shooter;
            shooter.obj = obj;
            shooter.type = SHOOTER_SHOOTER1;
            shooter.delay = (float)obj->m_delay / 1000.0f;
            m_shooters.push_back(shooter);
        }

        // A key takes the last free key slot (there are six).
        if (clip == m_keyClip || clip == m_keyPickupClip) {
            obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (m_keyClip & 0xff));
            KeySlot* slot = nullptr;
            for (KeySlot& key : m_keys)
                if (!key.obj)
                    slot = &key;
            if (slot) {
                slot->obj = obj;
                slot->lockColumn = obj->m_delay;
                slot->lockRow = obj->m_shotSpeed;
                slot->start[0] = obj->m_position[0];
                slot->start[1] = obj->m_position[1];
                ResetKey(*slot);
            }
        }
    }
}

// The key part of 0x00489e10 and 0x00493270: back where the level put
// it, still (0x00517aa0), bouncing at half speed.
void SMBPalette::ResetKey(KeySlot& key)
{
    key.body = SceneObject2D();
    key.obj->m_position[0] = key.start[0];
    key.obj->m_position[1] = key.start[1];
    key.body.m_position[0] = key.body.m_prevPosition[0] = key.start[0];   // 0x004555e0
    key.body.m_position[1] = key.body.m_prevPosition[1] = key.start[1];
    key.body.m_restitution = 0.5f;   // +0x88
}

// 0x00483bb0
void SMBPalette::StartLockBreak(TileLevelSetPiece* key, int type)
{
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    LockBreak entry;
    entry.tile = level->TileAtCell(key->m_delay, key->m_shotSpeed, 0);   // 0x0050c370
    entry.interval = key->m_interval == 0.0f ? 0.1f : key->m_interval;
    entry.timer = entry.interval;
    entry.type = type;
    m_lockBreaks.push_back(entry);
}

// The keys' part of 0x00495760: each key not yet picked up falls, its box
// half a tile each way, and lands (or bounces) on the tiles.
void SMBPalette::UpdateKeys(float step)
{
    TileLevel* level = g_game->m_level;
    static const float kHalfTile[2] = { kTileSize * 0.5f, kTileSize * 0.5f };   // 0x00517c80
    for (KeySlot& key : m_keys) {
        if (!key.obj || (key.obj->m_id & 0xff) != (m_keyClip & 0xff))
            continue;
        key.body.Integrate(step);   // 0x005177b0
        if (level) {
            TileContacts contacts;
            contacts.skipWallTiles = 1;
            key.body.m_ownerHalfSize = kHalfTile;
            level->Collide(&key.body, &contacts);   // 0x0050e230
            key.body.m_ownerHalfSize = nullptr;
        }
        key.obj->m_position[0] = key.body.m_position[0];
        key.obj->m_position[1] = key.body.m_position[1];
        key.body.m_acceleration[1] -= 550.0f;
    }
}

// 0x0048e550 (the obstacle part). TODO: the special tiles that kill
// (0x0048f550, +0x50 = 8), the moving obstacles (+0x2d00, 0x0048cf40),
// the lasers (0x00489050), the key doors (+0x1db8), the circling saws
// (+0x2c30) and the broad test against the object's bounds (palette
// vtable +0x1c) done in state 0.
bool SMBPalette::CheckHazards(SceneObject2D* mover, const Bounds2D& box)
{
    (void)mover;
    uint32_t replay = (m_checkMask >> 6) & 1;
    m_lastHit = 0;
    if (!(m_checkMask & PALCHECK_HAZARDS) || m_levelEnded == 1) {
        if (replay == 0)
            return false;
    }
    FlashLibraryInstance* hit = m_obstacle2;   // +0x70
    if (!hit)
        return false;

    for (size_t i = 0; i < m_obstacles.size(); ++i) {
        TileLevelSetPiece* obj = m_obstacles[i];
        int clip = obj->m_id & 0xff;
        // TODO: the entity clips skipped here (+0x2ffc, DAT_0070a3b4
        // +0x34 .. +0x44).
        if (BandageCollected(clip))
            continue;
        float flip[2] = { 1.0f, 1.0f };
        unsigned bits = (obj->m_id >> 10) & 3;
        if (bits == 1)
            flip[0] = -1.0f;
        else if (bits == 2)
            flip[1] = -1.0f;
        else if (bits == 3)
            flip[0] = flip[1] = -1.0f;
        hit->m_position[0] = obj->m_position[0];
        hit->m_position[1] = obj->m_position[1];
        hit->m_position[2] = obj->m_position[2];
        hit->m_unk30 = obj->m_position[3];
        hit->m_scale[0] = obj->m_scale[0] * flip[0];
        hit->m_scale[1] = obj->m_scale[1] * flip[1];
        hit->m_skew[0] = obj->m_rotation;
        hit->m_skew[1] = obj->m_rotation;
        hit->m_entry = clip;
        hit->m_hidden = 0;
        hit->m_time = obj->m_timeOffset + obj->m_time;
        hit->m_speed = obj->m_speed;
        if (!hit->HitTest(box))   // 0x00502120
            continue;

        if (clip == m_portalIdleClip) {
            // TODO: entering a portal (0x0048fe40); +0x50 = 4.
            continue;
        }
        if (clip == m_portalEnterClip || clip == m_portalExitClip || replay == 1)
            continue;

        for (size_t t = 0; t < m_obstacleTypes.size(); ++t) {
            ObstacleType& type = m_obstacleTypes[t];
            if (type.clip == clip) {
                uint32_t flags = type.flags;
                if (!(flags & OBSTACLE_ALT)) {
                    obj->m_time = 0.0f;
                    obj->m_timeOffset = 0.0f;
                }
                // A goal, warp or bandage counts as handled whether or not
                // its check is on.
                bool handled = false;
                if (flags & OBSTACLE_GOAL) {
                    handled = true;
                    // TODO: +0x5a (the warp zone's ends) calls 0x00466250(1)
                    // instead.
                    if (m_checkMask & PALCHECK_GOAL)
                        ReachGoal(obj);
                }
                if (flags & OBSTACLE_WARP) {
                    handled = true;
                    if (m_checkMask & PALCHECK_WARPS) {
                        obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (type.next & 0xff));
                        // TODO: into the warp zone (0x00466190).
                        Log_Printf(g_engineLog, "TODO: enter the warp zone");
                    }
                }
                if (flags & OBSTACLE_BANDAGE) {
                    handled = true;
                    if (m_checkMask & PALCHECK_PICKUPS) {
                        obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (type.next & 0xff));
                        g_levelPickups |= 1;
                    }
                }
                if (!(flags & OBSTACLE_KEY)) {
                    // A hazard drawn in frames moves on to its next frame.
                    // TODO: not while a replay plays (0x0046b3a0(0) +0x9f4).
                    if (!handled && (flags & OBSTACLE_DEADLY) && (flags & OBSTACLE_ALT2))
                        obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (type.next & 0xff));
                } else if (m_checkMask & PALCHECK_PICKUPS) {
                    obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (type.next & 0xff));
                    StartLockBreak(obj, m_lockTile);   // 0x00483bb0
                }
                return (flags & OBSTACLE_DEADLY) != 0;
            }
            if (type.next == clip && !(type.flags & OBSTACLE_ALT))
                return (type.flags & OBSTACLE_DEADLY) != 0;
        }
        // Any other obstacle kills.
        m_lastHit = 2;
        return true;
    }
    // Then the shots in flight.
    if (ShotHits(box)) {
        m_lastHit = 2;
        return true;
    }
    m_lastHit = 0;
    return false;
}

// The shooters' part of 0x0048e550: a flying shot is a circle as big as
// its clip, scaled like its shooter. TODO: a launcher's missile breaks
// on the player with a shake (0x00462980).
bool SMBPalette::ShotHits(const Bounds2D& box)
{
    for (Shooter& shooter : m_shooters) {
        for (Shot& shot : shooter.shots) {
            if (shot.state != SHOT_FLYING)
                continue;
            float size = 1.0f;
            switch (shooter.type) {
            case SHOOTER_SHOOTER1:
                size = m_ammo1Size;
                break;
            default:
                break;   // TODO: +0x2f40, +0x2f60, +0x2fb8
            }
            Bounds2D circle;
            circle.SetCircle(shot.m_position, shooter.obj->m_scale[0] * size);
            if (BoundsIntersect(box, circle))   // 0x005197d0
                return true;
        }
    }
    return false;
}

} // namespace SMB_1
