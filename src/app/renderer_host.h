#pragma once

#include "imgui.h"
#include "render/renderer.h"
#include <cstdint>
#include <string>

struct SDL_Window;

namespace vt
{
// Keeps the renderer running while the window loses and regains its surface, and scales the
// interface to the display.
class RendererHost
{
  public:
    RendererHost(SDL_Window* window, Renderer& renderer) : window_(window), renderer_(renderer) {}

    bool active() const
    {
        return active_;
    }
    // The surface of an active renderer is gone. Call suspend() before the next beginFrame().
    bool lost() const;
    // Starts the renderer if needed and opens a frame. On false call waitBeforeRetry().
    [[nodiscard]] bool beginFrame(std::uint32_t minimumImages);
    // Sleeps longer after each failure to get a surface and logs attempts 1, 2, 4, 8...
    void waitBeforeRetry();
    // Releases the window surface.
    void suspend();
    // Releases the device.
    void shutdown();
    float interfaceScale() const
    {
        return scale_;
    }

  private:
    bool start();
    void scaleInterface();

    SDL_Window* window_;
    Renderer& renderer_;
    bool active_ = false;
    unsigned surfaceFailures_ = 0;
    std::string surfaceError_; // Empty when the last failure was only a skipped frame.
    ImGuiStyle baseStyle_;
    float scale_ = 0;
};
} // namespace vt
