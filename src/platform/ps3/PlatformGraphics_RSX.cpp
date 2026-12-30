// PS3 backend (PSL1GHT, librsx) of PlatformGraphics.h.
//
//  - The picture is drawn into a texture, the back buffer, and Gfx_Present
//    draws that onto one of the two buffers the television is shown.
//  - Direct3D 9 has pixel centres at whole numbers; the viewport is moved
//    by half a pixel for that. Its z of 0..1 is the viewport's too.
//  - Shaders are compiled beforehand (shaders/Shaders.cmake). A pixel shader
//    is found by the colour its calls work out.
//  - The game's textures don't fit in the 256 MB of video memory as they
//    are, so the large ones are kept as DXT1 or DXT5 once the others have
//    taken their share.
//  - Pixel shaders, which have their constants inside, and the vertices of
//    large draws are written to a ring of video memory, one half for each
//    frame. The vertices of the others go along with the commands, which
//    keeps the RSX's vertex cache out of it.
//  - Only what changed is sent, but all of it anew for each frame: the RSX is
//    shared with the system, whose menu leaves its own settings behind.
#include "platform/PlatformGraphics.h"
#include "engine/Log.h"
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "platform/common/Png.h"
#include "platform/common/Dxt.h"
#include "platform/ps3/Ps3Shaders.h"
#include "platform/ps3/Ps3Video.h"
#include "platform/common/TexturePack.h"
#include "platform/ps3/VideoMemory.h"

#include <malloc.h>
#include <ppu-types.h>
#include <rsx/rsx.h>
#include <stdio.h>
#include <string.h>
#include <sys/systime.h>
#include <sysutil/video.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

// In librsx, but not in its headers.
extern "C" void rsxDrawInlineVertexArray(gcmContextData* context, u8 type, u32 count, const void* data);

