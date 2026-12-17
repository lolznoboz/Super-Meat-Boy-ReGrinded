// SuperMeatBoy\Src\main.cpp
#include "engine/Engine.h"
#include "engine/GameLocalizedText.h"
#include "engine/Log.h"
#include "SuperMeatBoy.h"

#include <string.h>
#include <windows.h>

// 0x004f1c00
int WINAPI WinMain(HINSTANCE instance, HINSTANCE /*prev*/, LPSTR commandLine, int /*show*/)
{
    // "-buildloc" (exactly) builds the localisation data and quits.
    if (commandLine && strcmp(commandLine, "-buildloc") == 0) {
        LocalizedText_BuildLoc("locdb.txt");
        return 0;
    }

    Log_Create("UserData/TommunismEngine.log", "UserData/SMBLog.log");

    // Not in the original (see g_consoleCharacters).
    SMB_1::g_consoleCharacters = commandLine && strstr(commandLine, "-consolecharacters") != nullptr;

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

    while (g_engine->Run()) {
    }
    delete g_engine;
    return 0;
}
