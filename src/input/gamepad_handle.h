#pragma once

#include <SDL3/SDL.h>
#include <memory>

namespace vt
{
struct CloseGamepad
{
    void operator()(SDL_Gamepad* pad) const noexcept
    {
        SDL_CloseGamepad(pad);
    }
};
// One reference to an open gamepad. SDL shares the device between all its references.
using GamepadHandle = std::unique_ptr<SDL_Gamepad, CloseGamepad>;

// Empty when the gamepad cannot be opened.
inline GamepadHandle openGamepad(SDL_JoystickID id)
{
    return GamepadHandle(SDL_OpenGamepad(id));
}
} // namespace vt
