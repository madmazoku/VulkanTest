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

// The first format supporting all the requested optimal-tiling operations.
inline VkFormat firstSupportedFormat(VkPhysicalDevice physical, std::span<const VkFormat> candidates,
                                     VkFormatFeatureFlags features)
{
    for (const auto format : candidates)
        if (supports(physical, format, features))
            return format;
    return VK_FORMAT_UNDEFINED;
}
} // namespace vt::boardvk
