#include "render/bloom.h"
#include "board_shaders.h"
#include "render/vk/vulkan_helpers.h"
#include "shared/shader_interface.h"
#include <algorithm>
#include <iterator>

namespace vt
{
namespace
{
using namespace boardvk;
using gpu::BloomData;

// Bloom needs no alpha; B10G11R11 halves memory bandwidth on mobile GPUs when supported.
VkFormat bloomColorFormat(VkPhysicalDevice physical)
{
    constexpr auto required =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    constexpr VkFormat candidates[] = {VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R16G16B16A16_SFLOAT};
    return pickFormat(physical, candidates, required, "No filterable HDR Vulkan bloom format");
}

} // namespace

Bloom::Bloom(VkPhysicalDevice physical, VkDevice device, VkExtent2D sceneExtent, VkImageView scene)
    : sceneExtent_(sceneExtent),
      sampler_(makeSampler(device, samplerInfo(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE)))
{
    const auto format = bloomColorFormat(physical);
    createPasses(device, format);
    createDescriptorPool(device);
    sceneSet_ = makeReadSet(device, scene);
    createLevels(physical, device, format);
    createPipelines(device);
}

void Bloom::createPasses(VkDevice device, VkFormat format)
{
    // Downsample overwrites each mip; upsample loads it and adds the blurred coarser mip.
    const auto makePass = [&](VkAttachmentLoadOp load, VkImageLayout initial)
    {
        VkAttachmentDescription color{};
        color.format = format;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = load;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = initial;
        color.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &ref;
        const VkSubpassDependency dependencies[] = {
            {VK_SUBPASS_EXTERNAL, 0,
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
             VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
             VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0},
            {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
             VK_ACCESS_SHADER_READ_BIT, 0}};
        VkRenderPassCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        info.attachmentCount = 1;
        info.pAttachments = &color;
        info.subpassCount = 1;
        info.pSubpasses = &subpass;
        info.dependencyCount = std::size(dependencies);
        info.pDependencies = dependencies;
        RenderPass result;
        check(vkCreateRenderPass(device, &info, nullptr, result.receive(device)));
        return result;
    };
    downPass_ = makePass(VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    upPass_ = makePass(VK_ATTACHMENT_LOAD_OP_LOAD, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void Bloom::createDescriptorPool(VkDevice device)
{
    constexpr auto type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkDescriptorSetLayoutBinding binding{0, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo setLayout{};
    setLayout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayout.bindingCount = 1;
    setLayout.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, setLayout_.receive(device)));

    constexpr uint32_t setCount = 1 + static_cast<uint32_t>(levelCount);
    const VkDescriptorPoolSize poolSize{type, setCount};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = setCount;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &poolSize;
    check(vkCreateDescriptorPool(device, &pool, nullptr, pool_.receive(device)));
}

VkDescriptorSet Bloom::makeReadSet(VkDevice device, VkImageView view) const
{
    VkDescriptorSetAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool = pool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &setLayout_.get();
    VkDescriptorSet result = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device, &alloc, &result));
    const VkDescriptorImageInfo image{sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = result;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    return result;
}

void Bloom::createLevels(VkPhysicalDevice physical, VkDevice device, VkFormat format)
{
    // Start at quarter resolution (1/4, 1/8, 1/16): 4x fewer pixels and 2 fewer TBDR passes on mobile.
    VkExtent2D mipExtent = {std::max(1u, sceneExtent_.width / 2), std::max(1u, sceneExtent_.height / 2)};
    for (auto& level : levels_)
    {
        mipExtent = {std::max(1u, mipExtent.width / 2), std::max(1u, mipExtent.height / 2)};
        level.extent = mipExtent;
        level.image = Image(
            physical, device,
            imageInfo(mipExtent, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
            VK_IMAGE_ASPECT_COLOR_BIT);
        const VkImageView views[] = {level.image.view()};
        level.downFramebuffer = makeFramebuffer(device, downPass_, views, mipExtent);
        level.upFramebuffer = makeFramebuffer(device, upPass_, views, mipExtent);
        level.readSet = makeReadSet(device, level.image.view());
    }
}

void Bloom::createPipelines(VkDevice device)
{
    const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(BloomData)};
    layout_ = makePipelineLayout(device, setLayout_, {&range, 1});

    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState replace{};
    replace.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                             VK_COLOR_COMPONENT_A_BIT;
    downPipeline_ =
        createTrianglePipeline(device, downPass_, layout_, sceneExtent_, input, replace,
                               shaders::fullscreenVertex, shaders::bloomDownFragment, true, nullptr, true);

    VkPipelineColorBlendAttachmentState additive = replace;
    additive.blendEnable = VK_TRUE;
    additive.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    additive.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    additive.colorBlendOp = VK_BLEND_OP_ADD;
    additive.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    additive.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    additive.alphaBlendOp = VK_BLEND_OP_ADD;
    upPipeline_ =
        createTrianglePipeline(device, upPass_, layout_, sceneExtent_, input, additive,
                               shaders::fullscreenVertex, shaders::bloomUpFragment, true, nullptr, true);
}

void Bloom::record(VkCommandBuffer commands) const
{
    const auto drawMip = [&](VkRenderPass pass, VkFramebuffer fb, VkExtent2D dst, VkExtent2D src,
                             VkPipeline pipeline, VkDescriptorSet srcSet, float a, float b)
    {
        VkRenderPassBeginInfo info{};
        info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        info.renderPass = pass;
        info.framebuffer = fb;
        info.renderArea.extent = dst;
        vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport viewport{0, 0, float(dst.width), float(dst.height), 0, 1};
        const VkRect2D scissor{{0, 0}, dst};
        vkCmdSetViewport(commands, 0, 1, &viewport);
        vkCmdSetScissor(commands, 0, 1, &scissor);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &srcSet, 0,
                                nullptr);
        const BloomData push{{1.f / float(src.width), 1.f / float(src.height)},
                             {1.f / float(dst.width), 1.f / float(dst.height)},
                             {a, b}};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(commands, 3, 1, 0, 0);
        vkCmdEndRenderPass(commands);
    };

    // Downsample from HDR scene into the pyramid (soft threshold only on mip 0).
    VkExtent2D srcExtent = sceneExtent_;
    VkDescriptorSet srcSet = sceneSet_;
    for (std::size_t i = 0; i < levelCount; ++i)
    {
        const float threshold = i == 0 ? 0.90f : 0.f;
        const float knee = i == 0 ? 0.30f : 0.f;
        drawMip(downPass_, levels_[i].downFramebuffer, levels_[i].extent, srcExtent, downPipeline_, srcSet,
                threshold, knee);
        srcExtent = levels_[i].extent;
        srcSet = levels_[i].readSet;
    }
    // Upsample additively back to mip 0 for a smooth, wide optical falloff.
    for (std::size_t i = levelCount - 1; i > 0; --i)
    {
        const auto& src = levels_[i];
        const auto& dst = levels_[i - 1];
        drawMip(upPass_, dst.upFramebuffer, dst.extent, src.extent, upPipeline_, src.readSet, 1.0f, 1.0f);
    }
}
} // namespace vt
