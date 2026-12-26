#pragma once
#include "render/board_renderer.h"
#include <cstdint>
#include <string>
struct SDL_Window;
namespace vt
{
// False means a transient surface loss; retry while continuing to process window events.
// After initRenderer fails this way, SDL_GetError() holds the reason.
[[nodiscard]] bool initRenderer(SDL_Window* window);
[[nodiscard]] bool beginRendererFrame(SDL_Window* window, std::uint32_t minimumImages = 2);
// True when the swapchain accepted the present request, including VK_SUBOPTIMAL_KHR.
bool renderFrame(const LevelDefinition& level, const BoardDrawing& drawing, const WorldFrame& world,
                 BoardView view, const VisibilityFrame& sight);
// Allow captureNextFrame(). Call before initRenderer: the swapchain must support copying.
void enableFrameCapture();
// Save the next rendered frame as a BMP without the interface.
void captureNextFrame(std::string path);
// Release the window surface on pause while keeping the device and explored area.
void suspendRenderer() noexcept;
void shutdownRenderer() noexcept;
const char* gpuName();
unsigned validationErrors();
bool validationEnabled();
bool rendererSurfaceLost();
} // namespace vt
