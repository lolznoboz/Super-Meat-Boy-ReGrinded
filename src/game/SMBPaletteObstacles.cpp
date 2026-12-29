// SuperMeatBoy\Src\SMBPalette.cpp: the obstacle clips placed in a level
// (saws, needles, Bandage Girl, bandages ...) and touching them.
#include "SMBPalette.h"
#include "SMBBoss.h"
#include "MeatBoyCharactor.h"
#include "ParticleEmitter.h"
#include "RibbonEmitter.h"
#include "SMBChapter.h"
#include "SMBGameCamera.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Bounds.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/Matrix.h"
#include "engine/Log.h"
#include "engine/VertexBuffer.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

namespace SMB_1 {

static void SetObjectClip(TileLevelSetPiece* obj, int clip)
{
    obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (clip & 0xff));
}

// ---------------------------------------------------------------------------
// The particle, smoke and quake markers' effects

namespace {

// SMB_1::QuakeEmitter (0x1c bytes; 0x004d8d20, vtable 0x00685ecc): shakes
// the level's camera by `amount` from `delay` milliseconds into each
// cycle for `length` milliseconds, then stops it and starts over.
class QuakeEmitter : public ParticleEmitter
{
public:
    QuakeEmitter(float amount, int delay, int length)
        : m_amount(amount), m_delay(delay), m_length(length) {}
    void Draw() override {}                          // 0x004d8de0
    void Reset() override { m_timer = 0.0f; }        // 0x004d8df0
    void SetPosition(const float*) override {}       // 0x004d8e00
    // 0x004d8e10
    void Update() override
    {
        float before = m_timer;
        m_timer = (float)(uint32_t)g_engine->TimeStepMs() + m_timer;
        if ((float)m_delay < m_timer) {
            if ((float)(m_delay + m_length) < m_timer) {
                m_timer = 0.0f;
                LevelCamera().Shake(0.0f, 0.0f);   // 0x00462980
                return;
            }
            if (before <= (float)m_delay)
                LevelCamera().Shake(m_amount, (float)m_length * 1000.0f);
        }
    }

private:
    float m_amount;          // +0x0c obj->m_interval
    int   m_delay;           // +0x10 obj->m_delay
    int   m_length;          // +0x14 obj->m_shotSpeed
    float m_timer = 0.0f;    // +0x18 milliseconds
};

// SMB_1::SmokeEmitter (0x116c bytes; 0x004d9970, vtable 0x00685f14): a
// puff of the obstacles' smoke clip every `interval` seconds, at the
// marker, drifting, turned at random, growing to its size and fading out.
class SmokeEmitter : public ParticleEmitter
{
public:
    struct Puff   // 0x2c bytes, from +0x0c
    {
        float position[4] = {};   // +0x00
        float velocity[2] = {};   // +0x10
        float rotation = 0.0f;    // +0x18
        float size = 0.0f;        // +0x1c
        float scale = 0.0f;       // +0x20 grows to size
        int   life = 0;           // +0x24 milliseconds
        int   age = 0;            // +0x28
    };

    SmokeEmitter(const float* colour, float speedX, float speedY, int maxLife, int minLife,
                 float interval, TileLevelSetPiece* obj, FlashLibraryInstance* sprite)
        : m_maxLife(maxLife), m_minLife(minLife), m_interval(interval), m_obj(obj),
          m_sprite(sprite), m_timer(interval)
    {
        memcpy(m_colour, colour, sizeof(m_colour));
        m_speed[0] = speedX;
        m_speed[1] = speedY;
    }

    // 0x004d9d10
    void Draw() override
    {
        if (!m_sprite)
            return;
        for (Puff& puff : m_puffs) {
            if (puff.life < puff.age)
                continue;
            float fade = 1.0f - (float)puff.age / (float)puff.life;
            if (fade < 0.0f)
                fade = 0.0f;
            m_sprite->m_position[0] = puff.position[0];
            m_sprite->m_position[1] = puff.position[1];
            m_sprite->m_position[2] = puff.position[2];
            m_sprite->m_unk30 = puff.position[3];
            m_sprite->m_colorMult[0] = m_colour[0];
            m_sprite->m_colorMult[1] = m_colour[1];
            m_sprite->m_colorMult[2] = m_colour[2];
            m_sprite->m_colorMult[3] = fade;
            m_sprite->m_scale[0] = m_obj->m_scale[0] * puff.scale;
            m_sprite->m_scale[1] = m_obj->m_scale[1] * puff.scale;
            m_sprite->m_skew[0] = puff.rotation;
            m_sprite->m_skew[1] = puff.rotation;
            m_sprite->Render();
        }
    }

    // 0x004d9f50
    void Update() override
    {
        m_timer = m_timer - g_engine->TimeStepF();
        if (m_timer <= 0.0f) {
            Spawn();
            m_timer = m_interval;
        }
        for (Puff& puff : m_puffs) {
            if (puff.life < puff.age)
                continue;
            puff.age += g_engine->TimeStepMs();
            puff.position[0] = g_engine->TimeStepF() * puff.velocity[0] + puff.position[0];
            puff.position[1] = g_engine->TimeStepF() * puff.velocity[1] + puff.position[1];
            float scale = puff.scale + 0.01f;
            if (puff.size <= puff.scale + 0.01f)
                scale = puff.size;
            puff.scale = scale;
        }
    }

    // 0x004d9f10
    void Reset() override
    {
        for (Puff& puff : m_puffs)
            puff.age = 0;
        m_timer = m_interval;
    }

    void SetPosition(const float*) override {}   // 0x004d9f40

private:
    // 0x004d9c00: into the first spent slot.
    void Spawn()
    {
        for (Puff& puff : m_puffs) {
            if (!(puff.life < puff.age))
                continue;
            memcpy(puff.position, m_obj->m_position, sizeof(puff.position));
            puff.velocity[0] = ((float)RandomInt(75, 100) / 100.0f) * m_speed[0];   // 0x00452f00
            puff.velocity[1] = ((float)RandomInt(75, 100) / 100.0f) * m_speed[1];
            puff.life = RandomInt(m_minLife, m_maxLife);
            puff.age = 0;
            puff.rotation = ((float)RandomInt(0, 100) / 100.0f) * 3.1415927f * 2.0f;
            puff.scale = 0.0f;
            puff.size = (float)RandomInt(75, 100) / 100.0f;
            return;
        }
    }

    Puff  m_puffs[100];
    float m_colour[4];                  // +0x113c
    float m_speed[2];                   // +0x114c
    int   m_maxLife;                    // +0x1154
    int   m_minLife;                    // +0x1158
    float m_interval;                   // +0x115c seconds between puffs
    TileLevelSetPiece* m_obj;           // +0x1160
    FlashLibraryInstance* m_sprite;     // +0x1164
    float m_timer;                      // +0x1168
};

// SMB_1::SparkEmitter (0x58 bytes; 0x0051c8e0, vtable 0x00693ff0): every
// so often a burst of sparks flies out of the marker, falls, bounces off
// the level's tiles and fades; each spark is a line from where it was to
// where it is, in the marker's colour.
class SparkEmitter : public ParticleEmitter
{
public:
    struct Spark   // 0x1c bytes
    {
        float velocity[2];   // +0x00
        float position[2];   // +0x08 where it started (or last bounced)
        float life;          // +0x10 seconds left; -1 once counted out
        float time;          // +0x14 since it started
        float lifeTotal;     // +0x18
    };

    SparkEmitter(const float* colour, float longLife, float shortLife, float speed,
                 float maxWait, float minWait, int count, int burst)
        : m_longLife(longLife), m_shortLife(shortLife), m_speed(speed), m_maxWait(maxWait),
          m_minWait(minWait), m_count(count), m_burst(burst)
    {
        memcpy(m_colour, colour, sizeof(m_colour));
        m_sparks = (Spark*)calloc(m_count, sizeof(Spark));
        CreateBuffers();
        // TODO: the device callbacks (0x004f3570 with 0x0051cd10, 0x004f3610
        // with 0x0051ce00), as for the lasers' beams.
    }

