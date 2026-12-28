// Vulkan bootstrap adapted from Dear ImGui example_sdl3_vulkan (MIT; third_party/imgui/LICENSE.txt).
#include "render/vk/graphics_device.h"
#include "render/vk/vulkan_helpers.h"
#include "shared/shader_interface.h"
#include "view/shadow_projection.h"
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace vt::boardvk
{
namespace
{
#if defined(VULKANTEST_VALIDATION) && !defined(__ANDROID__)
constexpr const char* validationLayer = "VK_LAYER_KHRONOS_validation";
#endif

using Extensions = std::vector<VkExtensionProperties>;

bool contains(const Extensions& extensions, std::string_view name)
{
    return std::any_of(extensions.begin(), extensions.end(),
                       [name](const auto& extension) { return name == extension.extensionName; });
}

Extensions instanceExtensions()
{
    uint32_t count = 0;
    check(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr));
    Extensions extensions(count);
    check(vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()));
    return extensions;
}

Extensions deviceExtensions(VkPhysicalDevice physical)
{
    uint32_t count = 0;
    check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr));
    Extensions extensions(count);
    check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()));
    return extensions;
}

#if defined(VULKANTEST_VALIDATION) && !defined(__ANDROID__)
bool validationLayerAvailable()
{
    uint32_t count = 0;
    check(vkEnumerateInstanceLayerProperties(&count, nullptr));
    std::vector<VkLayerProperties> layers(count);
    check(vkEnumerateInstanceLayerProperties(&count, layers.data()));
    return std::any_of(layers.begin(), layers.end(), [](const auto& layer)
                       { return std::string_view(validationLayer) == layer.layerName; });
}
#endif

VKAPI_ATTR VkBool32 VKAPI_CALL reportMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT,
                                             const VkDebugUtilsMessengerCallbackDataEXT* data, void* errors)
{
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        static_cast<std::atomic<unsigned>*>(errors)->fetch_add(1, std::memory_order_relaxed);
    std::fprintf(stderr, "[vulkan] %s\n", data->pMessage);
    return VK_FALSE;
}

std::optional<RendererFormats> rendererFormats(VkPhysicalDevice physical,
                                               const VkPhysicalDeviceLimits& limits)
{
    // Fixed scene buffers, descriptor counts and the largest fixed-size render target.
    constexpr auto materialBytes = sizeof(gpu::MaterialLook) * gpu::materialCapacity;
    constexpr std::uint32_t sampledImages = 7, storageBuffers = 3, uniformBuffers = 2;
    if (limits.maxPushConstantsSize < sizeof(gpu::HeatData) ||
        limits.maxUniformBufferRange < std::max(materialBytes, sizeof(gpu::SceneData)) ||
        limits.maxImageDimension2D < shadowSize || limits.maxFramebufferWidth < shadowSize ||
        limits.maxFramebufferHeight < shadowSize ||
        limits.maxImageArrayLayers < static_cast<std::uint32_t>(gpu::gardenLayerCount) ||
        limits.maxPerStageDescriptorSampledImages < sampledImages ||
        limits.maxPerStageDescriptorSamplers < sampledImages ||
        limits.maxPerStageDescriptorStorageBuffers < storageBuffers ||
        limits.maxPerStageDescriptorUniformBuffers < uniformBuffers ||
        limits.maxDescriptorSetSampledImages < sampledImages ||
        limits.maxDescriptorSetSamplers < sampledImages ||
        limits.maxDescriptorSetStorageBuffers < storageBuffers ||
        limits.maxDescriptorSetUniformBuffers < uniformBuffers ||
        limits.maxPerStageResources < sampledImages + storageBuffers + uniformBuffers)
        return {};

    constexpr auto color =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    constexpr auto depth =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    // Prefer HDR for the scene and a compact floating-point image for bloom.
    constexpr VkFormat scene[] = {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_SRGB,
                                  VK_FORMAT_B8G8R8A8_SRGB};
    constexpr VkFormat shadow[] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM};
    constexpr VkFormat bloom[] = {VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R16G16B16A16_SFLOAT};
    constexpr VkFormat mask[] = {VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
    const RendererFormats result{
        firstSupportedFormat(physical, scene, color), firstSupportedFormat(physical, shadow, depth),
        firstSupportedFormat(physical, bloom, color), firstSupportedFormat(physical, mask, color)};
    if (result.scene == VK_FORMAT_UNDEFINED || result.depth == VK_FORMAT_UNDEFINED ||
        result.bloom == VK_FORMAT_UNDEFINED || result.visibility == VK_FORMAT_UNDEFINED ||
        !supports(physical, VK_FORMAT_R8G8B8A8_UNORM, color))
        return {};
    return result;
}

bool usableSurface(VkPhysicalDevice physical, VkSurfaceKHR surface)
{
    std::uint32_t formats = 0;
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &formats, nullptr));
    VkSurfaceCapabilitiesKHR caps{};
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps));
    return formats > 0 && (caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) &&
           (caps.maxImageCount == 0 || caps.maxImageCount >= 2);
}

