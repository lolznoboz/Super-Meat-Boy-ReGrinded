// Src\Engine.cpp: engine start-up, main loop and shutdown.
#include "Engine.h"
#include "second/RaceLink.h"
#include "second/RaceOverlay.h"
#include "second/SecondGame.h"
#include "Input.h"
#include "Joystick.h"
#include "Animation.h"
#include "Audio.h"
#include "FontEmitter.h"
#include "RenderLayer.h"
#include "D3DGraphics.h"
#include "Graphics.h"
#include "ResourcePool.h"
#include "Texture.h"
#include "VertexBuffer.h"
#include "FilePackage.h"
#include "OverridePackages.h"
#include "GameInterface.h"
#include "GameLocalizedText.h"
#include "Loader.h"
#include "Log.h"
#include "PopupMessage.h"
#include "Registry.h"
#include "Window.h"
#include "platform/PlatformDisplay.h"
#include "platform/PlatformFile.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

Engine* g_engine = nullptr;            // DAT_0070bf28
int g_detailLevel = DETAIL_HIGH;       // DAT_00711ed4

// 0x00453d80
std::string PlatformPath(const char* path)
{
    const char* folder = "pc";
    if (g_detailLevel == DETAIL_LOW || g_detailLevel == DETAIL_ULTRALOW)
        folder = "pc_low";
    else if (g_detailLevel == DETAIL_MED)
        folder = "pc_med";
    return std::string(folder) + path;
}
int g_restartRequested = 0;            // DAT_0070bee4
int g_ignoreFragCache = 0;             // DAT_006fa104
const char* g_versionString = "1.2.5";
std::string g_restartArguments;        // DAT_006f9138 (std::string)

static char* g_scratch1K = nullptr;    // DAT_00711380 (also holds the window title)
static char* g_scratch2K = nullptr;    // DAT_00711384

static int64_t g_perfFrequency;        // DAT_0070bf78
static int64_t g_perfStart;            // DAT_0070bf80
static uint32_t g_startTime;           // DAT_0070bf00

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

// 0x004f8ef0: the video mode of the same size, or the one with the nearest
// number of pixels.
static void FitDisplayMode(uint16_t* width, uint16_t* height)
{
    const int wantedWidth = *width, wantedHeight = *height;
    int nearest = 100000000;
    Platform::DisplayMode mode;
    for (int i = 0; Platform::Display_Mode(i, &mode); ++i) {
        if ((int)mode.width == wantedWidth && (int)mode.height == wantedHeight) {
            *width = (uint16_t)wantedWidth;
            *height = (uint16_t)wantedHeight;
            return;
        }
        int off = abs(wantedWidth * wantedHeight - (int)(mode.width * mode.height));
        if (off < nearest) {
            nearest = off;
            *width = (uint16_t)mode.width;
            *height = (uint16_t)mode.height;
        }
    }
}

static const char* const kNewGameData = "new_gamedata.dat";

