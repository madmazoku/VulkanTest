#pragma once
struct SDL_Window;
namespace vt
{
void initRenderer(SDL_Window* window);
bool beginRendererFrame(SDL_Window* window);
void renderFrame();
void shutdownRenderer() noexcept;
const char* gpuName();
unsigned validationErrors();
bool validationEnabled();
bool rendererSurfaceLost();
} // namespace vt
