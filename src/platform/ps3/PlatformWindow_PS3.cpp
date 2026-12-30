// PS3 backend (PSL1GHT) of PlatformWindow.h, PlatformDisplay.h,
// PlatformTime.h, posix/PlatformPaths.h and User_Name, and the program's
// entry.
//
// The game's files, and UserData/, are in the folder the program is in:
// /dev_hdd0/game/<id>/USRDIR/ if it is installed.
#include "platform/PlatformDisplay.h"
#include "platform/PlatformFile.h"
#include "platform/PlatformServices.h"
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "platform/posix/PlatformPaths.h"
#include "platform/common/AudioMixer.h"
#include "platform/ps3/Ps3Video.h"
#include "engine/Log.h"

#include <lv2/process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sysutil/msg.h>
#include <sysutil/sysutil.h>
#include <sysutil/video.h>
#include <string>

SYS_PROCESS_PARAM(1001, 0x100000)

namespace Platform {


static bool        g_quit = false;
static int         g_argc = 0;
static char**      g_argv = nullptr;
static std::string g_folder;

// ---- The television ----

const Ps3Video& Ps3Video_Mode()
{
    static Ps3Video s_mode;
    if (s_mode.id)
        return s_mode;
    // 720p, as 1080p takes twice the memory and drawing. To try it, there is a
    // switch: a file 1080p.txt beside the program.
    const bool wanted = File_Exists((g_folder + "1080p.txt").c_str());
    static const int kModes[] = { VIDEO_RESOLUTION_1080, VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_480, VIDEO_RESOLUTION_576 };
    for (int id : kModes) {
        if (id == VIDEO_RESOLUTION_1080 && !wanted)
            continue;
        videoResolution size;
        if (videoGetResolutionAvailability(0, (u32)id, 0, 0) != 1 || videoGetResolution(id, &size) != 0)
            continue;
        s_mode.id = id;
        s_mode.width = size.width;
        s_mode.height = size.height;
        Log_Printf(g_engineLog, "PS3: the screen is %u x %u%s", (unsigned)s_mode.width, (unsigned)s_mode.height,
                   !wanted ? "" : id == VIDEO_RESOLUTION_1080 ? ", there is a 1080p.txt"
                                                              : ", there is a 1080p.txt but the console's settings don't have 1080p");
        return s_mode;
    }
    s_mode.id = VIDEO_RESOLUTION_720;
    s_mode.width = 1280;
    s_mode.height = 720;
    return s_mode;
}

bool Display_Mode(int index, DisplayMode* mode)
{
    if (index != 0)
        return false;
    mode->width = Ps3Video_Mode().width;
    mode->height = Ps3Video_Mode().height;
    mode->refreshRate = 60;
    return true;
}

bool Display_CurrentMode(DisplayMode* mode) { return Display_Mode(0, mode); }

// ---- The window: all of the screen ----

static void OnSystem(u64 status, u64, void*)
{
    if (status == SYSUTIL_EXIT_GAME)
        g_quit = true;
}

void* Window_Create(const WindowParams&, int* screenWidth, int* screenHeight)
{
    static int window;
    sysUtilRegisterCallback(0, OnSystem, nullptr);
    *screenWidth = (int)Ps3Video_Mode().width;
    *screenHeight = (int)Ps3Video_Mode().height;
    return &window;
}

void Window_Destroy(void*) { sysUtilUnregisterCallback(0); }
void Window_SetGame(void*) {}
void Window_SetMode(void*, uint16_t, uint16_t, bool) {}

static volatile uint32_t g_turns = 0;   // of the game's loop

WindowEvent Window_NextMessage()
{
    g_turns = g_turns + 1;
    sysUtilCheckCallback();
    return g_quit ? WINDOW_QUIT : WINDOW_NOTHING;
}
void Window_Dispatch() {}
void Window_PostQuit() { g_quit = true; }

// The system draws its own window over whatever is on the screen, so it
// needs something that is (see Gfx_Present); before that only the text
// output has the message.
static volatile bool g_answered;
static void OnAnswer(msgButton, void*) { g_answered = true; }

static void Message(const char* title, const char* text)
{
    printf("%s: %s\n", title, text);
    std::string all = std::string(title) + "\n" + text;
    all.resize(all.size() > 500 ? 500 : all.size());
    g_answered = false;
    if (msgDialogOpen2((msgType)(MSG_DIALOG_ERROR | MSG_DIALOG_BTN_TYPE_OK), all.c_str(), OnAnswer, nullptr, nullptr) != 0)
        return;
    for (int i = 0; i < 1000 && !g_answered && !g_quit; ++i) {
        sysUtilCheckCallback();
        Thread_Sleep(10);
    }
    msgDialogAbort();
}

void Window_ShowError(void*, const char* title, const char* text) { Message(title, text); }
void Display_Warning(const char* title, const char* text) { Message(title, text); }

void Debug_Print(const char* text) { printf("%s", text); }

bool App_HasOption(const char* option)
{
    for (int i = 1; i < g_argc; ++i)
        if (strcmp(g_argv[i], option) == 0)
            return true;
    return false;
}

// ---- Hangs ----

// A console that hangs can only be switched off, and tells nothing. This
// thread, more urgent than the others, sees to it that the log is on the
// disk, writes down what is known of a hang and then ends the program.
static volatile bool g_watching = false;
static ThreadHandle* g_watch = nullptr;

static void Watch(void*)
{
    sysThreadSetPriority(pthread_self(), 400);
    uint32_t turns = 0, pictures = 0, error = 0;
    int64_t turned = Time_Ticks(), shown = turned;
    bool toldTurns = false, toldPictures = false;
    while (g_watching) {
        Thread_Sleep(100);
        const int64_t now = Time_Ticks(), second = Time_TicksPerSecond();
        if (Ps3Graphics_Error() != error) {
            error = Ps3Graphics_Error();
            Log_Printf(g_engineLog, "PS3: the RSX reports error %x", (unsigned)error);
            Ps3Graphics_Report();
        }
        if (g_turns != turns) {
            turns = g_turns;
            turned = now;
            toldTurns = false;
        }
        if (Ps3Graphics_Pictures() != pictures) {
            pictures = Ps3Graphics_Pictures();
            shown = now;
            toldPictures = false;
        }
        const int64_t noTurn = (now - turned) / second, noPicture = (now - shown) / second;
        // Before the first turn it is still starting.
        if (turns && ((noPicture >= 5 && !toldPictures) || (noTurn >= 20 && !toldTurns))) {
            toldPictures = toldPictures || noPicture >= 5;
            toldTurns = toldTurns || noTurn >= 20;
            Log_Printf(g_engineLog, "PS3: no picture for %d s, no turn of the game for %d s", (int)noPicture, (int)noTurn);
            Ps3Graphics_Report();
        }
        if (turns && noPicture >= (Ps3Graphics_Behind() ? 15 : 60)) {
            Log_Printf(g_engineLog, "PS3: it hangs, ending the program");
            Files_Settle();
            Ps3Graphics_End();
            Files_Settle();
            sysProcessExit(1);
        }
        Files_Settle();
    }
}

static void Watch_Start()
{
    g_watching = true;
    g_watch = Thread_Start(Watch, nullptr, THREAD_NORMAL);
}

static void Watch_End()
{
    g_watching = false;
    if (!g_watch)
        return;
    Thread_Wait(g_watch);
    Thread_Release(g_watch);
    g_watch = nullptr;
}

// Ends what goes on by itself: the sound's thread and the RSX. The system
// takes the program's memory away without waiting for either.
static void End()
{
    static bool s_ended = false;
    if (s_ended)
        return;
    s_ended = true;
    Watch_End();
    Log_Printf(g_engineLog, "PS3: ending the sound");
    AudioOutput_Close();
    Log_Printf(g_engineLog, "PS3: ending the graphics");
    Ps3Graphics_End();
    sysUtilUnregisterCallback(0);
    Log_Printf(g_engineLog, "PS3: ended");
    Files_Settle();
}

void App_Restart(void*, const char* arguments)
{
    End();
    const char* args[] = { arguments, nullptr };
    sysProcessExitSpawn2(g_argv[0], args, nullptr, nullptr, 0, 1001, SYS_PROCESS_SPAWN_STACK_SIZE_1M);
}

// ---- Time ----

int64_t Time_Ticks() { return (int64_t)__builtin_ppc_get_timebase(); }

int64_t Time_TicksPerSecond()
{
    static const int64_t s_frequency = (int64_t)sysGetTimebaseFrequency();
    return s_frequency;
}

uint32_t Time_Ms() { return (uint32_t)(Time_Ticks() / (Time_TicksPerSecond() / 1000)); }

// ---- Files and the user ----

const char* GameFolder() { return g_folder.c_str(); }
const char* WriteFolder() { return g_folder.c_str(); }

const char* User_Name()
{
    static char s_name[32] = {};
    if (s_name[0])
        return s_name;
    char name[SYSUTIL_SYSTEMPARAM_CURRENT_USERNAME_SIZE] = {};
    sysUtilGetSystemParamString(SYSUTIL_SYSTEMPARAM_ID_CURRENT_USERNAME, name, sizeof(name));
    size_t n = 0;
    for (const char* c = name; *c && n + 1 < sizeof(s_name); ++c)
        s_name[n++] = *c >= 0x20 && *c < 0x7f ? *c : '?';
    if (n == 0)
        strcpy(s_name, "Player");
    return s_name;
}

} // namespace Platform

int main(int argc, char** argv)
{
    using namespace Platform;
    g_argc = argc;
    g_argv = argv;
    if (argc > 0 && argv[0])
        g_folder = argv[0];
    const size_t slash = g_folder.rfind('/');
    g_folder = slash == std::string::npos ? "/dev_hdd0/game/" SMB_PS3_ID "/USRDIR/" : g_folder.substr(0, slash + 1);
    std::string commandLine;
    for (int i = 1; i < argc && argv[i]; ++i) {
        if (i > 1)
            commandLine += ' ';
        commandLine += argv[i];
    }
    // The log of the last time, should that have ended badly.
    const std::string log = g_folder + "UserData/TommunismEngine";
    remove((log + "_before.log").c_str());
    rename((log + ".log").c_str(), (log + "_before.log").c_str());
    atexit(End);   // for errors that end the program elsewhere
    Watch_Start();
    const int result = Game_Main(nullptr, commandLine.c_str());
    End();
    fflush(nullptr);
    // At once: other threads may still be loading, and would do so with what
    // the end of a C++ program destroys.
    sysProcessExit(result);
    return result;
}
