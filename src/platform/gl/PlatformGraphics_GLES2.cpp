// OpenGL ES 2 backend of PlatformGraphics.h: Linux and PS4.
//
// Direct3D 9's rules are met here, so that the engine need not know:
//  - Everything is drawn upside down into textures, the back buffer too.
//    That way the first row of a render target is its top, as Direct3D has
//    it, and Gfx_Present turns the picture round.
//  - The vertex shader moves everything by half a pixel (Direct3D 9 has
//    pixel centres at whole numbers) and brings z from 0..1 to -1..1.
//  - Shaders are made of the same fragments as the original's, written
//    here in GLSL; the text of the HLSL is not looked at.
//
// The context belongs to one thread at a time. Everything but Gfx_Clear,
// Gfx_Draw and Gfx_Present only takes notes, so textures and buffers can
// be made on any thread: they are sent on the drawing one.
#include "platform/PlatformGraphics.h"
#include "engine/Log.h"
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "platform/common/Dxt.h"
#include "platform/common/TexturePack.h"
#if defined(SMB_GL_SHADER_LIST)
#include "platform/gl/ShaderList.h"
#include "platform/PlatformFile.h"
#endif
#include "platform/common/Png.h"
#include "platform/gl/GlContext.h"

#if defined(SMB_PLATFORM_PS4)
#include "platform/ps4/Piglet.h"
#else
#include <GLES2/gl2.h>
#endif
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <math.h>
#include <string>
#include <utility>
#include <vector>

#ifndef GL_DEPTH_COMPONENT24_OES
#define GL_DEPTH_COMPONENT24_OES 0x81A6
#endif
#ifndef GL_DEPTH_COMPONENT32_OES
#define GL_DEPTH_COMPONENT32_OES 0x81A7
#endif
#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif

