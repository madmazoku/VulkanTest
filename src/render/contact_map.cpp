#include "render/contact_map.h"
#include "board_shaders.h"
#include "render/board_vertices.h"
#include "render/vk/descriptors.h"
#include "shared/shader_interface.h"
#include <algorithm>
#include <iterator>

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{768, 768};
constexpr auto pushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

ColorTarget makeImage(const GraphicsDevice& gpu, VkAttachmentLoadOp load)
{
    return ColorTarget(gpu, extent, VK_FORMAT_R8G8B8A8_UNORM, load, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
}
} // namespace

ContactMap::ContactMap(const GraphicsDevice& gpu, PipelineBuilder& pipelines)
    : images_{makeImage(gpu, VK_ATTACHMENT_LOAD_OP_CLEAR), makeImage(gpu, VK_ATTACHMENT_LOAD_OP_DONT_CARE),
              makeImage(gpu, VK_ATTACHMENT_LOAD_OP_DONT_CARE)}
{
    const auto device = gpu.device();
    constexpr DescriptorSlot slots[] = {{gpu::sourceBinding}};
    setLayout_ = makeDescriptorLayout(device, slots);
    pool_ = makeDescriptorPool(device, slots, static_cast<uint32_t>(std::size(sets_)));
    for (std::size_t i = 0; i < std::size(sets_); ++i)
    {
        sets_[i] = allocateDescriptors(device, pool_, setLayout_);
        bindImage(device, sets_[i], gpu::sourceBinding, images_[i].descriptor());
    }

    const VkPushConstantRange range{
        pushStages, 0, static_cast<uint32_t>(std::max(sizeof(gpu::ContactData), sizeof(glm::vec2)))};
    layout_ = makePipelineLayout(device, setLayout_, {&range, 1});

    project_ = pipelines.make(images_[0].pass(), layout_,
                              {.name = "contact projection",
                               .vertexShader = shaders::contactVertex,
                               .fragmentShader = shaders::contactFragment,
                               .vertexBuffers = boardVertexBuffers,
                               .vertexAttributes = boardVertexPosition});
    blur_ = pipelines.make(images_[0].pass(), layout_,
                           {.name = "contact blur",
                            .vertexShader = shaders::fullscreenVertex,
                            .fragmentShader = shaders::contactBlurFragment});
}

void ContactMap::setMesh(const BoardMesh& mesh)
{
    // Keep a constant footprint (seven texels per ball radius) even on smaller test boards.
    const auto half = mesh.halfSize();
    const float span =
        std::max(extent.width * ballRadius / 7.f, 2.f * (std::max(half.x, half.y) + boardWallThickness));
    scale_ = 1.f / span;
    wallHeight_ = mesh.wallHeight();
    ready_ = false;
}

void ContactMap::record(VkCommandBuffer commands, const LevelBuffer& level)
{
    if (ready_)
        return;
    {
        const auto pass = images_[0].begin(commands);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, project_);
        level.bindVertices(commands);
        // Paint the floor first. The upper parts of walls overwrite any floor buried below them.
        for (const auto surface :
             {BoardSurface::Floor, BoardSurface::Frame, BoardSurface::InnerWall, BoardSurface::WallTop})
        {
            const auto range = level.range(surface);
            if (!range.count)
                continue;
            const gpu::ContactData push{scale_, wallHeight_, surface == BoardSurface::Floor ? 0.f : 1.f};
            vkCmdPushConstants(commands, layout_, pushStages, 0, sizeof(push), &push);
            vkCmdDraw(commands, range.count, 1, range.first, 0);
        }
    }

    for (int i = 0; i < 2; ++i)
    {
        const auto pass = images_[i + 1].begin(commands);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, blur_);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &sets_[i], 0,
                                nullptr);
        const glm::vec2 step = i == 0 ? glm::vec2(1, 0) : glm::vec2(0, 1);
        vkCmdPushConstants(commands, layout_, pushStages, 0, sizeof(step), &step);
        vkCmdDraw(commands, 3, 1, 0, 0);
    }
    ready_ = true;
}
} // namespace vt
