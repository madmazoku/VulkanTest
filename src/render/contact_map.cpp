#include "render/contact_map.h"
#include "board_shaders.h"
#include "render/vk/vulkan_helpers.h"
#include <algorithm>
#include <cstddef>

namespace vt
{
namespace
{
using namespace boardvk;
constexpr VkExtent2D extent{768, 768};
constexpr auto pushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
} // namespace

void ContactMap::init(VkPhysicalDevice physical, VkDevice device)
{
    for (auto& image : images_)
        image.init(physical, device, extent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                   VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

    constexpr auto type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkDescriptorSetLayoutBinding binding{0, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo set{};
    set.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set.bindingCount = 1;
    set.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(device, &set, nullptr, &setLayout_));
    const VkDescriptorPoolSize size{type, 2};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    pool.maxSets = 2;
    check(vkCreateDescriptorPool(device, &pool, nullptr, &pool_));
    const VkDescriptorSetLayout layouts[]{setLayout_, setLayout_};
    VkDescriptorSetAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool = pool_;
    alloc.descriptorSetCount = 2;
    alloc.pSetLayouts = layouts;
    check(vkAllocateDescriptorSets(device, &alloc, sets_));
    for (int i = 0; i < 2; ++i)
    {
        const auto info = images_[i].descriptor();
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = sets_[i];
        write.descriptorType = type;
        write.descriptorCount = 1;
        write.pImageInfo = &info;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }

    const VkPushConstantRange range{pushStages, 0, sizeof(glm::vec4)};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = layout.pushConstantRangeCount = 1;
    layout.pSetLayouts = &setLayout_;
    layout.pPushConstantRanges = &range;
    check(vkCreatePipelineLayout(device, &layout, nullptr, &layout_));

    const VkVertexInputBindingDescription vertex{0, sizeof(BoardVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription position{0, 0, VK_FORMAT_R32G32B32_SFLOAT,
                                                     offsetof(BoardVertex, position)};
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = input.vertexAttributeDescriptionCount = 1;
    input.pVertexBindingDescriptions = &vertex;
    input.pVertexAttributeDescriptions = &position;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    createTrianglePipeline(device, images_[0].pass(), layout_, extent, input, blend, shaders::contactVertex,
                           shaders::contactFragment, project_);
    input.vertexBindingDescriptionCount = input.vertexAttributeDescriptionCount = 0;
    createTrianglePipeline(device, images_[0].pass(), layout_, extent, input, blend,
                           shaders::fullscreenVertex, shaders::contactBlurFragment, blur_);
}

void ContactMap::setMesh(const BoardMesh& mesh)
{
    // Keep a constant footprint (seven texels per standard radius) even on smaller test boards.
    const auto half = mesh.halfSize();
    const float span = std::max(extent.width * standardBallRadius / 7.f,
                                2.f * (std::max(half.x, half.y) + boardWallThickness));
    parameters_ = {1.f / span, mesh.wallHeight()};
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
         {BoardSurface::Floor, BoardSurface::West, BoardSurface::East, BoardSurface::South,
          BoardSurface::North, BoardSurface::InnerWall, BoardSurface::WallTop})
    {
        const auto range = ranges[static_cast<size_t>(surface)];
        if (!range.count)
            continue;
        const gpu::ContactData push{parameters_.x, parameters_.y, surface == BoardSurface::Floor ? 0.f : 1.f};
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

void ContactMap::destroy(VkDevice device) noexcept
{
    vkDestroyPipeline(device, blur_, nullptr);
    vkDestroyPipeline(device, project_, nullptr);
    vkDestroyPipelineLayout(device, layout_, nullptr);
    vkDestroyDescriptorPool(device, pool_, nullptr);
    vkDestroyDescriptorSetLayout(device, setLayout_, nullptr);
    for (auto& image : images_)
        image.destroy(device);
    blur_ = project_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    pool_ = VK_NULL_HANDLE;
    setLayout_ = VK_NULL_HANDLE;
    ready_ = false;
}
} // namespace vt