// 0x004f6cd0
Engine::Engine(const EngineParams& params)
{
    g_perfFrequency = Platform::Time_TicksPerSecond();
    g_perfStart = Platform::Time_Ticks();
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
    Platform::DisplayMode mode;
    Platform::Display_CurrentMode(&mode);
    float desktopAspect = (float)mode.width / (float)mode.height;
    int widescreen = fabsf(1.7777778f - desktopAspect) <= fabsf(1.3333334f - desktopAspect) ? 1 : 0;

    WindowDesc desc;
    // Kyle's name for this version. The original: "Super Meat Boy v%s" with g_versionString.
    strncpy(desc.title, "Super Meat Boy: ReGrinded!", sizeof(desc.title) - 1);
    desc.unk00 = (uint32_t)(uintptr_t)params.instance;
    if (params.createWindow != 1) {
        desc.externalHwnd = params.externalHwnd;
    } else {
        desc.show = 1;
    }
    desc.createWindow = params.createWindow == 1 ? 1 : 0;
    Resolution res = Res(640, 480);

    // This version's own art (not in the original). Asked before there is a
    // window, so a fullscreen game can't hide the warning.
    const bool haveNewGameData = Platform::File_Exists(kNewGameData);
    if (m_usePackages && !haveNewGameData) {
        Log_Printf(g_engineLog, "%s is missing", kNewGameData);
        Platform::Display_Warning(desc.title,
            "WARNING: new_gamedata.dat is missing. Please put new_gamedata.dat next to the executable "
            "to show the game correctly.");
    }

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
        // Custom archives, not in the original.
        if (haveNewGameData)
            OverridePackages_LoadFile(kNewGameData);
        OverridePackages_Load("mods");
    }
    // 0x00454cf0: TODO
    CreateAudio();

    if (m_renderTest) {
#if !defined(SMB_PLATFORM_PS4)
        // Nothing uses its result. On a PS4 it was where the first run on a
        // console stood still.
        RunRenderTest();
#endif
        DestroyGraphics();
        delete g_window;
    }

    // Window size for the real window.
    g_detailLevel = DETAIL_HIGH;   // as in the original (0x00711ed4 = 1): its detail switches do nothing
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
#if defined(SMB_CONSOLE)
    // A larger screen than the last time (a 2160p.txt on a PS4 Pro, a 1080p.txt
    // on a PS3) is used, whatever the save says. After that the player's choice
    // in the options counts.
#if defined(SMB_PLATFORM_PS3)
    const int usualWidth = 1280;
#else
    const int usualWidth = 1920;
#endif
    Registry::Entry* regLargest = nullptr;
    if (!g_registry->Get("largestwidth", &regLargest)) {
        regLargest->type = Registry::TYPE_INT;
        regLargest->value.i = usualWidth;
    }
    if ((int)mode.width > regLargest->value.i)
        res = Res((uint16_t)mode.width, (uint16_t)mode.height);
    regLargest->value.i = (int)mode.width;
#endif
    FitDisplayMode(&res.width, &res.height);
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

    // 0x00505330: creates the UI render layer and loads the font.
    // 0x00520f90 and 0x0051a9c0 (0x34 bytes): TODO.
    SMB_1::UIBase_Init();
    Input_Init();   // 0x00506540 (the input module, 0x38 bytes)
    Log::Unindent(g_engineLog);
    // 0x00512b90 (4 bytes), 0x004f2af0, 0x004f2320, 0x00458ea0, 0x00505040: TODO
    g_startTime = Platform::Time_Ms();

    LocalizedText_Load("locdb.txt");
    if (LocalizedText_Count() == 0) {
        Log_Printf(g_engineLog, "ERROR: locdb.txt is missing or empty: most of the text can't be shown");
#if !defined(_WIN32)   // the original says nothing
        Platform::Display_Warning("Super Meat Boy",
            "WARNING: locdb.txt is missing. Please put locdb.txt next to gamedata.dat, or most of the text "
            "will be invisible.");
#endif
    }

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
    if (g_restartRequested)
        Platform::App_Restart(g_window ? g_window->Handle() : nullptr, g_restartArguments.c_str());
}

// 0x004f91d0
bool Engine::Run()
{
    bool keepRunning = true;
    const Platform::WindowEvent event = Platform::Window_NextMessage();
    if (event != Platform::WINDOW_NOTHING) {
        if (event == Platform::WINDOW_QUIT)
            keepRunning = false;
        else if (m_game && m_game->QuitRequested())
            keepRunning = false;
        Platform::Window_Dispatch();
    } else if (m_game && m_game->QuitRequested()) {
        // No message waiting: the original takes the same branch as for a
        // message (dispatching what the first peek left in its unfilled
        // MSG), so the quit is seen at once. A gamepad sends the window no
        // messages, so waiting for one left "Exit" needing more presses.
        keepRunning = false;
    } else {
        // The original checks three engine key states here (codes 0x68,
        // 0x6b, 0x40 through 0x004f6ba0) while the window has focus and
        // posts WM_QUIT on a match; probably Alt+F4. TODO with Input.cpp.
    }
    if (g_restartRequested == 1) {
        Platform::Window_PostQuit();
        return keepRunning;
    }
    Frame();
    return keepRunning;
}

