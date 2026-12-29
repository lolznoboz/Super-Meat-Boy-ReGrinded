// The OpenGL ES 2 context of the PS4: Piglet, the system's own OpenGL ES,
// which its browser draws with (see the piglet sample of OpenOrbis).
//
// The game's shaders are GLSL and have to be compiled on the console. The
// Piglet of a PS4 as sold can't do that. Homebrew has the player supply the
// one of a developer's system, 4.74, with its compiler:
//     libScePigletv2VSH.sprx     744,208 bytes
//     libSceShaccVSH.sprx     10,394,272 bytes
// They are Sony's and can't be part of this project. Even that Piglet has to
// be told that its compiler is there; the places to write to were found by
// flatz (https://github.com/flatz/ps4_gl_test) and are right for this one
// version only.
#include "platform/gl/GlContext.h"
#include "engine/Log.h"
#include "platform/PlatformWindow.h"
#include "platform/posix/PlatformPaths.h"
#include "platform/ps4/Console_PS4.h"
#include "platform/ps4/Piglet.h"

#include <orbis/SystemService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <string>

namespace Platform {

namespace Piglet {
#define PIGLET_DEFINE(name) decltype(p_##name) p_##name = nullptr;
PIGLET_CALLS(PIGLET_DEFINE)
decltype(p_glDepthRangef) p_glDepthRangef = nullptr;
} // namespace Piglet

const char* volatile g_glStep = "nothing yet";
volatile unsigned    g_glFrames = 0;   // shown so far

namespace {

uint32_t g_width = 1920, g_height = 1080;   // of the window, which stays

EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;

// The module's handle, or -1.
int32_t LoadModule(const std::string& path)
{
    const int32_t handle = (int32_t)sceKernelLoadStartModule(path.c_str(), 0, nullptr, 0, nullptr, nullptr);
    Log_Printf(g_engineLog, "PS4: %s: %s %08x", path.c_str(), handle > 0 ? "loaded," : "not loaded,", (unsigned)handle);
    return handle > 0 ? handle : -1;
}

// Code can't be written to as it is.
bool WriteCode(uint8_t* at, const void* data, size_t size)
{
    const uintptr_t page = (uintptr_t)at & ~(uintptr_t)0x3fff;
    const size_t span = ((uintptr_t)at + size - page + 0x3fff) & ~(size_t)0x3fff;
    const int32_t result = sceKernelMprotect((const void*)page, span, 7);   // read, write, run
    if (result != 0) {
        Log_Printf(g_engineLog, "PS4: Piglet's code can't be written to: %08x", (unsigned)result);
        return false;
    }
    memcpy(at, data, size);
    return true;
}

// Lets Piglet use the compiler. False if this is not the Piglet it is for.
bool TurnCompilerOn(int32_t piglet, int32_t compiler)
{
    OrbisKernelModuleInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    const int32_t result = sceKernelGetModuleInfo((OrbisKernelModule)piglet, &info);
    if (result != 0) {
        Log_Printf(g_engineLog, "PS4: nothing is known about Piglet: %08x", (unsigned)result);
        return false;
    }
    uint8_t* base = (uint8_t*)info.segmentInfo[0].address;
    for (uint32_t i = 0; i < info.segmentCount && i < 4; ++i)
        Log_Printf(g_engineLog, "PS4: Piglet's part %u: %p, %x bytes", (unsigned)i, info.segmentInfo[i].address,
                   (unsigned)info.segmentInfo[i].size);
    // The code of the one version is this long, and may be told in whole pages.
    const uint32_t size = info.segmentInfo[0].size;
    if (((size + 0x3fff) & ~0x3fffu) != 0xac000) {
        Log_Printf(g_engineLog, "PS4: this is not the Piglet of 4.74");
        return false;
    }
    static const uint8_t kYes[5] = { 0x31, 0xc0, 0xff, 0xc0, 0x90 };   // the check for the compiler says 1
    uint8_t* check = base + 0x5451f;
    Log_Printf(g_engineLog, "PS4: Piglet's check: %02x %02x %02x %02x %02x", check[0], check[1], check[2], check[3], check[4]);
    // Copies that go around often have this one changed already.
    if (memcmp(check, kYes, sizeof(kYes)) != 0 && !WriteCode(check, kYes, sizeof(kYes)))
        return false;
    // Its variables: there is a compiler, it is loaded, and which one it is.
    base[0xb2dec] = 0;
    base[0xb2ded] = 0;
    base[0xb2dee] = 1;
    base[0xb2e21] = 1;
    memcpy(base + 0xb2e24, &compiler, sizeof(compiler));
    return true;
}

bool FindCalls(int32_t piglet)
{
    bool all = true;
#define PIGLET_FIND(name) \
    if (sceKernelDlsym(piglet, #name, (void**)&Piglet::p_##name) != 0 || !Piglet::p_##name) { \
        Log_Printf(g_engineLog, "PS4: Piglet has no %s", #name); \
        all = false; \
    }
    PIGLET_CALLS(PIGLET_FIND)
#undef PIGLET_FIND
    // The game has another way without this one.
    if (sceKernelDlsym(piglet, "glDepthRangef", (void**)&Piglet::p_glDepthRangef) != 0)
        Piglet::p_glDepthRangef = nullptr;
    return all;
}

// 1 with its compiler, 0 without, -1 if there is none.
int LoadPiglet()
{
    const std::string folders[] = { WriteFolder(), std::string(GameFolder()) + "sce_module/",
                                    "/data/self/system/common/lib/" };
    for (const std::string& folder : folders) {
        const int32_t piglet = LoadModule(folder + "libScePigletv2VSH.sprx");
        if (piglet < 0)
            continue;
        if (!FindCalls(piglet))
            return -1;
        const int32_t compiler = LoadModule(folder + "libSceShaccVSH.sprx");
        return compiler >= 0 && TurnCompilerOn(piglet, compiler) ? 1 : 0;
    }
    return -1;
}

// Sets Piglet up with a window of g_width x g_height. Null, or what failed.
const char* OpenWindow()
{
    OrbisPglConfig memory;
    memset(&memory, 0, sizeof(memory));
    memory.size = sizeof(memory);
    memory.flags = ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY | 0x60;
    memory.processOrder = 1;
    memory.systemSharedMemorySize = 250 * 1024 * 1024;
    memory.videoSharedMemorySize = 512 * 1024 * 1024;
    // Textures come out of this one. All a program gets of it is 448 MB, and
    // the game's own memory is in there too.
    memory.maxMappedFlexibleMemory = (g_width > 1920 ? 248 : 232) * 1024 * 1024;
    memory.drawCommandBufferSize = 1 * 1024 * 1024;
    memory.lcueResourceBufferSize = 16 * 1024 * 1024;
    memory.dbgPosCmd_0x40 = g_width;
    memory.dbgPosCmd_0x44 = g_height;
    memory.unk_0x5C = 2;
    static const EGLint kConfig[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0, EGL_SAMPLE_BUFFERS, 0, EGL_SAMPLES, 0,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE,
    };
    static const EGLint kContext[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    static const EGLint kWindow[] = { EGL_RENDER_BUFFER, EGL_BACK_BUFFER, EGL_NONE };
    static OrbisPglWindow window;
    window = { 0, (khronos_uint32_t)g_width, (khronos_uint32_t)g_height, 0 };
    EGLConfig config = nullptr;
    EGLint count = 0;
    if (!scePigletSetConfigurationVSH(&memory))
        return "scePigletSetConfigurationVSH";
    if ((g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY)) == EGL_NO_DISPLAY)
        return "eglGetDisplay";
    if (!eglInitialize(g_display, nullptr, nullptr))
        return "eglInitialize";
    if (!eglBindAPI(EGL_OPENGL_ES_API))
        return "eglBindAPI";
    // Not 1, though Piglet takes it: every program known to draw with it on a
    // console has 0. The engine keeps the time of its frames itself. To try the
    // other, there can be a file: vsync.txt in /data/SuperMeatBoy/.
    const bool wait = access((std::string(WriteFolder()) + "vsync.txt").c_str(), F_OK) == 0;
    if (wait)
        Log_Printf(g_engineLog, "PS4: there is a vsync.txt, so each frame waits for the screen");
    if (!eglSwapInterval(g_display, wait ? 1 : 0))
        return "eglSwapInterval";
    if (!eglChooseConfig(g_display, kConfig, &config, 1, &count) || count < 1)
        return "eglChooseConfig";
    if ((g_surface = eglCreateWindowSurface(g_display, config, &window, kWindow)) == EGL_NO_SURFACE)
        return "eglCreateWindowSurface";
    if ((g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, kContext)) == EGL_NO_CONTEXT)
        return "eglCreateContext";
    if (!GlContext_MakeCurrent(true))
        return "eglMakeCurrent";
    return nullptr;
}

void CloseWindow()
{
    if (g_display == EGL_NO_DISPLAY)
        return;
    if (g_context != EGL_NO_CONTEXT)
        eglDestroyContext(g_display, g_context);
    if (g_surface != EGL_NO_SURFACE)
        eglDestroySurface(g_display, g_surface);
    eglTerminate(g_display);
    g_context = EGL_NO_CONTEXT;
    g_surface = EGL_NO_SURFACE;
    g_display = EGL_NO_DISPLAY;
}

} // namespace

bool GlContext_Open(void*, char* error, size_t errorSize)
{
    GlContext_Step("starting Piglet");
    // The game opens its device twice. Piglet is set up once and stays.
    if (g_context != EGL_NO_CONTEXT)
        return GlContext_MakeCurrent(true);
    Log_Printf(g_engineLog, "PS4: made on " __DATE__ " at " __TIME__);
    static const int s_piglet = LoadPiglet();
    if (s_piglet <= 0) {
        snprintf(error, errorSize, s_piglet < 0 ? "Put libScePigletv2VSH.sprx and libSceShaccVSH.sprx into /data/SuperMeatBoy/"
                                                : "libSceShaccVSH.sprx is missing, or not from the same system as Piglet (4.74)");
        return false;
    }
    Console_ScreenSize(&g_width, &g_height);
    if (g_width > 1920)
        Console_TryLargeScreen();
    const char* step = OpenWindow();
    if (step && g_width > 1920) {
        Log_Printf(g_engineLog, "ERROR: PS4: no 2160p, %s failed: 0x%x", step, (unsigned)eglGetError());
        CloseWindow();
        Console_NoLargeScreen();
        Console_ScreenSize(&g_width, &g_height);
        step = OpenWindow();
    }
    if (step) {
        snprintf(error, errorSize, "%s failed: 0x%x", step, (unsigned)eglGetError());
        Log_Printf(g_engineLog, "PS4: %s", error);
        return false;
    }
    Log_Printf(g_engineLog, "PS4: a window of %u x %u", (unsigned)g_width, (unsigned)g_height);
    GLboolean compiler = GL_FALSE;
    glGetBooleanv(GL_SHADER_COMPILER, &compiler);
    Log_Printf(g_engineLog, "PS4: Piglet says %s compiler", compiler ? "it has a" : "it has no");
    return true;
}

void GlContext_Ready()
{
    // An empty picture, before the game's own, and only then away with the
    // system's: should this one not come, it isn't the game's drawing.
    glViewport(0, 0, (GLsizei)g_width, (GLsizei)g_height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    GlContext_Swap();
    sceSystemServiceHideSplashScreen();
}

void GlContext_Close()
{
    if (g_context != EGL_NO_CONTEXT)
        GlContext_MakeCurrent(false);
}

bool GlContext_MakeCurrent(bool current)
{
    const EGLSurface surface = current ? g_surface : EGL_NO_SURFACE;
    if (eglMakeCurrent(g_display, surface, surface, current ? g_context : EGL_NO_CONTEXT))
        return true;
    static int s_failed = 0;
    if (++s_failed <= 10)
        Log_Printf(g_engineLog, "ERROR: PS4: the context can't be %s: %x", current ? "taken" : "let go", (unsigned)eglGetError());
    return false;
}

void GlContext_Size(int* width, int* height)
{
    *width = (int)g_width;
    *height = (int)g_height;
}

// Piglet shows the frames by itself and doesn't tell when. The system knows:
// how many pictures it has put on the screen, and when the last one.
static struct
{
    int32_t  handle = -1;       // of Piglet's screen
    uint64_t shown = 0, at = 0;   // so far, and when (microseconds)
    unsigned frames = 0, pictures = 0, held = 0, offBeat = 0, waiting = 0;
    uint64_t began = 0;
    char     when[120] = {};      // the first few that were held
} g_screen;

static bool ScreenStatus(int32_t handle, OrbisVideoOutFlipStatus* status)
{
    // With room to spare, should the system write more than is known of it.
    static uint64_t s_room[64];
    memset(s_room, 0, sizeof(s_room));
    if (sceVideoOutGetFlipStatus(handle, (OrbisVideoOutFlipStatus*)s_room) != 0)
        return false;
    memcpy(status, s_room, sizeof(*status));
    return true;
}

static void WatchScreen(unsigned frame)
{
    OrbisVideoOutFlipStatus status;
    if (frame == 60) {
        // The handle is one of the low numbers. The screen that has shown
        // the most is this one.
        uint64_t most = 0;
        for (int32_t handle = 0; handle < 256; ++handle) {
            if (!ScreenStatus(handle, &status))
                continue;
            Log_Printf(g_engineLog, "PS4: screen %d has shown %u pictures", (int)handle, (unsigned)status.num);
            if (status.num > most) {
                most = status.num;
                g_screen.handle = handle;
            }
        }
        if (g_screen.handle < 0)
            Log_Printf(g_engineLog, "PS4: the screen can't be watched");
    }
    if (g_screen.handle < 0 || !ScreenStatus(g_screen.handle, &status))
        return;
    ++g_screen.frames;
    g_screen.waiting += (unsigned)(status.numFlipPending + status.numGpuFlipPending);
    const uint64_t more = status.num - g_screen.shown, time = status.ptime - g_screen.at;
    if (more == 0)
        return;
    const bool first = g_screen.shown == 0 || time > 1000000;
    g_screen.shown = status.num;
    g_screen.at = status.ptime;
    if (!g_screen.began)
        g_screen.began = status.ptime;
    if (first)
        return;
    const double kEach = 1000000.0 * 1001.0 / 60000.0;   // 59.94 times a second
    const double screens = floor((double)time / kEach + 0.5);
    g_screen.pictures += (unsigned)more;
    if (fabs((double)time - screens * kEach) > 2000.0)
        ++g_screen.offBeat;
    if (screens > (double)more) {
        g_screen.held += (unsigned)(screens - (double)more);
        const size_t used = strlen(g_screen.when);
        if (used < sizeof(g_screen.when) - 12)
            snprintf(g_screen.when + used, sizeof(g_screen.when) - used, " %.1f", (double)(status.ptime - g_screen.began) / 1e6);
    }
}

bool GlContext_ScreenReport(char* text, size_t size)
{
    if (!g_screen.frames)
        return false;
    snprintf(text, size, "the screen showed %u of them, %u times one stayed too long (after%s s), %u not on its beat, %.2f waiting",
             g_screen.pictures, g_screen.held, g_screen.held ? g_screen.when : " 0", g_screen.offBeat,
             (double)g_screen.waiting / g_screen.frames);
    g_screen.frames = g_screen.pictures = g_screen.held = g_screen.offBeat = g_screen.waiting = 0;
    g_screen.began = 0;
    g_screen.when[0] = 0;
    return true;
}

void GlContext_Swap()
{
    static unsigned s_frame = 0, s_failed = 0;
    GlContext_Step("showing a frame");
    if (s_frame < 5)
        Log_Printf(g_engineLog, "PS4: showing frame %u", s_frame);
    const EGLBoolean shown = eglSwapBuffers(g_display, g_surface);
    if (!shown && ++s_failed <= 10)
        Log_Printf(g_engineLog, "ERROR: PS4: frame %u can't be shown: %x", s_frame, (unsigned)eglGetError());
    if (s_frame < 5)
        Log_Printf(g_engineLog, "PS4: frame %u was shown", s_frame);
    g_glFrames = s_frame + 1;
    WatchScreen(s_frame);
    if (s_frame == 300 && g_width > 1920)
        Console_LargeScreenWorks();
    GlContext_Step("the game's own work");
    if (s_frame++ % 600 == 0) {
        size_t left = 0;   // OpenOrbis's header has the parameter wrong
        if (((int32_t(*)(size_t*))sceKernelAvailableFlexibleMemorySize)(&left) == 0)
            Log_Printf(g_engineLog, "PS4: %u MB of memory left", (unsigned)(left >> 20));
    }
}

} // namespace Platform
