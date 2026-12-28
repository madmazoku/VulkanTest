#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Prints validation messages and counts the errors.
class DebugMessenger
{
  public:
    DebugMessenger(VkInstance instance, std::atomic<unsigned>& errors);
    ~DebugMessenger();
    DebugMessenger(const DebugMessenger&) = delete;
    DebugMessenger& operator=(const DebugMessenger&) = delete;

  private:
    VkInstance instance_;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
};

// The Vulkan instance, with the validation layer in builds that request it.
class Instance
{
  public:
    // The error counter must outlive the instance: objects leaked by the device are reported last.
    Instance(std::span<const char* const> surfaceExtensions, std::atomic<unsigned>& validationErrors);

    VkInstance get() const
    {
        return instance_.get();
    }
    bool validated() const
    {
        return messenger_.has_value();
    }

  private:
    struct Destroy
    {
        void operator()(VkInstance instance) const noexcept
        {
            vkDestroyInstance(instance, nullptr);
        }
    };
    std::unique_ptr<std::remove_pointer_t<VkInstance>, Destroy> instance_;
    std::optional<DebugMessenger> messenger_;
};

// Takes ownership of a window surface. The instance must outlive it.
class Surface
{
  public:
    Surface(VkInstance instance, VkSurfaceKHR surface) : instance_(instance), surface_(surface) {}
    ~Surface()
    {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;

    VkSurfaceKHR get() const
    {
        return surface_;
    }

  private:
    VkInstance instance_;
    VkSurfaceKHR surface_;
};

// The image formats are negotiated together with the device and reused by its passes.
struct RendererFormats
{
    VkFormat scene = VK_FORMAT_UNDEFINED;
    VkFormat depth = VK_FORMAT_UNDEFINED;
    VkFormat bloom = VK_FORMAT_UNDEFINED;
    VkFormat visibility = VK_FORMAT_UNDEFINED;
};

// The preferred compatible GPU, with one queue for graphics and presentation.
class GraphicsDevice
{
  public:
    GraphicsDevice(VkInstance instance, VkSurfaceKHR surface);

    VkPhysicalDevice physical() const
    {
        return physical_;
    }
    VkDevice device() const
    {
        return device_.get();
    }
    std::uint32_t queueFamily() const
    {
        return queueFamily_;
    }
    VkQueue queue() const
    {
        return queue_;
    }
    const RendererFormats& formats() const
    {
        return formats_;
    }
    bool presentsTo(VkSurfaceKHR surface) const;
    std::string name() const;

  private:
    struct Destroy
    {
        void operator()(VkDevice device) const noexcept
        {
            vkDestroyDevice(device, nullptr);
        }
    };
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    RendererFormats formats_;
    std::uint32_t queueFamily_ = 0;
    std::unique_ptr<std::remove_pointer_t<VkDevice>, Destroy> device_;
    VkQueue queue_ = VK_NULL_HANDLE;
};
} // namespace vt::boardvk
