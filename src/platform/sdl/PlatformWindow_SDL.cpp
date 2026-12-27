// SDL 3 backend of PlatformWindow.h, PlatformKeyboard.h, PlatformDisplay.h
// and the mouse of PlatformInput.h, the OpenGL ES context of gl/GlContext.h,
// and the program's entry: Linux.
#include "platform/PlatformDisplay.h"
#include "platform/PlatformInput.h"
#include "platform/PlatformKeyboard.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "platform/gl/GlContext.h"
#include "platform/posix/PlatformPaths.h"
#include "platform/sdl/SdlInput.h"

#include <SDL3/SDL.h>
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace Platform {

static SDL_Window*   g_sdlWindow = nullptr;
static SDL_GLContext g_context = nullptr;
static SDL_Event     g_event;
static float         g_wheel = 0.0f;   // turned since the last Mouse_Read

// ---- The window ----

static bool StartVideo()
{
    static bool started = false;
    if (started)
        return true;
    // Pads work while the window is not in front, as XInput's do.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // OpenGL ES comes from EGL, on X11 too.
    SDL_SetHint(SDL_HINT_VIDEO_FORCE_EGL, "1");
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
    // Without pads the game still plays.
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    started = true;
    return true;
}

static bool ScreenSize(int* width, int* height)
{
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if (!mode)
        return false;
    *width = mode->w;
    *height = mode->h;
    return true;
}

void* Window_Create(const WindowParams& params, int* screenWidth, int* screenHeight)
{
    if (!StartVideo())
        return nullptr;
    *screenWidth = params.width;
    *screenHeight = params.height;
    ScreenSize(screenWidth, screenHeight);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);   // the game's own targets have it
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
    if (params.fullscreen)
        flags |= SDL_WINDOW_FULLSCREEN;
    if (!params.show)
        flags |= SDL_WINDOW_HIDDEN;
    g_sdlWindow = SDL_CreateWindow(params.title, params.width, params.height, flags);
    if (!g_sdlWindow)
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
    return g_sdlWindow;
}

void Window_Destroy(void* window)
{
    if (window)
        SDL_DestroyWindow((SDL_Window*)window);
    g_sdlWindow = nullptr;
}

void Window_SetGame(void* window)
{
    if (window)
        SDL_HideCursor();
    else
        SDL_ShowCursor();
}

