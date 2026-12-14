// Src\Engine.cpp: engine start-up, main loop and shutdown.
#include "Engine.h"
#include "D3DGraphics.h"
#include "Graphics.h"
#include "ResourcePool.h"
#include "Texture.h"
#include "FilePackage.h"
#include "GameInterface.h"
#include "GameLocalizedText.h"
#include "Log.h"
#include "Registry.h"
#include "Window.h"

#include <mmsystem.h>
#include <math.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>

#pragma comment(lib, "winmm.lib")

Engine* g_engine = nullptr;            // DAT_0070bf28
int g_detailLevel = DETAIL_HIGH;       // DAT_00711ed4
int g_restartRequested = 0;            // DAT_0070bee4
int g_ignoreFragCache = 0;             // DAT_006fa104
const char* g_versionString = "1.2.5";
std::string g_restartArguments;        // DAT_006f9138 (std::string)

static char* g_scratch1K = nullptr;    // DAT_00711380 (also holds the window title)
static char* g_scratch2K = nullptr;    // DAT_00711384

static LARGE_INTEGER g_perfFrequency;  // DAT_0070bf78
static LARGE_INTEGER g_perfStart;      // DAT_0070bf80
static DWORD g_startTime;              // DAT_0070bf00

// Packs a resolution the way the original keeps it in one dword.
struct Resolution
{
    uint16_t width, height;
};

static Resolution Res(uint16_t w, uint16_t h)
{
    Resolution r = { w, h };
    return r;
}

// ---------------------------------------------------------------------------

void Engine::ParseArgument(const char* arg, bool singleArgument)
{
    // The two parsing loops in the original differ slightly: with several
    // arguments, -ultralowdetail logs "Forced Low Detail", and -960x540 is
    // only recognised as the whole command line. Kept as found. (g_detailLevel is reset to 1 right after
    // parsing anyway; the render test picks the real level.)
    if (strcmp(arg, "-nopackage") == 0) {
        m_usePackages = false;
    } else if (strcmp(arg, "-notest") == 0) {
        m_renderTest = false;
    } else if (strcmp(arg, "-highdetail") == 0) {
        g_detailLevel = DETAIL_HIGH;
        Log_Printf(g_engineLog, "Forced High Detail");
    } else if (strcmp(arg, "-meddetail") == 0) {
        g_detailLevel = DETAIL_MED;
        Log_Printf(g_engineLog, "Forced Med Detail");
    } else if (strcmp(arg, "-lowdetail") == 0) {
        g_detailLevel = DETAIL_LOW;
        Log_Printf(g_engineLog, "Forced Low Detail");
    } else if (strcmp(arg, "-ultralowdetail") == 0) {
        g_detailLevel = DETAIL_ULTRALOW;
        Log_Printf(g_engineLog, singleArgument ? "Force Ultra Low Detail" : "Forced Low Detail");
    } else if (strcmp(arg, "-fullscreen") == 0) {
        m_forceFullscreen = true;
    } else if (strcmp(arg, "-windowed") == 0) {
        m_forceWindowed = true;
    } else if (strcmp(arg, "-640x480") == 0) {
        m_640x480 = true;
    } else if (strcmp(arg, "-800x600") == 0) {
        m_800x600 = true;
    } else if (strcmp(arg, "-1024x768") == 0) {
        m_1024x768 = true;
    } else if (strcmp(arg, "-1280x720") == 0) {
        m_1280x720 = true;
    } else if (strcmp(arg, "-1920x1080") == 0) {
        m_1920x1080 = true;
    } else if (singleArgument && strcmp(arg, "-960x540") == 0) {
        m_960x540 = true;   // only recognised when it is the whole command line
    } else if (strcmp(arg, "-devmode") == 0) {
        m_devMode = true;
        m_1280x720 = true;
    } else if (strcmp(arg, "-ignorefragcache") == 0) {
        g_ignoreFragCache = 1;
    }
}

void Engine::ParseCommandLine(const char* commandLine)
{
    if (!commandLine)
        return;
    // 0x0044b950 splits on ' '. A command line without spaces is one argument.
    std::vector<std::string> args;
    std::string cur;
    bool sawSpace = false;
    for (const char* p = commandLine; *p; ++p) {
        if (*p == ' ') {
            args.push_back(cur);
            cur.clear();
            sawSpace = true;
        } else {
            cur += *p;
        }
    }
    args.push_back(cur);
    if (!sawSpace) {
        ParseArgument(commandLine, true);
        return;
    }
    for (size_t i = 0; i < args.size(); ++i)
        ParseArgument(args[i].c_str(), false);
}

