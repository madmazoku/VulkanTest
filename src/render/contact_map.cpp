#include "render/contact_map.h"
#include "board_shaders.h"
#include "render/vk/descriptors.h"
#include "render/vk/pipeline.h"
#include "shared/shader_interface.h"
#include <algorithm>
#include <cstddef>
#include <iterator>

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{768, 768};
constexpr auto pushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

ColorTarget makeImage(VkPhysicalDevice physical, VkDevice device)
{
    return ColorTarget(physical, device, extent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                       VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
}
} // namespace

ContactMap::ContactMap(VkPhysicalDevice physical, VkDevice device)
    : images_{makeImage(physical, device), makeImage(physical, device), makeImage(physical, device)}
{
    constexpr DescriptorSlot slots[] = {{gpu::sourceBinding}};
    setLayout_ = makeDescriptorLayout(device, slots);
    pool_ = makeDescriptorPool(device, slots, static_cast<uint32_t>(std::size(sets_)));
    for (std::size_t i = 0; i < std::size(sets_); ++i)
    {
        sets_[i] = allocateDescriptors(device, pool_, setLayout_);
        bindImage(device, sets_[i], gpu::sourceBinding, images_[i].descriptor());
    }

    const VkPushConstantRange range{pushStages, 0, sizeof(glm::vec4)};
    layout_ = makePipelineLayout(device, setLayout_, {&range, 1});

    const VkVertexInputBindingDescription vertices[] = {
        {0, sizeof(BoardVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
    const VkVertexInputAttributeDescription position[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, position)}};
    project_ = makePipeline(device, images_[0].pass(), layout_,
                            {.vertexShader = shaders::contactVertex,
                             .fragmentShader = shaders::contactFragment,
                             .vertexBuffers = vertices,
                             .vertexAttributes = position});
    blur_ = makePipeline(
        device, images_[0].pass(), layout_,
        {.vertexShader = shaders::fullscreenVertex, .fragmentShader = shaders::contactBlurFragment});
}

void ContactMap::setMesh(const BoardMesh& mesh)
{
    // Keep a constant footprint (seven texels per standard radius) even on smaller test boards.
    const auto half = mesh.halfSize();
    const float span = std::max(extent.width * standardBallRadius / 7.f,
                                2.f * (std::max(half.x, half.y) + boardWallThickness));
    scale_ = 1.f / span;
    wallHeight_ = mesh.wallHeight();
    ready_ = false;
}

void ContactMap::record(VkCommandBuffer commands, VkBuffer vertices, VkDeviceSize offset,
                        std::span<const BoardDrawRange> ranges)
{
    if (ready_)
        return;
    images_[0].begin(commands);
    VkClearAttachment clear{};
    clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    const VkClearRect rect{{{0, 0}, extent}, 0, 1};
    vkCmdClearAttachments(commands, 1, &clear, 1, &rect);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, project_);
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &offset);
    // Paint the floor first. The upper parts of walls overwrite any floor buried below them.
    for (const auto surface :
         {BoardSurface::Floor, BoardSurface::Frame, BoardSurface::InnerWall, BoardSurface::WallTop})
    {
        const auto range = ranges[static_cast<size_t>(surface)];
        if (!range.count)
            continue;
        const gpu::ContactData push{scale_, wallHeight_, surface == BoardSurface::Floor ? 0.f : 1.f};
        vkCmdPushConstants(commands, layout_, pushStages, 0, sizeof(push), &push);
        vkCmdDraw(commands, range.count, 1, range.first, 0);
    }
    vkCmdEndRenderPass(commands);

    for (int i = 0; i < 2; ++i)
    {
        images_[i + 1].begin(commands);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, blur_);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &sets_[i], 0,
                                nullptr);
        const glm::vec4 step = i == 0 ? glm::vec4(1, 0, 0, 0) : glm::vec4(0, 1, 0, 0);
        vkCmdPushConstants(commands, layout_, pushStages, 0, sizeof(step), &step);
        vkCmdDraw(commands, 3, 1, 0, 0);
        vkCmdEndRenderPass(commands);
    }
    ready_ = true;
}
} // namespace vt
