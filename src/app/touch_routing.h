#pragma once

#include "input/pinch_zoom.h"
#include "ui/game_menu.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

namespace vt
{
bool hasDirectTouch();
// Passes touches that start on the field, outside the interface, to the pinch gesture.
void routeBoardTouch(PinchZoom& pinch, const SDL_TouchFingerEvent& e, SDL_Window* window,
                     const GameMenu& menu);
} // namespace vt