// 0x004f6cd0
Engine::Engine(const EngineParams& params)
{
    QueryPerformanceFrequency(&g_perfFrequency);
    QueryPerformanceCounter(&g_perfStart);
    srand((unsigned)time(nullptr));   // 0x005d39b2(0) -> 0x005d5e0c

    g_scratch1K = (char*)malloc(0x1000);
    g_scratch2K = (char*)malloc(0x2000);
    g_engine = this;
    m_unk60 = 1;

    ParseCommandLine(params.commandLine);
    g_detailLevel = DETAIL_HIGH;
    m_noGame = params.noGame;

    // The original looks up GetLogicalProcessorInformation and reads the
    // process affinity mask here; nothing uses the result yet.

    g_registry = new Registry(0);
    Registry::Entry* regWidth = nullptr;
    Registry::Entry* regHeight = nullptr;
    bool haveSavedSize = g_registry->Get("winwidth", &regWidth) & g_registry->Get("winheight", &regHeight);

    // Widescreen if the desktop is closer to 16:9 than to 4:3.
    DEVMODEA mode = {};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    float desktopAspect = (float)mode.dmPelsWidth / (float)mode.dmPelsHeight;
    int widescreen = fabsf(1.7777778f - desktopAspect) <= fabsf(1.3333334f - desktopAspect) ? 1 : 0;

    WindowDesc desc;
    sprintf(g_scratch1K, "Super Meat Boy v%s", g_versionString);
    strncpy(desc.title, g_scratch1K, sizeof(desc.title) - 1);
    desc.unk00 = (uint32_t)(uintptr_t)params.instance;
    if (params.createWindow != 1) {
        desc.externalHwnd = params.externalHwnd;
    } else {
        desc.show = 1;
    }
    desc.createWindow = params.createWindow == 1 ? 1 : 0;
    Resolution res = Res(640, 480);

    Log_Printf(g_engineLog, "Creating Window");
    if (!m_renderTest) {
        if (!haveSavedSize && !m_1280x720 && !m_1024x768 && !m_640x480 && !m_800x600 && !m_1920x1080) {
            res = Res(800, 600);
            desc.fullscreen = m_1280x720;
            if (m_960x540)
                res = Res(960, 540);
        } else {
            res = Res((uint16_t)regWidth->value.i, (uint16_t)regHeight->value.i);
            regWidth->type = Registry::TYPE_INT;
            regHeight->type = Registry::TYPE_INT;
            if (m_1024x768) res = Res(1024, 768);
            else if (m_800x600) res = Res(800, 600);
            else if (m_640x480) res = Res(640, 480);
            else if (m_1280x720) res = Res(1280, 720);
            else if (m_1920x1080) res = Res(1920, 1080);
            else if (m_960x540) res = Res(960, 540);
        }
        if (m_forceFullscreen || m_forceWindowed)
            desc.fullscreen = m_forceFullscreen ? 1 : 0;
    }
    desc.width = res.width;
    desc.height = res.height;

    // With the render test on (the default), this first window, resource
    // pool and graphics device only exist to time some test frames; they
    // are torn down and created again below at the chosen detail level.
    new Window(desc);
    m_hwnd = g_window->Handle();
    Log_Printf(g_engineLog, "Window Created");
    Log_Printf(g_engineLog, "Creating Resource Pool");
    CreateResourcePool();
    Log_Printf(g_engineLog, "Resource Pool Created");
    if (!m_renderTest)
        InitSteam();
    CreateGraphics();

    if (m_usePackages) {
        g_gameData = new FilePackage("gamedata.dat");
        g_gameAudio = new FilePackage("gameaudio.dat");
    }
    // 0x00454cf0: TODO
    CreateAudio();

    if (m_renderTest) {
        RunRenderTest();
        DestroyGraphics();
        delete g_window;
    }

    // Window size for the real window.
    g_detailLevel = DETAIL_HIGH;   // TODO: the render test's choice should survive; the export loses it
    Registry::Entry* regWide = nullptr;
    bool wideChanged = g_registry->Get("widescreen", &regWide) && ((regWide->value.i == 1) != (widescreen == 1));
    regWide->value.i = widescreen;
    regWide->type = Registry::TYPE_INT;
    if (!haveSavedSize || wideChanged) {
        if (g_detailLevel == DETAIL_LOW || g_detailLevel == DETAIL_ULTRALOW)
            res = widescreen == 1 ? Res(853, 480) : Res(640, 480);
        else if (g_detailLevel == DETAIL_MED)
            res = widescreen == 1 ? Res(1280, 720) : Res(1024, 768);
        else
            res = widescreen == 1 ? Res(1680, 1050) : Res(1600, 1200);
    } else {
        res = Res((uint16_t)regWidth->value.i, (uint16_t)regHeight->value.i);
    }
    // 0x004f8ef0(&width, &height): TODO, probably fits the size to a supported display mode.
    g_registry->Get("winwidth", &regWidth);
    regWidth->type = Registry::TYPE_INT;
    regWidth->value.i = res.width;
    g_registry->Get("winheight", &regHeight);
    regHeight->type = Registry::TYPE_INT;
    regHeight->value.i = res.height;
    if (m_1024x768) res = Res(1024, 768);
    else if (m_800x600) res = Res(800, 600);
    else if (m_640x480) res = Res(640, 480);
    else if (m_1280x720) res = Res(1280, 720);
    else if (m_1920x1080) res = Res(1920, 1080);
    else if (m_960x540) res = Res(960, 540);
    desc.width = res.width;
    desc.height = res.height;

    Registry::Entry* regFullscreen = nullptr;
    if (!g_registry->Get("fullscreen", &regFullscreen)) {
        regFullscreen->type = Registry::TYPE_INT;
        regFullscreen->value.i = 1;
    }
    if (m_forceFullscreen || m_forceWindowed) {
        desc.fullscreen = m_forceFullscreen ? 1 : 0;
        regFullscreen->value.i = desc.fullscreen;
    } else {
        desc.fullscreen = regFullscreen->value.i == 1 ? 1 : 0;
    }

    if (m_renderTest) {
        new Window(desc);
        InitSteam();
        CreateResourcePool();
        CreateGraphics();
    }

    // 0x00505330, 0x00520f90, 0x00506540 (0x38 bytes), 0x0051a9c0 (0x34
    // bytes): TODO. In the original log the EFIGS font loads here.
    Log::Unindent(g_engineLog);
    // 0x00512b90 (4 bytes), 0x004f2af0, 0x004f2320, 0x00458ea0, 0x00505040: TODO
    g_startTime = timeGetTime();

    LocalizedText_Load("locdb.txt");

    if (m_noGame == 0) {
        m_game = params.game;
        m_game->Init();
    }

    // Frame time: 1 / refresh rate, but never below m_minFrameTime.
    // TODO: the refresh rate comes from the graphics device (DAT_0070b598).
    m_frameTime = 1.0f / 60.0f;
    if (m_frameTime <= m_minFrameTime)
        m_frameTime = m_minFrameTime;

    // 0x0044c4d0 / 0x0044c4f0 / 0x0044c1e0: starts a worker thread
    // (LAB_004f95c0). TODO.

    Registry::Entry* e = nullptr;
    g_registry->Get("winheight", &e);
    e->value.i = g_window->Height();
    e->type = Registry::TYPE_INT;
    g_registry->Get("winwidth", &e);
    e->value.i = g_window->Width();
    e->type = Registry::TYPE_INT;
    g_registry->Get("fullscreen", &e);
    e->type = Registry::TYPE_INT;
    e->value.i = g_window->Fullscreen() ? 1 : 0;
    // The original calls 0x00455bd0 (Registry::Save) here, but its `this`
    // is lost in the export, and the original log shows no Reg0.dat write
    // at this point, so it is not g_registry (or it bails out early).
    // TODO: find the object in the disassembly.
}

