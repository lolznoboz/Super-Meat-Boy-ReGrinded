// The Windows user's name, in the place of the Steam name.
#include "platform/PlatformServices.h"

#include <windows.h>

namespace Platform {

const char* User_Name()
{
    static char s_name[32] = {};
    if (s_name[0])
        return s_name;
    wchar_t wide[257] = {};
    DWORD size = 257;
    if (!GetUserNameW(wide, &size))
        wide[0] = 0;
    // The game's font is told one byte a character.
    int n = 0;
    for (int i = 0; wide[i] && n < 31; ++i)
        s_name[n++] = wide[i] >= 0x20 && wide[i] < 0x7f ? (char)wide[i] : '?';
    if (n == 0)
        strcpy_s(s_name, "Player");
    return s_name;
}

} // namespace Platform
