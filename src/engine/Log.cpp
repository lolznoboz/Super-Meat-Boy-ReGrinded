// Src\Log.cpp: engine and game logs.
#include "Log.h"
#include "Win32/File.h"
#include "Window.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Log* g_engineLog = nullptr;   // DAT_00711788
Log* g_gameLog = nullptr;     // DAT_0071178c

// Every Log_Printf formats into this one buffer (DAT_00711388).
// The original formats into one shared buffer, outside its lock; here each
// call has its own, since palettes also load on a thread.

// 0x0044c570
Log::Log()
    : m_file(nullptr), m_enabled(0), m_indent(0)
{
    InitializeCriticalSection(&m_lock);
}

// 0x0044c5a0
Log::~Log()
{
    m_enabled = 0;
    delete m_file;
    DeleteCriticalSection(&m_lock);
}

// 0x0044c670
void Log::Open(const char* path)
{
    FileDesc desc;
    desc.path = path;
    desc.mode = "wb+";
    m_file = new File(desc);
    m_enabled = 1;
}

// 0x0044c730
void Log::WriteText(const char* text)
{
    EnterCriticalSection(&m_lock);
    if (m_enabled == 1) {
        DWORD written = 0;
        for (int i = 0; i < m_indent; ++i)
            WriteFile(m_file->Handle(), "\t", 1, &written, nullptr);
        WriteFile(m_file->Handle(), text, (DWORD)strlen(text), &written, nullptr);
        WriteFile(m_file->Handle(), "\n", 1, &written, nullptr);
    }
    LeaveCriticalSection(&m_lock);
}

// 0x0044c890
void Log_Create(const char* engineLogPath, const char* gameLogPath)
{
    g_engineLog = new Log();
    g_engineLog->Open(engineLogPath);
    g_gameLog = new Log();
    g_gameLog->Open(gameLogPath);   // logged to the engine log: "Loading file: UserData/SMBLog.log"
}

// 0x0044c800
void Log_Printf(Log* log, const char* fmt, ...)
{
    if (log) {
        char text[0x400];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(text, sizeof(text), fmt, ap);
        va_end(ap);
        log->WriteText(text);

        OutputDebugStringA(text);
        OutputDebugStringA("\n");
    }
}

// 0x00455fa0
void FatalError(const char* msg)
{
    Log_Printf(g_engineLog, "ERROR: %s", msg);
    MessageBoxA(g_window ? g_window->Handle() : nullptr, msg, "Fatal Error", MB_ICONERROR);
    _exit(1);
}