// 0x004f8300
Engine::~Engine()
{
    if (g_restartRequested) {
        char exe[0x100];
        GetModuleFileNameA(GetModuleHandleA(nullptr), exe, sizeof(exe));
        SHELLEXECUTEINFOA info = {};
        info.cbSize = sizeof(info);
        info.hwnd = g_window ? g_window->Handle() : nullptr;
        info.lpVerb = "open";
        info.lpFile = exe;
        info.lpParameters = g_restartArguments.c_str();
        info.nShow = SW_SHOWDEFAULT;
        ShellExecuteExA(&info);
    }
}

// 0x004f91d0
bool Engine::Run()
{
    MSG msg;
    PeekMessageA(&msg, nullptr, 0, 0, PM_NOREMOVE);
    bool keepRunning = true;
    if (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT)
            keepRunning = false;
        else if (m_game && m_game->QuitRequested())
            keepRunning = false;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    } else if (m_game && m_game->QuitRequested()) {
        // falls through to the frame, like the original
    } else {
        // The original checks three engine key states here (codes 0x68,
        // 0x6b, 0x40 through 0x004f6ba0) while the window has focus and
        // posts WM_QUIT on a match; probably Alt+F4. TODO with Input.cpp.
    }
    if (g_restartRequested == 1) {
        PostQuitMessage(0);
        return keepRunning;
    }
    Frame();
    return keepRunning;
}

// 0x004f8640
void Engine::Frame()
{
    // TODO: timing (0x004f96e0), the game update/render callbacks and the
    // worker thread hand-off. For now: clear to black and present.
    if (!g_graphics)
        return;
    if (g_deviceLost) {
        // TODO: device reset (0x004f2a60 with the current resolution).
        Sleep(50);
        return;
    }
    static const Color black = { 0.0f, 0.0f, 0.0f, 1.0f };
    g_graphics->BeginFrame();
    g_graphics->Clear(black, 7);
    g_graphics->EndFrame();
}

