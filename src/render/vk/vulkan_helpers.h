#pragma once

#include "render/vk/handles.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <stdexcept>
#include <string>
#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Keeps the code, so that the caller can tell a lost surface from a failure.
struct VulkanError final : std::runtime_error
{
    VkResult result;
    explicit VulkanError(VkResult value)
        : std::runtime_error("Vulkan error " + std::to_string(value)), result(value)
    {
    }
};

inline void logResult(VkResult result)
{
    if (result != VK_SUCCESS)
        std::fprintf(stderr, "[vulkan] Error: VkResult = %d\n", static_cast<int>(result));
}

// Positive codes are not errors and are only logged.
inline void check(VkResult result)
{
    logResult(result);
    if (result < 0)
        throw VulkanError(result);
}

// The first candidate that supports all the features with optimal tiling.
inline VkFormat pickFormat(VkPhysicalDevice physical, std::span<const VkFormat> candidates,
                           VkFormatFeatureFlags required, const char* error)
{
    for (auto format : candidates)
    {
        VkFormatProperties caps{};
        vkGetPhysicalDeviceFormatProperties(physical, format, &caps);
        if ((caps.optimalTilingFeatures & required) == required)
            return format;
    }
    throw std::runtime_error(error);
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

inline ShaderModule shader(VkDevice device, const uint32_t* code, std::size_t bytes)
{
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = bytes;
    info.pCode = code;
    ShaderModule result;
    check(vkCreateShaderModule(device, &info, nullptr, result.receive(device)));
    return result;
}

// Fixed viewport triangle passes for screen-sized textures and the fog mask.
template <std::size_t N, std::size_t M>
inline Pipeline createTrianglePipeline(VkDevice device, VkRenderPass pass, VkPipelineLayout layout,
                                       VkExtent2D extent, const VkPipelineVertexInputStateCreateInfo& input,
                                       const VkPipelineColorBlendAttachmentState& blend,
                                       const uint32_t (&vertex)[N], const uint32_t (&fragment)[M],
                                       bool dynamicScissor = false,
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

    const auto vertexModule = shader(device, vertex, sizeof(vertex));
    const auto fragmentModule = shader(device, fragment, sizeof(fragment));
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pSpecializationInfo = fragmentConstants;
    stages[0].pName = stages[1].pName = "main";

    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_VIEWPORT};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = dynamicViewport ? 2u : 1u;
    dynamic.pDynamicStates = dynamicStates;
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
    config.pDynamicState = (dynamicScissor || dynamicViewport) ? &dynamic : nullptr;
    config.layout = layout;
    config.renderPass = pass;
    Pipeline pipeline;
    check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, pipeline.receive(device)));
    return pipeline;
}

} // namespace vt::boardvk
