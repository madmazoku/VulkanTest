#include "render/level_buffer.h"
#include "render/vk/barriers.h"
#include "render/vk/descriptors.h"
#include "shared/shader_interface.h"
#include <cstring>
#include <glm/common.hpp> // color_space.hpp needs glm::mix.
#include <glm/gtc/color_space.hpp>
#include <span>
#include <vector>

namespace vt
{
namespace
{
using namespace boardvk;

// The storage buffers use the std430 layout and the materials std140, with the same strides here.
static_assert(sizeof(gpu::MaterialLook) == 32); // A multiple of 16, as std140 needs.
static_assert(sizeof(LavaLightGrid::ranges) % 16 == 0 && sizeof(glm::ivec4) == 16 && sizeof(glm::vec4) == 16);

std::vector<gpu::MaterialLook> materialLooks(const BoardMesh& mesh)
{
    std::vector<gpu::MaterialLook> looks;
    for (const auto& material : mesh.materials())
        looks.push_back({glm::convertSRGBToLinear(material.color),
                         static_cast<int>(material.cover),
                         material.coarseness,
                         static_cast<int>(material.solidFinish),
                         {}});
    looks.resize(gpu::materialCapacity); // The uniform block has a fixed size.
    return looks;
}

// Copies the values and returns the place behind them.
template <typename Value> std::byte* store(std::byte* target, std::span<const Value> values)
{
    if (!values.empty())
        std::memcpy(target, values.data(), values.size_bytes());
    return target + values.size_bytes();
}
} // namespace

LevelBuffer::LevelBuffer(const GraphicsDevice& gpu, const BoardDrawing& drawing)
    : surfaces_(drawing.ranges), batches_(drawing.batches), glow_(drawing.glow)
{
    const auto& mesh = *drawing.mesh;
    const std::span nodes = mesh.materialMap().nodes(), walls = mesh.materialMap().wallNodes();
    const auto looks = materialLooks(mesh);
    const gpu::GardenHeader gardenHeader{drawing.garden.transform, drawing.garden.bounds};
    const std::span groups(drawing.garden.groups);
    const LavaLightGrid lights(mesh.halfSize(), drawing.heatSources);
    const std::span disks(lights.disks);
    const std::span vertices(drawing.vertices);

    VkDeviceSize end = 0;
    const auto reserve = [&](VkDeviceSize bytes)
    {
        constexpr VkDeviceSize alignment = 256; // The largest that Vulkan allows for both kinds of buffers.
        const Block block{(end + alignment - 1) / alignment * alignment, bytes};
        end = block.offset + bytes;
        return block;
    };
    materialMap_ = reserve(nodes.size_bytes() + walls.size_bytes());
    materialLooks_ = reserve(looks.size() * sizeof(gpu::MaterialLook));
    garden_ = reserve(sizeof(gardenHeader) + groups.size_bytes());
    lavaLights_ = reserve(sizeof(lights.ranges) + disks.size_bytes());
    vertices_ = reserve(vertices.size_bytes());

    // Every frame reads the vertices several times, so they must not stay in host memory.
    buffer_ = Buffer(gpu, end,
                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    upload_ = StagedUpload(gpu, end);
    const auto mapped = upload_.map();
    auto* const base = mapped.data();
    store(store(base + materialMap_.offset, nodes), walls);
    store(base + materialLooks_.offset, std::span(looks));
    store(store(base + garden_.offset, std::span(&gardenHeader, 1)), groups);
    store(store(base + lavaLights_.offset, std::span<const glm::uvec2>(lights.ranges)), disks);
    store(base + vertices_.offset, vertices);
}

void LevelBuffer::bindTables(VkDevice device, VkDescriptorSet set) const
{
    const auto bind = [&](std::uint32_t binding, const Block& block)
    { bindStorage(device, set, binding, {buffer_, block.offset, block.bytes}); };
    bind(gpu::materialMapBinding, materialMap_);
    bind(gpu::gardenGridBinding, garden_);
    bind(gpu::lavaLightsBinding, lavaLights_);
    bindUniforms(device, set, gpu::materialLooksBinding,
                 {buffer_, materialLooks_.offset, materialLooks_.bytes});
}

void LevelBuffer::upload(VkCommandBuffer commands)
{
    if (!upload_.startCopy(commands))
        return;
    const VkBufferCopy copy{0, 0, buffer_.size()};
    vkCmdCopyBuffer(commands, upload_.source(), buffer_, 1, &copy);
    memoryBarrier(
        commands, {VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT},
        {VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
         VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT});
}

void LevelBuffer::bindVertices(VkCommandBuffer commands) const
{
    vkCmdBindVertexBuffers(commands, 0, 1, &buffer_.get(), &vertices_.offset);
}
} // namespace vt