// --- graphics setup ---------------------------------------------------------

// Device resources shared by the engine (Src\Engine.cpp, globals
// DAT_0070c260..DAT_0070c270).
static IDirect3DVertexBuffer9* g_fullscreenQuad = nullptr;   // DAT_0070c260

// 0x005158a0: device-created callback. A 4-vertex quad of (x, y, u, v)
// floats for full-screen passes, plus four vertex declarations (TODO,
// 0x0051d700).
static void CreateDeviceResources()
{
    static const float quad[4][4] = {
        { -1.0f,  1.0f, 0.0f, 0.0f },
        {  1.0f,  1.0f, 1.0f, 0.0f },
        { -1.0f, -1.0f, 0.0f, 1.0f },
        {  1.0f, -1.0f, 1.0f, 1.0f },
    };
    IDirect3DDevice9* device = g_d3dGraphics->Device();
    if (SUCCEEDED(device->CreateVertexBuffer(sizeof(quad), D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED,
                                             &g_fullscreenQuad, nullptr))) {
        void* dst = nullptr;
        if (SUCCEEDED(g_fullscreenQuad->Lock(0, sizeof(quad), &dst, 0))) {
            memcpy(dst, quad, sizeof(quad));
            g_fullscreenQuad->Unlock();
        }
    }
}

// 0x00515850: device-released callback.
static void ReleaseDeviceResources()
{
    if (g_fullscreenQuad) {
        g_fullscreenQuad->Release();
        g_fullscreenQuad = nullptr;
    }
}

// 0x005084c0
void Engine::CreateResourcePool()
{
    new ResourcePool();
}

// 0x004f1ee0, then 0x00510930, 0x004f3570 / 0x004f3610 (register the
// device callbacks), 0x005158a0, 0x004f2af0, 0x004f2320.
void Engine::CreateGraphics()
{
    new Graphics();
    // TODO: the callbacks are kept in lists for device resets.
    CreateDeviceResources();
}

// The teardown after the render test: graphics (thunk 0x006287b0),
// 0x00515850, then the resource pool (0x005086a0). Engine::Engine deletes
// the window itself.
void Engine::DestroyGraphics()
{
    delete g_graphics;
    ReleaseDeviceResources();
    delete g_resourcePool;
}

// --- not reconstructed yet -------------------------------------------------

void Engine::CreateAudio() {}
void Engine::InitSteam() {}

static int RandomInt(int lo, int hi)   // 0x00452f00
{
    return lo + rand() % (hi - lo + 1);
}

// 0x004f8850: renders ten test frames and logs how long each took. Each
// frame draws eight passes, ping-ponging between two 2048x2048 render
// targets, then one pass to the back buffer, and presents.
//
// The original draws the full-screen quad through the shader system in
// every pass; until that exists, the passes only clear the targets.
float Engine::RunRenderTest()
{
    TextureDesc desc;
    desc.width = 0x800;
    desc.height = 0x800;
    desc.format = 1;                    // A8R8G8B8
    desc.flags = TEX_RENDER_TARGET;
    desc.levels = 1;
    SMB_1::Texture* targets[2];
    targets[0] = Texture_Create(desc);
    targets[1] = Texture_Create(desc);

    IDirect3DDevice9* device = g_d3dGraphics->Device();
    IDirect3DSurface9* backBuffer = nullptr;
    device->GetRenderTarget(0, &backBuffer);

    float total = 0.0f;
    Log::Indent(g_engineLog);
    for (int frame = 0; frame < 10; ++frame) {
        DWORD start = timeGetTime();
        g_graphics->BeginFrame();
        for (int pass = 0; pass < 8; ++pass) {
            Color c;
            c.r = RandomInt(0, 500) / 500.0f;
            c.g = RandomInt(0, 500) / 500.0f;
            c.b = RandomInt(0, 500) / 500.0f;
            c.a = 1.0f;
            device->SetRenderTarget(0, targets[pass & 1]->m_d3d->surface);
            g_graphics->Clear(c, 1);
        }
        device->SetRenderTarget(0, backBuffer);
        static const Color black = { 0.0f, 0.0f, 0.0f, 1.0f };   // DAT_0070bf64
        g_graphics->Clear(black, 3);
        g_graphics->EndFrame();
        int elapsed = (int)(timeGetTime() - start);
        total += elapsed / 10.0f;
        Log_Printf(g_engineLog, "Initial Render Test: %i", elapsed);
    }
    Log_Printf(g_engineLog, "Average Time: %f", (double)total);

    if (backBuffer)
        backBuffer->Release();
    delete targets[0];   // 0x00508e30
    delete targets[1];
    return total;
}
