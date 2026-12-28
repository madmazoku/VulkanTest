#include "app/renderer_host.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <bit>

namespace vt
{
bool RendererHost::lost() const
{
    return active_ && renderer_.surfaceLost();
}

bool RendererHost::beginFrame(std::uint32_t minimumImages)
{
    surfaceError_.clear();
    if (!active_ && !start())
        return false;
    scaleInterface();
    if (!renderer_.beginFrame(window_, minimumImages))
    {
        if (renderer_.surfaceLost())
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
    if (!renderer_.start(window_))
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
    renderer_.suspend();
    active_ = false;
}

void RendererHost::shutdown()
{
    renderer_.shutdown();
    active_ = false;
}

void RendererHost::scaleInterface()
{
    // ImGui works in window coordinates and applies the pixel density by itself. The display scale
    // includes this density.
    const float density = SDL_GetWindowPixelDensity(window_);
    const float scale =
        std::clamp(SDL_GetWindowDisplayScale(window_) / (density > 0 ? density : 1.f), 1.0f, 3.0f);
    if (scale == scale_)
        return;
    scale_ = scale;
    ImGui::GetStyle() = baseStyle_;
    ImGui::GetStyle().ScaleAllSizes(scale_);
    ImGui::GetIO().FontGlobalScale = scale_;
    ImGui::GetIO().IniFilename = nullptr;
}
} // namespace vt
