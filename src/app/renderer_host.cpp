#include "app/renderer_host.h"
#include "render/renderer.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <bit>

namespace vt
{
bool RendererHost::lost() const
{
    return active_ && rendererSurfaceLost();
}

bool RendererHost::beginFrame(std::uint32_t minimumImages)
{
    surfaceError_.clear();
    if (!active_ && !start())
        return false;
    scaleInterface();
    if (!beginRendererFrame(window_, minimumImages))
    {
        if (rendererSurfaceLost())
            surfaceError_ = "lost while preparing a frame";
        return false;
    }
    surfaceFailures_ = 0;
    return true;
}

bool RendererHost::start()
{
#ifdef __ANDROID__
    if (!(SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS))
        return false;
#endif
    if (!initRenderer(window_))
    {
        surfaceError_ = SDL_GetError();
        if (surfaceError_.empty())
            surfaceError_ = "unknown error";
        return false;
    }
    baseStyle_ = ImGui::GetStyle();
    scale_ = 0;
    active_ = true;
    SDL_Log("Vulkan resumed");
    return true;
}

void RendererHost::waitBeforeRetry()
{
    if (surfaceError_.empty())
    {
        SDL_Delay(16);
        return;
    }
    if (std::has_single_bit(++surfaceFailures_))
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Vulkan surface unavailable (attempt %u): %s",
                    surfaceFailures_, surfaceError_.c_str());
    SDL_Delay(std::min(16u * surfaceFailures_, 250u));
}

void RendererHost::suspend()
{
    suspendRenderer();
    active_ = false;
}

void RendererHost::shutdown()
{
    shutdownRenderer();
    active_ = false;
}

void RendererHost::scaleInterface()
{
    const float scale = std::clamp(SDL_GetWindowDisplayScale(window_), 1.0f, 3.0f);
    if (scale == scale_)
        return;
    scale_ = scale;
    ImGui::GetStyle() = baseStyle_;
    ImGui::GetStyle().ScaleAllSizes(scale_);
    ImGui::GetIO().FontGlobalScale = scale_;
    ImGui::GetIO().IniFilename = nullptr;
}
} // namespace vt
