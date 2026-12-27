// The Linux user's name, in the place of the Steam name.
#include "platform/PlatformServices.h"

#include <pwd.h>
#include <string.h>
#include <unistd.h>

namespace Platform {

const char* User_Name()
{
    static char s_name[32] = {};
    if (s_name[0])
        return s_name;
    const passwd* user = getpwuid(getuid());
    const char* name = user && user->pw_name ? user->pw_name : "";
    // The game's font is told one byte a character.
    int n = 0;
    for (; *name && n < 31; ++name)
        s_name[n++] = *name >= 0x20 && *name < 0x7f ? *name : '?';
    if (n == 0)
        strcpy(s_name, "Player");
    return s_name;
}

} // namespace Platform
