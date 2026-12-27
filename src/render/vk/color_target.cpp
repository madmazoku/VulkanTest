#include "render/vk/color_target.h"
#include "render/vk/pipeline.h"
#include "render/vk/vulkan_helpers.h"

namespace vt::boardvk
{
ColorTarget::ColorTarget(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkFormat format,
                         VkAttachmentLoadOp load, VkSamplerAddressMode address,
                         std::optional<VkClearColorValue> clear)
    : extent_(extent),
      clear_(load == VK_ATTACHMENT_LOAD_OP_CLEAR ? clear.value_or(VkClearColorValue{}) : clear),
      image_(physical, device,
             imageInfo(extent, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
             VK_IMAGE_ASPECT_COLOR_BIT),
      sampler_(makeSampler(device, samplerInfo(VK_FILTER_LINEAR, address)))
{
    VkAttachmentDescription color{};
    color.format = format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = load;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = load == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                                             : VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkAttachmentReference attachment{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &attachment;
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
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = 1;
    pass.pAttachments = &color;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = 2;
    pass.pDependencies = dependencies;
    check(vkCreateRenderPass(device, &pass, nullptr, pass_.receive(device)));
    const VkImageView views[] = {image_.view()};
    framebuffer_ = makeFramebuffer(device, pass_, views, extent);
}

ScopedRenderPass ColorTarget::begin(VkCommandBuffer commands) const
{
    VkClearValue clear{};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass_;
    begin.framebuffer = framebuffer_;
    begin.renderArea.extent = extent_;
    if (clear_)
    {
        clear.color = *clear_;
        begin.clearValueCount = 1;
        begin.pClearValues = &clear;
    }
    ScopedRenderPass scope(commands, begin);
    coverTarget(commands, extent_);
    return scope;
}
} // namespace vt::boardvk
