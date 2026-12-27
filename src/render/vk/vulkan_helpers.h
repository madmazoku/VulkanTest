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
    if (result != VK_SUCCESS)
        std::fprintf(stderr, "[vulkan] Error: VkResult = %d\n", static_cast<int>(result));
}

// Positive codes are not errors and are only logged.
inline void check(VkResult result)
{
    logResult(result);
    if (result < 0)
        throw VulkanError(result);
}

// The first candidate that supports all the features with optimal tiling.
inline VkFormat pickFormat(VkPhysicalDevice physical, std::span<const VkFormat> candidates,
                           VkFormatFeatureFlags required, const char* error)
{
    for (auto format : candidates)
    {
        VkFormatProperties caps{};
        vkGetPhysicalDeviceFormatProperties(physical, format, &caps);
        if ((caps.optimalTilingFeatures & required) == required)
            return format;
    }
    throw std::runtime_error(error);
}

inline VkFormat sampledDepthFormat(VkPhysicalDevice physicalDevice)
{
    constexpr auto features =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, VK_FORMAT_D32_SFLOAT, &properties);
    // D16 supports both uses on every Vulkan implementation.
    return (properties.optimalTilingFeatures & features) == features ? VK_FORMAT_D32_SFLOAT
                                                                     : VK_FORMAT_D16_UNORM;
}
} // namespace vt::boardvk
