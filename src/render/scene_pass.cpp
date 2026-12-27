#include "render/scene_pass.h"
#include "board_shaders.h"
#include "render/swapchain_plan.h"
#include "render/vk/descriptors.h"
#include "render/vk/pipeline.h"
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

ScenePass::ScenePass(VkPhysicalDevice physical, VkDevice device)
    : colorFormat_(sceneColorFormat(physical)), depthFormat_(sampledDepthFormat(physical))
{
    createPass(physical, device);
    createDescriptors(device);
}

void ScenePass::createPass(VkPhysicalDevice, VkDevice device)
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
    attachments[0].format = colorFormat_;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    attachments[1].format = depthFormat_;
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
}

void ScenePass::createDescriptors(VkDevice device)
{
    sampler_ = makeSampler(device, samplerInfo(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE));
    constexpr DescriptorSlot slots[] = {{gpu::presentSceneBinding},
                                        {gpu::presentDepthBinding},
                                        {gpu::presentSightBinding},
                                        {gpu::presentBloomBinding}};
    setLayout_ = makeDescriptorLayout(device, slots);
    pool_ = makeDescriptorPool(device, slots);
    set_ = allocateDescriptors(device, pool_, setLayout_);
    const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(HeatData)};
    layout_ = makePipelineLayout(device, setLayout_, {&range, 1});
}

void ScenePass::setOutput(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkRenderPass output,
                          VkFormat outputFormat, VkDescriptorImageInfo sight)
{
    releaseOutput();
    Image color(
        physical, device,
        imageInfo(extent, colorFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
        VK_IMAGE_ASPECT_COLOR_BIT);
    Image depth(physical, device,
                imageInfo(extent, depthFormat_,
                          VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
                VK_IMAGE_ASPECT_DEPTH_BIT);
    Bloom bloom(physical, device, extent, color.view());
    const VkImageView views[] = {color.view(), depth.view()};
    Framebuffer framebuffer = makeFramebuffer(device, pass_, views, extent);
    bindImage(device, set_, gpu::presentSceneBinding,
              {sampler_, color.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    bindImage(device, set_, gpu::presentDepthBinding,
              {sampler_, depth.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL});
    bindImage(device, set_, gpu::presentSightBinding, sight);
    bindImage(device, set_, gpu::presentBloomBinding, bloom.descriptor());

    const VkBool32 hardwareSrgb = encodesSrgb(outputFormat);
    const VkSpecializationMapEntry entry{0, 0, sizeof(hardwareSrgb)};
    const VkSpecializationInfo constants{1, &entry, sizeof(hardwareSrgb), &hardwareSrgb};
    Pipeline pipeline = makePipeline(device, output, layout_,
                                     {.vertexShader = shaders::fullscreenVertex,
                                      .fragmentShader = shaders::heatHazeFragment,
                                      .fragmentConstants = &constants});
    targets_.emplace(Targets{extent, std::move(color), std::move(depth), std::move(bloom),
                             std::move(framebuffer), std::move(pipeline)});
}

void ScenePass::releaseOutput() noexcept
{
    targets_.reset();
}

void ScenePass::begin(VkCommandBuffer commands) const
{
    VkClearValue clear[2]{};
    clear[1].depthStencil = {1.f, 0};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass_;
    begin.framebuffer = targets_->framebuffer;
    begin.renderArea.extent = targets_->extent;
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
    const auto extent = targets_->extent;
    coverTarget(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, targets_->pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set_, 0, nullptr);
    HeatData push{};
    const auto draw = [&](VkRect2D rect)
    {
        vkCmdSetScissor(commands, 0, 1, &rect);
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(commands, 3, 1, 0, 0);
    };
    draw({{0, 0}, extent});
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
    push.pixels = .0035f * std::min(extent.width, extent.height) * view.zoom;
    for (const auto& source : sources)
    {
        const auto bounds = heatBounds(boardToClip, source.mouth, source.radius, column);
        const auto rect = scissorFor(bounds, extent);
        if (!rect.extent.width || !rect.extent.height)
            continue;
        push.mouth = source.mouth;
        push.radius = source.radius;
        const bool struck = world.fall && glm::distance(glm::vec2(world.fall->origin),
                                                        glm::vec2(source.mouth)) <= source.radius;
        push.flash = struck ? lavaFlash(world) : 0.f;
        draw(rect);
    }
}
} // namespace vt
