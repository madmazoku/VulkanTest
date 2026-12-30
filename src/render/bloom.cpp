#include "render/bloom.h"
#include "board_shaders.h"
#include "render/vk/descriptors.h"
#include "render/vk/render_pass.h"
#include "render/vk/vulkan_helpers.h"
#include "shared/shader_interface.h"
#include <algorithm>
#include <glm/vec2.hpp>

namespace vt
{
namespace
{
using namespace boardvk;
using gpu::BloomData;
} // namespace

Bloom::Bloom(const GraphicsDevice& gpu, PipelineBuilder& pipelines)
    : sampler_(
          makeSampler(gpu.device(), samplerInfo(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE)))
{
    const auto device = gpu.device();
    const auto format = gpu.formats().bloom;
    // Downsample overwrites each mip; upsample loads it and adds the blurred coarser mip.
    downPass_ = makeColorPass(device, format, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    upPass_ = makeColorPass(device, format, VK_ATTACHMENT_LOAD_OP_LOAD);
    createDescriptors(device);
    createPipelines(device, pipelines);
}

void Bloom::createDescriptors(VkDevice device)
{
    constexpr DescriptorSlot slots[] = {{gpu::sourceBinding}};
    setLayout_ = makeDescriptorLayout(device, slots);
    pool_ = makeDescriptorPool(device, slots, 1 + static_cast<uint32_t>(levelCount)); // The scene and levels.
    sceneSet_ = allocateDescriptors(device, pool_, setLayout_);
    for (auto& level : levels_)
        level.readSet = allocateDescriptors(device, pool_, setLayout_);
}

void Bloom::createPipelines(VkDevice device, PipelineBuilder& pipelines)
{
    const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(BloomData)};
    layout_ = makePipelineLayout(device, setLayout_, {&range, 1});

    downPipeline_ = pipelines.make(downPass_, layout_,
                                   {.name = "bloom down",
                                    .vertexShader = shaders::fullscreenVertex,
                                    .fragmentShader = shaders::bloomDownFragment});
    upPipeline_ = pipelines.make(upPass_, layout_,
                                 {.name = "bloom up",
                                  .vertexShader = shaders::fullscreenVertex,
                                  .fragmentShader = shaders::bloomUpFragment,
                                  .blend = combineColor(VK_BLEND_OP_ADD)});
}

void Bloom::bindSource(VkDevice device, VkDescriptorSet set, VkImageView view) const
{
    bindImage(device, set, gpu::sourceBinding, {sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
}

void Bloom::setScene(const GraphicsDevice& gpu, VkExtent2D sceneExtent, VkImageView scene)
{
    const auto device = gpu.device();
    releaseScene();
    sceneExtent_ = sceneExtent;
    bindSource(device, sceneSet_, scene);
    // Start at quarter resolution (1/4, 1/8, 1/16): 4x fewer pixels and 2 fewer TBDR passes on mobile.
    VkExtent2D mipExtent = {std::max(1u, sceneExtent.width / 2), std::max(1u, sceneExtent.height / 2)};
    for (auto& level : levels_)
    {
        mipExtent = {std::max(1u, mipExtent.width / 2), std::max(1u, mipExtent.height / 2)};
        level.extent = mipExtent;
        level.image = Image(gpu,
                            imageInfo(mipExtent, gpu.formats().bloom,
                                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
                            VK_IMAGE_ASPECT_COLOR_BIT);
        const VkImageView views[] = {level.image.view()};
        level.downFramebuffer = makeFramebuffer(device, downPass_, views, mipExtent);
        level.upFramebuffer = makeFramebuffer(device, upPass_, views, mipExtent);
        bindSource(device, level.readSet, level.image.view());
    }
}

void Bloom::releaseScene() noexcept
{
    for (auto& level : levels_)
    {
        level.downFramebuffer = {};
        level.upFramebuffer = {};
        level.image = {};
    }
}

void Bloom::record(VkCommandBuffer commands) const
{
    // Draws one level of the pyramid from another image.
    struct Step
    {
        VkRenderPass pass;
        VkPipeline pipeline;
        VkFramebuffer target;
        VkExtent2D targetExtent;
        VkDescriptorSet source;
        VkExtent2D sourceExtent;
        glm::vec2 tuning; // See BloomData.
    };
    const auto draw = [&](const Step& step)
    {
        const ScopedRenderPass renderPass(commands, step.pass, step.target, step.targetExtent);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, step.pipeline);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &step.source, 0,
                                nullptr);
        const BloomData push{{1.f / float(step.sourceExtent.width), 1.f / float(step.sourceExtent.height)},
                             {1.f / float(step.targetExtent.width), 1.f / float(step.targetExtent.height)},
                             step.tuning};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(commands, 3, 1, 0, 0);
    };

    // Downsample the HDR scene into the pyramid. Only the first step drops the dark pixels.
    constexpr glm::vec2 softThreshold{.90f, .30f}, keepAll{0, 0};
    for (std::size_t i = 0; i < levelCount; ++i)
        draw({.pass = downPass_,
              .pipeline = downPipeline_,
              .target = levels_[i].downFramebuffer,
              .targetExtent = levels_[i].extent,
              .source = i ? levels_[i - 1].readSet : sceneSet_,
              .sourceExtent = i ? levels_[i - 1].extent : sceneExtent_,
              .tuning = i ? keepAll : softThreshold});
    // Upsample additively back to the finest level for a smooth, wide optical falloff.
    for (std::size_t i = levelCount - 1; i > 0; --i)
        draw({.pass = upPass_,
              .pipeline = upPipeline_,
              .target = levels_[i - 1].upFramebuffer,
              .targetExtent = levels_[i - 1].extent,
              .source = levels_[i].readSet,
              .sourceExtent = levels_[i].extent,
              .tuning = {1, 1}});
}
} // namespace vt
