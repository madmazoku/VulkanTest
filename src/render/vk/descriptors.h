#pragma once

#include "render/vk/handles.h"
#include <cstdint>
#include <span>

namespace vt::boardvk
{
// One resource that the shaders read. The binding numbers are in shared/shader_interface.h.
struct DescriptorSlot
{
    std::uint32_t binding = 0;
    VkDescriptorType type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT;
};

DescriptorSetLayout makeDescriptorLayout(VkDevice device, std::span<const DescriptorSlot> slots);
// Holds the given number of sets, each with all the slots.
DescriptorPool makeDescriptorPool(VkDevice device, std::span<const DescriptorSlot> slots,
                                  std::uint32_t setCount = 1);
// The pool owns the set.
VkDescriptorSet allocateDescriptors(VkDevice device, VkDescriptorPool pool, VkDescriptorSetLayout layout);

// The set must not be in use by submitted commands.
void bindImage(VkDevice device, VkDescriptorSet set, std::uint32_t binding,
               const VkDescriptorImageInfo& image);
void bindUniforms(VkDevice device, VkDescriptorSet set, std::uint32_t binding,
                  const VkDescriptorBufferInfo& buffer);
void bindStorage(VkDevice device, VkDescriptorSet set, std::uint32_t binding,
                 const VkDescriptorBufferInfo& buffer);
} // namespace vt::boardvk