    // 0x0051cae0 / 0x0051ca20
    ~SparkEmitter() override
    {
        FreeBuffers();
        free(m_sparks);
    }

    // 0x0051cc30
    void Draw() override
    {
        if (!m_enabled || m_alive <= 0 || !m_stream)
            return;
        g_graphics->ClearPixelStages();   // 0x004f2af0
        g_graphics->ClearTexGens();       // 0x004f2b10
        g_graphics->SetRenderState(RS_CULLMODE, 0);
        g_graphics->SetRenderState(RS_SRCBLEND, 4);
        g_graphics->SetRenderState(RS_DESTBLEND, 5);
        g_graphics->EditMatrix(0).SetIdentity();   // 0x004f2690, 0x00450920
        g_graphics->SetPixelStage(4, 0, 0, 0, 0, 1, -1);
        g_graphics->Draw(m_stream, nullptr);   // 0x004f2390
    }

    // 0x0051ce50
    void Update() override
    {
        if (!m_enabled)
            return;
        m_timer = m_timer - g_engine->TimeStepF();
        if (m_timer < 0.0f) {
            Spawn();
            int wait = RandomInt((int)(m_minWait * 1000.0f), (int)(m_maxWait * 1000.0f));
            m_timer = (float)wait / 1000.0f;
        }
        if (!m_buffers[0] || !m_buffers[1] || !m_stream)
            return;
        float* v = (float*)VertexBuffer_Lock(m_buffers[0]);   // 0x00515e60
        int vertices = 0;
        for (int i = 0; v && i < m_count; ++i) {
            Spark& spark = m_sparks[i];
            if (spark.life <= 0.0f) {
                if (spark.life != -1.0f) {
                    spark.life = -1.0f;
                    --m_alive;
                }
                continue;
            }
            float next = g_engine->TimeStepF() + spark.time;
            float prev = spark.time - g_engine->TimeStepF();
            float now[2] = { spark.position[0] + spark.velocity[0] * spark.time,
                             spark.position[1] + spark.velocity[1] * spark.time };
            now[1] = now[1] - spark.time * spark.time * 550.0f;
            float drop = next * next * 550.0f;
            if (m_level) {
                float before[2] = { spark.position[0] + spark.velocity[0] * prev,
                                    spark.position[1] + spark.velocity[1] * prev };
                before[1] = before[1] - prev * prev * 550.0f;
                const float a[2] = { before[0], now[1] };
                const float b[2] = { now[0], before[1] };
                const int down = TileWord(SolidAt(a), 0) & 0xff;   // 0x0050c3e0
                const int side = TileWord(SolidAt(b), 0) & 0xff;
                if (side != 0 || down != 0) {
                    spark.position[0] = before[0];
                    spark.position[1] = before[1];
                    if (down != 0) {
                        spark.velocity[1] = spark.velocity[1] * -0.7f;
                    } else {
                        spark.velocity[0] = spark.velocity[0] * -0.7f;
                        spark.velocity[1] = (now[1] - before[1]) - drop;
                    }
                    spark.time = 0.0f;
                }
            }
            // The fade is lerp(life / total, 1, 0), kept as the original has it.
            float fade = spark.life / spark.lifeTotal;
            fade = (1.0f - fade) * 0.0f + fade;
            uint32_t r = (uint32_t)(int)(m_colour[0] * 255.0f) & 0xff;   // 0x005cf920
            uint32_t g = (uint32_t)(int)(m_colour[1] * 255.0f) & 0xff;
            uint32_t b = (uint32_t)(int)(m_colour[2] * 255.0f) & 0xff;
            uint32_t colour = (((uint32_t)(int)(fade * 255.0f) << 8 | r) << 8 | g) << 8 | b;
            v[0] = spark.position[0] + spark.velocity[0] * spark.time;
            v[1] = spark.position[1] + spark.velocity[1] * spark.time - spark.time * spark.time * 550.0f;
            memcpy(&v[2], &colour, 4);
            v += 3;
            ++vertices;
            spark.time = g_engine->TimeStepF() + spark.time;
            fade = spark.life / spark.lifeTotal;
            fade = (1.0f - fade) * 0.0f + fade;
            colour = (((uint32_t)(int)(fade * 255.0f) << 8 | r) << 8 | g) << 8 | b;
            v[0] = spark.position[0] + spark.velocity[0] * spark.time;
            v[1] = spark.position[1] + spark.velocity[1] * spark.time - spark.time * spark.time * 550.0f;
            memcpy(&v[2], &colour, 4);
            v += 3;
            ++vertices;
            spark.life = spark.life - g_engine->TimeStepF();
        }
        VertexBuffer_Unlock(m_buffers[0]);   // 0x00515f50
        VertexBuffer* written = m_buffers[0];
        m_buffers[0] = m_buffers[1];
        m_buffers[1] = written;
        m_stream->streams[0] = written;   // 0x00516270
        m_stream->vertexCount = vertices;
        m_stream->primitiveCount = vertices / 2;
    }

    // 0x0051ccd0
    void Reset() override
    {
        memset(m_sparks, 0, m_count * sizeof(Spark));
        m_timer = 0.0f;
        m_alive = 0;
    }

    // 0x0051cd00
    void SetPosition(const float* pos) override
    {
        m_position[0] = pos[0];
        m_position[1] = pos[1];
    }

private:
    const LevelTile* SolidAt(const float* pos) const
    {
        int column = 0, row = 0;
        m_level->TileAt(pos, &column, &row);
        return m_level->TileAtCell(column, row, 0);
    }

    // 0x0051cb10: `burst` sparks into the first free slots.
    void Spawn()
    {
        for (int n = 0; n < m_burst; ++n) {
            Spark* spark = nullptr;
            for (int i = 0; i < m_count; ++i) {
                if (!(0.0f < m_sparks[i].life)) {
                    spark = &m_sparks[i];
                    break;
                }
            }
            if (!spark)
                return;
            int r = RandomInt(0, 30);   // 0x00452f00
            float life = (1.0f - (float)r / 30.0f) * m_longLife + m_shortLife * ((float)r / 30.0f);
            spark->life = life;
            spark->lifeTotal = life;
            spark->velocity[0] = (float)RandomInt((int)-m_speed, (int)m_speed);
            spark->velocity[1] = (float)RandomInt((int)-m_speed, (int)m_speed);
            spark->position[0] = m_position[0];
            spark->position[1] = m_position[1];
            spark->time = 0.0f;
            ++m_alive;
        }
    }

    // 0x0051cd10: two buffers of two vertices a spark, written by turns.
    void CreateBuffers()
    {
        VertexBufferDesc desc = {};
        desc.size = m_count * 24;
        desc.stride = 12;
        desc.usage = 5;
        desc.frequency = 1;
        m_buffers[0] = VertexBuffer_Create(desc);   // 0x00515d70
        m_buffers[1] = VertexBuffer_Create(desc);
        m_stream = VertexStream_Create(1, m_count, m_count * 2, PRIM_LINELIST, &m_buffers[1],
                                       g_declPos2Color);   // 0x00515fb0
    }

    // 0x0051ce00
    void FreeBuffers()
    {
        delete m_buffers[0];
        delete m_buffers[1];
        delete m_stream;   // 0x00508e30
        m_buffers[0] = m_buffers[1] = nullptr;
        m_stream = nullptr;
    }

