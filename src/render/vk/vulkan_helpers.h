#pragma once

#include <cstdio>
#include <span>
#include <stdexcept>
#include <string>
#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Keeps the code, so that the caller can tell a lost surface from a failure.
struct VulkanError final : std::runtime_error
{
    VkResult result;
    explicit VulkanError(VkResult value)
        : std::runtime_error("Vulkan error " + std::to_string(value)), result(value)
    {
    }
};

inline void logResult(VkResult result)
{
    if (result < 0)
        std::fprintf(stderr, "[vulkan] Error: VkResult = %d\n", static_cast<int>(result));
    else if (result != VK_SUCCESS)
        std::fprintf(stderr, "[vulkan] Status: VkResult = %d\n", static_cast<int>(result));
}

// Positive codes are not errors and are only logged.
inline void check(VkResult result)
{
    logResult(result);
    if (result < 0)
        throw VulkanError(result);
}

inline bool supports(VkPhysicalDevice physical, VkFormat format, VkFormatFeatureFlags features)
{
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physical, format, &properties);
    return (properties.optimalTilingFeatures & features) == features;
}

// The first candidate for a texture that is drawn with blending and then sampled with a linear filter.
inline VkFormat blendableColorFormat(VkPhysicalDevice physical, std::span<const VkFormat> candidates,
                                     const char* error)
{
    constexpr auto features =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    for (const auto format : candidates)
        if (supports(physical, format, features))
            return format;
    throw std::runtime_error(error);
}

inline VkFormat sampledDepthFormat(VkPhysicalDevice physical)
{
    constexpr auto features =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    // D16 supports both uses on every Vulkan implementation.
    return supports(physical, VK_FORMAT_D32_SFLOAT, features) ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_D16_UNORM;
}
} // namespace vt::boardvk
