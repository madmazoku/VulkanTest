// Vulkan bootstrap adapted from Dear ImGui example_sdl3_vulkan (MIT; third_party/imgui/LICENSE.txt).
#include "render/vk/graphics_device.h"
#include "render/vk/vulkan_helpers.h"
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
constexpr bool validationRequested = true;
#else
constexpr bool validationRequested = false;
#endif
constexpr const char* validationLayer = "VK_LAYER_KHRONOS_validation";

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

bool validationLayerAvailable()
{
    uint32_t count = 0;
    check(vkEnumerateInstanceLayerProperties(&count, nullptr));
    std::vector<VkLayerProperties> layers(count);
    check(vkEnumerateInstanceLayerProperties(&count, layers.data()));
    return std::any_of(layers.begin(), layers.end(), [](const auto& layer)
                       { return std::string_view(validationLayer) == layer.layerName; });
}

VKAPI_ATTR VkBool32 VKAPI_CALL reportMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT,
                                             const VkDebugUtilsMessengerCallbackDataEXT* data, void* errors)
{
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        static_cast<std::atomic<unsigned>*>(errors)->fetch_add(1, std::memory_order_relaxed);
    std::fprintf(stderr, "[vulkan] %s\n", data->pMessage);
    return VK_FALSE;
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
    if constexpr (validationRequested)
    {
        validate = validationLayerAvailable() && contains(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        if (validate)
        {
            info.enabledLayerCount = 1;
            info.ppEnabledLayerNames = &validationLayer;
            enabled.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        else
            SDL_Log("Vulkan validation unavailable: running without validation layer");
    }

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
        if (rank > bestRank)
        {
            physical_ = candidate;
            queueFamily_ = *family;
            bestRank = rank;
        }
    }
    if (!physical_)
        throw std::runtime_error("No Vulkan GPU with a graphics/presentation queue and swapchain support");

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
    return canPresent(physical_, queueFamily_, surface);
}

std::string GraphicsDevice::name() const
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_, &properties);
    return properties.deviceName;
}
} // namespace vt::boardvk