    float  m_position[2] = {};          // +0x0c
    Spark* m_sparks = nullptr;          // +0x14
    float  m_colour[4];                 // +0x18
    float  m_longLife;                  // +0x28 obj->m_interval
    float  m_shortLife;                 // +0x2c half that
    float  m_speed;                     // +0x30 obj->m_speed
    float  m_maxWait;                   // +0x34 obj->m_unk40
    float  m_minWait;                   // +0x38 half that
    int    m_count;                     // +0x3c (int)obj->m_timeOffset
    int    m_burst;                     // +0x40 obj->m_shotSpeed
    int    m_alive = 0;                 // +0x44
    VertexBuffer* m_buffers[2] = {};    // +0x48, +0x4c
    VertexStream* m_stream = nullptr;   // +0x50
    float  m_timer = 0.0f;              // +0x54
};

// 0x00458db0: 0xRRGGBB into an opaque colour.
void UnpackColour(uint32_t packed, float* colour)
{
    colour[3] = 1.0f;
    colour[0] = ((float)(packed >> 16 & 0xff) + 0.0f) / 255.0f;
    colour[1] = ((float)(packed >> 8 & 0xff) + 0.0f) / 255.0f;
    colour[2] = ((float)(packed & 0xff) + 0.0f) / 255.0f;
}

} // namespace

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

    m_conveyorClip = lib->FindClipIndex("convayer");   // sic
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
    // size of their shot (the launchers' missiles are not measured).
    static const char* const kShooterClipNames[6][5] = {
        { "shooter1", "shooter1shoot", "shooter1reload", "ammo1", "ammo1break" },
        { "shooter2", "shooter2shoot", "shooter2reload", "ammo2", "ammo2break" },
        { "turret1idle", "turret1shoot", "turret1reload", "bullet", "bulletbreak" },
        { "cannon", "launchershoot", "launcherreload", "missile", "missileexplosion" },
        { "buttholeidle", "buttholeshoot", "buttholereload", "buttholeammo", "missileexplosion" },
        { "launcher2", "launcher2shoot", "launcher2reload", "missile2", "missile2explosion" },
    };
    for (int type = 0; type < 6; ++type) {
        ShooterClips& clips = m_shooterClips[type];
        clips.idle = lib->FindClipIndex(kShooterClipNames[type][0]);
        clips.shoot = lib->FindClipIndex(kShooterClipNames[type][1]);
        clips.reload = lib->FindClipIndex(kShooterClipNames[type][2]);
        clips.ammo = lib->FindClipIndex(kShooterClipNames[type][3]);
        clips.ammoBreak = lib->FindClipIndex(kShooterClipNames[type][4]);
        if (clips.shoot != -1)
            clips.shootTime = ClipLength(lib->Entry(clips.shoot));
        if (clips.reload != -1)
            clips.reloadTime = ClipLength(lib->Entry(clips.reload));
        if (clips.ammo != -1 && type != SHOOTER_LAUNCHER && type != SHOOTER_LAUNCHER2) {
            if (FlashLibraryInstance* ammo = lib->CreateInstance(clips.ammo)) {
                float halfWidth = 0.0f, halfHeight = 0.0f, centre[2];
                ammo->GetExtents(&halfWidth, &halfHeight, centre);   // 0x005014b0
                clips.ammoSize = halfHeight > halfWidth ? halfHeight : halfWidth;
                delete ammo;
            }
        }
    }
    m_littleDemonClip = lib->FindClipIndex("littledemon");

    // The lasers: the wait clip's length is kept when all three of a kind
    // are found, the homing laser's over the laser's.
    static const char* const kLaserClipNames[2][3] = {
        { "lazeron", "lazeroff", "lazerwait" },
        { "hominglazeron", "hominglazeroff", "hominglazerwait" },
    };
    for (int type = 0; type < 2; ++type) {
        LaserClips& clips = m_laserClips[type];
        clips.on = lib->FindClipIndex(kLaserClipNames[type][0]);
        clips.off = lib->FindClipIndex(kLaserClipNames[type][1]);
        clips.wait = lib->FindClipIndex(kLaserClipNames[type][2]);
        if (clips.on != -1 && clips.off != -1 && clips.wait != -1)
            m_laserWaitTime = ClipLength(lib->Entry(clips.wait));
    }
    // TODO: shooter2, turret1, the launchers and the butthole's clips.

    m_keyClip = lib->FindClipIndex("key");     // DAT_006810c8
    m_keyPickupClip = lib->FindClipIndex("keypickup");
    if (m_keyClip != -1 && m_keyPickupClip != -1)
        AddObstacleType(m_keyClip, m_keyPickupClip, -1, OBSTACLE_KEY | OBSTACLE_SOLID);

    m_switchClips.idle = lib->FindClipIndex("switchidle");
    m_switchClips.in = lib->FindClipIndex("switchin");
    m_switchClips.out = lib->FindClipIndex("switchout");
    m_switchClips.onTick = lib->FindClipIndex("switchontick");
    m_switchClips.on = lib->FindClipIndex("switchon");
    if (m_switchClips.idle != -1 && m_switchClips.in != -1 && m_switchClips.out != -1 &&
        m_switchClips.onTick != -1 && m_switchClips.on != -1) {
        AddObstacleType(m_switchClips.idle, m_switchClips.idle, -1, OBSTACLE_SWITCH);
        m_switchClips.outTime = ClipLength(lib->Entry(m_switchClips.out));
        m_switchClips.inTime = ClipLength(lib->Entry(m_switchClips.in));
    }

    // Markers placed in the editor and not drawn in the game.
    m_buttholeKillerClip = lib->FindClipIndex("buttholekiller");
    m_particleClip = lib->FindClipIndex("particle");
    m_smokeClip = lib->FindClipIndex("smoke");
    m_quakeClip = lib->FindClipIndex("quake");
    delete m_smokeSprite;
    m_smokeSprite = lib->FindMovieClip("smoke");   // 0x00501800
    for (int i = 0; i < 10; ++i) {
        snprintf(name, sizeof(name), "bosspos%i", i);
        m_bossPosClips[i] = lib->FindClipIndex(name);
    }

    m_portalEnterClip = lib->FindClipIndex("portalenter");
    m_portalExitClip = lib->FindClipIndex("portalexit");
    m_portalIdleClip = lib->FindClipIndex("portalidle");
    if (m_portalEnterClip != -1)
        m_portalEnterTime = ClipLength(lib->Entry(m_portalEnterClip));
    if (m_portalExitClip != -1)
        m_portalExitTime = ClipLength(lib->Entry(m_portalExitClip));
    m_platformClip = lib->FindClipIndex("platform");
    m_orbClip = lib->FindClipIndex("orb");

    m_fanClip = lib->FindClipIndex("fan");   // DAT_00681304
    if (m_fanClip != -1) {
        if (FlashLibraryInstance* fan = lib->CreateInstance(m_fanClip)) {
            float halfHeight = 0.0f, centre[2];
            fan->GetExtents(&m_fanHalfWidth, &halfHeight, centre);   // 0x005014b0
            delete fan;
        }
    }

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
int SMBPalette::TurnsOnPath(const TileLevelSetPiece* object) const
{
    int clip = object->m_id & 0xff;
    const ShooterClips& cannon = m_shooterClips[SHOOTER_LAUNCHER];
    if (clip == cannon.idle || clip == cannon.reload || clip == cannon.shoot)
        return 0;
    return 1;
}

// The part of 0x00489e10 at 0x0048a010: marker `index`'s box is that of its
// clip as placed (0x0048ba60), halved and (as in the original) scaled once
// more, at the object.
void SMBPalette::AddBossMarker(TileLevelSetPiece* obj, int index)
{
    FlashLibraryInstance clip(m_obstacleLibrary, m_bossPosClips[index]);
    float half[2] = { 0.0f, 0.0f };
    float centre[2] = { 0.0f, 0.0f };
    clip.m_scale[0] = obj->m_scale[0];
    clip.m_scale[1] = obj->m_scale[1];
    clip.m_time = obj->m_time;
    clip.GetExtents(&half[0], &half[1], centre);   // 0x005014b0
    half[0] *= obj->m_scale[0] * 0.5f;
    half[1] *= obj->m_scale[1] * 0.5f;
    centre[0] += obj->m_position[0];
    centre[1] += obj->m_position[1];
    Boss_AddMarker(centre, half, index, obj);   // 0x004f1590
}

