#pragma once

#include "render/vk/resources.h"

namespace vt::boardvk
{
// Filterable color attachment sampled by the board after a graphics pass.
// begin() starts the pass and sets the viewport to the whole image.
class ColorTarget
{
  public:
    ColorTarget(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkFormat format,
                VkAttachmentLoadOp load, VkSamplerAddressMode address);
    void begin(VkCommandBuffer commands) const;
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, image_.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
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
    VkExtent2D extent_;
    Image image_;
    Sampler sampler_;
    RenderPass pass_;
    Framebuffer framebuffer_;
};
} // namespace vt::boardvk