// Time accumulated towards the next fixed step, and since the last step
// (DAT_0070bee8 / DAT_0070bef0, microseconds).
static int64_t g_stepAccumulator = 0;
static int64_t g_sinceLastStep = 0;

#if defined(SMB_SCREEN_PACE)
// The engine's frames are 16.666 ms, a television's 16.683. So the frames slowly
// run ahead of the screen, until for seconds every second one has to wait for a
// picture to draw in. This tells how much later, in microseconds, the next frame
// has to begin so that it doesn't: by what the last one waited.
static int64_t ScreenShift()
{
    // A clearing takes a little time without any waiting, too.
    const int64_t kNothing = 1000, kLeft = 500;
    // Frames that are simply too much for the graphics also wait. Being later
    // doesn't help them, so there is only so much of it: a frame's length at
    // once, back again after half a second.
    const int64_t kMost = 17000, kEachFrame = 500;
    static int64_t s_left = kMost;
    s_left = std::min(kMost, s_left + kEachFrame);
    const int64_t wait = Platform::Gfx_TakeScreenWait() * 1000000 / g_perfFrequency;
    if (wait < kNothing)
        return 0;
    const int64_t shift = std::min(wait - kLeft, s_left);
    s_left -= shift;
    Platform::Gfx_CountScreenShift(shift * g_perfFrequency / 1000000);
    return shift;
}
#endif

// 0x004f8fe0: spins (yielding) until 16.666 ms have passed since the last
// frame, then records the wait.
void Engine::WaitForFrame()
{
    int64_t now;
    int64_t micros;
#if defined(SMB_SCREEN_PACE)
    const int64_t shift = ScreenShift();
#else
    const int64_t shift = 0;
#endif
    for (;;) {
        now = Platform::Time_Ticks();
        micros = (now - g_perfStart) * 1000000 / g_perfFrequency;
        if (micros > 0xffffffffLL)
            break;
        if (micros < 0x4114 + shift)
            Platform::Thread_Yield();
        if (micros >= 0x411a + shift)
            break;
    }
    g_perfStart = now;
    m_frameMicros = micros;
    m_totalMicros += micros;
    m_frameMs = (int)(micros / 1000);
    m_totalMs += m_frameMs;
}

// The fixed-step timing at the start of 0x004f96e0 (the loading thread
// 0x004f9340 does the same with its own copy of the counters).
void Engine::StepTiming()
{
    m_ticked = 0;
    g_stepAccumulator += m_frameMicros;
    g_sinceLastStep += m_frameMicros;
    if (g_stepAccumulator < m_fixedStepMicros)
        return;
    m_ticked = 1;
    g_stepAccumulator %= m_fixedStepMicros;
    if (g_sinceLastStep <= m_fixedStepMicros) {
        m_stepMs = m_fixedStepMs;
        m_stepMicros = m_fixedStepMicros;
        m_stepSecondsF = m_fixedStepF;
        m_stepSeconds = m_fixedStep;
    } else {
        // A slow frame: the step covers the real time since the last one.
        m_stepMicros = g_sinceLastStep;
        m_stepMs = (int)(g_sinceLastStep / 1000);
        m_stepSecondsF = (float)g_sinceLastStep / 1e6f;
        m_stepSeconds = (double)g_sinceLastStep / 1000000.0;
    }
    g_sinceLastStep = 0;
}

// 0x004f85f0. The thread runs at priority 2 (THREAD_PRIORITY_NORMAL).
void Engine::StartLoadingThread(void (*draw)())
{
    if (m_loadingThreadRunning != 0)
        return;
    m_loadingDraw = draw;
    m_loadingThreadRunning = 1;
    Platform::Gfx_ReleaseThread();
    m_loadingThread = Platform::Thread_Start(&Engine::LoadingThreadMain, this, Platform::THREAD_NORMAL);   // 0x0044c1e0
}