// 0x00489e10
void SMBPalette::BuildObstacles(TileLevel* level)
{
    if (LevelPaths* paths = LevelPaths::Current())
        paths->Reset();   // 0x00514f40
    m_levelEnded = 0;
    m_obstacles.clear();
    m_obstacleRotations.clear();
    m_goal = nullptr;
    FreeShooters();
    FreeLasers();
    FreeEmitters();
    m_buttholeKillers.clear();
    m_fragments.clear();
    m_lockBreaks.clear();
    m_appearQueue.clear();
    m_switches.clear();
    m_portals.clear();
    m_platforms.clear();
    m_fans.clear();
    m_orbs.clear();
    for (KeySlot& key : m_keys)
        key.obj = nullptr;
    if (!level)
        return;
    TileLevelSetPiece* unpairedPortal = nullptr;
    for (int i = 0; i < level->m_numObjects; ++i) {
        TileLevelSetPiece* obj = &level->m_objects[i];
        if ((obj->m_id & 0x3000) != 0x3000)
            continue;
        // On layers 2, 4 and 5 an obstacle is only scenery; just the
        // effects' markers count there.
        if ((obj->m_layer == level->Layer(2) || obj->m_layer == level->Layer(4) || obj->m_layer == level->Layer(5)) &&
            (obj->m_id & 0xff) != m_smokeClip && (obj->m_id & 0xff) != m_particleClip)
            continue;
        // A boss's marker: only the boss knows about it.
        {
            int marker = 0;
            while (marker < 10 && (m_bossPosClips[marker] == -1 ||
                                   (m_bossPosClips[marker] & 0xff) != (obj->m_id & 0xff)))
                ++marker;
            if (marker < 10) {
                AddBossMarker(obj, marker);
                continue;
            }
        }
        // TODO: the entities: the boss's (state 2, 4, 5),
        // the signpost swapped for the pad's (+0x2ef0 / +0x2ef4) and the
        // other shooters' types (shooter2, turrets, launchers, buttholes).
        if (m_obstacles.size() >= 399)
            break;
        m_obstacles.push_back(obj);
        m_obstacleRotations.push_back(obj->m_rotation);

        // A shooter starts idle, at the start of its clip, and gets its
        // list of shots; a turret's first turn takes it an eighth round
        // from where it was placed. The types are tried in the original's
        // order.
        int clip = obj->m_id & 0xff;
        if (clip == (m_levelEndClip & 0xff) && m_levelEndClip != -1)
            m_goal = obj;   // +0x2e90: a saved replay ends here
        static const int kShooterOrder[6] = {
            SHOOTER_SHOOTER1, SHOOTER_LAUNCHER, SHOOTER_BUTTHOLE,
            SHOOTER_LAUNCHER2, SHOOTER_SHOOTER2, SHOOTER_TURRET,
        };
        bool shooterMade = false;
        for (int type : kShooterOrder) {
            const ShooterClips& clips = m_shooterClips[type];
            if (clip != clips.idle && clip != clips.reload && clip != clips.shoot)
                continue;
            obj->m_timeOffset = 0.0f;
            obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (clips.idle & 0xff));
            Shooter shooter;
            shooter.obj = obj;
            shooter.type = type;
            shooter.delay = (float)obj->m_delay / 1000.0f;
            if (type == SHOOTER_TURRET)
                shooter.unk0c = m_obstacleRotations.back() + 0.7853982f;
            CreateShotEffects(shooter);
            m_shooters.push_back(shooter);
            shooterMade = true;
            break;
        }
        if (!shooterMade && clip == m_buttholeKillerClip)
            m_buttholeKillers.push_back(obj);   // 0x00482da0

        // A fan: its edges and the way it blows, turned as it was placed
        // (0x00451a40 / 0x00452520, 0x00483280).
        if (!shooterMade && clip == m_fanClip) {
            float c = cosf(obj->m_rotation), s = sinf(obj->m_rotation);
            Fan fan;
            fan.obj = obj;
            fan.axis[0] = c;                       fan.axis[1] = s;
            fan.left[0] = -m_fanHalfWidth * c;     fan.left[1] = -m_fanHalfWidth * s;
            fan.right[0] = m_fanHalfWidth * c;     fan.right[1] = m_fanHalfWidth * s;
            fan.blow[0] = -s;                      fan.blow[1] = c;
            m_fans.push_back(fan);
        }
        // An orb (0x00483370).
        if (!shooterMade && clip == m_orbClip) {
            m_orbs.push_back(obj);
        }

        // Portals pair up in the level's order; both idle (0x00483790).
        if (clip == m_portalIdleClip || clip == m_portalEnterClip || clip == m_portalExitClip) {
            if (!unpairedPortal) {
                unpairedPortal = obj;
            } else {
                SetObjectClip(unpairedPortal, m_portalIdleClip);
                SetObjectClip(obj, m_portalIdleClip);
                PortalPair pair;
                pair.obj[0] = unpairedPortal;
                pair.obj[1] = obj;
                m_portals.push_back(pair);
                unpairedPortal = nullptr;
            }
        }

        // A switch starts idle, its first wait its start time.
        if (!shooterMade && IsSwitchClip(clip)) {
            Switch sw;
            sw.obj = obj;
            sw.timer = obj->m_timeOffset;
            sw.offTime = obj->m_speed;
            sw.onTime = obj->m_unk40;
            sw.start = obj->m_timeOffset;
            m_switches.push_back(sw);   // 0x00483910
            obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (m_switchClips.idle & 0xff));
        }

        // The effect markers (0x0048a520 on). A particle marker sprays
        // sparks: (int)m_timeOffset of them at most, halved at medium
        // detail; smoke puffs drift from a smoke marker; neither is made at
        // low detail. A quake marker shakes the camera.
        if (clip == (m_particleClip & 0xff) && m_particleClip != -1 &&
            (g_detailLevel == DETAIL_MED || g_detailLevel == DETAIL_HIGH)) {
            int count = (int)obj->m_timeOffset;
            if (g_detailLevel != DETAIL_HIGH)
                count /= 2;
            if (count > 0) {
                float colour[4];
                UnpackColour((uint32_t)obj->m_delay, colour);
                EmitterEntry entry;
                entry.obj = obj;
                entry.emitter = new SparkEmitter(colour, obj->m_interval, obj->m_interval * 0.5f,
                                                 obj->m_speed, obj->m_unk40, obj->m_unk40 * 0.5f,
                                                 count, obj->m_shotSpeed);
                m_emitters.push_back(entry);
            }
        } else if (clip == (m_quakeClip & 0xff) && m_quakeClip != -1) {
            EmitterEntry entry;
            entry.obj = obj;
            entry.emitter = new QuakeEmitter(obj->m_interval, obj->m_delay, obj->m_shotSpeed);
            m_emitters.push_back(entry);
        } else if (clip == (m_smokeClip & 0xff) && m_smokeClip != -1 &&
                   (g_detailLevel == DETAIL_MED || g_detailLevel == DETAIL_HIGH)) {
            float colour[4] = {};
            UnpackColour((uint32_t)obj->m_delay, colour);
            float interval = obj->m_speed;
            if (g_detailLevel != DETAIL_HIGH)
                interval = interval + 0.25f;
            int minLife = (int)((float)(RandomInt(75, 100) * obj->m_shotSpeed) / 100.0f);
            EmitterEntry entry;
            entry.obj = obj;
            entry.emitter = new SmokeEmitter(colour, obj->m_interval, obj->m_unk40, obj->m_shotSpeed,
                                             minLife, interval, obj, m_smokeSprite);
            m_emitters.push_back(entry);
        }

        // A laser starts off, its beam's vertices made (0x00488290).
        for (int type = 0; type < 2 && !shooterMade; ++type) {
            const LaserClips& clips = m_laserClips[type];
            if (clip != clips.on && clip != clips.off && clip != clips.wait)
                continue;
            obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (clips.off & 0xff));
            Laser laser;
            laser.obj = obj;
            laser.type = type;
            VertexBufferDesc desc = {};
            desc.size = 6 * 12;   // float2 position, D3DCOLOR
            desc.stride = 12;
            desc.usage = 5;
            desc.frequency = 1;
            VertexBuffer* buffer = VertexBuffer_Create(desc);   // 0x00515d70
            laser.beam = VertexStream_Create(1, 4, 6, PRIM_TRIANGLESTRIP, &buffer, g_declPos2Color);   // 0x00515fb0
            m_lasers.push_back(laser);
            break;
        }

        // A platform: three tiles in a row, or (turned a quarter) a column. Each
        // tile's open sides are in its second word (bits 6-9: up, down,
        // left, right as CollideTile's sides).
        if (clip == m_platformClip) {
            Platform platform;
            platform.obj = obj;
            platform.upright = fabsf(cosf(obj->m_rotation)) < 0.0001f ? 1 : 0;   // 0x005d0500, DAT_006815f8
            uint32_t faces[3];
            if (platform.upright) {
                faces[0] = 0x300;   // the sides
                faces[1] = 0x380;   // the top one: down and the sides
                faces[2] = 0x340;   // the bottom one: up and the sides
            } else {
                faces[0] = 0x0c0;   // up and down
                faces[1] = 0x1c0;   // the right one: and left
                faces[2] = 0x2c0;   // the left one: and right
            }
            for (int t = 0; t < 3; ++t)
                platform.tiles[t] = 1u | (faces[t] << 16);
            m_platforms.push_back(platform);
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

// 0x0048fe40: the portal entered plays its enter clip, the other its exit
// clip, both from the start, and the mover is put at the other.
bool SMBPalette::EnterPortal(SceneObject2D* mover, TileLevelSetPiece* obj)
{
    for (PortalPair& pair : m_portals) {
        int in;
        if (pair.obj[1] == obj)
            in = 1;
        else if (pair.obj[0] == obj)
            in = 0;
        else
            continue;
        int out = 1 - in;
        SetObjectClip(pair.obj[in], m_portalEnterClip);
        SetObjectClip(pair.obj[out], m_portalExitClip);
        pair.state[in] = 1;
        pair.state[out] = 2;
        mover->m_dirty = 1;
        mover->m_position[0] = mover->m_prevPosition[0] = pair.obj[out]->m_position[0];   // 0x004555e0
        mover->m_position[1] = mover->m_prevPosition[1] = pair.obj[out]->m_position[1];
        if (g_game && mover == g_game->m_player)
            LevelCamera().JumpToPlayer();
        for (TileLevelSetPiece* o : pair.obj) {
            o->m_time = 0.0f;
            o->m_timeOffset = 0.0f;
        }
        return true;
    }
    return false;
}

// 0x0049a8c0: a portal whose enter or exit clip has played idles.
void SMBPalette::UpdatePortals()
{
    for (PortalPair& pair : m_portals) {
        for (int i = 0; i < 2; ++i) {
            TileLevelSetPiece* obj = pair.obj[i];
            if ((pair.state[i] == 1 && m_portalEnterTime <= obj->m_time) ||
                (pair.state[i] == 2 && m_portalExitTime <= obj->m_time)) {
                obj->m_time = 0.0f;
                SetObjectClip(obj, m_portalIdleClip);
                pair.state[i] = 0;
            }
        }
    }
}

// 0x0048d4f0
bool SMBPalette::IsSwitchClip(int clip) const
{
    return clip == m_switchClips.in || clip == m_switchClips.out || clip == m_switchClips.on ||
           clip == m_switchClips.idle || clip == m_switchClips.onTick;
}

// 0x00483ac0
void SMBPalette::StartAppear(TileLevelSetPiece* sw, int type)
{
    TileLevel* level = g_game->m_level;
    if (!level)
        return;
    LockBreak entry;
    entry.tile = level->TileAtCell(sw->m_delay, sw->m_shotSpeed, 0);   // 0x0050c370
    entry.interval = sw->m_interval == 0.0f ? 0.1f : sw->m_interval;
    entry.timer = entry.interval;
    entry.type = type;
    m_appearQueue.push_back(entry);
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
    uint32_t replay = (m_checkMask >> 6) & 1;
    m_lastHit = 0;
    if (!(m_checkMask & PALCHECK_HAZARDS) || m_levelEnded == 1) {
        if (replay == 0)
            return false;
    } else if (replay == 0 && CrushedByPlatform(mover, box) == 1) {
        m_lastHit = 8;
        return true;
    }
    // A laser that is on, outside a replay (a box given or the mover's).
    if (replay == 0 && mover) {
        for (const Laser& laser : m_lasers)
            if (laser.state == LASER_ON && LaserHits(mover, box, laser))
                return true;
    }
    if ((m_checkMask & PALCHECK_HAZARDS) && FragmentHits(box)) {   // 0x00489050
        m_lastHit = 2;
        return true;
    }
    FlashLibraryInstance* hit = m_obstacle2;   // +0x70
    if (!hit)
        return false;

    // A switch touched is held (and pressed, when idle); nothing else is
    // checked then. Its clip is tested from its start, unflipped.
    if (m_checkMask & PALCHECK_PICKUPS) {
        for (Switch& sw : m_switches) {
            TileLevelSetPiece* obj = sw.obj;
            hit->m_position[0] = obj->m_position[0];
            hit->m_position[1] = obj->m_position[1];
            hit->m_position[2] = obj->m_position[2];
            hit->m_unk30 = obj->m_position[3];
            hit->m_scale[0] = obj->m_scale[0];
            hit->m_scale[1] = obj->m_scale[1];
            hit->m_skew[0] = obj->m_rotation;
            hit->m_skew[1] = obj->m_rotation;
            hit->m_entry = obj->m_id & 0xff;
            hit->m_time = 0.0f;
            hit->m_speed = obj->m_speed;
            if (hit->HitTest(box)) {   // 0x00502120
                if ((obj->m_id & 0xff) == m_switchClips.idle)
                    sw.pressed = 1;
                sw.held = 1;
                return false;
            }
            sw.held = 0;
        }
    }

    for (size_t i = 0; i < m_obstacles.size(); ++i) {
        TileLevelSetPiece* obj = m_obstacles[i];
        int clip = obj->m_id & 0xff;
        // The platforms and switches are not hazards.
        if (clip == m_platformClip || IsSwitchClip(clip))
            continue;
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
            if (((m_checkMask & PALCHECK_PORTALS) || replay == 1) && mover && EnterPortal(mover, obj)) {
                m_lastHit = 4;
                return false;
            }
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
                    // On a go picked for the glitch level, Bandage Girl
                    // takes Meat Boy there instead (0x00466250(1)).
                    if (m_checkMask & PALCHECK_GOAL) {
                        if (m_glitchWarp == 0)
                            ReachGoal(obj);   // 0x00482b10
                        else
                            g_game->LevelComplete(1);
                    }
                }
                if (flags & OBSTACLE_WARP) {
                    handled = true;
                    if (m_checkMask & PALCHECK_WARPS) {
                        obj->m_id = (uint16_t)((obj->m_id & 0xff00) | (type.next & 0xff));
                        g_chapter->ActivateWarp(nullptr, 0);   // 0x00466190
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
                    // A hazard drawn in frames moves on to its next frame (a
                    // saw gets bloodier), but only when the character played
                    // is Meat Boy himself (0x0046b3a0(0) +0x9f4 == 0): not the
                    // others, nor Meat Boy carrying Bandage Girl (type 0x1a).
                    const MeatBoyCharactor* player = g_game->m_player;
                    if (!handled && (flags & OBSTACLE_DEADLY) && (flags & OBSTACLE_ALT2) &&
                        player && player->Type() == CHAR_MEATBOY)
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
// its type's shot, scaled like its shooter (a cannon's missile measures
// as a shooter1 shot, a launcher2's as 1). A cannon's missile that hits
// breaks with a shake.
bool SMBPalette::ShotHits(const Bounds2D& box)
{
    for (Shooter& shooter : m_shooters) {
        for (Shot& shot : shooter.shots) {
            if (shot.state != SHOT_FLYING)
                continue;
            float size = 1.0f;
            switch (shooter.type) {
            case SHOOTER_SHOOTER1:
            case SHOOTER_LAUNCHER:
                size = m_shooterClips[SHOOTER_SHOOTER1].ammoSize;   // +0x2f20
                break;
            case SHOOTER_SHOOTER2:
            case SHOOTER_TURRET:
            case SHOOTER_BUTTHOLE:
                size = m_shooterClips[shooter.type].ammoSize;
                break;
            default:
                break;
            }
            Bounds2D circle;
            circle.SetCircle(shot.m_position, shooter.obj->m_scale[0] * size);
            if (!BoundsIntersect(box, circle))   // 0x005197d0
                continue;
            if (shooter.type == SHOOTER_LAUNCHER) {
                shot.state = SHOT_BREAKING;
                shot.clipTime = 0.0f;
                shot.m_dirty = 1;
                shot.rotation = (float)RandomInt(0, 314) / 100.0f;   // 0x00452f00
                LevelCamera().Shake(5.0f, 0.2f);   // 0x00462980
            }
            return true;
        }
    }
    return false;
}

// 0x00489050: each little demon is a point (a circle of radius 0,
// DAT_006f6c1c).
// 0x0048cf40: the mover's move this step (from m_prevPosition to
// m_position), pushed out by its half size the way it is going, and the
// box's middle lines, against the beam's line. The mover must be no further
// from the laser than the beam is long, and in front of it.
bool SMBPalette::LaserHits(const SceneObject2D* mover, const Bounds2D& box, const Laser& laser)
{
    float halfWidth = 0.0f, halfHeight = 0.0f;
    if (box.type == BOUNDS_BOX) {
        halfWidth = box.half[0];
        halfHeight = box.half[1];
    } else if (box.type == BOUNDS_CIRCLE) {
        halfWidth = halfHeight = box.radius;
    }
    const float* start = laser.start;
    float dir[2] = { laser.end[0] - start[0], laser.end[1] - start[1] };   // 0x004553f0
    float side[2] = { dir[1], -dir[0] };   // 0x00455200(.., 1)
    float beamLength = sqrtf(side[0] * side[0] + side[1] * side[1]);   // 0x00455260
    const float* pos = mover->m_position;
    float rel[2] = { pos[0] - start[0], pos[1] - start[1] };
    if (beamLength < sqrtf(rel[0] * rel[0] + rel[1] * rel[1]))
        return false;
    if (rel[0] * dir[0] + rel[1] * dir[1] < 0.0f)   // 0x004551e0
        return false;
    // Whether a and b are on opposite sides of the beam (neither on it).
    auto crosses = [&](const float* a, const float* b) {
        float sa = side[0] * (a[0] - start[0]) + side[1] * (a[1] - start[1]);
        float sb = side[0] * (b[0] - start[0]) + side[1] * (b[1] - start[1]);
        return (sa > 0.0f && sb < 0.0f) || (sa < 0.0f && sb > 0.0f);
    };
    float now[2] = { pos[0], pos[1] };
    float before[2] = { mover->m_prevPosition[0], mover->m_prevPosition[1] };
    if (mover->m_velocity[0] > 0.0f) {
        now[0] += halfWidth;
        before[0] += halfWidth;
    } else if (mover->m_velocity[0] < 0.0f) {
        now[0] -= halfWidth;
        before[0] -= halfWidth;
    }
    if (crosses(before, now))
        return true;
    now[0] = pos[0];
    now[1] = pos[1];
    before[0] = mover->m_prevPosition[0];
    before[1] = mover->m_prevPosition[1];
    if (mover->m_velocity[1] > 0.0f) {
        now[1] += halfHeight;
        before[1] += halfHeight;
    } else if (mover->m_velocity[1] < 0.0f) {
        now[1] -= halfHeight;
        before[1] -= halfHeight;
    }
    if (crosses(before, now))
        return true;
    float a[2] = { pos[0] + halfWidth, pos[1] }, b[2] = { pos[0] - halfWidth, pos[1] };
    if (crosses(a, b))
        return true;
    float c[2] = { pos[0], pos[1] + halfHeight }, d[2] = { pos[0], pos[1] - halfHeight };
    return crosses(c, d);
}

bool SMBPalette::FragmentHits(const Bounds2D& box)
{
    for (const Fragment& fragment : m_fragments) {
        Bounds2D point;
        point.SetCircle(fragment.m_position, 0.0f);
        if (BoundsIntersect(point, box))
            return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// The moving platforms

// The centre of a platform's tile `index`: the object's position, a tile
// along (index 1) or back (index 2) its row or column.
static void PlatformTileCentre(const TileLevelSetPiece* obj, int upright, int index, float* centre)
{
    centre[0] = obj->m_position[0];
    centre[1] = obj->m_position[1];
    float* along = upright ? &centre[1] : &centre[0];
    if (index == 1)
        *along += kTileSize;
    else if (index == 2)
        *along -= kTileSize;
}

static bool InTile(const float* centre, const float* p)
{
    float half = kTileSize * 0.5f;
    return p[0] <= half + centre[0] && centre[0] - half <= p[0] &&
           p[1] <= centre[1] + half && centre[1] - half <= p[1];
}

int SMBPalette::CollidePlatformTile(LevelTile* tile, SceneObject2D* mover, TileContacts* out, const float* centre,
                                    const float* platformVelocity, const TileContacts* in, int apply)
{
    float pos[2] = { mover->m_position[0], mover->m_position[1] };
    float velocity[2] = { mover->m_velocity[0], mover->m_velocity[1] };
    float move[2] = { mover->m_moveVelocity[0], mover->m_moveVelocity[1] };
    float prev[2] = { mover->m_prevPosition[0], mover->m_prevPosition[1] };
    const float* half = mover->HalfSize();
    float hw = half[0], hh = half[1];
    float halfTile = kTileSize * 0.5f;
    int result = 0;
    TilePalette* tiles = this;   // the original calls the level palette's slot 8

    // Moving right (or still, with the platform coming from the right),
    // from left of the tile.
    if ((0.0f < move[0] || (platformVelocity[0] < 0.0f && move[0] == 0.0f)) && in->xSide == 0 &&
        prev[0] + hw < (centre[0] - platformVelocity[0]) - halfTile) {
        float p1[2] = { pos[0] + hw, prev[1] - hh };
        float p2[2] = { pos[0] + hw, prev[1] + hh };
        if (InTile(centre, p1) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 8, 1) == 1) {
            out->wallTile = tile;
            out->xSide = 8;
            result = 1;
            goto done;
        }
        if (InTile(centre, p2) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 8, 1) == 1) {
            out->wallTile2 = tile;
            out->xSide = 8;
            result = 1;
            goto done;
        }
    }
    // Moving left, from right of the tile.
    if ((move[0] < 0.0f || (0.0f < platformVelocity[0] && move[0] == 0.0f)) && in->xSide == 0 &&
        (centre[0] - platformVelocity[0]) + halfTile < prev[0] - hw) {
        float p1[2] = { pos[0] - hw, prev[1] - hh };
        float p2[2] = { pos[0] - hw, prev[1] + hh };
        if (InTile(centre, p1) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 4, 1) == 1) {
            out->wallTile = tile;
            out->xSide = 4;
            result = 1;
            goto done;
        }
        if (InTile(centre, p2) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 4, 1) == 1) {
            out->wallTile2 = tile;
            out->xSide = 4;
            result = 1;
            goto done;
        }
    }
    // Moving up.
    if (0.0f < move[1] && in->ySide == 0) {
        float p1[2] = { prev[0] + hw, pos[1] + hh };
        float p2[2] = { prev[0] - hw, pos[1] + hh };
        if (InTile(centre, p1) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 1, 1) == 1) {
            out->floorTile = tile;
            out->ySide = 1;
            result = 1;
            goto done;
        }
        if (InTile(centre, p2) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 1, 1) == 1) {
            out->floorTile2 = tile;
            out->ySide = 1;
            result = 1;
            goto done;
        }
    }
    // Moving down (even onto a floor of tiles, when the platform rises).
    if (move[1] < 0.0f && (in->ySide == 0 || 0.0f < platformVelocity[1])) {
        float p1[2] = { prev[0] + hw, pos[1] - hh };
        float p2[2] = { prev[0] - hw, pos[1] - hh };
        if (InTile(centre, p1) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 2, 1) == 1) {
            out->floorTile = tile;
            out->ySide = 2;
            result = 1;
            goto done;
        }
        if (InTile(centre, p2) && tiles->CollideTile(tile, pos, prev, velocity, mover, centre, 2, 1) == 1) {
            out->floorTile2 = tile;
            out->ySide = 2;
            result = 1;
            goto done;
        }
    }
