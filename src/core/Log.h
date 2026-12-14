#pragma once

#include <stdio.h>
#include <stdarg.h>

// printf logging for tools and the port layer. (The game's own log,
// TommunismEngine.log / SMBLog.log, is reconstructed separately in
// src/engine/Log.cpp.)
namespace smb {

inline void logLine(const char* prefix, const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    printf("%s%s\n", prefix, buf);
}

} // namespace smb

#define SMB_LOG(...)   ::smb::logLine("[smb] ", __VA_ARGS__)
#define SMB_WARN(...)  ::smb::logLine("[smb][warn] ", __VA_ARGS__)
#define SMB_ERROR(...) ::smb::logLine("[smb][error] ", __VA_ARGS__)
