// Tommunism engine core (Src\Engine.cpp).
#pragma once

#include <windows.h>
#include <stdint.h>
#include <string>

class GameInterface;

// Built on WinMain's stack and passed to Engine::Engine (7 dwords).
struct EngineParams
{
    const char*    commandLine;    // [0]
    int            createWindow;   // [1] 1 = the engine creates its own window
    int            show;           // [2]
    int            noGame;         // [3] 1 = run without a game object
    GameInterface* game;           // [4]
    HINSTANCE      instance;       // [5]
    HWND           externalHwnd;   // [6] only read when createWindow != 1
};

// Detail level forced on the command line or picked by the startup render
// test (DAT_00711ed4). Selects the pc / pc_med / pc_low art.
enum DetailLevel
{
    DETAIL_HIGH = 1,
    DETAIL_MED = 2,
    DETAIL_LOW = 4,
    DETAIL_ULTRALOW = 8,
};
extern int g_detailLevel;

// 0x00453d80: "pc", "pc_med" or "pc_low" (by g_detailLevel) + `path`.
std::string PlatformPath(const char* path);

class Engine
{
public:
    // 0x004f6cd0
    explicit Engine(const EngineParams& params);
    // 0x004f8300 (body of the destructor: relaunches the exe if a restart
    // was requested, e.g. after changing graphics settings)
    ~Engine();

    // 0x004f91d0: pumps one window message, or runs a frame when there is
    // none. Returns false when the game should exit.
    bool Run();

    // 0x004f8640
    void Frame();

private:
    void ParseCommandLine(const char* commandLine);
    void ParseArgument(const char* arg, bool singleArgument);

    // Startup pieces not reconstructed yet. Each names the original call.
    void CreateResourcePool();      // 0x005084c0 (new, 0x4c bytes)
    void CreateGraphics();          // 0x004f1ee0 (new, 0x9cc bytes) + 0x00510930 ... 0x004f2320 (shaders)
    void CreateAudio();             // 0x004f9c80 (new, 0x80 bytes)
    float RunRenderTest();          // 0x004f8850: "Initial Render Test" timings, picks g_detailLevel
    void DestroyGraphics();
    void InitSteam();               // SteamAPI_Init and friends

    // Fields with known offsets (sizeof(Engine) == 0x90).
    double         m_fixedStep = 1.0 / 60.0;   // +0x20  0x3f91111120000000 (1/60)
    float          m_frameTime = 1.0f / 60.0f; // +0x58
    int            m_unk60 = 1;                // +0x60
    int            m_noGame = 0;               // +0x5c
    GameInterface* m_game = nullptr;           // +0x64
    float          m_minFrameTime = 0.0f;      // +0x84
    HWND           m_hwnd = nullptr;           // +0x8c

    // Command-line switches.
    bool m_usePackages = true;    // cleared by -nopackage
    bool m_renderTest = true;     // cleared by -notest
    bool m_forceFullscreen = false, m_forceWindowed = false;
    bool m_640x480 = false, m_800x600 = false, m_1024x768 = false, m_1280x720 = false;
    bool m_1920x1080 = false, m_960x540 = false, m_devMode = false;
};

extern Engine* g_engine;              // DAT_0070bf28
extern int     g_restartRequested;    // DAT_0070bee4
extern int     g_ignoreFragCache;     // DAT_006fa104
extern const char* g_versionString;   // "1.2.5" (PTR_s_1_2_5_006f90b4)
