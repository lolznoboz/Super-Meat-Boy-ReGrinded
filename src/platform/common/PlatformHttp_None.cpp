// No HTTP: the consoles, so far. Super Meat World says it can't connect.
#include "platform/PlatformHttp.h"

namespace Platform {

bool Http_PostForm(const char*, const char*, const char*, const std::string&, size_t, std::string* reply)
{
    reply->clear();
    return false;
}

} // namespace Platform