done:
    if (apply == 1) {
        mover->m_dirty = 1;
        mover->m_position[0] = pos[0];
        mover->m_position[1] = pos[1];
        mover->m_velocity[0] = velocity[0];
        mover->m_velocity[1] = velocity[1];
    }
    return result;
}

int SMBPalette::CollidePlatforms(SceneObject2D* mover, TileContacts* out, const TileContacts* in)
{
    out->floorTile = out->floorTile2 = out->wallTile2 = out->wallTile = nullptr;
    out->ySide = out->xSide = 0;
    float moverVelocityX = mover->m_velocity[0];
    int carried = 0;
    LevelPaths* paths = LevelPaths::Current();
    for (Platform& platform : m_platforms) {
        TileContacts hit;
        float platformVelocity[2] = { 0.0f, 0.0f };
        LevelPath* path = paths ? paths->Find(platform.obj) : nullptr;   // 0x00514280
        if (path) {
            platformVelocity[0] = path->velocity[0];
            platformVelocity[1] = path->velocity[1];
        }
        for (int i = 0; i < 3; ++i) {
            float centre[2];
            PlatformTileCentre(platform.obj, platform.upright, i, centre);
            int result = CollidePlatformTile(&platform.tiles[i], mover, &hit, centre, platformVelocity, in, 1);
            if (result == 0 && platformVelocity[1] < 0.0f) {
                // A platform going down: try again half a tile lower, so
                // it keeps what stands on it.
                float saved[2] = { mover->m_position[0], mover->m_position[1] };
                float lower[2] = { saved[0], saved[1] - kTileSize * 0.5f };
                mover->m_dirty = 1;
                mover->m_position[0] = lower[0];
                mover->m_position[1] = lower[1];
                result = CollidePlatformTile(&platform.tiles[i], mover, &hit, centre, platformVelocity, in, 1);
                if (result == 0) {
                    mover->m_dirty = 1;
                    mover->m_position[0] = saved[0];
                    mover->m_position[1] = saved[1];
                }
            }
            if (result != 1)
                continue;
            // Carried along the way the platform moves most.
            if (path) {
                float vx = path->velocity[0], vy = path->velocity[1];
                float carryX, carryY;
                if (fabsf(vx) <= fabsf(vy)) {
                    carryX = 0.0f;
                    carryY = vy;
                } else {
                    carryX = vx;
                    carryY = 0.0f;
                }
                if (hit.xSide == 0 || (0.0f < carryX && 0.0f < moverVelocityX) ||
                    (carryX < 0.0f && moverVelocityX < 0.0f))
                    mover->m_impulse[0] += carryX;
                mover->m_impulse[1] += carryY;
                if (0.0f < carryY && hit.ySide != 0)
                    mover->m_impulse[1] = 0.0f;
                if (hit.ySide == 1) {
                    mover->m_impulse[0] = 0.0f;
                    if (carryY <= 0.0f)
                        mover->m_velocity[1] = carryY;
                    else
                        mover->m_impulse[1] = 0.0f;
                }
            }
            if (hit.wallTile)
                out->wallTile = hit.wallTile;
            if (hit.wallTile2)
                out->wallTile2 = hit.wallTile2;
            if (hit.floorTile2)
                out->floorTile2 = hit.floorTile2;
            if (hit.floorTile)
                out->floorTile = hit.floorTile;
            if (hit.xSide)
                out->xSide = hit.xSide;
            if (hit.ySide)
                out->ySide = hit.ySide;
            carried = 1;
            break;
        }
    }
    if (carried == 1 && out->ySide == 2) {
        // Standing on it: its side is not a wall as well.
        if (out->wallTile && out->wallTile == out->floorTile2) {
            out->wallTile = nullptr;
            out->xSide = 0;
        }
        if (out->wallTile && out->wallTile == out->floorTile) {
            out->wallTile = nullptr;
            out->xSide = 0;
            return 1;
        }
    }
    return carried;
}