namespace Platform {

struct GfxTexture
{
    GLuint   id = 0;
    uint32_t width = 0, height = 0;
    bool     target = false;
    GLuint   frameBuffer = 0;
    bool     pending = true;          // `pixels` is still to be sent
    std::vector<uint8_t> pixels;      // R, G, B, A, or blocks; empty for an empty texture
    GLenum   compressed = 0;          // what blocks they are
    uint32_t solidFrom = 0xffffffff;  // Gfx_SolidFrom, in rows
    bool     opaque = false;
#if defined(SMB_HIDE_COVERED)
    std::vector<bool> opaqueBlocks;   // of 4 x 4 pixels; empty if it isn't known
#endif
    uint32_t bytes = 0;               // what the GL has of it
    GLint    filterMin = 0, filterMag = 0, wrapS = 0, wrapT = 0;   // what it is set to
};

struct GfxBuffer
{
    GLuint   id = 0;
    uint32_t allocated = 0;           // bytes the GL has
    bool     dynamic = false;
    bool     dirty = false;
    uint32_t dirtySize = 0;
    std::vector<uint8_t> data;
};

struct GfxLayout
{
    std::vector<GfxElement> elements;
};

struct GfxShader
{
    bool        vertex = false;
    std::string body;                 // of main
    bool        texCoords[8] = {};    // the varyings it has or wants
    bool        color = false;
};

extern std::atomic<int64_t> g_lastYield;   // posix/PlatformThread_Posix.cpp

namespace {

enum { NUM_VERTEX_CONSTANTS = 44, NUM_PIXEL_CONSTANTS = 6, NUM_STREAMS = 8 };
enum { ATTRIB_POSITION = 0, ATTRIB_COLOR = 1, ATTRIB_TEXCOORD = 2, NUM_ATTRIBS = 8 };

struct Program
{
    GLuint id = 0;
    GLint  vertexConstants = -1, pixelConstants = -1, halfPixel = -1;
    uint32_t vertexVersion = 0, pixelVersion = 0;   // of the constants it has
    float  half[2] = { -1.0f, -1.0f };
};

struct Stream
{
    GfxBuffer* buffer = nullptr;
    uint32_t   stride = 0;
};

struct Rect
{
    uint32_t x = 0, y = 0, width = 0, height = 0;
    bool operator==(const Rect& o) const { return x == o.x && y == o.y && width == o.width && height == o.height; }
};

// ---- What was asked for ----

GfxTexture* g_target = nullptr;       // null: the back buffer
GfxTexture* g_texture = nullptr;
GfxTexture* g_backBuffer = nullptr;
GfxLayout*  g_layout = nullptr;
GfxShader*  g_vertexShader = nullptr;
GfxShader*  g_pixelShader = nullptr;
Stream      g_streams[NUM_STREAMS];
bool        g_scissorOn = false;
GfxArea     g_scissor;
Rect        g_viewport;
#if defined(SMB_HIDE_COVERED)
GfxCovers   g_covers = GFX_COVERS_OFF;
float       g_nearest = 0.0f, g_farthest = 1.0f;   // what the GL has
#endif
#if defined(SMB_FEWER_PIXELS)
float       g_share = 1.0f;       // of the back buffer's width and height, what is drawn in
bool        g_heldUp = false;     // this frame had to wait for the graphics
#endif
uint32_t    g_samplerStates[GFX_SAMP_COUNT];
uint32_t    g_renderStates[GFX_RS_COUNT];
float       g_vertexConstants[NUM_VERTEX_CONSTANTS][4];
float       g_pixelConstants[NUM_PIXEL_CONSTANTS][4];
uint32_t    g_vertexVersion = 1, g_pixelVersion = 1;

// ---- What the GL has ----

bool        g_open = false;
pthread_t   g_owner;
bool        g_owned = false;
GLenum      g_depthFormat = GL_DEPTH_COMPONENT16;   // the finest there is
GLuint      g_noTexture = 0;
bool        g_compress = false, g_compressOdd = false;   // the second: sizes that are no multiple of 4
uint32_t    g_textureKB = 0;
bool        g_statesDirty = true;
GLuint      g_boundFrameBuffer = 0;
GLuint      g_boundTexture = 0;
GLuint      g_boundProgram = 0;
bool        g_attribsOn[NUM_ATTRIBS] = {};
std::map<std::pair<uint32_t, uint32_t>, GLuint>       g_depthBuffers;   // by size
std::map<std::pair<const GfxShader*, const GfxShader*>, Program*> g_programs;
std::map<std::string, Program> g_made;   // by their two texts; they stay
Program     g_presentProgram;
#if defined(SMB_FEWER_PIXELS)
Program     g_sharePresent;   // shows a part of the back buffer
GLint       g_shareAt = -1, g_shareLast = -1;
#endif
GLuint      g_presentQuad = 0;

// What other threads leave for the drawing one.
CriticalSection          g_lock;
std::vector<GfxTexture*> g_pending;
std::atomic<bool>        g_awaited{ false };   // the game waits for them
std::vector<GLuint>      g_oldTextures, g_oldFrameBuffers, g_oldBuffers;

// For the log: how long the last frames took.
struct Statistics
{
    int64_t  last = 0;                       // when the last frame was shown
    int64_t  sum = 0, longest = 0, shown = 0;   // `shown`: spent showing them
    uint32_t frames = 0, draws = 0, slow = 0;
    int64_t  first = 0;
    // Of this frame: the time textures and shaders took, and how much was sent.
    int64_t  sending = 0, making = 0, clearing = 0, shifted = 0;
    uint32_t sentKB = 0, drawsBefore = 0;
    // What the first few slow ones took, in milliseconds.
    enum { MAX_SLOW = 16 };
    struct SlowFrame
    {
        float    seconds, took, worked, sending, making, clearing, shown;
        uint32_t sentKB, draws;
    } slowFrames[MAX_SLOW];
} g_statistics;
#if defined(SMB_SCREEN_PACE)
int64_t g_screenWait = 0;
#endif
char g_framesName[64] = "start", g_nextName[64] = "";   // the second under g_lock
uint32_t g_errors = 0;

void WriteStatistics()
{
    const Statistics& s = g_statistics;
    if (s.frames) {
        const double ms = 1000.0 / (double)Time_TicksPerSecond();
        Log_Printf(g_engineLog, "OpenGL: %s: %u frames, %.1f ms each (longest %.1f), %.1f ms of it showing them, %u draws, %u slow",
                   g_framesName, (unsigned)s.frames, (double)s.sum * ms / s.frames, (double)s.longest * ms,
                   (double)s.shown * ms / s.frames, (unsigned)(s.draws / s.frames), (unsigned)s.slow);
        Log_Printf(g_engineLog, "OpenGL: %u MB of textures", (unsigned)(g_textureKB >> 10));
#if defined(SMB_SCREEN_PACE)
        Log_Printf(g_engineLog, "OpenGL: the frames were moved by %.1f ms to fit the screen", (double)s.shifted * ms);
#endif
        char screen[300];
        if (GlContext_ScreenReport(screen, sizeof(screen)))
            Log_Printf(g_engineLog, "OpenGL: %s", screen);
    }
    for (uint32_t i = 0; i < std::min(s.slow, (uint32_t)Statistics::MAX_SLOW); ++i) {
        const Statistics::SlowFrame& f = s.slowFrames[i];
        Log_Printf(g_engineLog, "OpenGL:   after %.1f s: %.1f ms, %.1f work, %.1f sending %u KB of textures, %.1f making shaders, %.1f clearing, %.1f showing, %u draws",
                   f.seconds, f.took, f.worked, f.sending, (unsigned)f.sentKB, f.making, f.clearing, f.shown, (unsigned)f.draws);
    }
    g_statistics = Statistics();
    g_statistics.last = Time_Ticks();   // the writing doesn't count
}

// What went wrong since the last look. Only the first few are written down.
void CheckErrors(const char* where)
{
    for (int i = 0; i < 8; ++i) {
        const GLenum error = glGetError();
        if (error == GL_NO_ERROR)
            return;
        if (++g_errors <= 40)
            Log_Printf(g_engineLog, "ERROR: OpenGL: %x %s", (unsigned)error, where);
    }
}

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

// ---- The context ----

void DeleteOld()
{
    ScopedLock lock(g_lock);
    if (!g_oldTextures.empty()) {
        glDeleteTextures((GLsizei)g_oldTextures.size(), g_oldTextures.data());
        g_oldTextures.clear();
        g_boundTexture = 0;
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (!g_oldFrameBuffers.empty()) {
        glDeleteFramebuffers((GLsizei)g_oldFrameBuffers.size(), g_oldFrameBuffers.data());
        g_oldFrameBuffers.clear();
        g_boundFrameBuffer = 0;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    if (!g_oldBuffers.empty()) {
        glDeleteBuffers((GLsizei)g_oldBuffers.size(), g_oldBuffers.data());
        g_oldBuffers.clear();
    }
}

// Gets the context to this thread. False once the device is closed.
bool Acquire()
{
    if (!g_open)
        return false;
    if (!g_owned || !pthread_equal(g_owner, pthread_self())) {
        if (!GlContext_MakeCurrent(true))
            return false;
        g_owner = pthread_self();
        g_owned = true;
    }
    DeleteOld();
    return true;
}

void BindTexture(GLuint id)
{
    if (g_boundTexture == id)
        return;
    glBindTexture(GL_TEXTURE_2D, id);
    g_boundTexture = id;
}

// The blocks of a texture. False if there is no memory for them.
bool SendBlocks(GLenum format, uint32_t width, uint32_t height, const std::vector<uint8_t>& blocks)
{
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, format, (GLsizei)width, (GLsizei)height, 0, (GLsizei)blocks.size(), blocks.data());
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR)
        Log_Printf(g_engineLog, "ERROR: OpenGL: %x from a compressed texture of %u x %u, after %u MB of textures", (unsigned)error,
                   (unsigned)width, (unsigned)height, (unsigned)(g_textureKB >> 10));
    return error == GL_NO_ERROR;
}

// Finds out which compressed textures the GL takes.
void TryCompression(const char* extensions)
{
#if !defined(SMB_GL_COMPRESS)
    if (!TexturePack_Exists())
        return;
#endif
    if (!extensions || !strstr(extensions, "GL_EXT_texture_compression_s3tc"))
        return;
    const auto takes = [](uint32_t width, uint32_t height) {
        const std::vector<uint8_t> rgba((size_t)width * height * 4, 255);
        std::vector<uint8_t> one, five;
        Dxt_Encode(rgba.data(), width, height, false, &one);
        Dxt_Encode(rgba.data(), width, height, true, &five);
        GLuint id = 0;
        glGenTextures(1, &id);
        BindTexture(id);
        const bool fine = SendBlocks(GL_COMPRESSED_RGB_S3TC_DXT1_EXT, width, height, one) &&
                          SendBlocks(GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, width, height, five);
        glDeleteTextures(1, &id);
        g_boundTexture = 0;
        return fine;
    };
    CheckErrors("before compressed textures");
    g_compress = takes(1000, 1000);
    g_compressOdd = g_compress && takes(665, 1022);
    Log_Printf(g_engineLog, "OpenGL: compressed textures: %s", g_compressOdd ? "of all sizes" : g_compress ? "of some sizes" : "no");
}

// Makes a picture a quarter or an eighth of its size in memory, if it is a
// large one. Any thread.
void Compress(GfxTexture* texture)
{
#if defined(SMB_GL_COMPRESS)
    const uint32_t w = texture->width, h = texture->height;
    if (!g_compress || w * h <= 512 * 512 || (!g_compressOdd && (w % 4 || h % 4)))
        return;
    std::vector<uint8_t> rgba;
    rgba.swap(texture->pixels);
    bool alpha = false;
    for (size_t i = 3; i < rgba.size() && !alpha; i += 4)
        alpha = rgba[i] != 255;
    texture->compressed = alpha ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT : GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
    Dxt_Encode(rgba.data(), w, h, alpha, &texture->pixels);
#else
    (void)texture;
#endif
}

// Four pixels into one, each colour as much as can be seen of it, for when
// memory runs out.
void Halve(GLenum compressed, uint32_t w, uint32_t h, std::vector<uint8_t>* blocks)
{
    const bool alpha = compressed == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    std::vector<uint8_t> rgba;
    Dxt_Decode(blocks->data(), w, h, alpha, &rgba);
    const uint32_t hw = w / 2, hh = h / 2;
    for (uint32_t y = 0; y < hh; ++y) {
        for (uint32_t x = 0; x < hw; ++x) {
            uint32_t sum[4] = {}, plain[3] = {};
            for (uint32_t k = 0; k < 4; ++k) {
                const uint8_t* p = &rgba[((size_t)(y * 2 + k / 2) * w + x * 2 + k % 2) * 4];
                for (uint32_t c = 0; c < 3; ++c) {
                    sum[c] += (uint32_t)p[c] * p[3];
                    plain[c] += p[c];
                }
                sum[3] += p[3];
            }
            uint8_t* to = &rgba[((size_t)y * hw + x) * 4];   // never ahead of what is read
            for (uint32_t c = 0; c < 3; ++c)
                to[c] = (uint8_t)(sum[3] ? sum[c] / sum[3] : plain[c] / 4);
            to[3] = (uint8_t)(sum[3] / 4);
        }
    }
    Dxt_Encode(rgba.data(), hw, hh, alpha, blocks);
}

// Sends a texture's pixels, if that is still to do.
void SendTexture(GfxTexture* texture)
{
    std::vector<uint8_t> pixels;
    {
        ScopedLock lock(g_lock);
        if (!texture->pending)
            return;
        texture->pending = false;
        pixels.swap(texture->pixels);
        g_pending.erase(std::remove(g_pending.begin(), g_pending.end(), texture), g_pending.end());
    }
    const int64_t start = Time_Ticks();
    GlContext_Step("sending a texture");
    glGenTextures(1, &texture->id);
    BindTexture(texture->id);
    CheckErrors("before a texture");
    if (texture->compressed) {
        texture->bytes = (uint32_t)pixels.size();
        if (!SendBlocks(texture->compressed, texture->width, texture->height, pixels)) {
            const uint32_t w = texture->width / 2, h = texture->height / 2;
            if (g_compressOdd || (w % 4 == 0 && h % 4 == 0)) {
                Halve(texture->compressed, texture->width, texture->height, &pixels);
                texture->bytes = (uint32_t)pixels.size();
                SendBlocks(texture->compressed, w, h, pixels);
            }
        }
    } else {
        texture->bytes = texture->width * texture->height * 4;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)texture->width, (GLsizei)texture->height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, pixels.empty() ? nullptr : pixels.data());
        const GLenum error = glGetError();
        if (error != GL_NO_ERROR)
            Log_Printf(g_engineLog, "ERROR: OpenGL: %x from a texture of %u x %u, after %u MB of textures", (unsigned)error,
                       (unsigned)texture->width, (unsigned)texture->height, (unsigned)(g_textureKB >> 10));
    }
    {
        ScopedLock lock(g_lock);
        g_textureKB += texture->bytes >> 10;
    }
    g_statistics.sending += Time_Ticks() - start;
    g_statistics.sentKB += texture->bytes >> 10;
    // No other levels: without this nothing would be drawn.
    texture->filterMin = texture->filterMag = GL_NEAREST;
    texture->wrapS = texture->wrapT = GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, texture->filterMin);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, texture->filterMag);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, texture->wrapS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, texture->wrapT);
}

