#pragma once

#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Copies one presented image to a file. Used by the renderer checks to compare builds.
class FrameCapture
{
  public:
    FrameCapture() = default;
    FrameCapture(const FrameCapture&) = delete;
    FrameCapture& operator=(const FrameCapture&) = delete;

    // Appends the copy after the output pass. The image returns to its presentation layout.
    void record(VkPhysicalDevice physical, VkDevice device, VkCommandBuffer commands, VkImage image,
                VkExtent2D extent, VkFormat format);
    // Call once the recorded commands have completed. Alpha is dropped.
    void save(VkDevice device, const char* path) const;
    void destroy(VkDevice device) noexcept;

  private:
    VkBuffer pixels_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkDeviceSize capacity_ = 0;
    VkExtent2D extent_{};
    VkFormat format_ = VK_FORMAT_UNDEFINED;
};
} // namespace vt::boardvk
