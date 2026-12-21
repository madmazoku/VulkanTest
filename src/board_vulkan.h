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

inline VkFormat sampledDepthFormat(VkPhysicalDevice physicalDevice)
{
    constexpr auto features =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, VK_FORMAT_D32_SFLOAT, &properties);
    // D16 supports both uses on every Vulkan implementation.
    return (properties.optimalTilingFeatures & features) == features ? VK_FORMAT_D32_SFLOAT
                                                                     : VK_FORMAT_D16_UNORM;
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

// Fixed viewport triangle passes for screen-sized textures and the fog mask.
template <std::size_t N, std::size_t M>
inline void createTrianglePipeline(VkDevice device, VkRenderPass pass, VkPipelineLayout layout,
                                   VkExtent2D extent, const VkPipelineVertexInputStateCreateInfo& input,
                                   const VkPipelineColorBlendAttachmentState& blend,
                                   const uint32_t (&vertex)[N], const uint32_t (&fragment)[M],
                                   VkPipeline& pipeline, bool dynamicScissor = false,
                                   const VkSpecializationInfo* fragmentConstants = nullptr,
                                   bool dynamicViewport = false)
{
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkViewport area{0, 0, float(extent.width), float(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent};
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = viewport.scissorCount = 1;
    viewport.pViewports = &area;
    viewport.pScissors = &scissor;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendStateCreateInfo colors{};
    colors.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colors.attachmentCount = 1;
    colors.pAttachments = &blend;

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].pSpecializationInfo = fragmentConstants;
    stages[0].pName = stages[1].pName = "main";
    try
    {
        stages[0].module = shader(device, vertex, sizeof(vertex));
        stages[1].module = shader(device, fragment, sizeof(fragment));
        VkGraphicsPipelineCreateInfo config{};
        config.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        config.stageCount = 2;
        config.pStages = stages;
        config.pVertexInputState = &input;
        config.pInputAssemblyState = &assembly;
        config.pViewportState = &viewport;
        config.pRasterizationState = &raster;
        config.pMultisampleState = &samples;
        config.pColorBlendState = &colors;
        const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_VIEWPORT};
        VkPipelineDynamicStateCreateInfo dynamic{};
        dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamic.dynamicStateCount = dynamicViewport ? 2u : 1u;
        dynamic.pDynamicStates = dynamicStates;
        config.pDynamicState = (dynamicScissor || dynamicViewport) ? &dynamic : nullptr;
        config.layout = layout;
        config.renderPass = pass;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, &pipeline));
    }
    catch (...)
    {
        for (auto& stage : stages)
            vkDestroyShaderModule(device, stage.module, nullptr);
        throw;
    }
    for (auto& stage : stages)
        vkDestroyShaderModule(device, stage.module, nullptr);
}

} // namespace vt::boardvk