// 0x004f8470
void Engine::StopLoadingThread()
{
#if defined(SMB_ARCHIVES_ON_DISK)
    // The loading picture stays until all pictures are read and the graphics
    // have them, so that the first frames after it don't have to wait.
    if (m_loadingThread)
        Loader_WaitAll();
    for (int i = 0; m_loadingThread && i < 500 && Platform::Gfx_TexturesWaiting(); ++i)
        Platform::Thread_Sleep(2);
#endif
    m_loadingThreadRunning = 0;
    if (m_loadingThread) {
        Platform::Thread_Wait(m_loadingThread);
        Platform::Thread_Release(m_loadingThread);
        m_loadingThread = nullptr;
    }
    m_ticked = 0;
}

// 0x004f9340: a cut-down frame loop. It presents every 1/60 s and draws
// only on the frames that step. Its step timing starts from the moment the
// thread starts (its own counters), so the cutscene starts from its first
// frame instead of jumping ahead by the time spent loading before it.
void Engine::LoadingThreadMain(void* param)
{
    Engine* engine = static_cast<Engine*>(param);
    const int64_t frequency = Platform::Time_TicksPerSecond();
    int64_t last = Platform::Time_Ticks();
    int64_t accumulator = 0;    // time towards the next step
    int64_t sinceStep = 0;      // time since the last step
#if defined(SMB_ARCHIVES_ON_DISK)
    // The game's loop has already waited for this frame. Doing so again, for a
    // frame that doesn't step, would hold the picture still for a moment.
    bool waited = true;
    last -= engine->m_fixedStepMicros * frequency / 1000000 + 1;
#else
    const bool waited = false;
#endif
    while (engine->m_loadingThreadRunning == 1) {
        const int64_t now = Platform::Time_Ticks();
        int64_t micros = (now - last) * 1000000 / frequency;
        last = now;
        if (!waited)
            engine->WaitForFrame();           // 0x004f8fe0 keeps the engine clock going
#if defined(SMB_ARCHIVES_ON_DISK)
        waited = false;
#endif
        accumulator += micros;
        sinceStep += micros;
        engine->m_ticked = 0;
        if (accumulator >= engine->m_fixedStepMicros) {
            engine->m_ticked = 1;
            accumulator %= engine->m_fixedStepMicros;
            if (sinceStep <= engine->m_fixedStepMicros) {
                engine->m_stepMicros = engine->m_fixedStepMicros;
                engine->m_stepMs = engine->m_fixedStepMs;
            } else {
                engine->m_stepMicros = sinceStep;
                engine->m_stepMs = (int)(sinceStep / 1000);
            }
            engine->m_stepSecondsF = (float)engine->m_stepMicros / 1e6f;
            engine->m_stepSeconds = (double)engine->m_stepMicros / 1000000.0;
            sinceStep = 0;
        }
        g_graphics->BeginFrame();             // thunk 0x006285f0
        g_graphics->RestoreBackBuffer();      // 0x004f29d0
        if (engine->m_ticked && engine->m_loadingDraw)
            engine->m_loadingDraw();
        g_graphics->EndFrame();               // 0x00628880, 0x006288a0
#if defined(SMB_ARCHIVES_ON_DISK)
        // The PS4 makes its shaders in the first of these frames, which takes
        // seconds. The clip that is shown must not jump ahead by them, nor the
        // next one, should the loading be over by now.
        const int64_t after = Platform::Time_Ticks();
        if (after - now > frequency / 4)
            last = g_perfStart = after;
#endif
    }
    // TODO: the original also sets a field of the graphics object
    // (+0x9c4 -> +0xb8) to -1 and signals an event (0x0044c4d0).
    Platform::Gfx_ReleaseThread();
}