// Direct3D keeps one depth buffer, as large as the back buffer, for every
// target. Here a target needs one of its own size.
GLuint DepthBuffer(uint32_t width, uint32_t height)
{
    GLuint& id = g_depthBuffers[std::make_pair(width, height)];
    if (!id) {
        glGenRenderbuffers(1, &id);
        glBindRenderbuffer(GL_RENDERBUFFER, id);
        CheckErrors("before a depth buffer");
        glRenderbufferStorage(GL_RENDERBUFFER, g_depthFormat, (GLsizei)width, (GLsizei)height);
        if (g_depthFormat != GL_DEPTH_COMPONENT16 && glGetError() != GL_NO_ERROR) {
            Log_Printf(g_engineLog, "OpenGL: no depth buffer of format %x", (unsigned)g_depthFormat);
            g_depthFormat = GL_DEPTH_COMPONENT16;
            glRenderbufferStorage(GL_RENDERBUFFER, g_depthFormat, (GLsizei)width, (GLsizei)height);
        }
    }
    return id;
}

GfxTexture* Target() { return g_target ? g_target : g_backBuffer; }

#if defined(SMB_HIDE_COVERED)
bool Marking() { return g_covers == GFX_COVERS_MARK && Target() == g_backBuffer; }
#endif

// Where in the target a part of it is drawn.
Rect Shared(const Rect& of)
{
#if defined(SMB_FEWER_PIXELS)
    if (g_share < 1.0f && Target() == g_backBuffer) {
        const uint32_t x = (uint32_t)((float)of.x * g_share), y = (uint32_t)((float)of.y * g_share);
        const uint32_t right = (uint32_t)((float)(of.x + of.width) * g_share + 0.01f);
        const uint32_t bottom = (uint32_t)((float)(of.y + of.height) * g_share + 0.01f);
        return Rect{ x, y, std::max(right, x + 1) - x, std::max(bottom, y + 1) - y };
    }
#endif
    return of;
}

void BindTarget()
{
    GfxTexture* target = Target();
    SendTexture(target);
    if (!target->frameBuffer) {
        glGenFramebuffers(1, &target->frameBuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, target->frameBuffer);
        g_boundFrameBuffer = target->frameBuffer;
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target->id, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                  DepthBuffer(target->width, target->height));
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            Log_Printf(g_engineLog, "ERROR: OpenGL: a render target of %u x %u can't be drawn into: %x", (unsigned)target->width,
                       (unsigned)target->height, (unsigned)glCheckFramebufferStatus(GL_FRAMEBUFFER));
        // It starts black; the GL leaves it undefined.
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        g_statesDirty = true;
    } else if (g_boundFrameBuffer != target->frameBuffer) {
        glBindFramebuffer(GL_FRAMEBUFFER, target->frameBuffer);
        g_boundFrameBuffer = target->frameBuffer;
    }
}

GfxTexture* NewTexture(uint32_t width, uint32_t height, bool target)
{
    GfxTexture* texture = new GfxTexture;
    texture->width = width;
    texture->height = height;
    texture->target = target;
    return texture;
}

// ---- Shaders ----

// Everything a pixel shader's calls work on, and the calls.
struct PixelCall
{
    const char* name;
    const char* code;   // $ is the argument
};
const PixelCall kPixelCalls[] = {
    { "_fragTexCoordToRegister", "coord = $;" },
    { "_fragChannel1FromVertexColor", "one = $;" },
    { "_fragChannel2FromVertexColor", "two = $;" },
    { "_fragChannel1FromOutColor", "one = result;" },
    { "_fragChannel2FromOutColor", "two = result;" },
    { "_fragChannel1FromConstant", "one = $;" },
    { "_fragChannel2FromConstant", "two = $;" },
    { "_fragChannel1FromTexture", "one = texture2D(uTexture, coord);" },
    { "_fragChannel2FromTexture", "two = texture2D(uTexture, coord);" },
    { "_fragChannel1ToOpRegister", "result = one;" },
    { "_fragChannel2ToOpRegister", "result = two;" },
    { "_fragModulateColors", "result = one * two;" },
    { "_fragAddColors", "result = one + two;" },
    { "_fragLerpColors", "result = vec4(mix(one.rgb, two.rgb, $), one.a);" },
    { "_fragOutputColor", "final = result;" },
    { "_fragOutputChannel1", "final = one;" },
    { "_fragOutputChannel2", "final = two;" },
    { "_fragChannel1FogLinear", "result *= 1.0 - clamp(uP[5].y * uP[5].x, 0.0, 1.0);" },
    { "_fragChannel2FogLinear", "result *= 1.0 - clamp(uP[5].y * uP[5].x, 0.0, 1.0);" },
};

// A pixel shader's argument in GLSL; false if there is no such thing here.
bool PixelArgument(const std::string& arg, GfxShader* shader, std::string* out)
{
    if (arg.compare(0, 9, "vTexCoord") == 0 && arg.size() == 10) {
        const int n = arg[9] - '0';
        shader->texCoords[n & 7] = true;
        *out = std::string("vTex") + arg[9];
    } else if (arg == "cVertexColor0") {
        shader->color = true;
        *out = "vColor";
    } else if (arg.compare(0, 14, "cColorConstant") == 0) {
        *out = std::string("uP[") + (char)(arg[14] - 1) + "]";
    } else if (arg.compare(0, 14, "vShaderParams.") == 0) {
        *out = "uP[3]." + arg.substr(14);
    } else if (arg == "texture0") {
        out->clear();
    } else {
        return false;   // the PC version sets no other sampler
    }
    return true;
}

bool PixelBody(const GfxShaderDesc& desc, GfxShader* shader, std::string* problem)
{
    for (int i = 0; i < desc.numFragments; ++i) {
        const GfxFragment& f = desc.fragments[i];
        if (!f.name)
            continue;
        const PixelCall* call = nullptr;
        for (const PixelCall& c : kPixelCalls)
            if (strcmp(c.name, f.name) == 0)
                call = &c;
        std::string arg;
        if (!call || (f.numArgs > 0 && !PixelArgument(f.args[0], shader, &arg))) {
            *problem = std::string("no such fragment: ") + f.name + "(" + (f.numArgs ? f.args[0] : "") + ")";
            return false;
        }
        for (const char* c = call->code; *c; ++c) {
            if (*c == '$')
                shader->body += arg;
            else
                shader->body += *c;
        }
        shader->body += '\n';
    }
    return true;
}

bool VertexBody(const GfxShaderDesc& desc, GfxShader* shader, std::string* problem)
{
    char line[256];
    for (int i = 0; i < desc.numFragments; ++i) {
        const GfxFragment& f = desc.fragments[i];
        if (!f.name)
            continue;
        const std::string name = f.name;
        const int from = f.numArgs > 0 ? f.args[0][strlen(f.args[0]) - 1] - '0' : 0;
        const int to = f.numArgs > 1 ? f.args[1][strlen(f.args[1]) - 1] - '0' : 0;
        const int matrix = f.numArgs > 2 ? f.args[2][strlen(f.args[2]) - 1] - '0' : 0;
        line[0] = 0;
        if (name == "_fragPosTrans") {
            // Matrices are applied as the original's vertex shader does: a
            // register is what one component of the result is made with.
            snprintf(line, sizeof(line), "pos = vec4(dot(aPos, uV[0]), dot(aPos, uV[1]), dot(aPos, uV[2]), dot(aPos, uV[3]));\n");
        } else if (name == "_fragColor") {
            shader->color = true;
            // Bytes B, G, R, A in memory.
            snprintf(line, sizeof(line), "vColor = aColor.zyxw;\n");
        } else if (name == "_fragTexCoordOut") {
            snprintf(line, sizeof(line), "vTex%d = aTex%d;\n", to, from);
        } else if (name == "_fragTransformTexCoordMat2x4") {
            const int reg = 28 + matrix * 2;
            snprintf(line, sizeof(line), "vTex%d = vec2(dot(vec3(aTex%d, 1.0), uV[%d].xyz), dot(vec3(aTex%d, 1.0), uV[%d].xyz));\n",
                     to, from, reg, from, reg + 1);
        } else if (name == "_fragTransformTexCoordMat3x4") {
            const int reg = 4 + matrix * 3;
            snprintf(line, sizeof(line), "vTex%d = aTex%d.x * uV[%d].xy + aTex%d.y * uV[%d].xy + uV[%d].xy;\n",
                     to, from, reg, from, reg + 1, reg + 2);
        } else {
            *problem = "no such fragment: " + name;
            return false;
        }
        if (name.compare(0, 8, "_fragTex") == 0 || name.compare(0, 14, "_fragTransform") == 0) {
            if (to >= NUM_ATTRIBS - ATTRIB_TEXCOORD) {
                *problem = "too many texture coordinates";
                return false;
            }
            shader->texCoords[to] = true;
        }
        shader->body += line;
    }
    return true;
}

