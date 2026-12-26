#include "render/sky_texture.h"
#include "board_shaders.h"
#include "render/vk/vulkan_helpers.h"

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{1024, 1024};
} // namespace

SkyTexture::SkyTexture(VkPhysicalDevice physical, VkDevice device)
    : target_(physical, device, extent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
              VK_SAMPLER_ADDRESS_MODE_REPEAT)
{
    const VkPushConstantRange scale{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(float)};
    layout_ = makePipelineLayout(device, VK_NULL_HANDLE, {&scale, 1});
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    pipeline_ = createTrianglePipeline(device, target_.pass(), layout_, extent, input, blend,
                                       shaders::fullscreenVertex, shaders::skyFragment);
}

void SkyTexture::record(VkCommandBuffer commands)
{
    if (ready_)
        return;

    target_.begin(commands);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    constexpr float inverseSide = 1.f / extent.width;
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(inverseSide), &inverseSide);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRenderPass(commands);
    ready_ = true;
}
} // namespace vt
