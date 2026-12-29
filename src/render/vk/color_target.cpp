#include "render/vk/color_target.h"
#include "render/vk/graphics_device.h"

namespace vt::boardvk
{
ColorTarget::ColorTarget(const GraphicsDevice& gpu, VkExtent2D extent, VkFormat format,
                         VkAttachmentLoadOp load, VkSamplerAddressMode address)
    : extent_(extent),
      image_(gpu, imageInfo(extent, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
             VK_IMAGE_ASPECT_COLOR_BIT),
      sampler_(makeSampler(gpu.device(), samplerInfo(VK_FILTER_LINEAR, address))),
      pass_(makeColorPass(gpu.device(), format, load))
{
    const VkImageView views[] = {image_.view()};
    framebuffer_ = makeFramebuffer(gpu.device(), pass_, views, extent);
}

ScopedRenderPass ColorTarget::begin(VkCommandBuffer commands) const
{
    const VkClearValue zero[1]{}; // Ignored by the other load operations.
    return {commands, pass_, framebuffer_, extent_, zero};
}
} // namespace vt::boardvk