GLuint CompileShader(GLenum type, const std::string& text)
{
    GlContext_Step("compiling a shader");
    GLuint id = glCreateShader(type);
    const char* source = text.c_str();
    glShaderSource(id, 1, &source, nullptr);
    glCompileShader(id);
    GLint fine = 0;
    glGetShaderiv(id, GL_COMPILE_STATUS, &fine);
    if (!fine) {
        char log[1024] = "";
        glGetShaderInfoLog(id, sizeof(log), nullptr, log);
        Log_Printf(g_engineLog, "ERROR: OpenGL: a shader does not compile: %s", log);
        // The log takes no more than 1 KB at a time.
        for (size_t from = 0; from < text.size();) {
            const size_t to = std::min(text.find('\n', from), text.size());
            Log_Printf(g_engineLog, "  %s", text.substr(from, to - from).c_str());
            from = to + 1;
        }
    }
    return id;
}

Program Link(const std::string& vertexText, const std::string& pixelText)
{
    Program program;
    program.id = glCreateProgram();
    GLuint vertex = CompileShader(GL_VERTEX_SHADER, vertexText), pixel = CompileShader(GL_FRAGMENT_SHADER, pixelText);
    glAttachShader(program.id, vertex);
    glAttachShader(program.id, pixel);
    glBindAttribLocation(program.id, ATTRIB_POSITION, "aPos");
    glBindAttribLocation(program.id, ATTRIB_COLOR, "aColor");
    for (int i = 0; i < NUM_ATTRIBS - ATTRIB_TEXCOORD; ++i)
        glBindAttribLocation(program.id, ATTRIB_TEXCOORD + i, (std::string("aTex") + (char)('0' + i)).c_str());
    GlContext_Step("linking a shader");
    glLinkProgram(program.id);
    glDeleteShader(vertex);
    glDeleteShader(pixel);
    GLint fine = 0;
    glGetProgramiv(program.id, GL_LINK_STATUS, &fine);
    if (!fine) {
        char log[1024] = "";
        glGetProgramInfoLog(program.id, sizeof(log), nullptr, log);
        Log_Printf(g_engineLog, "ERROR: OpenGL: a shader does not link: %s", log);
    }
    program.vertexConstants = glGetUniformLocation(program.id, "uV");
    program.pixelConstants = glGetUniformLocation(program.id, "uP");
    program.halfPixel = glGetUniformLocation(program.id, "uHalf");
    glUseProgram(program.id);
    g_boundProgram = program.id;
    glUniform1i(glGetUniformLocation(program.id, "uTexture"), 0);
    return program;
}

// Everything two texts can differ in, as g_made and the list of shaders know
// them: the vertex shader's inputs and body, the varyings, the pixel shader's
// body, a line of "~" between them.
Program* MakeProgram(const std::string& parts)
{
    const auto found = g_made.find(parts);
    if (found != g_made.end())
        return &found->second;
    std::string part[4];
    size_t from = 0;
    for (int i = 0; i < 4; ++i) {
        const size_t to = i < 3 ? parts.find("~\n", from) : parts.size();
        if (to == std::string::npos)
            return nullptr;
        part[i] = parts.substr(from, to - from);
        from = to + 2;
    }
    const std::string vertex =
        "precision highp float;\n"
        "uniform vec4 uV[44];\n"
        "uniform vec2 uHalf;\n"
        "attribute vec4 aPos;\n" + part[0] + part[1] +
        "void main() {\nvec4 pos = aPos;\n" + part[2] +
        "gl_Position = vec4(pos.x + pos.w * uHalf.x, pos.w * uHalf.y - pos.y, 2.0 * pos.z - pos.w, pos.w);\n"
#if !defined(SMB_PLATFORM_PS4)   // the game draws no points
        "gl_PointSize = 1.0;\n"
#endif
        "}\n";
    const std::string pixel =
        "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
        "uniform vec4 uP[6];\n"
        "uniform sampler2D uTexture;\n" + part[1] +
        "void main() {\nvec4 one = vec4(0.0), two = vec4(0.0), result = vec4(0.0), final = vec4(0.0);\n"
        "vec2 coord = vec2(0.0);\n" + part[3] +
        "gl_FragColor = final;\n}\n";
    const int64_t start = Time_Ticks();
    Program* program = &(g_made[parts] = Link(vertex, pixel));
    g_statistics.making += Time_Ticks() - start;
    Log_Printf(g_engineLog, "OpenGL: shader %u made in %.1f ms", (unsigned)g_made.size(),
               (double)(Time_Ticks() - start) * 1000.0 / (double)Time_TicksPerSecond());
    CheckErrors("from a shader");
    return program;
}

#if defined(SMB_GL_SHADER_LIST)
// The PS4 takes a tenth of a second for each shader, too long for the middle
// of a level: those the game is known to use are made at the start, and one
// that comes up later is remembered in this file for the next time.
const char kShaderFile[] = "UserData/shaders.txt";
std::string g_moreShaders;   // what is in it, a line of "~~" after each
bool        g_knownMade = false;

void MakeKnownPrograms()
{
    const int64_t start = Time_Ticks();
    for (const char* parts : kKnownShaders)
        MakeProgram(parts);
    if (ReadFile* file = File_OpenRead(kShaderFile)) {
        std::string text((size_t)std::min<uint64_t>(File_Size(file), 256 * 1024), '\0');
        text.resize(File_ReadAt(file, 0, &text[0], (uint32_t)text.size()));
        File_Close(file);
        for (size_t from = 0, to; (to = text.find("~~\n", from)) != std::string::npos; from = to + 3) {
            const std::string parts = text.substr(from, to - from);
            if (g_made.count(parts) == 0 && MakeProgram(parts))
                g_moreShaders += parts + "~~\n";
        }
    }
    Log_Printf(g_engineLog, "OpenGL: %u shaders ready after %.1f ms", (unsigned)g_made.size(),
               (double)(Time_Ticks() - start) * 1000.0 / (double)Time_TicksPerSecond());
}

void RememberProgram(const std::string& parts)
{
    g_moreShaders += parts + "~~\n";
    int error = 0;
    bool busy = false;
    if (FileStream* file = Stream_Open(kShaderFile, FILE_OPEN_CREATE, &error, &busy)) {
        Stream_Write(file, g_moreShaders.data(), (uint32_t)g_moreShaders.size());
        Stream_Close(file);
    }
}
#endif

