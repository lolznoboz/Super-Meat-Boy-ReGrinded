// PS4 backend (OpenOrbis) of PlatformWindow.h, PlatformDisplay.h,
// PlatformTime.h, posix/PlatformPaths.h and User_Name, and the program's
// entry.
//
// The package (/app0) can't be written to, so UserData/ is kept in
// /data/SuperMeatBoy/. Game files put there are found before the package's.
#include "platform/PlatformDisplay.h"
#include "platform/PlatformServices.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "platform/posix/PlatformPaths.h"

#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <string>

namespace Platform {

static bool  g_quit = false;
static int   g_argc = 0;
static char** g_argv = nullptr;

// ---- The window: all of the screen ----

void* Window_Create(const WindowParams&, int* screenWidth, int* screenHeight)
{
    static int window;
    *screenWidth = 1920;
    *screenHeight = 1080;
    return &window;
}

void Window_Destroy(void*) {}
void Window_SetGame(void*) {}
void Window_SetMode(void*, uint16_t, uint16_t, bool) {}

WindowEvent Window_NextMessage() { return g_quit ? WINDOW_QUIT : WINDOW_NOTHING; }
void Window_Dispatch() {}
void Window_PostQuit() { g_quit = true; }

// A notification in the corner, and time to read it.
static void Notify(const char* title, const char* text)
{
    printf("%s: %s\n", title, text);
    OrbisNotificationRequest request;
    memset(&request, 0, sizeof(request));
    request.type = NotificationRequest;
    request.targetId = -1;
    request.useIconImageUri = 0;
    snprintf(request.message, sizeof(request.message), "%s: %s", title, text);
    sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
    sceKernelUsleep(5000000);
}

void Window_ShowError(void*, const char* title, const char* text) { Notify(title, text); }
void Display_Warning(const char* title, const char* text) { Notify(title, text); }

void Debug_Print(const char* text) { sceKernelDebugOutText(0, "%s", text); }

bool App_HasOption(const char* option)
{
    for (int i = 1; i < g_argc; ++i)
        if (strcmp(g_argv[i], option) == 0)
            return true;
    return false;
}

void App_Restart(void*, const char* arguments)
{
    const char* args[] = { arguments, nullptr };
    sceSystemServiceLoadExec("/app0/eboot.bin", args);
}

// ---- The screen ----

bool Display_Mode(int index, DisplayMode* mode)
{
    static const uint32_t kModes[][2] = { { 1280, 720 }, { 1920, 1080 } };
    if (index < 0 || index > 1)
        return false;
    mode->width = kModes[index][0];
    mode->height = kModes[index][1];
    mode->refreshRate = 60;
    return true;
}

bool Display_CurrentMode(DisplayMode* mode) { return Display_Mode(1, mode); }

// ---- Time ----

int64_t Time_Ticks() { return (int64_t)sceKernelGetProcessTimeCounter(); }
int64_t Time_TicksPerSecond() { return (int64_t)sceKernelGetProcessTimeCounterFrequency(); }
uint32_t Time_Ms() { return (uint32_t)(sceKernelGetProcessTime() / 1000); }

// ---- Files and the user ----

const char* GameFolder() { return "/app0/"; }
const char* WriteFolder() { return "/data/SuperMeatBoy/"; }

const char* User_Name()
{
    static char s_name[32] = {};
    if (s_name[0])
        return s_name;
    int32_t user = 0;
    char name[ORBIS_USER_SERVICE_MAX_USER_NAME_LENGTH + 1] = {};
    if (sceUserServiceGetInitialUser(&user) == 0)
        sceUserServiceGetUserName(user, name, sizeof(name));
    int n = 0;
    for (const char* c = name; *c; ++c)
        s_name[n++] = *c >= 0x20 && *c < 0x7f ? *c : '?';
    if (n == 0)
        strcpy(s_name, "Player");
    return s_name;
}

} // namespace Platform

int main(int argc, char** argv)
{
    Platform::g_argc = argc;
    Platform::g_argv = argv;
    OrbisUserServiceInitializeParams user;
    user.priority = ORBIS_KERNEL_PRIO_FIFO_NORMAL;
    sceUserServiceInitialize(&user);
    mkdir(Platform::WriteFolder(), 0777);
    std::string commandLine;
    for (int i = 1; i < argc && argv[i]; ++i) {
        if (i > 1)
            commandLine += ' ';
        commandLine += argv[i];
    }
    sceSystemServiceHideSplashScreen();
    const int result = Game_Main(nullptr, commandLine.c_str());
    // Back to the menu; returning would be reported as a crash.
    sceSystemServiceLoadExec("exit", nullptr);
    return result;
}
