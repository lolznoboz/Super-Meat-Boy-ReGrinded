// Platform window: the game's window (all of the screen on a console), its
// messages, message boxes and the program itself.
#pragma once

#include <stdint.h>

namespace Platform {

struct WindowParams
{
    const char* title = "";
    uint16_t    width = 640;
    uint16_t    height = 480;
    bool        fullscreen = false;   // borderless, over the whole screen
    bool        show = true;
};

// Makes the window; null if that fails. The size of the screen goes to
// *screenWidth and *screenHeight.
void* Window_Create(const WindowParams& params, int* screenWidth, int* screenHeight);
void  Window_Destroy(void* window);
// The program is up and its window is `window`: from now on the window
// hides the pointer as the game wants it. Null when it goes.
void  Window_SetGame(void* window);
// A window of width x height in the middle of the screen, or one over all
// of it.
void  Window_SetMode(void* window, uint16_t width, uint16_t height, bool fullscreen);

enum WindowEvent { WINDOW_NOTHING = 0, WINDOW_MESSAGE, WINDOW_QUIT };
// Takes the next message of the window, if one waits. It is dealt with in
// Window_Dispatch.
WindowEvent Window_NextMessage();
void        Window_Dispatch();
// Asks the window to end the program: WINDOW_QUIT comes up next.
void        Window_PostQuit();

// Shows an error and waits until it is read. `window` may be null.
void Window_ShowError(void* window, const char* title, const char* text);
// Writes to the debugger, where there is one.
void Debug_Print(const char* text);
// Whether `option` is one of the program's arguments, exactly.
bool App_HasOption(const char* option);
// Starts the program again with `arguments`; this one is about to end.
void App_Restart(void* window, const char* arguments);

} // namespace Platform

// The game's own main (game/main.cpp), called by each platform's.
// `instance` is the system's handle of the program, if it has one.
int Game_Main(void* instance, const char* commandLine);