// The program of the two shaders that are set.
Program* CurrentProgram()
{
    ScopedLock lock(g_lock);
    const GfxShader* pixel = g_pixelShader;
#if defined(SMB_HIDE_COVERED)
    // A mark has no colour. Its vertices are worked out in the same words, so
    // that it is of just the pixels that will be drawn.
    static const GfxShader kNoColour = [] {
        GfxShader shader;
        shader.body = "final = vec4(1.0);\n";
        return shader;
    }();
    if (Marking())
        pixel = &kNoColour;
#endif
    const std::pair<const GfxShader*, const GfxShader*> key(g_vertexShader, pixel);
    auto found = g_programs.find(key);
    if (found != g_programs.end())
        return found->second;
    std::string attributes, varyings, unset;
    for (int i = 0; i < NUM_ATTRIBS - ATTRIB_TEXCOORD; ++i) {
        const char n = (char)('0' + i);
        if (g_vertexShader->texCoords[i])
            attributes += std::string("attribute vec2 aTex") + n + ";\n";
        if (g_vertexShader->texCoords[i] || pixel->texCoords[i])
            varyings += std::string("varying vec2 vTex") + n + ";\n";
        if (!g_vertexShader->texCoords[i] && pixel->texCoords[i])
            unset += std::string("vTex") + n + " = vec2(0.0);\n";
    }
    if (g_vertexShader->color)
        attributes += "attribute vec4 aColor;\n";
    if (g_vertexShader->color || pixel->color)
        varyings += "varying vec4 vColor;\n";
    if (!g_vertexShader->color && pixel->color)
        unset += "vColor = vec4(1.0);\n";
    const std::string parts = attributes + "~\n" + varyings + "~\n" + unset + g_vertexShader->body + "~\n" + pixel->body;
#if defined(SMB_GL_SHADER_LIST)
    if (g_made.count(parts) == 0)
        RememberProgram(parts);
#endif
    return g_programs[key] = MakeProgram(parts);
}

// ---- States ----

GLenum BlendFactor(uint32_t v)
{
    static const GLenum kFactors[] = {
        GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
        GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE,
    };
    return v < sizeof(kFactors) / sizeof(kFactors[0]) ? kFactors[v] : GL_ONE;
}

void SendStates()
{
    if (!g_statesDirty)
        return;
    g_statesDirty = false;
    const uint32_t* s = g_renderStates;
    if (s[GFX_RS_ZENABLE])
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);
    glDepthFunc(GL_NEVER + (std::min(8u, std::max(1u, s[GFX_RS_ZFUNC])) - 1));   // the same order
    glDepthMask(s[GFX_RS_ZWRITEENABLE] ? GL_TRUE : GL_FALSE);
    if (s[GFX_RS_ALPHABLENDENABLE])
        glEnable(GL_BLEND);
    else
        glDisable(GL_BLEND);
    glBlendFunc(BlendFactor(s[GFX_RS_SRCBLEND]), BlendFactor(s[GFX_RS_DESTBLEND]));
    // ES 2 has no smallest and largest (4, 5); the game does not use them.
    glBlendEquation(s[GFX_RS_BLENDOP] == 2 ? GL_FUNC_SUBTRACT
                    : s[GFX_RS_BLENDOP] == 3 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
    // The picture is upside down, so what is clockwise on the screen is
    // counterclockwise here, the GL's front.
    if (s[GFX_RS_CULLMODE] == 2 || s[GFX_RS_CULLMODE] == 3) {
        glEnable(GL_CULL_FACE);
        glCullFace(s[GFX_RS_CULLMODE] == 3 ? GL_BACK : GL_FRONT);
    } else {
        glDisable(GL_CULL_FACE);
    }
    const uint32_t write = s[GFX_RS_COLORWRITEENABLE];
    glColorMask((write & 1) != 0, (write & 2) != 0, (write & 4) != 0, (write & 8) != 0);
#if defined(SMB_HIDE_COVERED)
    // A mark is the nearest depth there is. Nothing the game draws has it, so
    // what is tested against the depth already leaves marked pixels alone, and
    // what isn't is drawn right behind the mark, before all else.
    const float kBehindMark = 1.0f / 1024.0f;
    const GfxCovers covers = Target() == g_backBuffer ? g_covers : GFX_COVERS_OFF;
    float nearest = 0.0f, farthest = 1.0f;
    if (covers == GFX_COVERS_MARK) {
        farthest = 0.0f;
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_ALWAYS);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    } else if (covers == GFX_COVERS_KEEP && (!s[GFX_RS_ZENABLE] || (s[GFX_RS_ZFUNC] == 8 && !s[GFX_RS_ZWRITEENABLE]))) {
        nearest = farthest = kBehindMark;
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_FALSE);
    }
    if (nearest != g_nearest || farthest != g_farthest)
        glDepthRangef(g_nearest = nearest, g_farthest = farthest);
#endif
}

GLint Wrap(uint32_t address)
{
    return address == 1 ? GL_REPEAT : address == 2 ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE;
}

void SendSampler(GfxTexture* texture)
{
    const GLint filterMin = g_samplerStates[GFX_SAMP_MINFILTER] >= 2 ? GL_LINEAR : GL_NEAREST;
    const GLint filterMag = g_samplerStates[GFX_SAMP_MAGFILTER] >= 2 ? GL_LINEAR : GL_NEAREST;
    const GLint wrapS = Wrap(g_samplerStates[GFX_SAMP_ADDRESSU]), wrapT = Wrap(g_samplerStates[GFX_SAMP_ADDRESSV]);
    if (texture->filterMin != filterMin)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, texture->filterMin = filterMin);
    if (texture->filterMag != filterMag)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, texture->filterMag = filterMag);
    if (texture->wrapS != wrapS)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, texture->wrapS = wrapS);
    if (texture->wrapT != wrapT)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, texture->wrapT = wrapT);
}

void SendBuffer(GfxBuffer* buffer)
{
    if (!buffer->id)
        glGenBuffers(1, &buffer->id);
    glBindBuffer(GL_ARRAY_BUFFER, buffer->id);
    if (!buffer->dirty && buffer->allocated)
        return;
    const GLenum usage = buffer->dynamic ? GL_STREAM_DRAW : GL_STATIC_DRAW;
    const uint32_t size = (uint32_t)buffer->data.size();
    // New memory each time, so that nothing waits for the frames before.
    glBufferData(GL_ARRAY_BUFFER, size, buffer->dirtySize == size ? buffer->data.data() : nullptr, usage);
    if (buffer->dirtySize != size)
        glBufferSubData(GL_ARRAY_BUFFER, 0, buffer->dirtySize, buffer->data.data());
    buffer->allocated = size;
    buffer->dirty = false;
}

// Points the attributes at the streams. False if one has no data.
bool SendVertices()
{
    bool used[NUM_ATTRIBS] = {};
    GfxBuffer* bound = nullptr;
    for (const GfxElement& e : g_layout->elements) {
        int index;
        if (e.usage == GFX_USAGE_POSITION)
            index = ATTRIB_POSITION;
        else if (e.usage == GFX_USAGE_COLOR)
            index = ATTRIB_COLOR;
        else if (e.usage == GFX_USAGE_TEXCOORD)
            index = ATTRIB_TEXCOORD + (int)e.usageIndex;
        else
            continue;   // normals: no shader looks at them
        if (index >= NUM_ATTRIBS || e.stream >= NUM_STREAMS)
            continue;
        const Stream& stream = g_streams[e.stream];
        if (!stream.buffer)
            return false;
        if (bound != stream.buffer)
            SendBuffer(stream.buffer);
        bound = stream.buffer;
        const bool color = e.format == GFX_COLOR;
        glVertexAttribPointer((GLuint)index, color ? 4 : (GLint)e.format + 1, color ? GL_UNSIGNED_BYTE : GL_FLOAT,
                              color ? GL_TRUE : GL_FALSE, (GLsizei)stream.stride, (const void*)(uintptr_t)e.offset);
        used[index] = true;
    }
    for (int i = 0; i < NUM_ATTRIBS; ++i) {
        if (used[i] == g_attribsOn[i])
            continue;
        if (used[i])
            glEnableVertexAttribArray((GLuint)i);
        else
            glDisableVertexAttribArray((GLuint)i);
        g_attribsOn[i] = used[i];
    }
    return true;
}

void MakeBackBuffer(uint32_t width, uint32_t height)
{
    g_backBuffer = NewTexture(width, height, true);
    if (!g_target)
        g_viewport = Rect{ 0, 0, width, height };
}

} // namespace

// ---- The device ----

