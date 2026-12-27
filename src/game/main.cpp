// SuperMeatBoy\Src\main.cpp
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Log.h"
#include "platform/PlatformInput.h"
#include "platform/PlatformWindow.h"
#include "PalettePreload.h"
#include "SuperMeatBoy.h"

#include <string.h>
// 0x004f1c00 (WinMain; the system's own entry is in the platform layer)
int Game_Main(void* instance, const char* commandLine)
{
    // "-buildloc" (exactly) builds the localisation data and quits.
    if (commandLine && strcmp(commandLine, "-buildloc") == 0) {
        LocalizedText_BuildLoc("locdb.txt");
        return 0;
    }

    Log_Create("UserData/TommunismEngine.log", "UserData/SMBLog.log");

    SMB_1::GSuperMeatBoy* game = new SMB_1::GSuperMeatBoy(commandLine);

    EngineParams params;
    params.commandLine = commandLine;
    params.createWindow = 1;
    params.show = 1;
    params.noGame = 0;
    params.game = game;
    params.instance = instance;
    params.externalHwnd = nullptr;
    new Engine(params);   // sets g_engine

    // Not in the PC original: Sony's pads glow red, as in the PS4 version.
    Platform::Pad_SetLight(255, 0, 0);
    while (g_engine->Run()) {
    }
    Platform::Pad_Shutdown();
    // Not in the original: the threads that load ahead end before the engine.
    game->m_chapter.DropBossIntro();
    SMB_1::PalettePreload_Drop();
    delete g_engine;
    return 0;
}
