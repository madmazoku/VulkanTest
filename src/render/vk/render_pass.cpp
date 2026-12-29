#include "render/vk/render_pass.h"
#include "render/vk/vulkan_helpers.h"
#include <cstdint>

namespace vt::boardvk
{
VkAttachmentDescription attachment(VkFormat format, VkAttachmentLoadOp load, VkImageLayout before,
                                   VkImageLayout after)
{
    VkAttachmentDescription result{};
    result.format = format;
    result.samples = VK_SAMPLE_COUNT_1_BIT;
    result.loadOp = load;
    result.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    result.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    result.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    result.initialLayout = before;
    result.finalLayout = after;
    return result;
}

RenderPass makeRenderPass(VkDevice device, const std::optional<VkAttachmentDescription>& color,
                          const std::optional<VkAttachmentDescription>& depth,
                          std::span<const VkSubpassDependency> dependencies)
{
    VkAttachmentDescription attachments[2]{};
    VkAttachmentReference colorReference{}, depthReference{};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    std::uint32_t count = 0;
    if (color)
    {
        colorReference = {count, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorReference;
        attachments[count++] = *color;
    }
    if (depth)
    {
        depthReference = {count, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        subpass.pDepthStencilAttachment = &depthReference;
        attachments[count++] = *depth;
    }
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = count;
    info.pAttachments = attachments;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = static_cast<std::uint32_t>(dependencies.size());
    info.pDependencies = dependencies.data();
    RenderPass pass;
    check(vkCreateRenderPass(device, &info, nullptr, pass.receive(device)));
    return pass;
}

RenderPass makeColorPass(VkDevice device, VkFormat format, VkAttachmentLoadOp load)
{
    const auto before = load == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                                           : VK_IMAGE_LAYOUT_UNDEFINED;
    // A single queue reuses the texture across frames, including camera-only frames.
    const VkSubpassDependency dependencies[] = {
        {VK_SUBPASS_EXTERNAL, 0,
         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
         VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
         VK_ACCESS_SHADER_READ_BIT, 0}};
    return makeRenderPass(device, attachment(format, load, before, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
                          {}, dependencies);
}

ScopedRenderPass::ScopedRenderPass(VkCommandBuffer commands, VkRenderPass pass, VkFramebuffer framebuffer,
                                   VkExtent2D extent, std::span<const VkClearValue> clear)
    : commands_(commands)
{
    const VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
    const VkRect2D area{{0, 0}, extent};
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = pass;
    info.framebuffer = framebuffer;
    info.renderArea = area;
    info.clearValueCount = static_cast<std::uint32_t>(clear.size());
    info.pClearValues = clear.data();
    vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &area);
}
} // namespace vt::boardvk
