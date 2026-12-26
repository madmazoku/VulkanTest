#pragma once

#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Filterable color attachment sampled by the board after a graphics pass.
class ColorTarget
{
  public:
    ColorTarget() = default;
    ColorTarget(const ColorTarget&) = delete;
    ColorTarget& operator=(const ColorTarget&) = delete;

    void init(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkFormat format,
              VkAttachmentLoadOp load, VkSamplerAddressMode address);
    void destroy(VkDevice device) noexcept;
    void begin(VkCommandBuffer commands) const;
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }
    VkImage image() const
    {
        return image_;
    }
    VkRenderPass pass() const
    {
        return pass_;
    }

  private:
    VkExtent2D extent_{};
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
};
} // namespace vt::boardvk
