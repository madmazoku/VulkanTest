#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vulkan/vulkan.h>

namespace vt::boardvk
{
inline void check(VkResult result)
{
    if (result != VK_SUCCESS)
        throw std::runtime_error("Board renderer Vulkan error " + std::to_string(result));
}

inline VkShaderModule shader(VkDevice device, const uint32_t* code, std::size_t bytes)
{
    VkShaderModule result = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = bytes;
    info.pCode = code;
    check(vkCreateShaderModule(device, &info, nullptr, &result));
    return result;
}

inline uint32_t memoryType(VkPhysicalDevice physicalDevice, uint32_t allowed, VkMemoryPropertyFlags required)
{
    VkPhysicalDeviceMemoryProperties types{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &types);
    for (uint32_t type = 0; type < types.memoryTypeCount; ++type)
    {
        if ((allowed & (1u << type)) && (types.memoryTypes[type].propertyFlags & required) == required)
            return type;
    }
    throw std::runtime_error("No suitable Vulkan memory type for the board renderer");
}

inline void allocate(VkPhysicalDevice physicalDevice, VkDevice device,
                     const VkMemoryRequirements& requirements, VkMemoryPropertyFlags flags,
                     VkDeviceMemory& memory)
{
    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = memoryType(physicalDevice, requirements.memoryTypeBits, flags);
    check(vkAllocateMemory(device, &allocation, nullptr, &memory));
}

inline void createBuffer(VkPhysicalDevice physicalDevice, VkDevice device, VkDeviceSize bytes,
                         VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer,
                         VkDeviceMemory& memory)
{
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check(vkCreateBuffer(device, &info, nullptr, &buffer));
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, buffer, &requirements);
    allocate(physicalDevice, device, requirements, properties, memory);
    check(vkBindBufferMemory(device, buffer, memory, 0));
}

} // namespace vt::boardvk
