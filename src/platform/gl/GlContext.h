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

} // namespace Platform
