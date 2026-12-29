// Src\Log.cpp: engine and game logs.
#include "Log.h"
#include "Win32/File.h"
#include "Window.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

Log* g_engineLog = nullptr;   // DAT_00711788
Log* g_gameLog = nullptr;     // DAT_0071178c

// Every Log_Printf formats into this one buffer (DAT_00711388).
// The original formats into one shared buffer, outside its lock; here each
// call has its own, since palettes also load on a thread.

// 0x0044c570
Log::Log()
    : m_file(nullptr), m_enabled(0), m_indent(0)
{
}

// 0x0044c5a0
Log::~Log()
{
    m_enabled = 0;
    delete m_file;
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
    m_lock.Enter();
    if (m_enabled == 1) {
        // One write for the line: on a console each takes its time.
        const int indent = m_indent;
        std::string line((size_t)(indent > 0 ? indent : 0), '\t');
        line += text;
        line += '\n';
#if defined(SMB_CONSOLE)
        m_file->WriteLater(line.data(), (uint32_t)line.size());
#else
        m_file->Write(line.data(), (uint32_t)line.size());
#endif
    }
    m_lock.Leave();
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

#if !defined(SMB_CONSOLE)   // there Files_WriteLines does it
        Platform::Debug_Print(text);
        Platform::Debug_Print("\n");
#endif
    }
}

// 0x00455fa0
void FatalError(const char* msg)
{
    Log_Printf(g_engineLog, "ERROR: %s", msg);
#if defined(SMB_CONSOLE)
    Platform::Files_Settle();
#endif
    Platform::Window_ShowError(g_window ? g_window->Handle() : nullptr, "Fatal Error", msg);
    _Exit(1);
}
