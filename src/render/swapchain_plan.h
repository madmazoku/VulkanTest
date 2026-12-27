#pragma once
#include <algorithm>
#include <limits>
#include <span>
#include <stdexcept>
#include <vulkan/vulkan.h>

namespace vt
{
// An sRGB attachment encodes linear shader output automatically. A UNORM
// attachment with the same presentation color space needs encoded RGB.
constexpr bool encodesSrgb(VkFormat format)
{
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB ||
           format == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
}

inline VkSurfaceFormatKHR selectSurfaceFormat(std::span<const VkSurfaceFormatKHR> formats)
{
    if (formats.empty())
        throw std::runtime_error("Surface has no Vulkan formats");
    if (formats.size() == 1 && formats.front().format == VK_FORMAT_UNDEFINED)
        return {VK_FORMAT_B8G8R8A8_UNORM, formats.front().colorSpace};

    // Prefer the native ImGui vertex palette path. Some surfaces only expose sRGB views.
    for (auto format : formats)
        if (format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
            (format.format == VK_FORMAT_B8G8R8A8_UNORM || format.format == VK_FORMAT_R8G8B8A8_UNORM))
            return format;
    for (auto format : formats)
        if (format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR && encodesSrgb(format.format))
            return format;
    return formats.front();
}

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
    VkSurfaceTransformFlagBitsKHR transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    bool repeatsOutput = false; // Replaced a suboptimal swapchain with the same output.
    bool drawable() const
    {
        return extent.width != 0 && extent.height != 0;
    }
    // Such a swapchain reports VK_SUBOPTIMAL_KHR for as long as the screen stays rotated.
    bool rotatedBySystem() const
    {
        return transform != capabilities.currentTransform;
    }
    bool sameOutput(const SwapchainPlan& other) const
    {
        return extent.width == other.extent.width && extent.height == other.extent.height &&
               transform == other.transform;
    }
    // The surface called the installed swapchain suboptimal. An equal new one is worth a single attempt:
    // a driver that still finds it suboptimal would ask for another one after every frame.
    bool improves(const SwapchainPlan& installed) const
    {
        return !sameOutput(installed) || (!rotatedBySystem() && !installed.repeatsOutput);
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
    // The scene is drawn upright in window coordinates. Let the system rotate it to the panel.
    plan.transform = caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                         ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                         : caps.currentTransform;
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
