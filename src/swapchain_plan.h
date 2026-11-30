#pragma once
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <vulkan/vulkan.h>

namespace vt
{
enum class SwapchainResult
{
    Ready,
    Retry,
    SurfaceLost,
    Failure
};
constexpr SwapchainResult swapchainResult(VkResult result)
{
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR)
        return SwapchainResult::Ready;
    if (result == VK_ERROR_SURFACE_LOST_KHR)
        return SwapchainResult::SurfaceLost;
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_NOT_READY || result == VK_TIMEOUT)
        return SwapchainResult::Retry;
    return SwapchainResult::Failure;
}

// Keep the SDL request separate from the extent selected by the surface.
struct SwapchainPlan
{
    VkSurfaceCapabilitiesKHR capabilities{};
    VkExtent2D extent{};
    int requestedWidth = 0, requestedHeight = 0;
    uint32_t requestedMinimum = 2, minimumImages = 2;
    bool drawable() const
    {
        return extent.width != 0 && extent.height != 0;
    }
    bool matchesRequest(int width, int height, uint32_t minimum) const
    {
        return requestedWidth == width && requestedHeight == height && requestedMinimum == minimum;
    }
};

inline SwapchainPlan planSwapchain(const VkSurfaceCapabilitiesKHR& caps, int width, int height,
                                   uint32_t minimum = 2)
{
    SwapchainPlan plan;
    plan.capabilities = caps;
    plan.requestedWidth = width;
    plan.requestedHeight = height;
    plan.requestedMinimum = minimum;
    if (minimum < 2)
        throw std::invalid_argument("ImGui requires at least two swapchain images");
    if (width <= 0 || height <= 0 || caps.maxImageExtent.width == 0 || caps.maxImageExtent.height == 0)
        return plan;
    plan.extent = caps.currentExtent;
    if (plan.extent.width == std::numeric_limits<uint32_t>::max())
    {
        plan.extent.width =
            std::clamp(static_cast<uint32_t>(width), caps.minImageExtent.width, caps.maxImageExtent.width);
        plan.extent.height =
            std::clamp(static_cast<uint32_t>(height), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (!plan.drawable())
        return plan;
    plan.minimumImages = std::max(minimum, caps.minImageCount);
    if (caps.maxImageCount)
        plan.minimumImages = std::min(plan.minimumImages, caps.maxImageCount);
    if (plan.minimumImages < 2)
        throw std::runtime_error("Surface cannot provide two swapchain images");
    return plan;
}
} // namespace vt
