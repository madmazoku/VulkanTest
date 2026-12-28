#include "render/vk/resources.h"
#include "render/vk/graphics_device.h"
#include "render/vk/vulkan_helpers.h"
#include <cstdint>
#include <stdexcept>

namespace vt::boardvk
{
namespace
{
uint32_t memoryType(VkPhysicalDevice physical, uint32_t allowed, VkMemoryPropertyFlags required)
{
    VkPhysicalDeviceMemoryProperties types{};
    vkGetPhysicalDeviceMemoryProperties(physical, &types);
    for (uint32_t type = 0; type < types.memoryTypeCount; ++type)
    {
        if ((allowed & (1u << type)) && (types.memoryTypes[type].propertyFlags & required) == required)
            return type;
    }
    throw std::runtime_error("No suitable Vulkan memory type for the board renderer");
}

DeviceMemory allocate(const GraphicsDevice& gpu, const VkMemoryRequirements& requirements,
                      VkMemoryPropertyFlags properties)
{
    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = memoryType(gpu.physical(), requirements.memoryTypeBits, properties);
    DeviceMemory memory;
    check(vkAllocateMemory(gpu.device(), &allocation, nullptr, memory.receive(gpu.device())));
    return memory;
}
} // namespace

MappedMemory::MappedMemory(VkDevice device, VkDeviceMemory memory) : device_(device), memory_(memory)
{
    void* mapped = nullptr;
    check(vkMapMemory(device_, memory_, 0, VK_WHOLE_SIZE, 0, &mapped));
    data_ = static_cast<std::byte*>(mapped);
}

MappedMemory::~MappedMemory()
{
    vkUnmapMemory(device_, memory_);
}

Buffer::Buffer(const GraphicsDevice& gpu, VkDeviceSize bytes, VkBufferUsageFlags usage,
               VkMemoryPropertyFlags properties)
    : size_(bytes)
{
    const auto device = gpu.device();
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check(vkCreateBuffer(device, &info, nullptr, buffer_.receive(device)));
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, buffer_, &requirements);
    memory_ = allocate(gpu, requirements, properties);
    check(vkBindBufferMemory(device, buffer_, memory_, 0));
}

MappedMemory Buffer::map() const
{
    return MappedMemory(memory_.device(), memory_);
}

Image::Image(const GraphicsDevice& gpu, const VkImageCreateInfo& info, VkImageAspectFlags aspect,
             VkImageViewType viewType)
{
    const auto device = gpu.device();
    check(vkCreateImage(device, &info, nullptr, image_.receive(device)));
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, image_, &requirements);
    memory_ = allocate(gpu, requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkBindImageMemory(device, image_, memory_, 0));

    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = image_;
    view.viewType = viewType;
    view.format = info.format;
    view.subresourceRange = {aspect, 0, info.mipLevels, 0, info.arrayLayers};
    check(vkCreateImageView(device, &view, nullptr, view_.receive(device)));
}

VkImageCreateInfo imageInfo(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage)
{
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {extent.width, extent.height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    return info;
}

VkSamplerCreateInfo samplerInfo(VkFilter filter, VkSamplerAddressMode address)
{
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = info.minFilter = filter;
    info.addressModeU = info.addressModeV = info.addressModeW = address;
    return info;
}

Sampler makeSampler(VkDevice device, const VkSamplerCreateInfo& info)
{
    Sampler sampler;
    check(vkCreateSampler(device, &info, nullptr, sampler.receive(device)));
    return sampler;
}

Framebuffer makeFramebuffer(VkDevice device, VkRenderPass pass, std::span<const VkImageView> attachments,
                            VkExtent2D extent)
{
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = pass;
    info.attachmentCount = static_cast<uint32_t>(attachments.size());
    info.pAttachments = attachments.data();
    info.width = extent.width;
    info.height = extent.height;
    info.layers = 1;
    Framebuffer framebuffer;
    check(vkCreateFramebuffer(device, &info, nullptr, framebuffer.receive(device)));
    return framebuffer;
}

PipelineLayout makePipelineLayout(VkDevice device, VkDescriptorSetLayout descriptors,
                                  std::span<const VkPushConstantRange> constants)
{
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    if (descriptors)
    {
        info.setLayoutCount = 1;
        info.pSetLayouts = &descriptors;
    }
    info.pushConstantRangeCount = static_cast<uint32_t>(constants.size());
    info.pPushConstantRanges = constants.data();
    PipelineLayout layout;
    check(vkCreatePipelineLayout(device, &info, nullptr, layout.receive(device)));
    return layout;
}
} // namespace vt::boardvk