// 0x004f96e0. The timing, input, the message box and the game's update are
// rebuilt; the pads, sound and UI updates are TODO.
void Engine::Update()
{
    // SteamAPI_RunCallbacks, 0x004539b0 (input) ...
    Loader_Update();   // 0x00510e70
    StepTiming();
    if (!m_ticked)
        return;
    // While a message box is up the pads always answer; otherwise, until a
    // pad has taken the player, the first one pressed may take it and the
    // input is read again with its callbacks on.
    if (SMB_1::PopupMessage_IsOpen()) {
        Input_SetPadCallbacks(1);   // 0x005069f0
        Input_Update();             // 0x00507000
    } else {
        Input_Update();
        if (!PlayerPad_Claimed()) {
            for (int i = 0; i < PAD_COUNT; ++i) {
                if (g_pads[i].m_anyPressed == 1 && PlayerPad_Claim(&g_pads[i])) {
                    Input_SetPadCallbacks(1);
                    Input_Update();
                }
            }
        }
    }
    if (SMB_1::g_audio)
        SMB_1::g_audio->Update();   // 0x004fca80
    SMB_1::ClipEvents_Run();   // 0x005040f0
    // TODO: 0x0051b510.
    SMB_1::PopupMessage_Update();   // 0x00454d70
    if (m_game && SMB_1::PopupMessage_UpdatesGame())
        m_game->Update();
    // The second player of a two-player race; while the first is asked
    // something, both wait.
    if (g_raceLink.on)
        Player2::SecondGame_Update(g_raceLink.leaving || !SMB_1::PopupMessage_UpdatesGame());
    // TODO: the UI (0x00505420).
    SMB_1::PopupMessage_ShowPending();   // 0x00454e20
}

// 0x004f90c0
void Engine::Render()
{
    // Between two steps, and after something was loaded, there is nothing
    // to draw. The original shows its back buffer as it is then, the last
    // picture. With the clearing below that would be a black one, so here the
    // last picture just stays.
    if (!m_ticked)
        return;
    g_graphics->BeginFrame();
    // The original never clears here (each screen draws over the whole
    // target); with nothing else drawn yet the back buffer is cleared so
    // the frame starts from black.
    // That includes the bars beside a letterboxed picture.
    static const Color black = { 0.0f, 0.0f, 0.0f, 1.0f };
    g_d3dGraphics->ResetViewport(0);
    g_graphics->Clear(black, 7);
    g_d3dGraphics->ResetViewport(g_graphics->ViewportMode());
    // Two players: a picture for each, and what is theirs together over
    // both.
    const bool split = g_raceLink.on;
    if (split)
        g_d3dGraphics->SetSplit(1);
    if (SMB_1::PopupMessage_DrawsLayers())
        SMB_1::RenderLayer_RenderAll();
    // (While DAT_0070acb4 is 1, the race's picture of two halves, the
    // original leaves the box to the HUD.)
    SMB_1::PopupMessage_Render();   // 0x00454da0
    if (split) {
        g_d3dGraphics->SetSplit(2);
        Player2::SecondGame_Render();
        g_d3dGraphics->SetSplit(0);
        SMB_1::RaceOverlay_Render();
    }
    // 0x00512d10 (the guide lines of the 4:3 and 16:9 pictures and
    // their title safe areas, a developer switch) is left out.
    g_graphics->EndFrame();
}

// 0x004f8640
void Engine::Frame()
{
    if (!g_graphics)
        return;
    WaitForFrame();
    if (g_deviceLost) {
        // Without a device that can be reset (no D3D9Ex), the frames stop
        // as in the original while the device stays lost.
        if (g_d3dGraphics && g_d3dGraphics->CanReset())
            g_graphics->ResetDevice(g_videoMode);   // 0x004f2a60
        g_graphics->ClearTexGens();
        g_graphics->ClearPixelStages();
        return;
    }
    // The original also keeps a timeGetTime() clock (+0x38..+0x54,
    // DAT_0070bee0) for the game.
    Update();
    // TODO: the worker-thread hand-off (DAT_00711ed0 / DAT_00711ed8).
    Render();
    ++g_frameCounter;
}

// --- graphics setup ---------------------------------------------------------