int deviceRank(VkPhysicalDeviceType type)
{
    switch (type)
    {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        return 4;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        return 3;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
        return 2;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
        return 0;
    default:
        return 1;
    }
}

bool canPresent(VkPhysicalDevice physical, uint32_t queueFamily, VkSurfaceKHR surface)
{
    VkBool32 present = VK_FALSE;
    check(vkGetPhysicalDeviceSurfaceSupportKHR(physical, queueFamily, surface, &present));
    return present == VK_TRUE;
}

// The first queue family that both draws and presents.
std::optional<uint32_t> findQueueFamily(VkPhysicalDevice physical, VkSurfaceKHR surface)
{
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    for (uint32_t family = 0; family < count; ++family)
        if ((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) && canPresent(physical, family, surface))
            return family;
    return std::nullopt;
}
} // namespace

DebugMessenger::DebugMessenger(VkInstance instance, std::atomic<unsigned>& errors) : instance_(instance)
{
    const auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
    if (!create)
        throw std::runtime_error("Vulkan debug utils entry point unavailable");
    VkDebugUtilsMessengerCreateInfoEXT info{};
    info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    info.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
    info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    info.pfnUserCallback = reportMessage;
    info.pUserData = &errors;
    check(create(instance_, &info, nullptr, &messenger_));
}

DebugMessenger::~DebugMessenger()
{
    const auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
    if (destroy)
        destroy(instance_, messenger_, nullptr);
}

Instance::Instance(std::span<const char* const> surfaceExtensions, std::atomic<unsigned>& validationErrors)
{
    VkApplicationInfo application{};
    application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application.pApplicationName = "VulkanTest";
    application.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &application;

    const auto available = instanceExtensions();
    std::vector<const char*> enabled(surfaceExtensions.begin(), surfaceExtensions.end());
    if (contains(available, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME))
        enabled.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
#ifdef VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME
    if (contains(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
    {
        enabled.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
#endif

    bool validate = false;
#if defined(VULKANTEST_VALIDATION) && !defined(__ANDROID__)
    validate = validationLayerAvailable() && contains(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (validate)
    {
        info.enabledLayerCount = 1;
        info.ppEnabledLayerNames = &validationLayer;
        enabled.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    else
        SDL_Log("Vulkan validation unavailable: running without validation layer");
#endif

    info.enabledExtensionCount = static_cast<uint32_t>(enabled.size());
    info.ppEnabledExtensionNames = enabled.data();
    VkInstance instance = VK_NULL_HANDLE;
    check(vkCreateInstance(&info, nullptr, &instance));
    instance_.reset(instance);
    if (validate)
        messenger_.emplace(instance, validationErrors);
}

GraphicsDevice::GraphicsDevice(VkInstance instance, VkSurfaceKHR surface)
{
    uint32_t count = 0;
    check(vkEnumeratePhysicalDevices(instance, &count, nullptr));
    std::vector<VkPhysicalDevice> candidates(count);
    check(vkEnumeratePhysicalDevices(instance, &count, candidates.data()));
    int bestRank = -1;
    for (const auto candidate : candidates)
    {
        if (!contains(deviceExtensions(candidate), VK_KHR_SWAPCHAIN_EXTENSION_NAME))
            continue;
        const auto family = findQueueFamily(candidate, surface);
        if (!family)
            continue;
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(candidate, &properties);
        const int rank = deviceRank(properties.deviceType);
        const auto formats = rendererFormats(candidate, properties.limits);
        if (!formats || !usableSurface(candidate, surface))
        {
            SDL_Log("Skipping incompatible Vulkan GPU: %s", properties.deviceName);
            continue;
        }
        if (rank > bestRank)
        {
            physical_ = candidate;
            formats_ = *formats;
            queueFamily_ = *family;
            bestRank = rank;
        }
    }
    if (!physical_)
        throw std::runtime_error(
            "No compatible Vulkan GPU with the required scene formats, limits and presentation support");

    std::vector<const char*> enabled{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
#ifdef VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME
    if (contains(deviceExtensions(physical_), VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME))
        enabled.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
#endif
    constexpr float priority = 1.f;
    VkDeviceQueueCreateInfo queue{};
    queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = queueFamily_;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    info.enabledExtensionCount = static_cast<uint32_t>(enabled.size());
    info.ppEnabledExtensionNames = enabled.data();
    VkDevice device = VK_NULL_HANDLE;
    check(vkCreateDevice(physical_, &info, nullptr, &device));
    device_.reset(device);
    vkGetDeviceQueue(device, queueFamily_, 0, &queue_);
}

bool GraphicsDevice::presentsTo(VkSurfaceKHR surface) const
{
    return canPresent(physical_, queueFamily_, surface) && usableSurface(physical_, surface);
}

std::string GraphicsDevice::name() const
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_, &properties);
    return properties.deviceName;
}
} // namespace vt::boardvk
