// The pads of PlatformInput_SDL.cpp hear of the events here.
#pragma once

#include <SDL3/SDL_events.h>

namespace Platform {

void SdlPads_Event(const SDL_Event& event);

} // namespace Platform
