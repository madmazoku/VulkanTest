#pragma once

#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Turf, plant atlases and gravel shared by every layout and both cameras.
class TurfTexture
{
  public:
    TurfTexture() = default;
    TurfTexture(const TurfTexture&) = delete;
    TurfTexture& operator=(const TurfTexture&) = delete;

    void init(VkPhysicalDevice physical, VkDevice device);
    void prepare(VkCommandBuffer commands);
    void releaseCompletedUpload() noexcept;
    void destroy() noexcept;
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }

  private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkBuffer staging_ = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory_ = VK_NULL_HANDLE;
    VkCommandBuffer uploadFrame_ = VK_NULL_HANDLE;
};
} // namespace vt::boardvk
