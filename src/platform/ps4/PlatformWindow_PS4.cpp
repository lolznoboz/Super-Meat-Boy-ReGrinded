// PS4 backend (OpenOrbis) of PlatformWindow.h, PlatformDisplay.h,
// PlatformTime.h, posix/PlatformPaths.h and User_Name, and the program's
// entry.
//
// The package (/app0) can't be written to, so UserData/ is kept in
// /data/SuperMeatBoy/. Game files put there are found before the package's.
#include "engine/Log.h"
#include "platform/PlatformDisplay.h"
#include "platform/PlatformFile.h"
#include "platform/PlatformServices.h"
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "platform/gl/GlContext.h"
#include "platform/posix/PlatformPaths.h"
#include "platform/ps4/Console_PS4.h"

#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <atomic>
#include <string>

namespace Platform {

static bool  g_quit = false;
static int   g_argc = 0;
static char** g_argv = nullptr;

// ---- The window: all of the screen ----

void* Window_Create(const WindowParams&, int* screenWidth, int* screenHeight)
{
    static int window;
    uint32_t width, height;
    Console_ScreenSize(&width, &height);
    *screenWidth = (int)width;
    *screenHeight = (int)height;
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
    Files_Settle();
    sceSystemServiceLoadExec("/app0/eboot.bin", args);
}

// ---- The screen ----

bool Display_Mode(int index, DisplayMode* mode)
{
    static const uint32_t kModes[][2] = { { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 } };
    uint32_t width, height;
    Console_ScreenSize(&width, &height);
    if (index < 0 || index > 2 || kModes[index][0] > width)
        return false;
    mode->width = kModes[index][0];
    mode->height = kModes[index][1];
    mode->refreshRate = 60;
    return true;
}

bool Display_CurrentMode(DisplayMode* mode) { return Display_Mode(2, mode) || Display_Mode(1, mode); }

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

// ---- The log ----

static std::atomic<bool> g_settling(false);
static ThreadHandle*     g_settler = nullptr;

extern volatile unsigned g_glFrames;   // GlContext_PS4.cpp

// Puts what the game wrote on the disk, so that it is there should the
// console have to be switched off, and writes down when no frame is shown
// for long, and what is waited for.
static void Settle(void*)
{
    unsigned frames = 0, waits = 0;   // half seconds
    while (g_settling) {
        if (frames != g_glFrames) {
            frames = g_glFrames;
            waits = 0;
        } else if (++waits == 10 || waits == 30 || waits == 60) {
            Log_Printf(g_engineLog, "ERROR: PS4: no picture for %u s after %u frames; it is at: %s", waits / 2, frames, g_glStep);
        }
        Files_Settle();
        for (int i = 0; i < 10 && g_settling; ++i) {
            sceKernelUsleep(50000);
            Files_WriteLines();
        }
    }
}

// ---- Crashes ----

// In the system, but not in OpenOrbis's headers.
extern "C" int sceKernelInstallExceptionHandler(int signal, void (*handler)(int, void*));

static void CrashLine(int file, const char* format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length > 0)
        write(file, line, (size_t)length < sizeof(line) ? (size_t)length : sizeof(line) - 1);
}

// Writes UserData/crash.txt: where the program was, counted from Game_Main
// (llvm-nm on SuperMeatBoy.elf tells the function).
static void OnCrash(int signal, void* context)
{
    static volatile bool busy = false;
    if (busy)
        _exit(1);
    busy = true;
    const int file = open("/data/SuperMeatBoy/UserData/crash.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (file >= 0) {
        CrashLine(file, "signal %i, Game_Main at %p\n", signal, (void*)Game_Main);
        const uint64_t* words = (const uint64_t*)context;
        if (words) {
            const uint64_t at = words[0xe0 / 8], stack = words[0xf8 / 8];
            CrashLine(file, "at %llx, %+lld from Game_Main; stack %llx\n", (unsigned long long)at,
                      (long long)(at - (uint64_t)Game_Main), (unsigned long long)stack);
            for (int i = 0; i < 40; i += 4)
                CrashLine(file, "%016llx %016llx %016llx %016llx\n", (unsigned long long)words[i], (unsigned long long)words[i + 1],
                          (unsigned long long)words[i + 2], (unsigned long long)words[i + 3]);
            // Whatever on the stack may be a way back into the game. Not past
            // the memory page: the stack may end there.
            for (uint64_t p = stack; stack && !(stack & 7) && p < (stack | 0x3fff) && p < stack + 4096; p += 8) {
                const long long from = (long long)(*(const uint64_t*)p - (uint64_t)Game_Main);
                if (from > -0x1000000 && from < 0x1000000)
                    CrashLine(file, "  called near %+lld\n", from);
            }
        }
        fsync(file);
        close(file);
    }
    Files_CrashLines();
    _exit(1);
}

} // namespace Platform

int main(int argc, char** argv)
{
    Platform::g_argc = argc;
    Platform::g_argv = argv;
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_PAD);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_AUDIOOUT);
    for (int signal : { 4, 8, 10, 11 })   // SIGILL, SIGFPE, SIGBUS, SIGSEGV
        Platform::sceKernelInstallExceptionHandler(signal, Platform::OnCrash);
    OrbisUserServiceInitializeParams user;
    user.priority = ORBIS_KERNEL_PRIO_FIFO_NORMAL;
    sceUserServiceInitialize(&user);
    mkdir(Platform::WriteFolder(), 0777);
    // The log of the last time, should that have ended badly.
    const std::string log = std::string(Platform::WriteFolder()) + "UserData/TommunismEngine";
    remove((log + "_before.log").c_str());
    rename((log + ".log").c_str(), (log + "_before.log").c_str());
    std::string commandLine;
    for (int i = 1; i < argc && argv[i]; ++i) {
        if (i > 1)
            commandLine += ' ';
        commandLine += argv[i];
    }
    Platform::g_settling = true;
    Platform::g_settler = Platform::Thread_Start(Platform::Settle, nullptr, Platform::THREAD_NORMAL);
    const int result = Game_Main(nullptr, commandLine.c_str());
    Platform::g_settling = false;
    if (Platform::g_settler)
        Platform::Thread_Wait(Platform::g_settler);
    Platform::Files_Settle();
    // Back to the menu; returning would be reported as a crash.
    sceSystemServiceLoadExec("exit", nullptr);
    return result;
}
