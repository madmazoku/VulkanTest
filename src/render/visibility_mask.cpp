#include "render/visibility_mask.h"
#include "board/mesh.h"
#include "board_shaders.h"
#include "render/vk/barriers.h"
#include "render/vk/vulkan_helpers.h"
#include <algorithm>

namespace vt
{
namespace
{
using namespace boardvk;
constexpr uint32_t side = 1024;
using gpu::MaskData;
static_assert(sizeof(glm::vec2) == 8);
} // namespace

VisibilityMask::VisibilityMask(const GraphicsDevice& gpu, PipelineBuilder& pipelines)
    : target_(gpu, {side, side}, gpu.formats().visibility, VK_ATTACHMENT_LOAD_OP_LOAD,
              VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE)
{
    createPipelines(gpu.device(), pipelines);
}

void VisibilityMask::createPipelines(VkDevice device, PipelineBuilder& pipelines)
{
    const VkPushConstantRange ranges[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(MaskData)},
                                          {VK_SHADER_STAGE_FRAGMENT_BIT, gpu::fogAgeOffset, sizeof(float)}};
    layout_ = makePipelineLayout(device, VK_NULL_HANDLE, ranges);

    // Two views of the same ring, one vertex apart. Each instance consumes one edge.
    const VkVertexInputBindingDescription bindings[] = {
        {0, sizeof(glm::vec2), VK_VERTEX_INPUT_RATE_INSTANCE},
        {1, sizeof(glm::vec2), VK_VERTEX_INPUT_RATE_INSTANCE}};
    const VkVertexInputAttributeDescription attributes[] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
                                                            {1, 1, VK_FORMAT_R32G32_SFLOAT, 0}};
    // First ADD age to the loaded mask, then MIN the new distance and age into it.
    constexpr VkColorComponentFlags channels = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
    pipeline_ = pipelines.make(target_.pass(), layout_,
                               {.name = "visible area",
                                .vertexShader = shaders::visibilityVertex,
                                .fragmentShader = shaders::visibilityFragment,
                                .vertexBuffers = bindings,
                                .vertexAttributes = attributes,
                                .blend = combineColor(VK_BLEND_OP_MIN, channels)});
    agePipeline_ = pipelines.make(target_.pass(), layout_,
                                  {.name = "fog age",
                                   .vertexShader = shaders::fullscreenVertex,
                                   .fragmentShader = shaders::fogAgeFragment,
                                   .blend = combineColor(VK_BLEND_OP_ADD, channels)});
}

void VisibilityMask::setMesh(const GraphicsDevice& gpu, const BoardMesh& mesh)
{
    ready_ = false;
    constexpr float limit = 2 * partitionHalfWidth + wallFillet;
    // The clamp-to-edge sampler carries the inner face's visibility across the entire
    // frame without increasing the reveal distance behind interior partitions.
    mapping_ = {.5f / mesh.halfSize(), partitionHalfWidth, limit};
    // At most two angular events per edge, each with a near and a far vertex.
    const VkDeviceSize ring = (4ull * (mesh.wallOutline().size() + 4) + 1) * sizeof(glm::vec2);
    const VkDeviceSize bytes = 2 * ring;
    if (bytes <= vertices_.size())
        return;
    vertices_ = {}; // Release the old buffer before allocating a larger one.
    vertices_ = Buffer(gpu, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

void VisibilityMask::record(VkCommandBuffer commands, const VisibilityFrame& sight)
{
    const auto polygon = sight.polygon;
    const bool sameAttempt = ready_ && sight.clock.sameAttempt(lastClock_);
    // Keep the last valid view and its timestamp through a degenerate frame, but never across restarts.
    if (sameAttempt && polygon.empty())
        return;
    const unsigned elapsed = sight.clock.stepsSince(lastClock_);
    const bool moved = !sameAttempt || sight.origin != lastOrigin_;
    if (!moved && (elapsed == 0 || (sight.clock.instant() && lastClock_.instant())))
        return;
    const auto longest = std::max(polygon.size_bytes(), sight.throughStones.size_bytes());
    if (longest + sizeof(glm::vec2) > vertices_.size() / 2)
        throw std::logic_error("Visibility polygon does not belong to the active board");
    if (moved && !polygon.empty())
    {
        uploadPolygon(commands, polygon, 0);
        if (!sight.throughStones.empty())
            uploadPolygon(commands, sight.throughStones, vertices_.size() / 2);
    }
    if (!initialized_)
    {
        // LOAD requires a known layout even when the first draw clears every texel.
        imageBarrier(commands, target_.image(),
                     {VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0},
                     {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT});
        initialized_ = true;
    }
    {
        const auto pass = target_.begin(commands);
        if (!ready_ || elapsed == FogClock::expired)
            forgetAll(commands);
        else
            age(commands, elapsed);
        if (!polygon.empty())
            reveal(commands, sight);
    }
    lastOrigin_ = sight.origin;
    lastClock_ = sight.clock;
    ready_ = !polygon.empty();
}

void VisibilityMask::uploadPolygon(VkCommandBuffer commands, std::span<const glm::vec2> polygon,
                                   VkDeviceSize offset)
{
    constexpr Access read{VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT};
    constexpr Access write{VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    memoryBarrier(commands, read, write);
    // vkCmdUpdateBuffer copies at most 64 KiB per command. Repeat the first point to close the loop.
    constexpr std::size_t chunk = 65536 / sizeof(glm::vec2);
    for (std::size_t i = 0; i < polygon.size(); i += chunk)
        vkCmdUpdateBuffer(commands, vertices_, offset + i * sizeof(glm::vec2),
                          std::min(chunk, polygon.size() - i) * sizeof(glm::vec2), polygon.data() + i);
    vkCmdUpdateBuffer(commands, vertices_, offset + polygon.size_bytes(), sizeof(glm::vec2), polygon.data());
    memoryBarrier(commands, write, read);
}

void VisibilityMask::forgetAll(VkCommandBuffer commands) const
{
    VkClearAttachment clear{};
    clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    clear.clearValue.color.float32[0] = clear.clearValue.color.float32[1] = 1.f;
    const VkClearRect rect{{{0, 0}, {side, side}}, 0, 1};
    vkCmdClearAttachments(commands, 1, &clear, 1, &rect);
}

void VisibilityMask::age(VkCommandBuffer commands, unsigned steps) const
{
    const float increment = float(steps) / FogClock::expired;
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, agePipeline_);
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, gpu::fogAgeOffset, sizeof(increment),
                       &increment);
    vkCmdDraw(commands, 3, 1, 0, 0);
}

void VisibilityMask::reveal(VkCommandBuffer commands, const VisibilityFrame& sight) const
{
    const MaskData push{mapping_, sight.origin, glm::vec2(0)};
    const VkBuffer buffers[] = {vertices_, vertices_};
    const VkDeviceSize offsets[] = {0, sizeof(glm::vec2)};
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
    vkCmdBindVertexBuffers(commands, 0, 2, buffers, offsets);
    vkCmdDraw(commands, 9, static_cast<uint32_t>(sight.polygon.size()), 0, 0);
    if (sight.throughStones.empty())
        return;
    // Only the fan, without the soft edge: the floor behind a stone stays hidden.
    const VkDeviceSize half = vertices_.size() / 2;
    const VkDeviceSize through[] = {half, half + sizeof(glm::vec2)};
    vkCmdBindVertexBuffers(commands, 0, 2, buffers, through);
    vkCmdDraw(commands, 3, static_cast<uint32_t>(sight.throughStones.size()), 0, 0);
}
} // namespace vt