// Device resources shared by the engine (Src\Engine.cpp). Created by the
// device-created callback and released by the device-released one.
static VertexBuffer*      g_quadVertices = nullptr;         // local in 0x005158a0
VertexDeclaration*        g_declPos2Tex2 = nullptr;         // DAT_0070c264: float2 pos, float2 uv
VertexDeclaration*        g_declPos3Tex2 = nullptr;         // DAT_0070c268: float3 pos, float2 uv
VertexDeclaration*        g_declPos2Color = nullptr;        // DAT_0070c26c: float2 pos, D3DCOLOR
VertexDeclaration*        g_declPos2 = nullptr;             // DAT_0070c270: float2 pos
VertexStream*             g_fullscreenQuad = nullptr;       // DAT_0070c260

// 0x005158a0
static void CreateDeviceResources()
{
    // Triangle strip over the whole target: (x, y, u, v).
    static const float quad[16] = {
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
    };
    VertexBufferDesc vbDesc = {};
    vbDesc.size = sizeof(quad);
    vbDesc.stride = 0x10;
    vbDesc.usage = 5;          // as the original: dynamic + write-only
    vbDesc.data = quad;
    vbDesc.frequencyType = 0;
    vbDesc.frequency = 1;
    vbDesc.tracked = 0;
    g_quadVertices = VertexBuffer_Create(vbDesc);

    static const VertexElement pos2Tex2[] = {
        { 0, 0, VE_POSITION, VF_FLOAT2, 0 }, { 0, 8, VE_TEXCOORD, VF_FLOAT2, 0 }, { 0xff, 0, 0, 0, 0 } };
    static const VertexElement pos3Tex2[] = {
        { 0, 0, VE_POSITION, VF_FLOAT3, 0 }, { 0, 12, VE_TEXCOORD, VF_FLOAT2, 0 }, { 0xff, 0, 0, 0, 0 } };
    static const VertexElement pos2Color[] = {
        { 0, 0, VE_POSITION, VF_FLOAT2, 0 }, { 0, 8, VE_COLOR, VF_COLOR, 0 }, { 0xff, 0, 0, 0, 0 } };
    static const VertexElement pos2[] = {
        { 0, 0, VE_POSITION, VF_FLOAT2, 0 }, { 0xff, 0, 0, 0, 0 } };
    g_declPos2Tex2 = VertexDeclaration_Create(pos2Tex2, 3);
    g_declPos3Tex2 = VertexDeclaration_Create(pos3Tex2, 3);
    g_fullscreenQuad = VertexStream_Create(1, 2, 4, PRIM_TRIANGLESTRIP, &g_quadVertices, g_declPos2Tex2);
    // The stream holds its own reference to the buffer; the original drops
    // the creation reference here (0x00508e30).
    g_declPos2Color = VertexDeclaration_Create(pos2Color, 3);
    g_declPos2 = VertexDeclaration_Create(pos2, 2);
}