bool Gfx_Open(void* window, uint32_t width, uint32_t height, GfxInfo* info, char* error, size_t errorSize)
{
    if (!GlContext_Open(window, error, errorSize))
        return false;
    g_open = true;
    if (!Acquire()) {
        g_open = false;
        GlContext_Close();
        snprintf(error, errorSize, "The OpenGL ES context can't be used");
        return false;
    }
    GLint size = 0, units = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &size);
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
    info->name = "OpenGL ES 2";
    info->maxTextureWidth = info->maxTextureHeight = (uint32_t)size;
    info->maxSimultaneousTextures = (uint32_t)units;
    const char* extensions = (const char*)glGetString(GL_EXTENSIONS);
    const char* version = (const char*)glGetString(GL_VERSION);
    const char* renderer = (const char*)glGetString(GL_RENDERER);
    Log_Printf(g_engineLog, "OpenGL: %s, %s; pictures up to %i, %i at once", version ? version : "?", renderer ? renderer : "?",
               (int)size, (int)units);
    // Many; the log takes no more than 1 KB at a time.
    for (size_t from = 0, all = extensions ? strlen(extensions) : 0; from < all; from += 800)
        Log_Printf(g_engineLog, "OpenGL: %.800s", extensions + from);
    if ((extensions && strstr(extensions, "GL_OES_depth24")) || (version && strstr(version, "OpenGL ES 3")))
        g_depthFormat = GL_DEPTH_COMPONENT24_OES;
    else if (extensions && strstr(extensions, "GL_OES_depth32"))   // Piglet
        g_depthFormat = GL_DEPTH_COMPONENT32_OES;
    // What a shader sees where no texture is set: black, as in Direct3D.
    static const uint8_t kBlack[4] = { 0, 0, 0, 255 };
    glGenTextures(1, &g_noTexture);
    BindTexture(g_noTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, kBlack);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    TryCompression(extensions);
    glDisable(GL_DITHER);
    SetDefaults();
    MakeBackBuffer(width, height);
    CheckErrors("at the start");
    GlContext_Ready();
    return true;
}

void Gfx_Close()
{
    if (!g_open)
        return;
    // The context takes everything along.
    if (Acquire()) {
#if defined(SMB_HIDE_COVERED)
        if (g_nearest != 0.0f || g_farthest != 1.0f)   // but the PS4's stays
            glDepthRangef(g_nearest = 0.0f, g_farthest = 1.0f);
#endif
        GlContext_MakeCurrent(false);
    }
    g_open = false;
    g_owned = false;
    GlContext_Close();
    ScopedLock lock(g_lock);
    g_programs.clear();
    g_made.clear();
#if defined(SMB_GL_SHADER_LIST)
    g_knownMade = false;
#endif
    g_depthBuffers.clear();
    delete g_backBuffer;
    g_backBuffer = nullptr;
    // Nothing of it is there when the device is opened again, as after the
    // speed test at the start.
    g_presentProgram = Program();
    g_presentQuad = g_noTexture = 0;
    g_boundProgram = g_boundTexture = g_boundFrameBuffer = 0;
    memset(g_attribsOn, 0, sizeof(g_attribsOn));
    g_oldTextures.clear();
    g_oldFrameBuffers.clear();
    g_oldBuffers.clear();
    g_textureKB = 0;
}

bool Gfx_CanReset() { return true; }

bool Gfx_Reset(uint32_t width, uint32_t height)
{
    if (!g_open)
        return false;
    if (g_backBuffer->width != width || g_backBuffer->height != height) {
        GfxTexture* old = g_backBuffer;
        g_target = nullptr;
        MakeBackBuffer(width, height);
        Gfx_DestroyTexture(old);
    }
    return true;
}

void Gfx_BeginScene() {}
void Gfx_EndScene() {}

#if defined(SMB_FEWER_PIXELS)
// A level can be more than the graphics can draw 60 times a second with all
// of 2160p's pixels. A frame that has to wait for them to be done with those
// before it says that it's close. Then the level is drawn with fewer, in the
// upper left of the back buffer, and Gfx_Present makes that as large as the
// screen. It stays so when the level is played again.
static void ChooseShare(uint32_t width, uint32_t height, const char* name)
{
    static const float kShares[] = { 1.0f, 5.0f / 6.0f, 2.0f / 3.0f };   // 2160, 1800 and 1440 rows
    enum { SHARES = 3, AT_FIRST = 60, AGAIN = 60, LOOK_BACK = 300, TOO_MANY = 2 };
    static std::map<std::string, int> s_shares;   // by the level
    static std::string s_name;
    static int s_frames = 0, s_waits = 0, s_since = 0;
    // The menus' letters are to stay sharp; they come before any level's name.
    if (height <= 1080 || strcmp(name, "start") == 0)
        return;
    const bool heldUp = g_heldUp;
    g_heldUp = false;
    if (s_name != name) {
        s_name = name;
        s_frames = s_waits = s_since = 0;
        g_share = kShares[s_shares[s_name]];   // 0, the first, for a new one
        if (g_share < 1.0f)
            Log_Printf(g_engineLog, "OpenGL: %s is drawn with %u rows again", name, (unsigned)((float)height * g_share + 0.5f));
        return;
    }
    // The first frames also have the pictures to take in.
    if (++s_frames <= AT_FIRST)
        return;
    s_waits += heldUp;
    if (++s_since > LOOK_BACK)
        s_since = s_waits = 0;
    int& share = s_shares[s_name];
    if (s_waits < TOO_MANY || share == SHARES - 1)
        return;
    g_share = kShares[++share];
    s_waits = 0;
    s_frames = AT_FIRST - AGAIN;
    s_since = 0;
    Log_Printf(g_engineLog, "OpenGL: %s is too much for the graphics: from now on %u x %u", name,
               (unsigned)((float)width * g_share + 0.5f), (unsigned)((float)height * g_share + 0.5f));
}
#endif

bool Gfx_Present()
{
    if (!Acquire())
        return false;
#if defined(SMB_GL_SHADER_LIST)
    // Now rather than when the device is opened: the first one the game opens
    // is closed again without a frame.
    if (!g_knownMade) {
        g_knownMade = true;
        MakeKnownPrograms();
    }
#endif
#if defined(SMB_HIDE_COVERED)
    g_covers = GFX_COVERS_OFF;
#endif
    int width = 0, height = 0;
    GlContext_Size(&width, &height);
    GfxTexture* picture = g_backBuffer;
    SendTexture(picture);
    GlContext_Step("putting the frame together");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g_boundFrameBuffer = 0;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g_statesDirty = true;
    glViewport(0, 0, width, height);
    if (!g_presentProgram.id) {
        // Row 0 of the picture is its top.
        g_presentProgram = Link("attribute vec4 aPos;\nvarying vec2 vTex;\n"
                                "void main() { vTex = vec2(aPos.x, 1.0 - aPos.y); gl_Position = vec4(aPos.xy * 2.0 - 1.0, 0.0, 1.0); }\n",
                                "precision mediump float;\nuniform sampler2D uTexture;\nvarying vec2 vTex;\n"
                                "void main() { gl_FragColor = vec4(texture2D(uTexture, vTex).rgb, 1.0); }\n");
#if defined(SMB_FEWER_PIXELS)
        // For a part of it, made larger. What is beside the part, left over
        // from before, must not get into its edge.
        g_sharePresent = Link("attribute vec4 aPos;\nvarying highp vec2 vTex;\nuniform vec2 uShare;\n"
                              "void main() { vTex = vec2(aPos.x, 1.0 - aPos.y) * uShare; gl_Position = vec4(aPos.xy * 2.0 - 1.0, 0.0, 1.0); }\n",
                              "precision highp float;\nuniform sampler2D uTexture;\nuniform vec2 uLast;\nvarying highp vec2 vTex;\n"
                              "void main() { gl_FragColor = vec4(texture2D(uTexture, min(vTex, uLast)).rgb, 1.0); }\n");
        g_shareAt = glGetUniformLocation(g_sharePresent.id, "uShare");
        g_shareLast = glGetUniformLocation(g_sharePresent.id, "uLast");
#endif
        static const float kQuad[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f };
        glGenBuffers(1, &g_presentQuad);
        glBindBuffer(GL_ARRAY_BUFFER, g_presentQuad);
        glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
    }
    g_boundProgram = g_presentProgram.id;
#if defined(SMB_FEWER_PIXELS)
    if (g_share < 1.0f)
        g_boundProgram = g_sharePresent.id;
#endif
    glUseProgram(g_boundProgram);
#if defined(SMB_FEWER_PIXELS)
    if (g_share < 1.0f) {
        const Rect all = Shared(Rect{ 0, 0, picture->width, picture->height });
        const float w = (float)picture->width, h = (float)picture->height;
        glUniform2f(g_shareAt, (float)all.width / w, (float)all.height / h);
        glUniform2f(g_shareLast, ((float)all.width - 0.5f) / w, ((float)all.height - 0.5f) / h);
    }
#endif
    BindTexture(picture->id);
    bool same = (uint32_t)width == picture->width && (uint32_t)height == picture->height;
#if defined(SMB_FEWER_PIXELS)
    same = same && g_share == 1.0f;
#endif
    const GLint filter = same ? GL_NEAREST : GL_LINEAR;
    if (picture->filterMin != filter) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, picture->filterMin = filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, picture->filterMag = filter);
    }
    glBindBuffer(GL_ARRAY_BUFFER, g_presentQuad);
    for (int i = 0; i < NUM_ATTRIBS; ++i) {
        if (g_attribsOn[i] && i != ATTRIB_POSITION)
            glDisableVertexAttribArray((GLuint)i);
        g_attribsOn[i] = i == ATTRIB_POSITION;
    }
    glEnableVertexAttribArray(ATTRIB_POSITION);
    glVertexAttribPointer(ATTRIB_POSITION, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    GlContext_Step("asking for errors");
    CheckErrors("from a frame");
    const int64_t before = Time_Ticks();
    GlContext_Swap();
    const int64_t now = Time_Ticks();
    Statistics& s = g_statistics;
    if (s.last) {
        const int64_t took = now - s.last;
        ++s.frames;
        s.sum += took;
        s.shown += now - before;
        s.longest = std::max(s.longest, took);
        if (!s.first)
            s.first = now;
        if (took * 50 > Time_TicksPerSecond()) {   // over 20 ms
            if (s.slow < Statistics::MAX_SLOW) {
                const double ms = 1000.0 / (double)Time_TicksPerSecond();
                // The engine first waits until it is time for the frame.
                const int64_t yield = g_lastYield, idle = yield > s.last && yield < now ? yield - s.last : 0;
                s.slowFrames[s.slow] = { (float)((now - s.first) * ms / 1000.0), (float)(took * ms), (float)((took - idle) * ms),
                                         (float)(s.sending * ms), (float)(s.making * ms), (float)(s.clearing * ms), (float)((now - before) * ms),
                                         s.sentKB, s.draws - s.drawsBefore };
            }
            ++s.slow;
        }
    }
    s.last = now;
    s.sending = s.making = s.clearing = 0;
    s.sentKB = 0;
    s.drawsBefore = s.draws;
    {
        ScopedLock lock(g_lock);
        if (g_nextName[0] || s.frames >= 600)
            WriteStatistics();
        if (g_nextName[0]) {
            memcpy(g_framesName, g_nextName, sizeof(g_framesName));
            g_nextName[0] = 0;
        }
    }

#if defined(SMB_FEWER_PIXELS)
    ChooseShare(picture->width, picture->height, g_framesName);
#endif

    // Send some of what was loaded, so that it doesn't all come at once
    // when it is first drawn.
    const int64_t start = Time_Ticks(), most = Time_TicksPerSecond() / (g_awaited.exchange(false) ? 80 : 250);
    while (Time_Ticks() - start < most) {
        ScopedLock lock(g_lock);
        if (g_pending.empty())
            break;
        SendTexture(g_pending.front());
    }
    return false;
}

