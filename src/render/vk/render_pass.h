#pragma once

#include "render/vk/handles.h"
#include <optional>
#include <span>
#include <utility>

namespace vt::boardvk
{
// One sample per pixel, no stencil. The contents are kept after the pass.
VkAttachmentDescription attachment(VkFormat format, VkAttachmentLoadOp load, VkImageLayout before,
                                   VkImageLayout after);
// One subpass with a color attachment, a depth attachment or both, in this order.
RenderPass makeRenderPass(VkDevice device, const std::optional<VkAttachmentDescription>& color,
                          const std::optional<VkAttachmentDescription>& depth,
                          std::span<const VkSubpassDependency> dependencies);
// Draws a texture that fragment shaders sample before and after the pass.
RenderPass makeColorPass(VkDevice device, VkFormat format, VkAttachmentLoadOp load);

// Begins a render pass over the whole target and ends it when the scope exits.
class ScopedRenderPass
{
  public:
    // One clear value per attachment, or none when the pass clears nothing.
    ScopedRenderPass(VkCommandBuffer commands, VkRenderPass pass, VkFramebuffer framebuffer,
                     VkExtent2D extent, std::span<const VkClearValue> clear = {});
    ~ScopedRenderPass()
    {
        if (commands_)
            vkCmdEndRenderPass(commands_);
    }
    ScopedRenderPass(const ScopedRenderPass&) = delete;
    ScopedRenderPass& operator=(const ScopedRenderPass&) = delete;
    ScopedRenderPass(ScopedRenderPass&& other) noexcept : commands_(std::exchange(other.commands_, {})) {}
    ScopedRenderPass& operator=(ScopedRenderPass&&) = delete;

  private:
    VkCommandBuffer commands_;
};
} // namespace vt::boardvk
