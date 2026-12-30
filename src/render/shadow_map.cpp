#include "render/shadow_map.h"
#include "board_shaders.h"
#include "render/board_vertices.h"
#include "render/vk/vulkan_helpers.h"
#include "view/shadow_projection.h"

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{shadowSize, shadowSize};
} // namespace

ShadowMap::ShadowMap(const GraphicsDevice& gpu, PipelineBuilder& pipelines)
{
    const auto device = gpu.device();
    const VkFormat format = gpu.formats().depth;
    image_ = Image(
        gpu,
        imageInfo(extent, format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
        VK_IMAGE_ASPECT_DEPTH_BIT);

    linear_ = supports(gpu.physical(), format, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
    auto sampler =
        samplerInfo(linear_ ? VK_FILTER_LINEAR : VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sampler_ = makeSampler(device, sampler);

    createPass(device, format);
    const VkImageView views[] = {image_.view()};
    framebuffer_ = makeFramebuffer(device, pass_, views, extent);
    createPipeline(device, pipelines);
}

void ShadowMap::createPass(VkDevice device, VkFormat format)
{
    const auto depth = attachment(format, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED,
                                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    constexpr auto depthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    const VkSubpassDependency dependencies[] = {
        // Wait for the previous frame's sampling before overwriting the map.
        {VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, depthStages, 0,
         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0},
        // Make the cleared and written depth map visible to the fragment shaders of the main pass.
        {0, VK_SUBPASS_EXTERNAL, depthStages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0}};
    pass_ = makeRenderPass(device, {}, depth, dependencies);
}

void ShadowMap::createPipeline(VkDevice device, PipelineBuilder& pipelines)
{
    const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
    layout_ = makePipelineLayout(device, VK_NULL_HANDLE, {&range, 1});
    // The slope bias bounds the bilinear taps around each corrected sample.
    pipeline_ = pipelines.make(pass_, layout_,
                               {.name = "shadow map",
                                .vertexShader = shaders::shadowVertex,
                                .vertexBuffers = boardVertexBuffers,
                                .vertexAttributes = boardVertexPosition,
                                .depth = DepthTest{},
                                .depthBias = DepthBias{.constant = 0.6f, .slope = 1.45f}});
}

ScopedRenderPass ShadowMap::begin(VkCommandBuffer commands) const
{
    VkClearValue clear{};
    clear.depthStencil = {1.0f, 0};
    ScopedRenderPass scope(commands, pass_, framebuffer_, extent, {&clear, 1});
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    return scope;
}

void ShadowMap::cast(VkCommandBuffer commands, BoardDrawRange range, const glm::mat4& modelToLight) const
{
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(modelToLight), &modelToLight);
    vkCmdDraw(commands, range.count, 1, range.first, 0);
}
} // namespace vt
