// Platform HTTP: one request at a time to a web server, for Super Meat
// World's site (the original links libcurl): win32/PlatformHttp_WinHttp.cpp
// and posix/PlatformHttp_Posix.cpp. The consoles have none
// (common/PlatformHttp_None.cpp).
#pragma once

#include <stddef.h>
#include <string>

namespace Platform {

// Sends `body` as a form ("application/x-www-form-urlencoded") to
// http://`host``path` and waits for the answer. False when there was no
// answer, it was not a 200 or it was longer than `maxReply`.
bool Http_PostForm(const char* host, const char* path, const char* userAgent, const std::string& body,
                   size_t maxReply, std::string* reply);

} // namespace Platform