int SMBPalette::PlatformAt(const float* point, float* centre)
{
    for (Platform& platform : m_platforms) {
        for (int i = 0; i < 3; ++i) {
            // As the original: a turned platform's middle tile is not
            // tested.
            if (!platform.upright && i == 0)
                continue;
            float c[2];
            PlatformTileCentre(platform.obj, platform.upright, i, c);
            float half = kTileSize * 0.5f;
            if (point[0] <= half + c[0] && c[0] - half <= point[0] && point[1] <= half + c[1] &&
                c[1] - half <= point[1]) {
                centre[0] = c[0];
                centre[1] = c[1];
                return 1;
            }
        }
    }
    return 0;
}

int SMBPalette::CrushedByPlatform(SceneObject2D* mover, const Bounds2D& hazardBox)
{
    TileLevel* level = g_game->m_level;
    // The meat chunks pass no mover here (the original gives them a scene
    // object of their own, with a circle whose +0x8c is not a size).
    if (!level || !mover)
        return 0;
    float hw = hazardBox.half[0] * 0.75f, hh = hazardBox.half[1] * 0.75f;   // +0x8c, DAT_00681610
    float x = mover->m_position[0], y = mover->m_position[1];
    int fromLeft = 0, fromRight = 0, fromAbove = 0, below = 0;
    int pushed = 0;
    LevelPaths* paths = LevelPaths::Current();
    if (!m_platforms.empty()) {
        float topLeft[2] = { x - hw, y + hh }, bottomLeft[2] = { x - hw, y - hh };
        float topRight[2] = { x + hw, y + hh }, bottomRight[2] = { x + hw, y - hh };
        for (Platform& platform : m_platforms) {
            TileLevelSetPiece* obj = platform.obj;
            float along = kTileSize * 3.0f, across = kTileSize;
            float width, height;
            if (!platform.upright) {
                width = along * obj->m_scale[0];
                height = across * obj->m_scale[1];
            } else {
                width = across * obj->m_scale[0];
                height = along * obj->m_scale[1];
            }
            Bounds2D box;
            float boxHalf[2] = { width * 0.5f, height * 0.5f };
            box.SetBox(obj->m_position, 0.0f, boxHalf);   // 0x00517c80
            // Where it was before this step.
            LevelPath* path = paths ? paths->Find(obj) : nullptr;
            const float* was = path ? path->prevPosition : obj->m_position;
            float wasBottom = was[1] - height * 0.5f;
            float wasRight = width * 0.5f + was[0];
            float wasLeft = was[0] - width * 0.5f;
            if (BoxContains(box, topLeft) || BoxContains(box, bottomLeft))
                fromLeft = wasRight < topLeft[0] ? 1 : 0;
            if (BoxContains(box, topRight) || BoxContains(box, bottomRight))
                fromRight = topRight[0] < wasLeft ? 1 : 0;
            if (BoxContains(box, topLeft) || BoxContains(box, topRight))
                fromAbove = topLeft[1] < wasBottom ? 1 : 0;
            if (BoxContains(box, bottomLeft) || BoxContains(box, bottomRight))
                below = 1;
        }
        pushed = (fromLeft || fromRight || below || fromAbove) ? 1 : 0;
    }
    // The tiles beside each corner of the box.
    float corners[4][2] = { { x - hw, y + hh }, { x + hw, y + hh }, { x + hw, y - hh }, { x - hw, y - hh } };
    for (int i = 0; i < 4; ++i) {
        float centre[2];
        int column, row;
        level->TileAt(corners[i], centre, &column, &row);   // 0x0050c560
        bool right = (*level->TileAtCell(column + 1, row) & 0xff) != 0;
        bool left = (*level->TileAtCell(column - 1, row) & 0xff) != 0;
        bool under = (*level->TileAtCell(column, row - 1) & 0xff) != 0;
        bool over = (*level->TileAtCell(column, row + 1) & 0xff) != 0;
        if (pushed == 1) {
            if ((over && below == 1) || (fromAbove == 1 && under))
                return 1;
            if ((right && fromLeft == 1) || (left && fromRight == 1))
                return 1;
        }
    }
    return 0;
}