// 0x00515850
static void ReleaseDeviceResources()
{
    delete g_fullscreenQuad;   g_fullscreenQuad = nullptr;
    delete g_quadVertices;     g_quadVertices = nullptr;
    delete g_declPos2Tex2;     g_declPos2Tex2 = nullptr;
    delete g_declPos3Tex2;     g_declPos3Tex2 = nullptr;
    delete g_declPos2Color;    g_declPos2Color = nullptr;
    delete g_declPos2;         g_declPos2 = nullptr;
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
    // 0x00510930 clears DAT_0070c1cc. TODO: the callbacks are kept in
    // lists (0x004f3570 / 0x004f3610) for device resets.
    CreateDeviceResources();
    // GPUState::Reset leaves the fog stage at 0xffffffff, so fog must be
    // switched off before the first draw.
    g_graphics->ClearPixelStages();
    g_graphics->DisableFog();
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

// 0x004f9c80 (new, 0x80 bytes)
void Engine::CreateAudio()
{
    new SMB_1::Audio;
}
void Engine::InitSteam() {}

// 0x00452f00: rand() scaled into [lo, hi].
int RandomInt(int lo, int hi)
{
    return (int)((float)rand() * 3.0517578e-05f * (float)((hi - lo) + 1) + (float)lo);
}

// 0x004f8850: renders ten test frames and logs how long each took. Each
// frame draws the full-screen quad eight times, each pass sampling the
// previous pass's 2048x2048 render target into the other one, then once
// to the back buffer, and presents.
float Engine::RunRenderTest()
{
    TextureDesc desc;
    desc.width = 0x800;
    desc.height = 0x800;
    desc.format = 1;                    // A8R8G8B8
    desc.flags = TEX_RENDER_TARGET;
    desc.levels = 1;
    SMB_1::Texture* first = Texture_Create(desc);
    SMB_1::Texture* second = Texture_Create(desc);

    Graphics* g = g_graphics;
    float total = 0.0f;
    float elapsed = 0.0f;
    Log::Indent(g_engineLog);
    for (int frame = 0; frame < 10; ++frame) {
        uint32_t start = Platform::Time_Ms();
        g->BeginFrame();
        g->RestoreBackBuffer();
        g->ClearPixelStages();
        g->DisableFog();
        g->ClearTexGens();

        SMB_1::Texture* source = second;
        SMB_1::Texture* target = first;
        for (int pass = 0; pass < 8; ++pass) {
            g->SetRenderTarget(target);
            Color c;
            c.r = RandomInt(0, 500) / 500.0f;
            c.g = RandomInt(0, 500) / 500.0f;
            c.b = RandomInt(0, 500) / 500.0f;
            c.a = 1.0f;
            g->Clear(c, 1);
            // The original passes the pass number as the texture slot; the
            // PC build only tracks one texture, so it lands in sampler 0.
            g->SetTexture(pass, source);
            g->SetRenderState(RS_CULLMODE, 0);
            g->SetRenderState(RS_ALPHABLENDENABLE, 1);
            g->SetRenderState(RS_ZWRITEENABLE, 1);
            g->SetRenderState(RS_ZFUNC, 7);   // always
            g->ClearPixelStages();
            g->SetPixelStage(SourceTexture(0), 1, SRC_NONE, 0, OP_ADD, OUT_CHANNEL1);
            g->SetSamplerState(pass, SS_MINFILTER, 2);   // linear
            g->SetSamplerState(pass, SS_MAGFILTER, 2);
            // Matrix 3 is a (random-sized) orthographic projection; the
            // size comes from 0x00452f00(1), which the export cuts short.
            float half = (float)RandomInt(1, 1);
            g->EditMatrix(3).SetOrtho(half, -half, -half, half, -1.0f, 1.0f);
            g->EditMatrix(0).SetIdentity();
            g->SetMatrixMode(0);
            g->EditMatrix(1).SetIdentity();
            g->Draw(g_fullscreenQuad, nullptr);
            g->ReleaseRenderTarget();
            std::swap(source, target);
        }

        // Final pass to the back buffer: the last target, tinted by the
        // clear colour in cColorConstant1.
        static const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };   // DAT_0070bf64
        g->RestoreBackBuffer();
        g->Clear(*(const Color*)clearColor, 1);
        g->SetTexture(0, source);
        g->SetRenderState(RS_CULLMODE, 0);
        g->SetRenderState(RS_ALPHABLENDENABLE, 1);
        g->SetRenderState(RS_ZWRITEENABLE, 1);
        g->SetRenderState(RS_ZFUNC, 7);
        for (int slot = 1; slot < 8; ++slot)
            g->SetTexture(slot, nullptr);   // lands on sampler 0 too, so this pass draws untextured
        g->ClearPixelStages();
        g->SetPixelStage(SourceTexture(0), 1, SRC_CONSTANT1, 0, OP_MODULATE, OUT_RESULT);
        g->SetPixelConstant(0, clearColor);
        g->EditMatrix(3).SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
        g->EditMatrix(0).SetIdentity();
        g->SetMatrixMode(0);
        g->EditMatrix(1).SetIdentity();
        g->Draw(g_fullscreenQuad, nullptr);
        g->EndFrame();

        int ms = (int)(Platform::Time_Ms() - start);
        elapsed = ms / 10.0f + total;
        total = elapsed;
        Log_Printf(g_engineLog, "Initial Render Test: %i", ms);
    }
    Log_Printf(g_engineLog, "Average Time: %f", (double)total);

    delete first;    // 0x00508e30
    delete second;
    return elapsed;
}
