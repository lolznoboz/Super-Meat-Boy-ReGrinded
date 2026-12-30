#include "platform/ps4/Console_PS4.h"
#include "engine/Log.h"
#include "platform/posix/PlatformPaths.h"

#include <orbis/libkernel.h>
#include <cpuid.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <string>

namespace Platform {

namespace {

struct Console
{
    bool ps5 = false;
    bool pro = false;     // the program has all of a PS4 Pro
    bool large = false;   // 2160p

    Console();
};

std::string LargeFile() { return std::string(WriteFolder()) + "2160p.txt"; }
std::string TriedFile() { return std::string(WriteFolder()) + "2160p_failed.txt"; }

Console::Console()
{
    // The PS4's and the PS4 Pro's processor are of AMD's family 16h, the
    // PS5's is of 17h. The system of a PS5 also has a call that says so.
    unsigned a = 0, b = 0, c = 0, d = 0;
    char maker[13] = {};
    unsigned family = 0, model = 0;
    if (__get_cpuid(0, &a, &b, &c, &d)) {
        memcpy(maker, &b, 4);
        memcpy(maker + 4, &d, 4);
        memcpy(maker + 8, &c, 4);
    }
    if (__get_cpuid(1, &a, &b, &c, &d)) {
        family = (a >> 8 & 15) + (a >> 20 & 255);
        model = (a >> 4 & 15) | (a >> 12 & 0xf0);
    }
    int32_t (*isProspero)() = nullptr;
    const int32_t kernel = 0x2001;   // libkernel is always this one
    if (sceKernelDlsym(kernel, "sceKernelIsProspero", (void**)&isProspero) != 0)
        isProspero = nullptr;
    const int32_t prospero = isProspero ? isProspero() : -1;
    ps5 = prospero == 1 || (strcmp(maker, "AuthenticAMD") == 0 && family == 0x17);
    const int32_t hasNeo = sceKernelHasNeoMode(), isNeo = sceKernelIsNeoMode();
    pro = isNeo == 1;
    const bool wanted = access(LargeFile().c_str(), F_OK) == 0;
    const bool failed = !wanted && access(TriedFile().c_str(), F_OK) == 0;
    large = pro && wanted;
    Log_Printf(g_engineLog, "PS4: %s family %x model %x, PS5 says %i, can be a Pro %i, is one %i%s: %s, %s", maker, family, model,
               (int)prospero, (int)hasNeo, (int)isNeo, wanted ? ", there is a 2160p.txt" : failed ? ", there is a 2160p_failed.txt" : "", ps5 ? "a PS5" : "a PS4",
               large ? "2160p" : "1080p");
}

Console& TheConsole()
{
    static Console s_console;
    return s_console;
}

} // namespace

bool Console_IsPs5() { return TheConsole().ps5; }

void Console_ScreenSize(uint32_t* width, uint32_t* height)
{
    const bool large = TheConsole().large;
    *width = large ? 3840 : 1920;
    *height = large ? 2160 : 1080;
}

void Console_NoLargeScreen() { TheConsole().large = false; }

void Console_TryLargeScreen()
{
    rename(LargeFile().c_str(), TriedFile().c_str());
}

void Console_LargeScreenWorks() { rename(TriedFile().c_str(), LargeFile().c_str()); }

} // namespace Platform