// Part of 0x00489e10. The cannon's smoke is grey, 5 units either side
// fading to nothing over the last 20 points; a launcher2's is black and 6.
// The straight shots' sparks fly for 0.1 to 0.25 seconds.
void SMBPalette::CreateShotEffects(Shooter& shooter)
{
    if (g_detailLevel != DETAIL_MED && g_detailLevel != DETAIL_HIGH)
        return;
    if (shooter.type == SHOOTER_LAUNCHER || shooter.type == SHOOTER_LAUNCHER2) {
        const bool cannon = shooter.type == SHOOTER_LAUNCHER;
        const float grey = cannon ? 0.92941177f : 0.0f;
        RibbonDesc desc;
        desc.halfWidth[0] = cannon ? 5.0f : 6.0f;
        desc.halfWidth[1] = 0.0f;
        for (int i = 0; i < 2; ++i) {
            desc.colour[i][0] = desc.colour[i][1] = desc.colour[i][2] = grey;
            desc.colour[i][3] = i == 0 ? 0.1f : 0.0f;
        }
        desc.numPoints = 20;
        for (Shot& shot : shooter.shots)
            shot.trail = new RibbonEmitter(desc);   // 0x0051c130
    } else if (shooter.type != SHOOTER_BUTTHOLE) {
        float colour[4];
        UnpackColour(0xfaffad, colour);
        for (Shot& shot : shooter.shots) {
            shot.sparks = new SparkEmitter(colour, 0.25f, 0.1f, 300.0f, 4.0f, 4.0f, 10, 10);   // 0x0051c8e0
            shot.sparks->m_enabled = 0;
        }
    }
}

