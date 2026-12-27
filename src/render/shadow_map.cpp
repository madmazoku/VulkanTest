#include "render/shadow_map.h"
#include "board_shaders.h"
#include "render/vk/pipeline.h"
#include "render/vk/vulkan_helpers.h"
#include "view/camera.h"
#include <cstddef>

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{shadowSize, shadowSize};
} // namespace

ShadowMap::ShadowMap(VkPhysicalDevice physical, VkDevice device)
{
    const VkFormat format = sampledDepthFormat(physical);
    image_ = Image(
        physical, device,
        imageInfo(extent, format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
        VK_IMAGE_ASPECT_DEPTH_BIT);

    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physical, format, &properties);
    linear_ = (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
    auto sampler =
        samplerInfo(linear_ ? VK_FILTER_LINEAR : VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sampler_ = makeSampler(device, sampler);

    createPass(device, format);
    const VkImageView views[] = {image_.view()};
    framebuffer_ = makeFramebuffer(device, pass_, views, extent);
    createPipeline(device);
}

void ShadowMap::createPass(VkDevice device, VkFormat format)
{
    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = format;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const VkAttachmentReference depthReference{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthReference;
    constexpr auto depthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkSubpassDependency dependencies[2]{};
    // Wait for the previous frame's sampling before overwriting the map.
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[0].dstStageMask = depthStages;
    dependencies[0].dstAccessMask =
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    // Make the map visible to the fragment shaders of the main pass.
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = 1;
    pass.pAttachments = &depthAttachment;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = 2;
    pass.pDependencies = dependencies;
    check(vkCreateRenderPass(device, &pass, nullptr, pass_.receive(device)));
}

// Position is the only attribute the casters need.
void ShadowMap::createPipeline(VkDevice device)
{
    const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
    layout_ = makePipelineLayout(device, VK_NULL_HANDLE, {&range, 1});
    const VkVertexInputBindingDescription vertices[] = {
        {0, sizeof(BoardVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
    const VkVertexInputAttributeDescription position[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, position)}};
    // The slope bias bounds the bilinear taps around each corrected sample.
    pipeline_ = makePipeline(device, pass_, layout_,
                             {.vertexShader = shaders::shadowVertex,
                              .vertexBuffers = vertices,
                              .vertexAttributes = position,
                              .depth = DepthTest{},
                              .depthBias = DepthBias{.constant = 0.6f, .slope = 1.45f}});
}

void ShadowMap::begin(VkCommandBuffer commands) const
{
    VkClearValue clear{};
    clear.depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass_;
    begin.framebuffer = framebuffer_;
    begin.renderArea.extent = extent;
    begin.clearValueCount = 1;
    begin.pClearValues = &clear;
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
    coverTarget(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
}

void ShadowMap::cast(VkCommandBuffer commands, BoardDrawRange range, const glm::mat4& modelToLight) const
{
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(modelToLight), &modelToLight);
    vkCmdDraw(commands, range.count, 1, range.first, 0);
}
} // namespace vt
