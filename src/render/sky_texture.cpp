#include "render/sky_texture.h"
#include "board_shaders.h"
#include "render/vk/pipeline.h"

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{1024, 1024};
} // namespace

SkyTexture::SkyTexture(const GraphicsDevice& gpu)
    : target_(gpu, extent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
              VK_SAMPLER_ADDRESS_MODE_REPEAT)
{
    const auto device = gpu.device();
    const VkPushConstantRange scale{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(float)};
    layout_ = makePipelineLayout(device, VK_NULL_HANDLE, {&scale, 1});
    pipeline_ =
        makePipeline(device, target_.pass(), layout_,
                     {.vertexShader = shaders::fullscreenVertex, .fragmentShader = shaders::skyFragment});
}

void SkyTexture::record(VkCommandBuffer commands)
{
    if (ready_)
        return;

    const auto pass = target_.begin(commands);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    constexpr float inverseSide = 1.f / extent.width;
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(inverseSide), &inverseSide);
    vkCmdDraw(commands, 3, 1, 0, 0);
    ready_ = true;
}
} // namespace vt
