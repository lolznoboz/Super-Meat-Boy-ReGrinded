// What PlatformGraphics_GLES2.cpp needs of the system: an OpenGL ES 2
// context on the game's window. Each platform's own source has these.
#pragma once

#include <stddef.h>

namespace Platform {

bool GlContext_Open(void* window, char* error, size_t errorSize);
void GlContext_Close();
// Makes the context this thread's, or lets it go.
bool GlContext_MakeCurrent(bool current);
// The size, in pixels, of what the player sees.
void GlContext_Size(int* width, int* height);
// Shows the frame; waits for the screen.
void GlContext_Swap();

// What the drawing thread is about to do, for a system that writes down where
// the game stands still.
#if defined(SMB_PLATFORM_PS4)
extern const char* volatile g_glStep;
inline void GlContext_Step(const char* step) { g_glStep = step; }
// All is set up: the system's own picture can go.
void GlContext_Ready();
// What the screen did with the frames since the last time, for the log.
bool GlContext_ScreenReport(char* text, size_t size);
#else
inline bool GlContext_ScreenReport(char*, size_t) { return false; }
inline void GlContext_Ready() {}
inline void GlContext_Step(const char*) {}
#endif

} // namespace Platform