namespace Platform {

struct GfxTexture
{
    int      tile = -1;       // of what is drawn into
    void*    memory = nullptr;
    uint32_t offset = 0;
    uint32_t width = 0, height = 0;            // what the game thinks it is
    uint32_t realWidth = 0, realHeight = 0;    // smaller if memory was short
    uint32_t pitch = 0;
    uint32_t plain = 0;                        // bytes of PLAIN_SHARE it has
    uint8_t  format = 0;
    bool     target = false;
    bool     cleared = false;
    uint32_t solidFrom = 0xffffffff;  // Gfx_SolidFrom, in rows
    bool     opaque = false;
};

struct GfxBuffer
{
    std::vector<uint8_t> data;
    uint32_t offset = 0;      // of the copy in the ring
    uint32_t copied = 0;      // bytes of it
    uint32_t frame = 0;       // when that was made; 0 never
    // Vertices that stay the same get a copy of their own.
    void*    kept = nullptr;
    uint32_t keptOffset = 0, keptSize = 0;
    uint32_t seen = 0, still = 0;   // the last frame, and how many without a change
    volatile bool changed = true, locked = false;
};

struct GfxLayout
{
    std::vector<GfxElement> elements;
};

struct GfxShader
{
    bool vertex = false;
    int  texGen = -1;         // the vertex shader: the 2x4 transform it uses
    const rsxFragmentProgram* program = nullptr;
    const void* code = nullptr;
    uint32_t    codeSize = 0;
    struct Constant
    {
        const rsxConstOffsetTable* places = nullptr;
        int reg = 0;
    };
    std::vector<Constant> constants;
    bool textured = false;
};

extern std::atomic<int64_t> g_lastYield;   // posix/PlatformThread_Posix.cpp

namespace {

enum { NUM_VERTEX_CONSTANTS = 44, NUM_PIXEL_CONSTANTS = 6, NUM_STREAMS = 8 };
enum { COMMAND_SIZE = 1024 * 1024, HOST_SIZE = 2 * 1024 * 1024, RING_HALF = 3 * 1024 * 1024 };
enum { LABEL = 255 };
// Draws up to this many bytes of vertices take them along.
enum { INLINE_BYTES = 8 * 1024 };
// Pictures up to this many pixels are always kept as they are, larger ones
// while they don't take more bytes than this together.
// Buffers with at least this many bytes to draw are kept once they were the
// same for so many frames, while they take no more than this together.
enum { KEEP_FROM = 4 * 1024, KEEP_AFTER = 8, KEEP_SHARE = 8 * 1024 * 1024 };
enum { SMALL_PICTURE = 256 * 256, PLAIN_SHARE = 96 * 1024 * 1024 };

struct Stream
{
    GfxBuffer* buffer = nullptr;
    uint32_t   stride = 0;
};

struct Rect
{
    uint32_t x = 0, y = 0, width = 0, height = 0;
};

GfxTexture* g_target = nullptr;       // null: the back buffer
GfxTexture* g_texture = nullptr;
GfxTexture* g_backBuffer = nullptr;
const GfxTexture* g_boundTarget = nullptr;   // the one the RSX draws into
GfxLayout*  g_layout = nullptr;
GfxShader*  g_vertexShader = nullptr;
GfxShader*  g_pixelShader = nullptr;
Stream      g_streams[NUM_STREAMS];
Rect        g_viewport;
bool        g_scissorOn = false;
Rect        g_scissor;
uint32_t    g_samplerStates[GFX_SAMP_COUNT];
uint32_t    g_renderStates[GFX_RS_COUNT];
float       g_vertexConstants[NUM_VERTEX_CONSTANTS][4];
float       g_pixelConstants[NUM_PIXEL_CONSTANTS][4];
bool        g_pixelDirty = true;      // the shader or a constant changed
bool        g_statesDirty = true;

bool             g_open = false;
gcmContextData*  g_context = nullptr;
void*            g_host = nullptr;
pthread_t        g_drawing;           // the thread that draws, or 0 for one that is yet to start
pthread_t        g_mainThread;
const char* volatile g_waitingFor = "nothing";   // for Ps3Graphics_Report
volatile uint32_t    g_error = 0;

// The two pictures the television is shown.
struct Shown
{
    void*    memory = nullptr;
    uint32_t offset = 0;
};
// One is on the screen, one may be waiting for the next refresh, and one is
// free, so that a frame that is a little late costs no whole refresh.
enum { NUM_SHOWN = 3 };
Shown       g_shown[NUM_SHOWN];
uint32_t    g_shownPitch = 0;
int         g_next = 0;
uint32_t          g_flipsAsked = 0;
volatile uint32_t g_flipsDone = 0;    // counted by the system's thread

// What the RSX was sent last in this frame.
struct Sent
{
    struct Attribute
    {
        uint32_t offset;
        uint8_t  stride, elements, type;
    };
    struct Texture
    {
        uint32_t offset, pitch, width, height, filterMin, filterMag, wrapU, wrapV;
        uint32_t format;
    };
    bool      constants, viewport, shader;    // whether these are known
    float     rows[16], texRows[8];
    Rect      rect, scissor;
    Texture   texture;
    Attribute attributes[16];
    const rsxFragmentProgram* program;
    uint32_t  code[256];
};
Sent g_sent;

// For the log.
struct SlowFrame
{
    float seconds, took, worked, waited, rsx, sound;   // the others in milliseconds
    uint32_t draws;
};
struct Statistics
{
    enum { MAX_SLOW = 16 };
    SlowFrame slow[MAX_SLOW];
    uint32_t numSlow = 0;
    int64_t  sumWorked = 0, sumSound = 0, first = 0;
    uint32_t drawsBefore = 0;
    int64_t  start = 0;           // of this frame
    int64_t  waited = 0;          // ticks in this frame
    int64_t  sumFrame = 0, sumWaited = 0, longest = 0;
    uint64_t sumRsx = 0;          // nanoseconds
    uint32_t frames = 0, rsxFrames = 0, draws = 0;
} g_statistics;

void*       g_depth = nullptr;
uint32_t    g_depthOffset = 0, g_depthWidth = 0, g_depthHeight = 0, g_depthPitch = 0;
int         g_depthTile = -1;
char        g_framesName[64] = "start", g_nextName[64] = "";   // the second under g_lock

uint8_t*    g_ring = nullptr;
uint32_t    g_ringOffset = 0, g_ringUsed = 0;
uint32_t    g_frame = 1;              // the one being made
uint32_t    g_label = 1;

const rsxVertexProgram* g_vertexProgram = nullptr;
void*                   g_vertexCode = nullptr;
uint32_t                g_rows = 0;       // the registers of its arrays
uint32_t                g_texRows = 0;
GfxShader*              g_presentShader = nullptr;

// Other threads make and destroy textures too.
CriticalSection g_lock;
bool            g_newTextures = false;
uint32_t        g_plain = 0;          // bytes of PLAIN_SHARE in use
uint32_t        g_kept = 0;           // bytes of KEEP_SHARE in use
struct Old
{
    void*    memory;
    uint32_t frame;      // the last that may use it
    int      tile;       // or -1
};
std::vector<Old> g_old;
VideoMemory      g_memory;            // who has what of the RSX's memory
uint8_t*         g_memoryStart = nullptr;

void SetDefaults()
{
    memset(g_samplerStates, 0, sizeof(g_samplerStates));
    g_samplerStates[GFX_SAMP_ADDRESSU] = g_samplerStates[GFX_SAMP_ADDRESSV] = 1;   // wrap
    g_samplerStates[GFX_SAMP_MAGFILTER] = g_samplerStates[GFX_SAMP_MINFILTER] = 1; // point
    memset(g_renderStates, 0, sizeof(g_renderStates));
    g_renderStates[GFX_RS_ZENABLE] = 1;
    g_renderStates[GFX_RS_ZFUNC] = 4;       // less or equal
    g_renderStates[GFX_RS_FILLMODE] = 3;    // solid
    g_renderStates[GFX_RS_ZWRITEENABLE] = 1;
    g_renderStates[GFX_RS_BLENDOP] = 1;     // add
    g_renderStates[GFX_RS_SRCBLEND] = 2;    // one
    g_renderStates[GFX_RS_DESTBLEND] = 1;   // zero
    g_renderStates[GFX_RS_CULLMODE] = 3;    // counterclockwise
    g_renderStates[GFX_RS_ALPHAFUNC] = 8;   // always
    g_renderStates[GFX_RS_COLORWRITEENABLE] = 0xf;
    g_statesDirty = true;
}

// ---- Waiting for the RSX ----

// The label holds the number of the last frame the RSX has finished.
uint32_t FinishedFrame() { return *(volatile u32*)gcmGetLabelAddress(LABEL); }

// Lets the threads that load go on meanwhile: they are the least urgent, so
// one that only asks over and over would keep them from running.
void Pause() { sysUsleep(50); }

// Has the RSX write down the time once it gets here. librsx's own function
// for this leaves the command unfinished.
void SendTimeStamp(uint32_t index)
{
    rsxSetWaitForIdle(g_context);            // makes room for a command and its number
    g_context->current[-2] = 1u << 18 | 0x1800;   // one number, NV4097_GET_REPORT
    g_context->current[-1] = 1u << 24 | index << 4;
}

void WaitForFrame(uint32_t frame)
{
    const int64_t start = Time_Ticks();
    g_waitingFor = "the RSX";
    while ((int32_t)(FinishedFrame() - frame) < 0)
        Pause();
    g_waitingFor = "nothing";
    g_statistics.waited += Time_Ticks() - start;
}

// Ends the frame for the ring's sake: everything asked for gets done.
void FinishAll()
{
    rsxSetWriteBackendLabel(g_context, LABEL, g_frame);
    rsxFlushBuffer(g_context);
    WaitForFrame(g_frame);
    ++g_frame;
    g_ringUsed = 0;
    // The other half gets used again: nothing sent before is there to stay.
    g_pixelDirty = true;
    g_sent.shader = false;
    rsxInvalidateVertexCache(g_context);
}

// ---- Video memory ----

// What is drawn into is laid out in tiles that suit the RSX's memory. Only
// the memory itself knows about it: everything else, the textures too, goes
// on as if the rows followed each other.
uint32_t g_tiles = 0;   // a bit for each in use; there are 15

uint32_t TilePitch(uint32_t width)
{
    const uint32_t pitch = gcmGetTiledPitchSize(width * 4);
    return pitch ? pitch : (width * 4 + 63) & ~63u;
}

uint32_t TileSize(uint32_t pitch, uint32_t height)
{
    const uint32_t rows = (height + GCM_TILE_LOCAL_ALIGN_HEIGHT - 1) & ~(uint32_t)(GCM_TILE_LOCAL_ALIGN_HEIGHT - 1);
    return (pitch * rows + GCM_TILE_ALIGN_SIZE - 1) & ~(uint32_t)(GCM_TILE_ALIGN_SIZE - 1);
}

// -1 if the memory has to stay as it is, which only makes it slower.
int MakeTile(uint32_t offset, uint32_t size, uint32_t pitch, uint8_t bank)
{
    if (gcmGetTiledPitchSize(pitch) != pitch || offset % GCM_TILE_ALIGN_OFFSET)
        return -1;
    for (int i = 0; i < 15; ++i) {
        if (g_tiles & 1u << i)
            continue;
        if (gcmSetTileInfo((u8)i, GCM_LOCATION_RSX, offset, size, pitch, GCM_COMPMODE_DISABLED, 0, bank) != 0 ||
            gcmBindTile((u8)i) != 0) {
            Log_Printf(g_engineLog, "PS3: no tiles for a picture");
            return -1;
        }
        g_tiles |= 1u << i;
        return i;
    }
    return -1;
}

void FreeTile(int tile)
{
    if (tile < 0)
        return;
    gcmUnbindTile((u8)tile);
    g_tiles &= ~(1u << tile);
}

// These two with g_lock held.
void* Take(uint32_t size, uint32_t align, uint32_t* offset)
{
    return g_memory.Take((size + 127) & ~127u, align, offset) ? g_memoryStart + *offset : nullptr;
}

void Give(void* memory)
{
    if (memory && !g_memory.Give((uint32_t)((uint8_t*)memory - g_memoryStart)))
        Log_Printf(g_engineLog, "ERROR: video memory at %p was given back twice", memory);
}

void FreeOld()
{
    ScopedLock lock(g_lock);
    const uint32_t finished = FinishedFrame();
    for (size_t i = 0; i < g_old.size();) {
        if ((int32_t)(finished - g_old[i].frame) >= 0) {
            FreeTile(g_old[i].tile);
            Give(g_old[i].memory);
            g_old[i] = g_old.back();
            g_old.pop_back();
        } else {
            ++i;
        }
    }
}

void* Allocate(uint32_t size, uint32_t* offset, uint32_t align = 128)
{
    for (int tries = 0;; ++tries) {
        bool waiting;
        {
            ScopedLock lock(g_lock);
            if (void* memory = Take(size, align, offset))
                return memory;
            waiting = !g_old.empty();
        }
        // Some may be on its way back.
        if (!waiting || tries == 30)
            return nullptr;
        if (pthread_equal(g_drawing, pthread_self()))
            FinishAll();
        else
            Thread_Sleep(5);
        FreeOld();
    }
}

// Room in this frame's half of the ring.
uint8_t* Room(uint32_t size, uint32_t align, uint32_t* offset)
{
    uint32_t at = (g_ringUsed + align - 1) & ~(align - 1);
    if (at + size > RING_HALF) {
        FinishAll();
        at = 0;
    }
    g_ringUsed = at + size;
    at += (g_frame & 1) * RING_HALF;
    *offset = g_ringOffset + at;
    return g_ring + at;
}

// ---- Shaders ----

// The game has few pixel shaders, so one can be told by what it works out,
// written down (see shaders/Shaders.cmake).
struct Working
{
    std::string one = "0", two = "0", result = "0", final = "0";
};

std::string Source(const GfxFragment& f)
{
    const std::string arg = f.numArgs ? f.args[0] : "";
    if (arg == "cVertexColor0")
        return "V";
    if (arg == "texture0")
        return "T";
    if (arg.compare(0, 14, "cColorConstant") == 0)
        return arg.substr(14);
    return "?";
}

std::string PixelName(const GfxShaderDesc& desc)
{
    Working w;
    for (int i = 0; i < desc.numFragments; ++i) {
        const GfxFragment& f = desc.fragments[i];
        if (!f.name)
            continue;
        const std::string name = f.name;
        if (name == "_fragTexCoordToRegister")
            continue;   // there is only one
        else if (name == "_fragChannel1FromOutColor")
            w.one = w.result;
        else if (name == "_fragChannel2FromOutColor")
            w.two = w.result;
        else if (name.compare(0, 17, "_fragChannel1From") == 0)
            w.one = Source(f);
        else if (name.compare(0, 17, "_fragChannel2From") == 0)
            w.two = Source(f);
        else if (name == "_fragChannel1ToOpRegister")
            w.result = w.one;
        else if (name == "_fragChannel2ToOpRegister")
            w.result = w.two;
        else if (name == "_fragModulateColors")
            // The constant always comes last.
            w.result = w.one.size() == 1 && w.one[0] >= '1' && w.one[0] <= '3' ? "(" + w.two + "*" + w.one + ")"
                                                                              : "(" + w.one + "*" + w.two + ")";
        else if (name == "_fragAddColors")
            w.result = "(" + w.one + "+" + w.two + ")";
        else if (name == "_fragLerpColors")
            w.result = std::string(1, f.args[0][strlen(f.args[0]) - 1]) + "(" + w.one + "," + w.two + ")";
        else if (name == "_fragOutputColor")
            w.final = w.result;
        else if (name == "_fragOutputChannel1")
            w.final = w.one;
        else if (name == "_fragOutputChannel2")
            w.final = w.two;
        else
            return "?" + name;
    }
    return w.final;
}

bool FindPixelShader(const char* name, GfxShader* shader)
{
    for (const Ps3PixelShader* s = kPs3PixelShaders; s->name; ++s) {
        if (strcmp(s->name, name) != 0)
            continue;
        const rsxFragmentProgram* program = (const rsxFragmentProgram*)s->program;
        shader->program = program;
        void* code = nullptr;
        u32 size = 0;
        rsxFragmentProgramGetUCode(program, &code, &size);
        shader->code = code;
        shader->codeSize = size;
        shader->textured = strchr(name, 'T') != nullptr;
        static const struct { const char* name; int reg; } kConstants[] = {
            { "color1", 0 }, { "color2", 1 }, { "color3", 2 }, { "params", 3 },
        };
        for (const auto& c : kConstants) {
            const rsxProgramConst* constant = rsxFragmentProgramGetConst(program, c.name);
            if (!constant || constant->index == 0xffffffff)
                continue;
            GfxShader::Constant out;
            out.places = rsxFragmentProgramGetConstOffsetTable(program, constant->index);
            out.reg = c.reg;
            shader->constants.push_back(out);
        }
        return true;
    }
    return false;
}

// Writes a copy of the shader with its constants, and sets it.
void SendPixelShader(const GfxShader* shader, const float (*constants)[4])
{
    uint32_t code[256];
    const uint32_t size = std::min(shader->codeSize, (uint32_t)sizeof(code));
    memcpy(code, shader->code, size);
    for (const GfxShader::Constant& c : shader->constants) {
        uint32_t words[4];
        memcpy(words, constants[c.reg], sizeof(words));
        for (uint32_t& w : words)
            w = w << 16 | w >> 16;   // how the RSX has its instructions
        for (uint32_t i = 0; i < c.places->num; ++i)
            memcpy((uint8_t*)code + c.places->offset[i], words, sizeof(words));
    }
    if (g_sent.shader && g_sent.program == shader->program && memcmp(g_sent.code, code, size) == 0)
        return;
    g_sent.shader = true;
    g_sent.program = shader->program;
    memcpy(g_sent.code, code, size);
    uint32_t offset;
    memcpy(Room(size, 64, &offset), code, size);
    rsxLoadFragmentProgramLocation(g_context, shader->program, offset, GCM_LOCATION_RSX);
}

// ---- States ----

uint16_t BlendFactor(uint32_t v)
{
    static const uint16_t kFactors[] = {
        GCM_ONE, GCM_ZERO, GCM_ONE, GCM_SRC_COLOR, GCM_ONE_MINUS_SRC_COLOR, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA,
        GCM_DST_ALPHA, GCM_ONE_MINUS_DST_ALPHA, GCM_DST_COLOR, GCM_ONE_MINUS_DST_COLOR, GCM_SRC_ALPHA_SATURATE,
    };
    return v < sizeof(kFactors) / sizeof(kFactors[0]) ? kFactors[v] : (uint16_t)GCM_ONE;
}

void SendStates()
{
    if (!g_statesDirty)
        return;
    g_statesDirty = false;
    const uint32_t* s = g_renderStates;
    // Without a look at the depth where it makes no difference (8: always).
    const bool depth = s[GFX_RS_ZENABLE] && (s[GFX_RS_ZWRITEENABLE] || s[GFX_RS_ZFUNC] != 8);
    rsxSetDepthTestEnable(g_context, depth ? GCM_TRUE : GCM_FALSE);
    rsxSetDepthFunc(g_context, GCM_NEVER + (std::min(8u, std::max(1u, s[GFX_RS_ZFUNC])) - 1));   // the same order
    // Direct3D writes no depth without the test.
    rsxSetDepthWriteEnable(g_context, s[GFX_RS_ZENABLE] && s[GFX_RS_ZWRITEENABLE] ? GCM_TRUE : GCM_FALSE);
    rsxSetBlendEnable(g_context, s[GFX_RS_ALPHABLENDENABLE] ? GCM_TRUE : GCM_FALSE);
    const uint16_t from = BlendFactor(s[GFX_RS_SRCBLEND]), to = BlendFactor(s[GFX_RS_DESTBLEND]);
    rsxSetBlendFunc(g_context, from, to, from, to);
    const uint16_t op = s[GFX_RS_BLENDOP] == 2 ? GCM_FUNC_SUBTRACT
                        : s[GFX_RS_BLENDOP] == 3 ? GCM_FUNC_REVERSE_SUBTRACT
                        : GCM_FUNC_ADD;   // the game uses no others
    rsxSetBlendEquation(g_context, op, op);
    rsxSetFrontFace(g_context, GCM_FRONTFACE_CW);
    if (s[GFX_RS_CULLMODE] == 2 || s[GFX_RS_CULLMODE] == 3) {
        rsxSetCullFace(g_context, s[GFX_RS_CULLMODE] == 3 ? GCM_CULL_BACK : GCM_CULL_FRONT);
        rsxSetCullFaceEnable(g_context, GCM_TRUE);
    } else {
        rsxSetCullFaceEnable(g_context, GCM_FALSE);
    }
    const uint32_t write = s[GFX_RS_COLORWRITEENABLE];
    rsxSetColorMask(g_context, (write & 1 ? GCM_COLOR_MASK_R : 0) | (write & 2 ? GCM_COLOR_MASK_G : 0) |
                               (write & 4 ? GCM_COLOR_MASK_B : 0) | (write & 8 ? GCM_COLOR_MASK_A : 0));
}

uint8_t Wrap(uint32_t address)
{
    return address == 1 ? GCM_TEXTURE_REPEAT : address == 2 ? GCM_TEXTURE_MIRRORED_REPEAT : GCM_TEXTURE_CLAMP_TO_EDGE;
}

void SendTexture(const GfxTexture* t, uint32_t filterMin, uint32_t filterMag, uint32_t wrapU, uint32_t wrapV)
{
    if (!t || !t->memory) {
        memset(&g_sent.texture, 0, sizeof(g_sent.texture));
        rsxTextureControl(g_context, 0, GCM_FALSE, 0, 0, GCM_TEXTURE_MAX_ANISO_1);
        return;
    }
    Sent::Texture now;
    memset(&now, 0, sizeof(now));
    now.offset = t->offset;
    now.pitch = t->pitch;
    now.width = t->realWidth;
    now.height = t->realHeight;
    now.filterMin = filterMin;
    now.filterMag = filterMag;
    now.wrapU = wrapU;
    now.wrapV = wrapV;
    now.format = t->format;
    if (memcmp(&now, &g_sent.texture, sizeof(now)) == 0)
        return;
    g_sent.texture = now;
    gcmTexture texture;
    memset(&texture, 0, sizeof(texture));
    texture.format = t->format | GCM_TEXTURE_FORMAT_LIN;
    texture.mipmap = 1;
    texture.dimension = GCM_TEXTURE_DIMS_2D;
    texture.cubemap = GCM_FALSE;
    texture.remap = (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
                    (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
                    (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
                    (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
                    (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
                    (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
                    (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
                    (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT);
    texture.width = (uint16_t)t->realWidth;
    texture.height = (uint16_t)t->realHeight;
    texture.depth = 1;
    texture.location = GCM_LOCATION_RSX;
    texture.pitch = t->pitch;
    texture.offset = t->offset;
    rsxLoadTexture(g_context, 0, &texture);
    rsxTextureControl(g_context, 0, GCM_TRUE, 0, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
    rsxTextureFilter(g_context, 0, 0, filterMin >= 2 ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST,
                     filterMag >= 2 ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
    rsxTextureWrapMode(g_context, 0, Wrap(wrapU), Wrap(wrapV), GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
}

void SendScissor(const Rect& v)
{
    if (memcmp(&g_sent.scissor, &v, sizeof(v)) == 0)
        return;
    g_sent.scissor = v;
    rsxSetScissor(g_context, (u16)v.x, (u16)v.y, (u16)v.width, (u16)v.height);
}

void SendViewport(const Rect& v)
{
    if (g_sent.viewport && memcmp(&g_sent.rect, &v, sizeof(v)) == 0) {
        SendScissor(v);
        return;
    }
    g_sent.viewport = true;
    g_sent.rect = v;
    const float scale[4] = { (float)v.width * 0.5f, (float)v.height * -0.5f, 1.0f, 0.0f };
    const float offset[4] = { (float)v.x + (float)v.width * 0.5f + 0.5f, (float)v.y + (float)v.height * 0.5f + 0.5f,
                              0.0f, 0.0f };
    rsxSetViewport(g_context, (u16)v.x, (u16)v.y, (u16)v.width, (u16)v.height, 0.0f, 1.0f, scale, offset);
    memset(&g_sent.scissor, 0, sizeof(g_sent.scissor));
    SendScissor(v);
}

// ---- Targets ----

GfxTexture* Target() { return g_target ? g_target : g_backBuffer; }

// Direct3D keeps one depth buffer for every target; so does this.
void SendSurface(uint32_t offset, uint32_t pitch, uint32_t width, uint32_t height)
{
    if (width > g_depthWidth || height > g_depthHeight) {
        FinishAll();
        const uint32_t w = std::max(width, g_depthWidth), h = std::max(height, g_depthHeight);
        if (g_depth) {
            ScopedLock lock(g_lock);
            FreeTile(g_depthTile);
            Give(g_depth);
        }
        g_depthPitch = TilePitch(w);
        const uint32_t size = TileSize(g_depthPitch, h);
        g_depth = Allocate(size, &g_depthOffset, GCM_TILE_ALIGN_OFFSET);
        ScopedLock lock(g_lock);
        g_depthTile = g_depth ? MakeTile(g_depthOffset, size, g_depthPitch, 2) : -1;
        g_depthWidth = w;
        g_depthHeight = h;
    }
    gcmSurface surface;
    memset(&surface, 0, sizeof(surface));
    surface.type = GCM_SURFACE_TYPE_LINEAR;
    surface.antiAlias = GCM_SURFACE_CENTER_1;
    surface.colorFormat = GCM_SURFACE_A8R8G8B8;
    surface.colorTarget = GCM_SURFACE_TARGET_0;
    surface.colorOffset[0] = offset;
    surface.colorPitch[0] = pitch;
    for (int i = 0; i < GCM_MAX_MRT_COUNT; ++i) {
        surface.colorLocation[i] = GCM_LOCATION_RSX;
        if (i > 0)
            surface.colorPitch[i] = 64;
    }
    surface.depthFormat = GCM_SURFACE_ZETA_Z24S8;
    surface.depthLocation = GCM_LOCATION_RSX;
    surface.depthOffset = g_depthOffset;
    surface.depthPitch = g_depthPitch;
    surface.width = (u16)width;
    surface.height = (u16)height;
    rsxSetSurface(g_context, &surface);
}

bool BindTarget()
{
    GfxTexture* target = Target();
    if (!target || !target->memory)
        return false;
    if (g_boundTarget == target)
        return true;
    SendSurface(target->offset, target->pitch, target->realWidth, target->realHeight);
    g_boundTarget = target;
    g_newTextures = true;   // the one drawn into before may be drawn with now
    if (!target->cleared) {
        // It starts black.
        target->cleared = true;
        SendViewport(Rect{ 0, 0, target->realWidth, target->realHeight });
        rsxSetColorMask(g_context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
        rsxSetClearColor(g_context, 0);
        rsxClearSurface(g_context, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
        g_statesDirty = true;
    }
    return true;
}

GfxTexture* NewTarget(uint32_t width, uint32_t height)
{
    GfxTexture* t = new GfxTexture;
    t->width = t->realWidth = width;
    t->height = t->realHeight = height;
    t->pitch = TilePitch(width);
    t->format = GCM_TEXTURE_FORMAT_A8R8G8B8;
    t->target = true;
    const uint32_t size = TileSize(t->pitch, height);
    t->memory = Allocate(size, &t->offset, GCM_TILE_ALIGN_OFFSET);
    if (!t->memory) {
        delete t;
        return nullptr;
    }
    ScopedLock lock(g_lock);
    t->tile = MakeTile(t->offset, size, t->pitch, 0);
    return t;
}

// Half as wide and high, each pixel the middle of four.
void Halve(std::vector<uint8_t>* pixels, uint32_t* width, uint32_t* height)
{
    const uint32_t w = std::max(1u, *width / 2), h = std::max(1u, *height / 2), from = *width * 4;
    uint8_t* out = pixels->data();
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const uint8_t* a = pixels->data() + (size_t)std::min(y * 2, *height - 1) * from + std::min(x * 2, *width - 1) * 4;
            const uint32_t right = x * 2 + 1 < *width ? 4 : 0, below = y * 2 + 1 < *height ? from : 0;
            for (int c = 0; c < 4; ++c)
                *out++ = (uint8_t)((a[c] + a[c + right] + a[c + below] + a[c + right + below] + 2) / 4);
        }
    }
    pixels->resize((size_t)w * h * 4);
    *width = w;
    *height = h;
}

void SendConstants(const float* rows, const float* texRows)
{
    if (!g_sent.constants || memcmp(g_sent.rows, rows, sizeof(g_sent.rows)) != 0) {
        memcpy(g_sent.rows, rows, sizeof(g_sent.rows));
        rsxLoadVertexProgramParameterBlock(g_context, g_rows, 4, rows);
    }
    if (!g_sent.constants || memcmp(g_sent.texRows, texRows, sizeof(g_sent.texRows)) != 0) {
        memcpy(g_sent.texRows, texRows, sizeof(g_sent.texRows));
        rsxLoadVertexProgramParameterBlock(g_context, g_texRows, 2, texRows);
    }
    g_sent.constants = true;
}

// No elements: the shader gets (0, 0, 0, 1).
void SendAttribute(uint8_t index, uint32_t offset, uint8_t stride, uint8_t elements, uint8_t type)
{
    Sent::Attribute& a = g_sent.attributes[index];
    if (a.offset == offset && a.stride == stride && a.elements == elements && a.type == type)
        return;
    a.offset = offset;
    a.stride = stride;
    a.elements = elements;
    a.type = type;
    rsxBindVertexArrayAttrib(g_context, index, 0, offset, stride, elements, type, GCM_LOCATION_RSX);
}

// Everything the RSX can be told that this depends on.
void SendAll()
{
    memset(&g_sent, 0, sizeof(g_sent));
    g_statesDirty = g_pixelDirty = true;
    g_boundTarget = nullptr;
    SendTimeStamp((g_frame & 1) * 2);
    rsxLoadVertexProgram(g_context, g_vertexProgram, g_vertexCode);
    rsxSetTransformBranchBits(g_context, 0);
    rsxSetUserClipPlaneControl(g_context, 0, 0, 0, 0, 0, 0);
    rsxSetZMinMaxControl(g_context, GCM_TRUE, GCM_FALSE, GCM_FALSE);
    rsxSetShadeModel(g_context, GCM_SHADE_MODEL_SMOOTH);
    rsxSetFrontPolygonMode(g_context, GCM_POLYGON_MODE_FILL);
    rsxSetBackPolygonMode(g_context, GCM_POLYGON_MODE_FILL);
    rsxSetPolygonOffsetFillEnable(g_context, GCM_FALSE);
    rsxSetPolygonOffsetLineEnable(g_context, GCM_FALSE);
    rsxSetPolygonSmoothEnable(g_context, GCM_FALSE);
    rsxSetCylindricalWrap(g_context, 0);
    rsxSetTwoSideLightEnable(g_context, GCM_FALSE);
    rsxSetPointSpriteControl(g_context, GCM_FALSE, 0, 0);
    rsxSetPointSize(g_context, 1.0f);
    rsxSetRestartIndexEnable(g_context, GCM_FALSE);
    rsxSetFrequencyDividerOperation(g_context, 0);
    rsxSetAntialiasingControl(g_context, GCM_FALSE, GCM_FALSE, GCM_FALSE, 0xffff);
    rsxSetColorMaskMrt(g_context, 0);
    rsxSetBlendEnableMrt(g_context, GCM_FALSE, GCM_FALSE, GCM_FALSE);
    rsxSetBlendColor(g_context, 0, 0);
    rsxSetLogicOpEnable(g_context, GCM_FALSE);
    rsxSetDitherEnable(g_context, GCM_FALSE);
    rsxSetFragmentProgramGammaEnable(g_context, GCM_FALSE);
    rsxSetAlphaTestEnable(g_context, GCM_FALSE);   // the game never asks for it
    rsxSetStencilTestEnable(g_context, GCM_FALSE);
    rsxSetTwoSidedStencilTestEnable(g_context, GCM_FALSE);
    rsxSetStencilMask(g_context, 0xff);
    rsxSetDepthBoundsTestEnable(g_context, GCM_FALSE);
    rsxSetZCullEnable(g_context, GCM_FALSE, GCM_FALSE);
    for (uint8_t i = 0; i < 16; ++i)
        rsxTextureControl(g_context, i, GCM_FALSE, 0, 0, GCM_TEXTURE_MAX_ANISO_1);
    for (uint8_t i = 0; i < 4; ++i)
        rsxVertexTextureControl(g_context, i, GCM_FALSE, 0, 0);
    for (uint8_t i = 0; i < 16; ++i) {
        g_sent.attributes[i].type = GCM_VERTEX_DATA_TYPE_F32;
        rsxBindVertexArrayAttrib(g_context, i, 0, 0, 0, 0, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    }
    // This half of the ring held something else until now.
    rsxInvalidateVertexCache(g_context);
    rsxInvalidateTextureCache(g_context, GCM_INVALIDATE_TEXTURE);
}

void OnFlip(const u32) { g_flipsDone = g_flipsDone + 1; }
void OnError(const u32 error) { g_error = error ? error : 0xffffffff; }

// What the frames took, as only the console itself can tell: a line now and
// then and for each new level, and one for each slow frame. They are only
// written together, as writing takes time too.
void CountFrame()
{
    enum { EVERY = 600 };
    Statistics& s = g_statistics;
    const int64_t now = Time_Ticks(), took = now - s.start;
    const double ms = 1000.0 / (double)Time_TicksPerSecond();
    // The engine first waits until it is time for the frame.
    const int64_t yield = g_lastYield, idle = yield > s.start && yield < now ? yield - s.start : 0;
    const int64_t worked = took - idle - s.waited;
    char name[sizeof(g_nextName)] = "";
    {
        ScopedLock lock(g_lock);
        memcpy(name, g_nextName, sizeof(name));
        g_nextName[0] = 0;
    }
    const uint32_t sound = Ps3Sound_TakeTicks();
    s.start = now;
    if (!s.first)
        s.first = now;
    if (took * ms < 1000.0) {   // else it was loading
        s.sumFrame += took;
        s.sumWaited += s.waited;
        s.sumWorked += worked;
        s.sumSound += sound;
        s.longest = std::max(s.longest, took);
        ++s.frames;
        // The frame before this one is finished (see Gfx_Present).
        const u32 index = ((g_frame - 1) & 1) * 2;
        const u64 from = gcmGetTimeStamp(index), to = gcmGetTimeStamp(index + 1);
        uint64_t rsx = 0;
        if (to > from && to - from < 1000000000ull) {
            rsx = to - from;
            s.sumRsx += rsx;
            ++s.rsxFrames;
        }
        if (took * ms > 20.0) {
            if (s.numSlow < Statistics::MAX_SLOW)
                s.slow[s.numSlow] = SlowFrame{ (float)((now - s.first) * ms / 1000.0), (float)(took * ms), (float)(worked * ms),
                                               (float)(s.waited * ms), (float)((double)rsx / 1e6), (float)(sound * ms), s.draws - s.drawsBefore };
            ++s.numSlow;
        }
    }
    s.waited = 0;
    s.drawsBefore = s.draws;
    if (s.frames < EVERY && !(name[0] && s.frames))
        return;
    char text[320];
    snprintf(text, sizeof(text), "PS3: %s: %u frames, %.1f ms each (longest %.1f), %.1f ms of it work, %.1f ms waiting for the RSX, RSX %.1f ms, sound %.1f ms, %u draws, %u slow",
             g_framesName, (unsigned)s.frames, (double)s.sumFrame * ms / s.frames, (double)s.longest * ms,
             (double)s.sumWorked * ms / s.frames, (double)s.sumWaited * ms / s.frames,
             s.rsxFrames ? (double)s.sumRsx / 1e6 / s.rsxFrames : 0.0, (double)s.sumSound * ms / s.frames, (unsigned)(s.draws / s.frames), (unsigned)s.numSlow);
    Log_Printf(g_engineLog, "%s", text);
    for (uint32_t i = 0; i < std::min(s.numSlow, (uint32_t)Statistics::MAX_SLOW); ++i) {
        const SlowFrame& f = s.slow[i];
        snprintf(text, sizeof(text), "PS3:   after %.1f s: %.1f ms, %.1f work, %.1f waiting, RSX %.1f for the one before, sound %.1f, %u draws",
                 f.seconds, f.took, f.worked, f.waited, f.rsx, f.sound, (unsigned)f.draws);
        Log_Printf(g_engineLog, "%s", text);
    }
    if (name[0])
        memcpy(g_framesName, name, sizeof(name));
    s = Statistics();
    s.start = Time_Ticks();   // the writing doesn't count
}

} // namespace

// ---- The device ----

bool Gfx_Open(void*, uint32_t width, uint32_t height, GfxInfo* info, char* error, size_t errorSize)
{
    g_drawing = g_mainThread = pthread_self();
    info->name = "RSX";
    info->maxTextureWidth = info->maxTextureHeight = 4096;
    info->maxSimultaneousTextures = 16;
    if (g_context) {
        // The game opens its device twice; the RSX can only be opened once.
        g_backBuffer = NewTarget(width, height);
        if (!g_backBuffer) {
            snprintf(error, errorSize, "Not enough video memory");
            return false;
        }
        g_viewport = Rect{ 0, 0, width, height };
        SetDefaults();
        g_open = true;
        return true;
    }
    g_host = memalign(1024 * 1024, HOST_SIZE);
    if (!g_host || rsxInit(&g_context, COMMAND_SIZE, HOST_SIZE, g_host) != 0) {
        snprintf(error, errorSize, "The RSX can't be used");
        return false;
    }
    gcmConfiguration memory;
    gcmGetConfiguration(&memory);
    g_memoryStart = (uint8_t*)memory.localAddress;
    g_memory.Start((memory.localSize - 4096) & ~127u);   // as much as PSL1GHT uses
    const Ps3Video& mode = Ps3Video_Mode();
    videoConfiguration video;
    memset(&video, 0, sizeof(video));
    video.resolution = (u8)mode.id;
    video.format = VIDEO_BUFFER_FORMAT_XRGB;
    video.pitch = mode.width * 4;
    if (videoConfigure(0, &video, nullptr, 0) != 0) {
        snprintf(error, errorSize, "The television's mode can't be set");
        return false;
    }
    *(volatile u32*)gcmGetLabelAddress(LABEL) = 0;
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    gcmSetFlipHandler(OnFlip);
    gcmSetGraphicsHandler(OnError);
    g_shownPitch = mode.width * 4;
    bool enough = true;
    for (int i = 0; i < NUM_SHOWN; ++i) {
        g_shown[i].memory = Allocate(g_shownPitch * mode.height, &g_shown[i].offset);
        enough = enough && g_shown[i].memory;
        if (enough) {
            memset(g_shown[i].memory, 0, g_shownPitch * mode.height);
            gcmSetDisplayBuffer((u8)i, g_shown[i].offset, g_shownPitch, mode.width, mode.height);
        }
    }
    g_ring = (uint8_t*)Allocate(RING_HALF * 2, &g_ringOffset);
    g_backBuffer = NewTarget(width, height);
    if (!enough || !g_ring || !g_backBuffer) {
        snprintf(error, errorSize, "Not enough video memory");
        return false;
    }
    g_viewport = Rect{ 0, 0, width, height };

    g_vertexProgram = (const rsxVertexProgram*)kPs3VertexShader;
    u32 size = 0;
    rsxVertexProgramGetUCode(g_vertexProgram, &g_vertexCode, &size);
    const rsxProgramConst* rows = rsxVertexProgramGetConst(g_vertexProgram, "rows[0]");
    const rsxProgramConst* texRows = rsxVertexProgramGetConst(g_vertexProgram, "texRows[0]");
    g_presentShader = new GfxShader;
    if (!rows || !texRows || !FindPixelShader("T", g_presentShader)) {
        snprintf(error, errorSize, "The shaders are not as expected");
        return false;
    }
    g_rows = rows->index + g_vertexProgram->const_start;
    g_texRows = texRows->index + g_vertexProgram->const_start;
    SetDefaults();
    SendAll();
    g_open = true;
    return true;
}

void Gfx_Close()
{
    if (!g_open)
        return;
    g_drawing = pthread_self();
    FinishAll();
    g_open = false;
    g_target = g_texture = nullptr;
    GfxTexture* picture = g_backBuffer;
    g_backBuffer = nullptr;
    Gfx_DestroyTexture(picture);
}

// Not Gfx_Close: the game closes its device in the middle too.
void Ps3Graphics_End()
{
    if (!g_context)
        return;
    g_open = false;
    if (g_flipsAsked)
        gcmSetWaitFlip(g_context);
    rsxSetWriteBackendLabel(g_context, LABEL, g_frame);
    rsxFlushBuffer(g_context);
    const int64_t limit = Time_Ticks() + Time_TicksPerSecond();
    while (((int32_t)(FinishedFrame() - g_frame) < 0 || g_flipsDone != g_flipsAsked) && Time_Ticks() < limit)
        Pause();
    if (Time_Ticks() >= limit)
        Log_Printf(g_engineLog, "PS3: the RSX did not finish");
    gcmSetFlipHandler(nullptr);
    gcmSetGraphicsHandler(nullptr);
    g_context = nullptr;
}

uint32_t Ps3Graphics_Pictures() { return g_flipsAsked; }
bool Ps3Graphics_Behind() { return g_context && (int32_t)(FinishedFrame() - (g_frame - 1)) < 0; }
uint32_t Ps3Graphics_Error() { return g_error; }

void Ps3Graphics_Report()
{
    if (!g_context)
        return;
    const gcmControlRegister* control = gcmGetControlRegister();
    Log_Printf(g_engineLog, "PS3:   frame %u, the RSX finished %u; commands up to %x, read up to %x; %u pictures asked for, %u shown",
               (unsigned)g_frame, (unsigned)FinishedFrame(), (unsigned)control->put, (unsigned)control->get,
               (unsigned)g_flipsAsked, (unsigned)g_flipsDone);
    Log_Printf(g_engineLog, "PS3:   waiting for %s; %s draws; error %x", g_waitingFor,
               g_drawing == 0 ? "no one" : pthread_equal(g_drawing, g_mainThread) ? "the game" : "the loading picture", (unsigned)g_error);
}

bool Gfx_CanReset() { return true; }

bool Gfx_Reset(uint32_t width, uint32_t height)
{
    if (!g_open)
        return false;
    if (g_backBuffer->width != width || g_backBuffer->height != height) {
        GfxTexture* fresh = NewTarget(width, height);
        if (!fresh)
            return false;
        GfxTexture* old = g_backBuffer;
        g_target = nullptr;
        g_backBuffer = fresh;
        g_viewport = Rect{ 0, 0, width, height };
        Gfx_DestroyTexture(old);
    }
    return true;
}

void Gfx_BeginScene() {}
void Gfx_EndScene() {}

bool Gfx_Present()
{
    if (!g_open)
        return false;
    g_drawing = pthread_self();
    const Ps3Video& mode = Ps3Video_Mode();
    if (BindTarget())   // so that a new back buffer is black
        SendSurface(g_shown[g_next].offset, g_shownPitch, mode.width, mode.height);
    g_boundTarget = nullptr;
    SendViewport(Rect{ 0, 0, mode.width, mode.height });
    rsxSetDepthTestEnable(g_context, GCM_FALSE);
    rsxSetDepthWriteEnable(g_context, GCM_FALSE);
    rsxSetBlendEnable(g_context, GCM_FALSE);
    rsxSetCullFaceEnable(g_context, GCM_FALSE);
    rsxSetColorMask(g_context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
    g_statesDirty = true;
    rsxInvalidateTextureCache(g_context, GCM_INVALIDATE_TEXTURE);
    const uint32_t filter = mode.width == g_backBuffer->width && mode.height == g_backBuffer->height ? 1 : 2;
    SendTexture(g_backBuffer, filter, filter, 3, 3);
    SendPixelShader(g_presentShader, g_pixelConstants);
    g_pixelDirty = true;
    // Half a pixel back: here a pixel's centre should be its centre.
    const float dx = -1.0f / (float)mode.width, dy = 1.0f / (float)mode.height;
    const float rows[16] = { 2, 0, 0, -1 + dx,  0, -2, 0, 1 + dy,  0, 0, 0, 0,  0, 0, 0, 1 };
    const float texRows[8] = { 1, 0, 0, 0,  0, 1, 0, 0 };
    SendConstants(rows, texRows);
    for (uint8_t i = 0; i < 16; ++i)
        if (i != GCM_VERTEX_ATTRIB_POS && i != GCM_VERTEX_ATTRIB_TEX0)
            SendAttribute(i, 0, 0, 0, GCM_VERTEX_DATA_TYPE_F32);
    // The texture coordinates of its corners are the corners too.
    static const float kCorners[16] = { 0, 0, 0, 0,  1, 0, 1, 0,  0, 1, 0, 1,  1, 1, 1, 1 };
    SendAttribute(GCM_VERTEX_ATTRIB_POS, 0, 16, 2, GCM_VERTEX_DATA_TYPE_F32);
    SendAttribute(GCM_VERTEX_ATTRIB_TEX0, 0, 16, 2, GCM_VERTEX_DATA_TYPE_F32);
    rsxDrawInlineVertexArray(g_context, GCM_TYPE_TRIANGLE_STRIP, 16, kCorners);

    SendTimeStamp((g_frame & 1) * 2 + 1);
    rsxSetWriteBackendLabel(g_context, LABEL, g_frame);
    // The picture before has to be on the screen first. The RSX waits for
    // that itself, and then goes on with the next frame.
    if (g_flipsAsked)
        gcmSetWaitFlip(g_context);
    gcmSetFlip(g_context, (u8)g_next);
    rsxFlushBuffer(g_context);
    ++g_flipsAsked;
    g_next = (g_next + 1) % NUM_SHOWN;

    // The next frame gets the half of the ring the one before this had.
    WaitForFrame(g_frame - 1);
    // No more than one picture may wait, or the game would answer late.
    const int64_t start = Time_Ticks(), limit = Time_TicksPerSecond() / 10;
    while ((int32_t)(g_flipsAsked - g_flipsDone) > 1 && Time_Ticks() - start < limit)
        Pause();
    g_statistics.waited += Time_Ticks() - start;
    CountFrame();
    ++g_frame;
    g_ringUsed = 0;
    FreeOld();
    SendAll();
    return false;
}

bool Gfx_TexturesWaiting() { return false; }

void Gfx_NameFrames(const char* name)
{
    ScopedLock lock(g_lock);
    snprintf(g_nextName, sizeof(g_nextName), "%s", name);
}

// Any thread may write commands, if it is the only one. The game calls this
// before the loading picture's thread starts, and that one when it ends.
// In between the game must not write any (see Allocate), not even before
// the other thread's first ones.
void Gfx_ReleaseThread() { g_drawing = pthread_equal(pthread_self(), g_mainThread) ? 0 : g_mainThread; }

// ---- Drawing ----

void Gfx_Clear(bool target, bool depth, uint32_t argb)
{
    if (!g_open || !BindTarget())
        return;
    g_drawing = pthread_self();
    // Direct3D clears the viewport, whatever the write states are.
    SendViewport(g_viewport);
    u32 what = 0;
    if (target) {
        rsxSetColorMask(g_context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
        rsxSetClearColor(g_context, argb);
        what |= GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A;
    }
    if (depth) {
        rsxSetDepthWriteEnable(g_context, GCM_TRUE);
        rsxSetClearDepthStencil(g_context, 0xffffff00);
        what |= GCM_CLEAR_Z | GCM_CLEAR_S;
    }
    if (what)
        rsxClearSurface(g_context, what);
    g_statesDirty = true;
}

void Gfx_SetTarget(GfxTexture* texture)
{
    g_target = texture;
    if (const GfxTexture* target = Target())
        g_viewport = Rect{ 0, 0, target->width, target->height };   // as Direct3D does
}

void Gfx_SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    const GfxTexture* target = Target();
    if (target && (x + width > target->width || y + height > target->height))
        return;   // Direct3D refuses it
    g_viewport = Rect{ x, y, width, height };
}

void Gfx_SetScissor(const GfxArea* area)
{
    g_scissorOn = area != nullptr;
    if (area)
        g_scissor = Rect{ area->x, area->y, area->width, area->height };
}

void Gfx_SetTexture(GfxTexture* texture) { g_texture = texture; }

void Gfx_SetSamplerState(GfxSamplerState state, uint32_t value) { g_samplerStates[state] = value; }

void Gfx_SetRenderState(GfxRenderState state, uint32_t value)
{
    if (g_renderStates[state] != value) {
        g_renderStates[state] = value;
        g_statesDirty = true;
    }
}

void Gfx_SetVertexConstants(uint32_t reg, const float* values, uint32_t count)
{
    if (reg + count <= NUM_VERTEX_CONSTANTS)
        memcpy(g_vertexConstants[reg], values, sizeof(float) * 4 * count);
}

void Gfx_SetPixelConstants(uint32_t reg, const float* values, uint32_t count)
{
    if (reg + count <= NUM_PIXEL_CONSTANTS && memcmp(g_pixelConstants[reg], values, sizeof(float) * 4 * count) != 0) {
        memcpy(g_pixelConstants[reg], values, sizeof(float) * 4 * count);
        g_pixelDirty = true;
    }
}

namespace {

void DropCopy(GfxBuffer* b)
{
    if (!b->kept)
        return;
    ScopedLock lock(g_lock);
    g_old.push_back(Old{ b->kept, g_frame, -1 });
    g_kept -= b->keptSize;
    b->kept = nullptr;
    b->keptSize = 0;
}

// A copy that stays, if the buffer seems to; else it goes into the ring for
// each frame, which takes the processor's time.
bool KeepCopy(GfxBuffer* b, uint32_t need)
{
    if (b->changed || b->locked) {
        b->changed = false;
        b->still = 0;
        DropCopy(b);
    } else if (b->seen != g_frame) {
        ++b->still;
    }
    b->seen = g_frame;
    if (need < KEEP_FROM || b->still < KEEP_AFTER)
        return false;
    if (b->keptSize < need) {
        DropCopy(b);
        ScopedLock lock(g_lock);
        if (g_kept + need > KEEP_SHARE)
            return false;
        void* memory = Take(need, 128, &b->keptOffset);
        if (!memory)
            return false;
        memcpy(memory, b->data.data(), need);
        b->kept = memory;
        b->keptSize = need;
        g_kept += need;
        rsxInvalidateVertexCache(g_context);
    }
    b->offset = b->keptOffset;
    b->copied = b->keptSize;
    b->frame = g_frame;
    return true;
}

// The attribute of the vertex shader an element is, or -1.
int Attribute(const GfxElement& e)
{
    if (e.usage == GFX_USAGE_POSITION)
        return GCM_VERTEX_ATTRIB_POS;
    if (e.usage == GFX_USAGE_COLOR)
        return GCM_VERTEX_ATTRIB_COLOR0;
    if (e.usage == GFX_USAGE_TEXCOORD && e.usageIndex == 0)
        return GCM_VERTEX_ATTRIB_TEX0;
    return -1;
}

// Whether the vertices can be sent with the commands: all numbers, in the
// order of the attributes, with nothing between them.
bool GoAlong(uint32_t count)
{
    const std::vector<GfxElement>& elements = g_layout->elements;
    if (elements.empty() || elements[0].stream >= NUM_STREAMS)
        return false;
    const Stream& s = g_streams[elements[0].stream];
    uint32_t at = 0;
    int last = -1;
    for (const GfxElement& e : elements) {
        const int index = Attribute(e);
        if (e.stream != elements[0].stream || e.format == GFX_COLOR || e.offset != at || index <= last)
            return false;
        last = index;
        at += (e.format + 1) * 4;
    }
    return at == s.stride && count * s.stride <= INLINE_BYTES && count * s.stride <= s.buffer->data.size();
}

} // namespace

void Gfx_Draw(GfxPrimitive primitive, uint32_t primitiveCount)
{
    if (!g_open || !primitiveCount || !g_layout || !g_vertexShader || !g_pixelShader || !g_pixelShader->program)
        return;
    g_drawing = pthread_self();
    static const uint32_t kTypes[] = { GCM_TYPE_TRIANGLES, GCM_TYPE_TRIANGLE_FAN, GCM_TYPE_TRIANGLE_STRIP,
                                       GCM_TYPE_TRIANGLES, GCM_TYPE_POINTS, GCM_TYPE_LINES };
    const uint32_t n = primitiveCount;
    const uint32_t counts[] = { n * 3, n + 2, n + 2, n * 3, n, n * 2 };
    const uint32_t count = counts[primitive];

    for (const GfxElement& e : g_layout->elements)
        if (e.stream < NUM_STREAMS && !g_streams[e.stream].buffer)
            return;
    ++g_statistics.draws;
    // The vertices first: if the ring is full, everything before is done.
    const bool along = GoAlong(count);
    for (int pass = 0; pass < 2 && !along; ++pass) {
        const uint32_t frame = g_frame;
        for (const GfxElement& e : g_layout->elements) {
            if (e.stream >= NUM_STREAMS)
                continue;
            const Stream& s = g_streams[e.stream];
            GfxBuffer* b = s.buffer;
            const uint32_t need = std::min((uint32_t)b->data.size(), count * s.stride);
            if (b->frame == g_frame && b->copied >= need)
                continue;
            if (KeepCopy(b, need))
                continue;
            if (need > RING_HALF / 2)
                return;
            memcpy(Room(need, 16, &b->offset), b->data.data(), need);
            b->copied = need;
            b->frame = g_frame;
        }
        if (g_frame == frame)
            break;
    }
    if (!BindTarget())
        return;
    SendViewport(g_viewport);
    if (g_scissorOn)
        SendScissor(g_scissor);
    SendStates();
    if (g_newTextures) {
        g_newTextures = false;
        rsxInvalidateTextureCache(g_context, GCM_INVALIDATE_TEXTURE);
    }
    if (g_pixelShader->textured)
        SendTexture(g_texture, g_samplerStates[GFX_SAMP_MINFILTER], g_samplerStates[GFX_SAMP_MAGFILTER],
                    g_samplerStates[GFX_SAMP_ADDRESSU], g_samplerStates[GFX_SAMP_ADDRESSV]);
    if (g_pixelDirty) {
        g_pixelDirty = false;
        SendPixelShader(g_pixelShader, g_pixelConstants);
    }
    static const float kIdentity[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
    SendConstants(g_vertexConstants[0], g_vertexShader->texGen < 0 ? kIdentity[0]
                                                                   : g_vertexConstants[28 + g_vertexShader->texGen * 2]);
    bool used[16] = {};
    for (const GfxElement& e : g_layout->elements) {
        const int index = Attribute(e);
        if (index < 0)
            continue;   // no shader looks at the others
        const Stream& s = g_streams[e.stream];
        const bool color = e.format == GFX_COLOR;
        used[index] = true;
        SendAttribute((uint8_t)index, along ? 0 : s.buffer->offset + e.offset, (u8)s.stride,
                      color ? 4 : (u8)(e.format + 1), color ? GCM_VERTEX_DATA_TYPE_U8 : GCM_VERTEX_DATA_TYPE_F32);
    }
    for (uint8_t i = 0; i < 16; ++i)
        if (!used[i])
            SendAttribute(i, 0, 0, 0, GCM_VERTEX_DATA_TYPE_F32);
    if (along) {
        const Stream& s = g_streams[g_layout->elements[0].stream];
        rsxDrawInlineVertexArray(g_context, (u8)kTypes[primitive], count * s.stride / 4, s.buffer->data.data());
    } else {
        rsxDrawVertexArray(g_context, kTypes[primitive], 0, count);
    }
}

// ---- Textures ----

GfxTexture* Gfx_CreateTexture(uint32_t width, uint32_t height, uint32_t, GfxFormat, bool, bool)
{
    return NewTarget(width, height);   // drawn into or not, it is the same
}

// The picture as made beforehand, or null.
static GfxTexture* FromPack(const uint8_t* png, uint32_t size)
{
    uint32_t w, h;
    TexturePackFormat format;
    std::vector<uint8_t> pixels;
    if (!TexturePack_Load(png, size, &w, &h, &format, &pixels))
        return nullptr;
    uint32_t offset = 0;
    void* memory = Allocate((uint32_t)pixels.size(), &offset);
    if (!memory)
        return nullptr;   // made from the PNG, it can be made smaller
    memcpy(memory, pixels.data(), pixels.size());
    GfxTexture* t = new GfxTexture;
    t->memory = memory;
    t->offset = offset;
    t->width = t->realWidth = w;
    t->height = t->realHeight = h;
    t->cleared = true;
    t->format = format == TEXPACK_ARGB ? GCM_TEXTURE_FORMAT_A8R8G8B8
                : format == TEXPACK_DXT1 ? GCM_TEXTURE_FORMAT_DXT1 : GCM_TEXTURE_FORMAT_DXT45;
    t->pitch = format == TEXPACK_ARGB ? w * 4 : (w + 3) / 4 * (format == TEXPACK_DXT1 ? 8 : 16);
    if (format != TEXPACK_ARGB)
        t->solidFrom = Dxt_SolidFrom(pixels.data(), w, h, format == TEXPACK_DXT5, &t->opaque);
    return t;
}

float Gfx_SolidFrom(const GfxTexture* texture, bool* opaque)
{
    if (!texture || texture->solidFrom >= texture->height)
        return 1.0f;
    *opaque = texture->opaque;
    return (float)texture->solidFrom / (float)texture->height;
}

GfxTexture* Gfx_CreateImageTexture(const void* data, uint32_t size, uint32_t* width, uint32_t* height)
{
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> pixels;
    if (GfxTexture* ready = FromPack((const uint8_t*)data, size)) {
        *width = ready->width;
        *height = ready->height;
        g_newTextures = true;
        return ready;
    }
    if (!Png_Decode((const uint8_t*)data, size, &w, &h, &pixels))
        return nullptr;
    GfxTexture* t = new GfxTexture;
    t->width = w;
    t->height = h;
    t->cleared = true;
    t->solidFrom = Rgba_SolidFrom(pixels.data(), w, h, &t->opaque);
    std::vector<uint8_t> packed;
    while (true) {
        t->realWidth = w;
        t->realHeight = h;
        bool pack = w * h > SMALL_PICTURE;
        if (pack) {
            ScopedLock lock(g_lock);
            if (g_plain + w * h * 4 <= PLAIN_SHARE) {
                g_plain += t->plain = w * h * 4;
                pack = false;
            }
        }
        if (pack) {
            bool alpha = false;
            for (size_t i = 3; i < pixels.size() && !alpha; i += 4)
                alpha = pixels[i] != 255;
            Dxt_Encode(pixels.data(), w, h, alpha, &packed);
            t->format = alpha ? GCM_TEXTURE_FORMAT_DXT45 : GCM_TEXTURE_FORMAT_DXT1;
            t->pitch = (w + 3) / 4 * (alpha ? 16 : 8);
            t->memory = Allocate((uint32_t)packed.size(), &t->offset);
            if (t->memory)
                memcpy(t->memory, packed.data(), packed.size());
        } else {
            t->format = GCM_TEXTURE_FORMAT_A8R8G8B8;
            t->pitch = w * 4;
            t->memory = Allocate(t->pitch * h, &t->offset);
            if (t->memory) {
                uint32_t* out = (uint32_t*)t->memory;
                const uint8_t* p = pixels.data();
                for (size_t i = 0; i < (size_t)w * h; ++i, p += 4)
                    out[i] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        }
        if (t->memory || w * h < 64)
            break;
        if (t->plain) {
            ScopedLock lock(g_lock);
            g_plain -= t->plain;
            t->plain = 0;
        }
        // Better a coarse picture than none.
        Debug_Print("RSX: out of video memory, a picture is made smaller\n");
        Halve(&pixels, &w, &h);
    }
    if (!t->memory) {
        delete t;
        return nullptr;
    }
    *width = t->width;
    *height = t->height;
    g_newTextures = true;
    return t;
}

void Gfx_DestroyTexture(GfxTexture* texture)
{
    if (!texture)
        return;
    {
        ScopedLock lock(g_lock);
        if (texture->memory)
            g_old.push_back(Old{ texture->memory, g_frame, texture->tile });
        g_plain -= texture->plain;
    }
    if (g_texture == texture)
        g_texture = nullptr;
    if (g_target == texture)
        g_target = nullptr;
    if (g_boundTarget == texture)
        g_boundTarget = nullptr;
    delete texture;
}

// ---- Vertices ----

GfxBuffer* Gfx_CreateBuffer(uint32_t size, bool, bool, int*)
{
    GfxBuffer* buffer = new GfxBuffer;
    buffer->data.resize(size);
    return buffer;
}

void Gfx_DestroyBuffer(GfxBuffer* buffer)
{
    for (Stream& stream : g_streams)
        if (stream.buffer == buffer)
            stream.buffer = nullptr;
    DropCopy(buffer);
    delete buffer;
}

void* Gfx_LockBuffer(GfxBuffer* buffer, uint32_t, bool)
{
    buffer->locked = true;
    return buffer->data.data();
}

void Gfx_UnlockBuffer(GfxBuffer* buffer)
{
    buffer->changed = true;
    buffer->locked = false;
    buffer->frame = 0;
}

GfxLayout* Gfx_CreateLayout(const GfxElement* elements, uint32_t count)
{
    GfxLayout* layout = new GfxLayout;
    for (uint32_t i = 0; i < count && elements[i].stream != 0xff; ++i)
        layout->elements.push_back(elements[i]);
    return layout;
}

void Gfx_DestroyLayout(GfxLayout* layout)
{
    if (g_layout == layout)
        g_layout = nullptr;
    delete layout;
}

void Gfx_SetLayout(GfxLayout* layout) { g_layout = layout; }

void Gfx_SetStream(uint32_t stream, GfxBuffer* buffer, uint32_t stride)
{
    if (stream < NUM_STREAMS)
        g_streams[stream] = Stream{ buffer, stride };
}

// The game draws no instances: the frequency is always once per vertex.
void Gfx_SetStreamFrequency(uint32_t, uint32_t, uint32_t) {}

// ---- Shaders ----

GfxShader* Gfx_CreateShader(const GfxShaderDesc& desc, char* error, size_t errorSize)
{
    GfxShader* shader = new GfxShader;
    shader->vertex = desc.vertex;
    if (desc.vertex) {
        for (int i = 0; i < desc.numFragments; ++i) {
            const GfxFragment& f = desc.fragments[i];
            if (f.name && strcmp(f.name, "_fragTransformTexCoordMat2x4") == 0 && f.numArgs > 2)
                shader->texGen = f.args[2][strlen(f.args[2]) - 1] - '0';
        }
        return shader;
    }
    const std::string name = PixelName(desc);
    if (FindPixelShader(name.c_str(), shader))
        return shader;
    snprintf(error, errorSize, "\"%s\" is not in ps3/shaders/Shaders.cmake", name.c_str());
    delete shader;
    return nullptr;
}

void Gfx_DestroyShader(GfxShader* shader)
{
    if (g_vertexShader == shader)
        g_vertexShader = nullptr;
    if (g_pixelShader == shader)
        g_pixelShader = nullptr;
    delete shader;
}

void Gfx_SetVertexShader(GfxShader* shader) { g_vertexShader = shader; }

void Gfx_SetPixelShader(GfxShader* shader)
{
    if (g_pixelShader != shader)
        g_pixelDirty = true;
    g_pixelShader = shader;
}

} // namespace Platform