void Gfx_ReleaseThread()
{
    if (g_open && g_owned && pthread_equal(g_owner, pthread_self())) {
        GlContext_MakeCurrent(false);
        g_owned = false;
    }
}

// ---- Drawing ----

void Gfx_Clear(bool target, bool depth, uint32_t argb)
{
    if (!Acquire())
        return;
    GlContext_Step("clearing");
    BindTarget();
    // Direct3D clears the viewport, whatever the write states are.
    glEnable(GL_SCISSOR_TEST);
    const Rect area = Shared(g_viewport);
    glScissor((GLint)area.x, (GLint)area.y, (GLsizei)area.width, (GLsizei)area.height);
    if (target) {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor((float)(argb >> 16 & 255) / 255.0f, (float)(argb >> 8 & 255) / 255.0f, (float)(argb & 255) / 255.0f,
                     (float)(argb >> 24) / 255.0f);
    }
    if (depth) {
        glDepthMask(GL_TRUE);
        glClearDepthf(1.0f);
    }
    // The first one of a frame may have to wait until the graphics have a
    // buffer to draw in.
    const int64_t start = Time_Ticks();
    glClear((target ? GL_COLOR_BUFFER_BIT : 0) | (depth ? GL_DEPTH_BUFFER_BIT : 0));
    const int64_t took = Time_Ticks() - start;
    g_statistics.clearing += took;
#if defined(SMB_SCREEN_PACE)
    g_screenWait = std::max(g_screenWait, took);
#endif
#if defined(SMB_FEWER_PIXELS)
    g_heldUp = g_heldUp || took * 1000 > Time_TicksPerSecond();   // over 1 ms
#endif
    glDisable(GL_SCISSOR_TEST);
    g_statesDirty = true;
}

void Gfx_SetScissor(const GfxArea* area)
{
    g_scissorOn = area != nullptr;
    if (area)
        g_scissor = *area;
}

#if defined(SMB_SCREEN_PACE)
int64_t Gfx_TakeScreenWait()
{
    const int64_t wait = g_screenWait;
    g_screenWait = 0;
    return wait;
}

void Gfx_CountScreenShift(int64_t ticks) { g_statistics.shifted += ticks; }
#endif

bool Gfx_TexturesWaiting()
{
    ScopedLock lock(g_lock);
    g_awaited = !g_pending.empty();
    return g_awaited;
}

void Gfx_NameFrames(const char* name)
{
    ScopedLock lock(g_lock);
    snprintf(g_nextName, sizeof(g_nextName), "%s", name);
}

void Gfx_SetTarget(GfxTexture* texture)
{
    g_target = texture;
#if defined(SMB_HIDE_COVERED)
    g_statesDirty = g_statesDirty || g_covers != GFX_COVERS_OFF;
#endif
    const GfxTexture* target = Target();
    if (target)
        g_viewport = Rect{ 0, 0, target->width, target->height };   // as Direct3D does
}

void Gfx_SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    const GfxTexture* target = Target();
    if (target && (x + width > target->width || y + height > target->height))
        return;   // Direct3D refuses it
    g_viewport = Rect{ x, y, width, height };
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
    if (reg + count <= NUM_VERTEX_CONSTANTS) {
        memcpy(g_vertexConstants[reg], values, sizeof(float) * 4 * count);
        ++g_vertexVersion;
    }
}

void Gfx_SetPixelConstants(uint32_t reg, const float* values, uint32_t count)
{
    if (reg + count <= NUM_PIXEL_CONSTANTS) {
        memcpy(g_pixelConstants[reg], values, sizeof(float) * 4 * count);
        ++g_pixelVersion;
    }
}

void Gfx_Draw(GfxPrimitive primitive, uint32_t primitiveCount)
{
    if (!primitiveCount || !g_layout || !g_vertexShader || !g_pixelShader || !Acquire())
        return;
    GlContext_Step("a draw: its target");
    BindTarget();
    GlContext_Step("a draw: its states");
    const Rect viewport = Shared(g_viewport);
    glViewport((GLint)viewport.x, (GLint)viewport.y, (GLsizei)viewport.width, (GLsizei)viewport.height);
    SendStates();

    Program* program = CurrentProgram();
    if (g_boundProgram != program->id) {
        glUseProgram(program->id);
        g_boundProgram = program->id;
    }
    if (program->vertexVersion != g_vertexVersion) {
        glUniform4fv(program->vertexConstants, NUM_VERTEX_CONSTANTS, g_vertexConstants[0]);
        program->vertexVersion = g_vertexVersion;
    }
    if (program->pixelVersion != g_pixelVersion) {
        glUniform4fv(program->pixelConstants, NUM_PIXEL_CONSTANTS, g_pixelConstants[0]);
        program->pixelVersion = g_pixelVersion;
    }
    const float half[2] = { 1.0f / (float)std::max(1u, viewport.width), 1.0f / (float)std::max(1u, viewport.height) };
    if (memcmp(program->half, half, sizeof(half)) != 0) {
        glUniform2f(program->halfPixel, half[0], half[1]);
        memcpy(program->half, half, sizeof(half));
    }

    if (g_texture) {
        SendTexture(g_texture);
        BindTexture(g_texture->id);
        SendSampler(g_texture);
    } else {
        BindTexture(g_noTexture);
    }
    GlContext_Step("a draw: its vertices");
    if (!SendVertices())
        return;
    GlContext_Step("a draw");

    static const GLenum kModes[] = { GL_TRIANGLES, GL_TRIANGLE_FAN, GL_TRIANGLE_STRIP, GL_TRIANGLES, GL_POINTS, GL_LINES };
    const uint32_t n = primitiveCount;
    const uint32_t counts[] = { n * 3, n + 2, n + 2, n * 3, n, n * 2 };
    if (g_scissorOn) {
        glEnable(GL_SCISSOR_TEST);
        const Rect part = Shared(Rect{ g_scissor.x, g_scissor.y, g_scissor.width, g_scissor.height });
        glScissor((GLint)part.x, (GLint)part.y, (GLsizei)part.width, (GLsizei)part.height + (part.height != g_scissor.height));
    }
    glDrawArrays(kModes[primitive], 0, (GLsizei)counts[primitive]);
    ++g_statistics.draws;
    GlContext_Step("the game's own work");
    if (g_scissorOn)
        glDisable(GL_SCISSOR_TEST);
}