void Window_SetMode(void* window, uint16_t width, uint16_t height, bool fullscreen)
{
    SDL_Window* sdl = (SDL_Window*)window;
    SDL_SetWindowFullscreen(sdl, fullscreen);
    if (!fullscreen) {
        SDL_SetWindowSize(sdl, width, height);
        SDL_SetWindowPosition(sdl, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
}

WindowEvent Window_NextMessage()
{
    if (!SDL_PollEvent(&g_event))
        return WINDOW_NOTHING;
    return g_event.type == SDL_EVENT_QUIT ? WINDOW_QUIT : WINDOW_MESSAGE;
}

void Window_Dispatch()
{
    if (g_event.type == SDL_EVENT_MOUSE_WHEEL)
        Mouse_AddWheel(g_event.wheel.y);
    else
        SdlPads_Event(g_event);
}

void Window_PostQuit()
{
    SDL_Event event = {};
    event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&event);
}

void Window_ShowError(void* window, const char* title, const char* text)
{
    fprintf(stderr, "%s: %s\n", title, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, (SDL_Window*)window);
}

void Debug_Print(const char* text) { fputs(text, stderr); }

static int    g_argc = 0;
static char** g_argv = nullptr;

bool App_HasOption(const char* option)
{
    for (int i = 1; i < g_argc; ++i)
        if (strcmp(g_argv[i], option) == 0)
            return true;
    return false;
}

void App_Restart(void*, const char* arguments)
{
    char exe[PATH_MAX] = {};
    if (readlink("/proc/self/exe", exe, sizeof(exe) - 1) <= 0)
        return;
    // Everything that a child may not make: it goes on with exec only.
    std::vector<std::string> parts(1, exe);
    for (const char* p = arguments; *p;) {
        while (*p == ' ')
            ++p;
        const char* start = p;
        while (*p && *p != ' ')
            ++p;
        if (p > start)
            parts.push_back(std::string(start, p));
    }
    std::vector<char*> args;
    for (std::string& part : parts)
        args.push_back(&part[0]);
    args.push_back(nullptr);
    if (fork() == 0) {
        execv(exe, args.data());
        _exit(1);
    }
}

// ---- The OpenGL ES context ----

bool GlContext_Open(void* window, char* error, size_t errorSize)
{
    g_context = SDL_GL_CreateContext((SDL_Window*)window);
    if (!g_context) {
        snprintf(error, errorSize, "Could not create an OpenGL ES 2 context: %s", SDL_GetError());
        return false;
    }
    SDL_GL_SetSwapInterval(1);
    return true;
}

void GlContext_Close()
{
    if (g_context)
        SDL_GL_DestroyContext(g_context);
    g_context = nullptr;
}

bool GlContext_MakeCurrent(bool current)
{
    return SDL_GL_MakeCurrent(g_sdlWindow, current ? g_context : nullptr);
}

void GlContext_Size(int* width, int* height) { SDL_GetWindowSizeInPixels(g_sdlWindow, width, height); }

void GlContext_Swap() { SDL_GL_SwapWindow(g_sdlWindow); }

// ---- The keyboard ----

struct KeyPair
{
    uint8_t dik;
    SDL_Scancode scancode;
};

// DIK_* numbers.
static const KeyPair kKeys[] = {
    { 0x01, SDL_SCANCODE_ESCAPE }, { 0x02, SDL_SCANCODE_1 }, { 0x03, SDL_SCANCODE_2 }, { 0x04, SDL_SCANCODE_3 },
    { 0x05, SDL_SCANCODE_4 }, { 0x06, SDL_SCANCODE_5 }, { 0x07, SDL_SCANCODE_6 }, { 0x08, SDL_SCANCODE_7 },
    { 0x09, SDL_SCANCODE_8 }, { 0x0a, SDL_SCANCODE_9 }, { 0x0b, SDL_SCANCODE_0 }, { 0x0c, SDL_SCANCODE_MINUS },
    { 0x0d, SDL_SCANCODE_EQUALS }, { 0x0e, SDL_SCANCODE_BACKSPACE }, { 0x0f, SDL_SCANCODE_TAB },
    { 0x10, SDL_SCANCODE_Q }, { 0x11, SDL_SCANCODE_W }, { 0x12, SDL_SCANCODE_E }, { 0x13, SDL_SCANCODE_R },
    { 0x14, SDL_SCANCODE_T }, { 0x15, SDL_SCANCODE_Y }, { 0x16, SDL_SCANCODE_U }, { 0x17, SDL_SCANCODE_I },
    { 0x18, SDL_SCANCODE_O }, { 0x19, SDL_SCANCODE_P }, { 0x1a, SDL_SCANCODE_LEFTBRACKET },
    { 0x1b, SDL_SCANCODE_RIGHTBRACKET }, { 0x1c, SDL_SCANCODE_RETURN }, { 0x1d, SDL_SCANCODE_LCTRL },
    { 0x1e, SDL_SCANCODE_A }, { 0x1f, SDL_SCANCODE_S }, { 0x20, SDL_SCANCODE_D }, { 0x21, SDL_SCANCODE_F },
    { 0x22, SDL_SCANCODE_G }, { 0x23, SDL_SCANCODE_H }, { 0x24, SDL_SCANCODE_J }, { 0x25, SDL_SCANCODE_K },
    { 0x26, SDL_SCANCODE_L }, { 0x27, SDL_SCANCODE_SEMICOLON }, { 0x28, SDL_SCANCODE_APOSTROPHE },
    { 0x29, SDL_SCANCODE_GRAVE }, { 0x2a, SDL_SCANCODE_LSHIFT }, { 0x2b, SDL_SCANCODE_BACKSLASH },
    { 0x2c, SDL_SCANCODE_Z }, { 0x2d, SDL_SCANCODE_X }, { 0x2e, SDL_SCANCODE_C }, { 0x2f, SDL_SCANCODE_V },
    { 0x30, SDL_SCANCODE_B }, { 0x31, SDL_SCANCODE_N }, { 0x32, SDL_SCANCODE_M }, { 0x33, SDL_SCANCODE_COMMA },
    { 0x34, SDL_SCANCODE_PERIOD }, { 0x35, SDL_SCANCODE_SLASH }, { 0x36, SDL_SCANCODE_RSHIFT },
    { 0x37, SDL_SCANCODE_KP_MULTIPLY }, { 0x38, SDL_SCANCODE_LALT }, { 0x39, SDL_SCANCODE_SPACE },
    { 0x3a, SDL_SCANCODE_CAPSLOCK }, { 0x3b, SDL_SCANCODE_F1 }, { 0x3c, SDL_SCANCODE_F2 },
    { 0x3d, SDL_SCANCODE_F3 }, { 0x3e, SDL_SCANCODE_F4 }, { 0x3f, SDL_SCANCODE_F5 }, { 0x40, SDL_SCANCODE_F6 },
    { 0x41, SDL_SCANCODE_F7 }, { 0x42, SDL_SCANCODE_F8 }, { 0x43, SDL_SCANCODE_F9 }, { 0x44, SDL_SCANCODE_F10 },
    { 0x45, SDL_SCANCODE_NUMLOCKCLEAR }, { 0x46, SDL_SCANCODE_SCROLLLOCK }, { 0x47, SDL_SCANCODE_KP_7 },
    { 0x48, SDL_SCANCODE_KP_8 }, { 0x49, SDL_SCANCODE_KP_9 }, { 0x4a, SDL_SCANCODE_KP_MINUS },
    { 0x4b, SDL_SCANCODE_KP_4 }, { 0x4c, SDL_SCANCODE_KP_5 }, { 0x4d, SDL_SCANCODE_KP_6 },
    { 0x4e, SDL_SCANCODE_KP_PLUS }, { 0x4f, SDL_SCANCODE_KP_1 }, { 0x50, SDL_SCANCODE_KP_2 },
    { 0x51, SDL_SCANCODE_KP_3 }, { 0x52, SDL_SCANCODE_KP_0 }, { 0x53, SDL_SCANCODE_KP_PERIOD },
    { 0x56, SDL_SCANCODE_NONUSBACKSLASH }, { 0x57, SDL_SCANCODE_F11 }, { 0x58, SDL_SCANCODE_F12 },
    { 0x9c, SDL_SCANCODE_KP_ENTER }, { 0x9d, SDL_SCANCODE_RCTRL }, { 0xb5, SDL_SCANCODE_KP_DIVIDE },
    { 0xb7, SDL_SCANCODE_PRINTSCREEN }, { 0xb8, SDL_SCANCODE_RALT }, { 0xc5, SDL_SCANCODE_PAUSE },
    { 0xc7, SDL_SCANCODE_HOME }, { 0xc8, SDL_SCANCODE_UP }, { 0xc9, SDL_SCANCODE_PAGEUP },
    { 0xcb, SDL_SCANCODE_LEFT }, { 0xcd, SDL_SCANCODE_RIGHT }, { 0xcf, SDL_SCANCODE_END },
    { 0xd0, SDL_SCANCODE_DOWN }, { 0xd1, SDL_SCANCODE_PAGEDOWN }, { 0xd2, SDL_SCANCODE_INSERT },
    { 0xd3, SDL_SCANCODE_DELETE }, { 0xdb, SDL_SCANCODE_LGUI }, { 0xdc, SDL_SCANCODE_RGUI },
    { 0xdd, SDL_SCANCODE_APPLICATION },
};

static bool InFront(void* window)
{
    return window && (SDL_GetWindowFlags((SDL_Window*)window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

bool Keyboard_Open() { return StartVideo(); }
void Keyboard_Close() {}

bool Keyboard_Read(void* window, uint8_t keys[256])
{
    if (!InFront(window))
        return false;
    const bool* state = SDL_GetKeyboardState(nullptr);
    memset(keys, 0, 256);
    for (const KeyPair& key : kKeys)
        if (state[key.scancode])
            keys[key.dik] = 0x80;
    return true;
}

uint8_t Keyboard_Char(uint8_t dik)
{
    for (const KeyPair& key : kKeys) {
        if (key.dik != dik)
            continue;
        const SDL_Keycode code = SDL_GetKeyFromScancode(key.scancode, SDL_KMOD_NONE, false);
        return code < 0x80 ? (uint8_t)toupper((int)code) : 0;
    }
    return 0;
}

// ---- The mouse ----

void Mouse_AddWheel(float notches) { g_wheel += notches; }

bool Mouse_Read(void* window, MouseState* state)
{
    const float wheel = g_wheel;
    g_wheel = 0.0f;
    if (!InFront(window))
        return false;
    int width = 0, height = 0;
    SDL_GetWindowSize((SDL_Window*)window, &width, &height);
    if (width <= 0 || height <= 0)
        return false;
    float x = 0.0f, y = 0.0f;
    const SDL_MouseButtonFlags buttons = SDL_GetMouseState(&x, &y);
    state->wheel = wheel;
    state->x = x / (float)width * 2.0f - 1.0f;
    state->y = y / (float)height * 2.0f - 1.0f;
    state->buttons[0] = (buttons & SDL_BUTTON_LMASK) != 0;
    state->buttons[1] = (buttons & SDL_BUTTON_RMASK) != 0;
    state->buttons[2] = (buttons & SDL_BUTTON_MMASK) != 0;
    return true;
}

uint32_t Mouse_Time() { return Time_Ms(); }

// ---- The screen ----

static void Convert(const SDL_DisplayMode& in, DisplayMode* out)
{
    out->width = (uint32_t)in.w;
    out->height = (uint32_t)in.h;
    out->refreshRate = in.refresh_rate > 0.0f ? (uint32_t)(in.refresh_rate + 0.5f) : 60;
}

bool Display_Mode(int index, DisplayMode* mode)
{
    if (index < 0 || !StartVideo())
        return false;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &count);
    // SDL has the largest first, Windows the smallest.
    const bool there = modes && index < count;
    if (there)
        Convert(*modes[count - 1 - index], mode);
    SDL_free(modes);
    return there;
}

bool Display_CurrentMode(DisplayMode* mode)
{
    if (!StartVideo())
        return false;
    const SDL_DisplayMode* current = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
    if (!current)
        return false;
    Convert(*current, mode);
    return true;
}

void Display_Warning(const char* title, const char* text)
{
    fprintf(stderr, "%s: %s\n", title, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, title, text, g_sdlWindow);
}

// ---- Files: all in the working directory (see main) ----

const char* GameFolder() { return ""; }
const char* WriteFolder() { return ""; }

} // namespace Platform

int main(int argc, char** argv)
{
    // Started from somewhere else, the game's files are next to the program.
    if (access("gamedata.dat", R_OK) != 0) {
        char exe[PATH_MAX] = {};
        if (readlink("/proc/self/exe", exe, sizeof(exe) - 1) > 0) {
            *strrchr(exe, '/') = 0;
            if (access((std::string(exe) + "/gamedata.dat").c_str(), R_OK) == 0 && chdir(exe) != 0)
                fprintf(stderr, "Can't enter %s\n", exe);
        }
    }
    Platform::g_argc = argc;
    Platform::g_argv = argv;
    std::string commandLine;
    for (int i = 1; i < argc; ++i) {
        if (i > 1)
            commandLine += ' ';
        commandLine += argv[i];
    }
    const int result = Game_Main(nullptr, commandLine.c_str());
    SDL_Quit();
    return result;
}
