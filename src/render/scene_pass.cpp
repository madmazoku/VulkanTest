#include "render/scene_pass.h"
#include "board_shaders.h"
#include "render/swapchain_plan.h"
#include "render/vk/vulkan_helpers.h"
#include "shared/shader_interface.h"
#include "view/lava_flash.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace vt
{
namespace
{
using namespace boardvk;
using gpu::HeatData;

// Prefer linear HDR floating-point so emissive runes, gems and lava survive into bloom.
// Alpha carries direct visibility and is never gamma corrected.
VkFormat sceneColorFormat(VkPhysicalDevice physical)
{
    constexpr auto required =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    constexpr VkFormat candidates[] = {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_SRGB,
                                       VK_FORMAT_B8G8R8A8_SRGB};
    return pickFormat(physical, candidates, required, "No blendable HDR or sRGB Vulkan scene format");
}

VkRect2D scissorFor(glm::vec4 bounds, VkExtent2D extent)
{
    const glm::vec2 size(extent.width, extent.height);
    const glm::ivec2 lo(glm::floor((glm::vec2(bounds) + 1.f) * .5f * size));
    const glm::ivec2 hi(glm::ceil((glm::vec2(bounds.z, bounds.w) + 1.f) * .5f * size));
    return {{lo.x, lo.y}, {uint32_t(hi.x - lo.x), uint32_t(hi.y - lo.y)}};
}

} // namespace

ScenePass::ScenePass(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkRenderPass output,
                     VkFormat outputFormat, VkDescriptorImageInfo sight)
    : extent_(extent), color_(physical, device,
                              imageInfo(extent, sceneColorFormat(physical),
                                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
                              VK_IMAGE_ASPECT_COLOR_BIT),
      depth_(physical, device,
             imageInfo(extent, sampledDepthFormat(physical),
                       VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
             VK_IMAGE_ASPECT_DEPTH_BIT),
      bloom_(physical, device, extent, color_.view())
{
    createPass(physical, device);
    createPipeline(device, output, outputFormat, sight);
}

void ScenePass::createPass(VkPhysicalDevice physical, VkDevice device)
{
    VkAttachmentDescription attachments[2]{};
    for (auto& attachment : attachments)
    {
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    }
    attachments[0].format = sceneColorFormat(physical);
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    attachments[1].format = sampledDepthFormat(physical);
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    const VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;
    // One graphics queue reuses both images. Finish previous sampling and depth writes
    // before clearing, then make both images readable by the bloom and distortion passes.
    constexpr VkPipelineStageFlags writes = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags attachmentWrites =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    const VkSubpassDependency dependencies[] = {
        {VK_SUBPASS_EXTERNAL, 0, writes | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, writes,
         attachmentWrites | VK_ACCESS_SHADER_READ_BIT,
         attachmentWrites | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
         0},
        {0, VK_SUBPASS_EXTERNAL, writes, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, attachmentWrites,
         VK_ACCESS_SHADER_READ_BIT, 0}};
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = std::size(attachments);
    pass.pAttachments = attachments;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = std::size(dependencies);
    pass.pDependencies = dependencies;
    check(vkCreateRenderPass(device, &pass, nullptr, pass_.receive(device)));
    const VkImageView views[] = {color_.view(), depth_.view()};
    framebuffer_ = makeFramebuffer(device, pass_, views, extent_);
}

void ScenePass::createPipeline(VkDevice device, VkRenderPass output, VkFormat outputFormat,
                               VkDescriptorImageInfo sight)
{
    sampler_ = makeSampler(device, samplerInfo(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE));
    const VkDescriptorImageInfo images[] = {
        {sampler_, color_.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {sampler_, depth_.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
        sight,
        bloom_.descriptor()};
    constexpr uint32_t count = std::size(images);
    constexpr auto type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding bindings[count]{};
    for (uint32_t i = 0; i < count; ++i)
        bindings[i] = {i, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo setLayout{};
    setLayout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayout.bindingCount = count;
    setLayout.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, setLayout_.receive(device)));
    const VkDescriptorPoolSize size{type, count};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(device, &pool, nullptr, pool_.receive(device)));
    VkDescriptorSetAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool = pool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &setLayout_.get();
    check(vkAllocateDescriptorSets(device, &alloc, &set_));
    VkWriteDescriptorSet writes[count]{};
    for (uint32_t i = 0; i < count; ++i)
    {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set_;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = type;
        writes[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(device, count, writes, 0, nullptr);

    const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(HeatData)};
    layout_ = makePipelineLayout(device, setLayout_, {&range, 1});
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    const VkBool32 hardwareSrgb = encodesSrgb(outputFormat);
    const VkSpecializationMapEntry entry{0, 0, sizeof(hardwareSrgb)};
    const VkSpecializationInfo constants{1, &entry, sizeof(hardwareSrgb), &hardwareSrgb};
    pipeline_ =
        createTrianglePipeline(device, output, layout_, extent_, input, blend, shaders::fullscreenVertex,
                               shaders::heatHazeFragment, true, &constants);
}

void ScenePass::begin(VkCommandBuffer commands) const
{
    VkClearValue clear[2]{};
    clear[1].depthStencil = {1.f, 0};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass_;
    begin.framebuffer = framebuffer_;
    begin.renderArea.extent = extent_;
    begin.clearValueCount = std::size(clear);
    begin.pClearValues = clear;
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
}

void ScenePass::composite(VkCommandBuffer commands, const FrameScene& frame, const BoardCamera& camera,
                          const gpu::SightMapping& sight) const
{
    const auto& world = frame.world;
    const auto& view = frame.view;
    const auto& sources = frame.drawing.heatSources;
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set_, 0, nullptr);
    HeatData push{};
    const auto draw = [&](VkRect2D rect)
    {
        vkCmdSetScissor(commands, 0, 1, &rect);
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(commands, 3, 1, 0, 0);
    };
    draw({{0, 0}, extent_});
    if (!view.heatHaze || sources.empty())
        return;

    // Only shade the projected rectangle of each pit. No per-pixel loop over the maze.
    const auto boardToClip = camera.viewProjection * camera.board;
    const auto column = makeHeatColumn(world.tiltRadians);
    push.clipToBoard = glm::inverse(glm::dmat4(boardToClip));
    push.sight = sight;
    push.rise = column.rise;
    push.spread = column.spread;
    push.seconds = view.ambientSeconds;
    push.lavaLevel = lavaHeight;
    push.pixels = .0035f * std::min(extent_.width, extent_.height) * view.zoom;
    for (const auto& source : sources)
    {
        const auto bounds = heatBounds(boardToClip, source.mouth, source.radius, column);
        const auto rect = scissorFor(bounds, extent_);
        if (!rect.extent.width || !rect.extent.height)
            continue;
        push.mouth = source.mouth;
        push.radius = source.radius;
        push.flash = glm::distance(glm::vec2(world.fallOrigin), glm::vec2(source.mouth)) <= source.radius
                         ? lavaFlash(world)
                         : 0.f;
        draw(rect);
    }
}
} // namespace vt