void SMBPalette::FreeShooters()
{
    for (Shooter& shooter : m_shooters) {
        for (Shot& shot : shooter.shots) {
            delete shot.trail;
            delete shot.sparks;
        }
    }
    m_shooters.clear();
}

void SMBPalette::FreeEmitters()
{
    for (EmitterEntry& entry : m_emitters)
        delete entry.emitter;
    m_emitters.clear();
}

void SMBPalette::UpdateEmitters()
{
    if (g_detailLevel == DETAIL_LOW || g_detailLevel == DETAIL_ULTRALOW)
        return;
    for (EmitterEntry& entry : m_emitters) {
        entry.emitter->m_level = g_game->m_level;
        entry.emitter->SetPosition(entry.obj->m_position);
        entry.emitter->Update();
    }
}

void SMBPalette::DrawEmitters(LevelRenderLayer* layer)
{
    if (g_detailLevel == DETAIL_LOW || g_detailLevel == DETAIL_ULTRALOW)
        return;
    for (EmitterEntry& entry : m_emitters)
        if (entry.obj->m_layer == layer)
            entry.emitter->Draw();
}

// 0x00485820
bool SMBPalette::PushFromConveyor(const LevelTile* tile, SceneObject2D* character) const
{
    if ((int)(*tile & 0xff) != m_conveyorTile)
        return false;
    switch ((*tile >> 12) & 3) {
    case 1:
        character->m_acceleration[1] += 1200.0f;
        break;
    case 2:
        character->m_impulse[0] = -200.0f;
        character->m_impulse[1] = 0.0f;
        break;
    case 3:
        character->m_acceleration[1] += -1200.0f;
        break;
    default:
        character->m_impulse[0] = 200.0f;
        character->m_impulse[1] = 0.0f;
        break;
    }
    return true;
}

// 0x00485160
bool SMBPalette::OrbForce(SceneObject2D* character, const TileLevelSetPiece* orb)
{
    float outer = (float)orb->m_delay;
    float outer2 = outer * outer;
    if (outer2 == 0.0f)
        return false;
    float toOrb[2] = { orb->m_position[0] - character->m_position[0],
                       orb->m_position[1] - character->m_position[1] };   // 0x004553f0
    float inner = (float)orb->m_shotSpeed;
    float inner2 = inner * inner;
    float length = sqrtf(toOrb[0] * toOrb[0] + toOrb[1] * toOrb[1]);   // 0x00455260
    float length2 = length * length;
    float force, t;
    if (outer2 >= length2 && length2 >= inner2) {
        if (length > 0.0f) {
            toOrb[0] /= length;   // 0x00455550
            toOrb[1] /= length;
        }
        t = 1.0f - length / outer;
        force = orb->m_interval;
    } else if (inner2 > length2 && inner != 0.0f) {
        if (length > 0.0f) {
            toOrb[0] /= length;
            toOrb[1] /= length;
        }
        t = 1.0f - length / inner;
        force = orb->m_unk40;
    } else {
        return false;
    }
    character->m_acceleration[0] += toOrb[0] * force * t;   // 0x00455450 / 0x004553c0
    character->m_acceleration[1] += toOrb[1] * force * t;
    return true;
}

// 0x004852e0
bool SMBPalette::ApplyForces(SceneObject2D* character)
{
    bool pushed = false;
    const float* p = character->m_position;
    for (const Fan& fan : m_fans) {
        TileLevelSetPiece* obj = fan.obj;
        float reach = obj->m_unk40;
        if (reach == 0.0f)
            continue;
        float origin[2] = { obj->m_position[0], obj->m_position[1] };
        float hit[2];
        TileLevel* level = g_game ? g_game->m_level : nullptr;
        if (!level || !level->LineOfSight(p, origin, hit))   // 0x0050eb00
            continue;
        // In front of the fan, and between its two edges.
        float d[2] = { p[0] - origin[0], p[1] - origin[1] };
        if (fan.blow[0] * d[0] + fan.blow[1] * d[1] < 0.0f)
            continue;
        float e[2] = { p[0] - (origin[0] + fan.left[0]), p[1] - (origin[1] + fan.left[1]) };
        if (!(-fan.axis[0] * e[0] - fan.axis[1] * e[1] < 0.0f))
            continue;
        e[0] = p[0] - (origin[0] + fan.right[0]);
        e[1] = p[1] - (origin[1] + fan.right[1]);
        if (!(fan.axis[0] * e[0] + fan.axis[1] * e[1] < 0.0f))
            continue;
        float distance = sqrtf(d[0] * d[0] + d[1] * d[1]);
        if (reach <= distance)
            distance = reach;
        float t = 1.0f - distance / reach;
        if (t >= 0.5f)
            t *= 5.0f;
        if (t > 0.0f) {
            pushed = true;
            character->m_acceleration[0] += fan.blow[0] * obj->m_interval * t;
            character->m_acceleration[1] += fan.blow[1] * obj->m_interval * t;
        }
    }
    for (TileLevelSetPiece* orb : m_orbs) {
        if (OrbForce(character, orb))
            pushed = true;
    }
    return pushed;
}

} // namespace SMB_1
