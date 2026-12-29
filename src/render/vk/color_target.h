#pragma once

#include "render/vk/render_pass.h"
#include "render/vk/resources.h"
#include <utility>

namespace vt::boardvk
{
// Filterable color attachment sampled by the board after a graphics pass.
class ColorTarget
{
  public:
    // LOAD_OP_CLEAR clears to zero.
    ColorTarget(const GraphicsDevice& gpu, VkExtent2D extent, VkFormat format, VkAttachmentLoadOp load,
                VkSamplerAddressMode address);
    ColorTarget(ColorTarget&&) noexcept = default;
    ColorTarget& operator=(ColorTarget&& other) noexcept
    {
        if (this != &other)
        {
            ColorTarget moved(std::move(other));
            std::swap(extent_, moved.extent_);
            std::swap(image_, moved.image_);
            std::swap(sampler_, moved.sampler_);
            std::swap(pass_, moved.pass_);
            std::swap(framebuffer_, moved.framebuffer_);
        }
        return *this;
    }
    [[nodiscard]] ScopedRenderPass begin(VkCommandBuffer commands) const;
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
