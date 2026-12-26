#include "platform/PlatformDisplay.h"

#include <windows.h>

namespace Platform {

static bool ReadMode(DWORD index, DisplayMode* out)
{
    DEVMODEA mode = {};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsA(nullptr, index, &mode))
        return false;
    out->width = mode.dmPelsWidth;
    out->height = mode.dmPelsHeight;
    out->refreshRate = mode.dmDisplayFrequency;
    return true;
}

bool Display_Mode(int index, DisplayMode* mode)
{
    return ReadMode((DWORD)index, mode);
}

bool Display_CurrentMode(DisplayMode* mode)
{
    return ReadMode(ENUM_CURRENT_SETTINGS, mode);
}

void Display_Warning(const char* title, const char* text)
{
    MessageBoxA(nullptr, text, title, MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
}

} // namespace Platform
