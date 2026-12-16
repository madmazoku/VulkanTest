#pragma once
#include "board_renderer.h"
#include <cstdint>
struct SDL_Window;
namespace vt
{
// False means a transient surface loss; retry while continuing to process window events.
[[nodiscard]] bool initRenderer(SDL_Window* window);
[[nodiscard]] bool beginRendererFrame(SDL_Window* window, std::uint32_t minimumImages = 2);
void renderFrame(const LevelDefinition& level, const BoardDrawing& drawing, const WorldFrame& world,
                 BoardView view, const VisibilityFrame& sight);
void shutdownRenderer() noexcept;
const char* gpuName();
unsigned validationErrors();
bool validationEnabled();
bool rendererSurfaceLost();
} // namespace vt
