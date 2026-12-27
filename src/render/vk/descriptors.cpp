#include "render/vk/descriptors.h"
#include "render/vk/vulkan_helpers.h"
#include <vector>

namespace vt::boardvk
{
namespace
{
VkWriteDescriptorSet writeTo(VkDescriptorSet set, std::uint32_t binding, VkDescriptorType type)
{
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set;
    write.dstBinding = binding;
    write.descriptorCount = 1;
    write.descriptorType = type;
    return write;
}

void bindBuffer(VkDevice device, VkDescriptorSet set, std::uint32_t binding, VkDescriptorType type,
                const VkDescriptorBufferInfo& buffer)
{
    auto write = writeTo(set, binding, type);
    write.pBufferInfo = &buffer;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}
} // namespace

DescriptorSetLayout makeDescriptorLayout(VkDevice device, std::span<const DescriptorSlot> slots)
{
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    for (const auto& slot : slots)
        bindings.push_back({slot.binding, slot.type, 1, slot.stages, nullptr});
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<std::uint32_t>(bindings.size());
    info.pBindings = bindings.data();
    DescriptorSetLayout layout;
    check(vkCreateDescriptorSetLayout(device, &info, nullptr, layout.receive(device)));
    return layout;
}

DescriptorPool makeDescriptorPool(VkDevice device, std::span<const DescriptorSlot> slots,
                                  std::uint32_t setCount)
{
    // Vulkan adds up the sizes of the same type.
    std::vector<VkDescriptorPoolSize> sizes;
    for (const auto& slot : slots)
        sizes.push_back({slot.type, setCount});
    VkDescriptorPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.maxSets = setCount;
    info.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
    info.pPoolSizes = sizes.data();
    DescriptorPool pool;
    check(vkCreateDescriptorPool(device, &info, nullptr, pool.receive(device)));
    return pool;
}

VkDescriptorSet allocateDescriptors(VkDevice device, VkDescriptorPool pool, VkDescriptorSetLayout layout)
{
    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device, &info, &set));
    return set;
}

void bindImage(VkDevice device, VkDescriptorSet set, std::uint32_t binding,
               const VkDescriptorImageInfo& image)
{
    auto write = writeTo(set, binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

void bindUniforms(VkDevice device, VkDescriptorSet set, std::uint32_t binding,
                  const VkDescriptorBufferInfo& buffer)
{
    bindBuffer(device, set, binding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, buffer);
}

void bindStorage(VkDevice device, VkDescriptorSet set, std::uint32_t binding,
                 const VkDescriptorBufferInfo& buffer)
{
    bindBuffer(device, set, binding, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buffer);
}
} // namespace vt::boardvk
