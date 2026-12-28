// Tommunism engine log (Src\Log.cpp).
//
// Two logs are open while the game runs: the engine log
// (UserData/TommunismEngine.log, g_engineLog) and the game log
// (UserData/SMBLog.log, g_gameLog). Each line is written as
// <indent tabs><message>\n and also sent to the debugger.
#pragma once

#include "platform/PlatformThread.h"

#include <atomic>

class File;

class Log
{
public:
    // 0x0044c570
    Log();
    // 0x0044c5a0 (also the body of the deleting destructor 0x0044c970)
    ~Log();

    // 0x0044c670: opens (truncates) the log file. Logging is off while the
    // file opens, so a log never records its own "Loading file:" line.
    void Open(const char* path);

    // 0x0044c730: writes g_logBuffer with the current indent.
    void WriteText(const char* text);

    // 0x0044c870 / 0x0044c880
    static void Indent(Log* log)   { if (log) ++log->m_indent; }
    static void Unindent(Log* log) { if (log) --log->m_indent; }

private:
    File*            m_file;     // +0x00
    int              m_enabled;  // +0x04
    std::atomic<int>              m_indent;   // +0x08
    Platform::CriticalSection m_lock;   // +0x0c   (sizeof(Log) == 0x24)
};

extern Log* g_engineLog;   // DAT_00711788
extern Log* g_gameLog;     // DAT_0071178c

// 0x0044c890: creates both logs. Called first thing in WinMain.
void Log_Create(const char* engineLogPath, const char* gameLogPath);

// 0x0044c800: printf into the shared 1 KB buffer, write it to `log` (if not
// NULL) and to the debugger.
void Log_Printf(Log* log, const char* fmt, ...);

// 0x00455fa0: logs "ERROR: <msg>", shows a "Fatal Error" message box and exits.
[[noreturn]] void FatalError(const char* msg);
