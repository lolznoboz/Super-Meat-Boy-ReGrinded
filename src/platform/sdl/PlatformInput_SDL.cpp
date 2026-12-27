// SDL 3 backend of PlatformInput.h: the pads. SDL knows the buttons of
// nearly every pad there is, so the three groups of the Windows version
// (XInput, Sony, others) are one list here, in the order they are plugged in.
#include "platform/PlatformInput.h"
#include "platform/sdl/SdlInput.h"

#include <SDL3/SDL.h>

namespace Platform {

static SDL_Gamepad* g_pads[PAD_MAX] = {};
static uint8_t      g_light[3] = {};
static bool         g_lightSet = false;

void SdlPads_Event(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
        for (SDL_Gamepad* pad : g_pads)
            if (pad && SDL_GetGamepadID(pad) == event.gdevice.which)
                return;
        for (SDL_Gamepad*& pad : g_pads) {
            if (pad)
                continue;
            pad = SDL_OpenGamepad(event.gdevice.which);
            if (pad && g_lightSet)
                SDL_SetGamepadLED(pad, g_light[0], g_light[1], g_light[2]);
            return;
        }
    } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        for (SDL_Gamepad*& pad : g_pads) {
            if (pad && SDL_GetGamepadID(pad) == event.gdevice.which) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
            }
        }
    }
}

bool Pad_Read(int index, PadState* state)
{
    SDL_Gamepad* pad = g_pads[index];
    if (!pad || !SDL_GamepadConnected(pad))
        return false;
    static const struct { SDL_GamepadButton from; uint16_t to; } kButtons[] = {
        { SDL_GAMEPAD_BUTTON_DPAD_UP, PAD_DPAD_UP }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, PAD_DPAD_DOWN },
        { SDL_GAMEPAD_BUTTON_DPAD_LEFT, PAD_DPAD_LEFT }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, PAD_DPAD_RIGHT },
        { SDL_GAMEPAD_BUTTON_START, PAD_START }, { SDL_GAMEPAD_BUTTON_BACK, PAD_BACK },
        { SDL_GAMEPAD_BUTTON_LEFT_STICK, PAD_LEFT_THUMB }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, PAD_RIGHT_THUMB },
        { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, PAD_LEFT_SHOULDER }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, PAD_RIGHT_SHOULDER },
        { SDL_GAMEPAD_BUTTON_SOUTH, PAD_A }, { SDL_GAMEPAD_BUTTON_EAST, PAD_B },
        { SDL_GAMEPAD_BUTTON_WEST, PAD_X }, { SDL_GAMEPAD_BUTTON_NORTH, PAD_Y },
    };
    *state = PadState();
    for (const auto& button : kButtons)
        if (SDL_GetGamepadButton(pad, button.from))
            state->buttons |= button.to;
    state->leftTrigger = (uint8_t)(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) >> 7);
    state->rightTrigger = (uint8_t)(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) >> 7);
    // SDL has down positive; ~ is a minus that can't overflow.
    state->leftX = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
    state->leftY = (int16_t)~SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    state->rightX = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX);
    state->rightY = (int16_t)~SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY);
    return true;
}

PadKind Pad_Kind(int index)
{
    switch (SDL_GetGamepadType(g_pads[index])) {
    case SDL_GAMEPAD_TYPE_XBOXONE: return PAD_KIND_XBOXONE;
    case SDL_GAMEPAD_TYPE_PS3: return PAD_KIND_DUALSHOCK3;
    case SDL_GAMEPAD_TYPE_PS4: return PAD_KIND_DUALSHOCK4;
    case SDL_GAMEPAD_TYPE_PS5: return PAD_KIND_DUALSENSE;
    default: return PAD_KIND_XBOX360;
    }
}

void Pad_SetLight(uint8_t red, uint8_t green, uint8_t blue)
{
    g_light[0] = red;
    g_light[1] = green;
    g_light[2] = blue;
    g_lightSet = true;
    for (SDL_Gamepad* pad : g_pads)
        if (pad)
            SDL_SetGamepadLED(pad, red, green, blue);
}

void Pad_Shutdown()
{
    for (SDL_Gamepad*& pad : g_pads) {
        if (!pad)
            continue;
        SDL_SetGamepadLED(pad, 0, 0, 64);
        SDL_CloseGamepad(pad);
        pad = nullptr;
    }
}

} // namespace Platform
