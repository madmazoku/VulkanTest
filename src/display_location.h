#pragma once

#include "board_camera.h"
struct SDL_Window;

namespace vt
{
DisplayLocation windowDisplayLocation(SDL_Window* window);
const char* displayLocationName(DisplayLocation location);
} // namespace vt