// ---- Textures ----

// Levels, the format and `dynamic` don't matter: the game samples one
// level, and its render targets are all A8R8G8B8.
GfxTexture* Gfx_CreateTexture(uint32_t width, uint32_t height, uint32_t, GfxFormat, bool renderTarget, bool)
{
    return NewTexture(width, height, renderTarget);
}

// The picture as made beforehand, or null.
static GfxTexture* FromPack(const uint8_t* png, uint32_t size)
{
    if (!g_compress)
        return nullptr;
    uint32_t w, h;
    TexturePackFormat format;
    std::vector<uint8_t> pixels;
    if (!TexturePack_Load(png, size, &w, &h, &format, &pixels) ||
        (format != TEXPACK_ARGB && !g_compressOdd && (w % 4 || h % 4)))
        return nullptr;
    GfxTexture* texture = NewTexture(w, h, false);
    if (format == TEXPACK_ARGB) {
        for (size_t i = 0; i < pixels.size(); i += 4)   // to R, G, B, A
            std::rotate(&pixels[i], &pixels[i] + 1, &pixels[i] + 4);
        texture->solidFrom = Rgba_SolidFrom(pixels.data(), w, h, &texture->opaque);
#if defined(SMB_HIDE_COVERED)
        Rgba_OpaqueBlocks(pixels.data(), w, h, &texture->opaqueBlocks);
#endif
    } else {
        texture->compressed = format == TEXPACK_DXT5 ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT : GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
        texture->solidFrom = Dxt_SolidFrom(pixels.data(), w, h, format == TEXPACK_DXT5, &texture->opaque);
#if defined(SMB_HIDE_COVERED)
        Dxt_OpaqueBlocks(pixels.data(), w, h, format == TEXPACK_DXT5, &texture->opaqueBlocks);
#endif
    }
    texture->pixels.swap(pixels);
    return texture;
}

float Gfx_SolidFrom(const GfxTexture* texture, bool* opaque)
{
    if (!texture || texture->solidFrom >= texture->height)
        return 1.0f;
    *opaque = texture->opaque;
    return (float)texture->solidFrom / (float)texture->height;
}

#if defined(SMB_HIDE_COVERED)
bool Gfx_IsOpaque(const GfxTexture* texture, float left, float top, float right, float bottom)
{
    if (!texture || texture->opaqueBlocks.empty())
        return false;
    // With the pixels beside them, which the filter takes in.
    const int width = (int)texture->width, height = (int)texture->height, across = (width + 3) / 4;
    const int x0 = (int)floorf(left * (float)width) - 1, x1 = (int)ceilf(right * (float)width) + 1;
    const int y0 = (int)floorf(top * (float)height) - 1, y1 = (int)ceilf(bottom * (float)height) + 1;
    if (x0 < 0 || y0 < 0 || x1 >= width || y1 >= height)
        return false;
    for (int y = y0 / 4; y <= y1 / 4; ++y)
        for (int x = x0 / 4; x <= x1 / 4; ++x)
            if (!texture->opaqueBlocks[(size_t)(y * across + x)])
                return false;
    return true;
}

bool Gfx_SetCovers(GfxCovers covers)
{
#if defined(SMB_PLATFORM_PS4)
    if (!glDepthRangef)
        return false;
#endif
    if (g_covers != covers)
        g_statesDirty = true;
    g_covers = covers;
    return true;
}
#endif

GfxTexture* Gfx_CreateImageTexture(const void* data, uint32_t size, uint32_t* width, uint32_t* height)
{
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> pixels;
    if (GfxTexture* ready = FromPack((const uint8_t*)data, size)) {
        *width = ready->width;
        *height = ready->height;
        ScopedLock lock(g_lock);
        g_pending.push_back(ready);
        return ready;
    }
    if (!Png_Decode((const uint8_t*)data, size, &w, &h, &pixels))
        return nullptr;
    GfxTexture* texture = NewTexture(w, h, false);
    texture->solidFrom = Rgba_SolidFrom(pixels.data(), w, h, &texture->opaque);
    texture->pixels.swap(pixels);
    Compress(texture);
#if defined(SMB_HIDE_COVERED)
    // Of what the GL gets, which isn't the same when it was compressed just now.
    if (texture->compressed)
        Dxt_OpaqueBlocks(texture->pixels.data(), w, h, texture->compressed == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, &texture->opaqueBlocks);
    else
        Rgba_OpaqueBlocks(texture->pixels.data(), w, h, &texture->opaqueBlocks);
#endif
    *width = w;
    *height = h;
    ScopedLock lock(g_lock);
    g_pending.push_back(texture);
    return texture;
}

void Gfx_DestroyTexture(GfxTexture* texture)
{
    if (!texture)
        return;
    {
        ScopedLock lock(g_lock);
        g_pending.erase(std::remove(g_pending.begin(), g_pending.end(), texture), g_pending.end());
        if (g_open && texture->id) {
            g_oldTextures.push_back(texture->id);
            g_textureKB -= texture->bytes >> 10;
        }
        if (g_open && texture->frameBuffer)
            g_oldFrameBuffers.push_back(texture->frameBuffer);
    }
    if (g_texture == texture)
        g_texture = nullptr;
    if (g_target == texture)
        g_target = nullptr;
    delete texture;
}

// ---- Vertices ----

GfxBuffer* Gfx_CreateBuffer(uint32_t size, bool dynamic, bool, int*)
{
    GfxBuffer* buffer = new GfxBuffer;
    buffer->dynamic = dynamic;
    buffer->data.resize(size);
    return buffer;
}

void Gfx_DestroyBuffer(GfxBuffer* buffer)
{
    if (!buffer)
        return;
    if (g_open && buffer->id) {
        ScopedLock lock(g_lock);
        g_oldBuffers.push_back(buffer->id);
    }
    for (Stream& stream : g_streams)
        if (stream.buffer == buffer)
            stream.buffer = nullptr;
    delete buffer;
}

void* Gfx_LockBuffer(GfxBuffer* buffer, uint32_t size, bool discard)
{
    // 0 is all of it, as in Direct3D.
    const uint32_t whole = (uint32_t)buffer->data.size();
    size = size == 0 ? whole : std::min(size, whole);
    buffer->dirtySize = discard ? size : whole;
    return buffer->data.data();
}

void Gfx_UnlockBuffer(GfxBuffer* buffer) { buffer->dirty = true; }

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
    std::string problem;
    if (desc.vertex ? VertexBody(desc, shader, &problem) : PixelBody(desc, shader, &problem))
        return shader;
    snprintf(error, errorSize, "%s", problem.c_str());
    delete shader;
    return nullptr;
}

void Gfx_DestroyShader(GfxShader* shader)
{
    if (!shader)
        return;
    ScopedLock lock(g_lock);
    for (auto it = g_programs.begin(); it != g_programs.end();) {
        if (it->first.first == shader || it->first.second == shader) {
            it = g_programs.erase(it);
        } else {
            ++it;
        }
    }
    if (g_vertexShader == shader)
        g_vertexShader = nullptr;
    if (g_pixelShader == shader)
        g_pixelShader = nullptr;
    delete shader;
}

void Gfx_SetVertexShader(GfxShader* shader) { g_vertexShader = shader; }
void Gfx_SetPixelShader(GfxShader* shader) { g_pixelShader = shader; }

} // namespace Platform
