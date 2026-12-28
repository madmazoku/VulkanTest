#include "app/touch_routing.h"
#include <SDL3/SDL.h>

namespace vt
{
bool hasDirectTouch()
{
    int count = 0;
    const auto devices = SDL_GetTouchDevices(&count);
    bool direct = false;
    for (int i = 0; i < count; ++i)
        direct |= SDL_GetTouchDeviceType(devices[i]) == SDL_TOUCH_DEVICE_DIRECT;
    SDL_free(devices);
    return direct;
}

void routeBoardTouch(PinchZoom& pinch, const SDL_TouchFingerEvent& e, SDL_Window* window, GameMenu& menu)
{
    if (e.windowID != SDL_GetWindowID(window) || SDL_GetTouchDeviceType(e.touchID) != SDL_TOUCH_DEVICE_DIRECT)
        return;
    if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED)
    {
        pinch.up(e.touchID, e.fingerID, e.type == SDL_EVENT_FINGER_CANCELED);
        return;
    }
    int width, height;
    if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0)
        return;
    const glm::vec2 pixels{e.x * width, e.y * height};
    if (e.type == SDL_EVENT_FINGER_DOWN)
    {
        // ImGui hit boxes use window coordinates even on high-DPI displays.
        const bool sized = SDL_GetWindowSize(window, &width, &height);
        const glm::vec2 point{e.x * width, e.y * height};
        const bool field = sized && menu.touchOnField(point);
        if (sized && !field)
            menu.pressByTouch(point);
        pinch.down(e.touchID, e.fingerID, pixels, field);
    }
    else if (e.type == SDL_EVENT_FINGER_MOTION)
        pinch.move(e.touchID, e.fingerID, pixels);
}
} // namespace vt
