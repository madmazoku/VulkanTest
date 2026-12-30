#include "render/vk/pipeline.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>
#include <iterator>
#include <stdexcept>

namespace vt::boardvk
{
namespace
{
ShaderModule shaderModule(VkDevice device, std::span<const std::uint32_t> code)
{
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    ShaderModule result;
    check(vkCreateShaderModule(device, &info, nullptr, result.receive(device)));
    return result;
}
} // namespace

VkPipelineColorBlendAttachmentState replaceColor(VkColorComponentFlags channels)
{
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = channels;
    return blend;
}

VkPipelineColorBlendAttachmentState combineColor(VkBlendOp operation, VkColorComponentFlags channels)
{
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.srcAlphaBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorBlendOp = blend.alphaBlendOp = operation;
    blend.colorWriteMask = channels;
    return blend;
}

Pipeline PipelineBuilder::make(VkRenderPass pass, VkPipelineLayout layout, const PipelineDesc& desc)
{
    if (cancelled_.load(std::memory_order_relaxed))
        throw std::runtime_error("Pipeline creation was cancelled");
    const auto started = SDL_GetTicksNS();
    const bool drawsColor = !desc.fragmentShader.empty();
    const auto vertexModule = shaderModule(device_, desc.vertexShader);
    const auto fragmentModule = drawsColor ? shaderModule(device_, desc.fragmentShader) : ShaderModule{};
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pSpecializationInfo = desc.fragmentConstants;
    stages[0].pName = stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = static_cast<std::uint32_t>(desc.vertexBuffers.size());
    input.pVertexBindingDescriptions = desc.vertexBuffers.data();
    input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(desc.vertexAttributes.size());
    input.pVertexAttributeDescriptions = desc.vertexAttributes.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = viewport.scissorCount = 1;
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = static_cast<std::uint32_t>(std::size(dynamicStates));
    dynamic.pDynamicStates = dynamicStates;

    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = desc.cull;
    // The projection flips Y for Vulkan, so counter-clockwise mesh faces stay counter-clockwise on
    // screen.
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1;
    if (desc.depthBias)
    {
        raster.depthBiasEnable = VK_TRUE;
        raster.depthBiasConstantFactor = desc.depthBias->constant;
        raster.depthBiasSlopeFactor = desc.depthBias->slope;
    }
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    if (desc.depth)
    {
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = desc.depth->write ? VK_TRUE : VK_FALSE;
        depth.depthCompareOp = desc.depth->compare;
    }
    VkPipelineColorBlendStateCreateInfo colors{};
    colors.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colors.attachmentCount = 1;
    colors.pAttachments = &desc.blend;

    VkGraphicsPipelineCreateInfo config{};
    config.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    config.stageCount = drawsColor ? 2u : 1u;
    config.pStages = stages;
    config.pVertexInputState = &input;
    config.pInputAssemblyState = &assembly;
    config.pViewportState = &viewport;
    config.pRasterizationState = &raster;
    config.pMultisampleState = &samples;
    config.pDepthStencilState = desc.depth ? &depth : nullptr;
    config.pColorBlendState = drawsColor ? &colors : nullptr;
    config.pDynamicState = &dynamic;
    config.layout = layout;
    config.renderPass = pass;
    Pipeline pipeline;
    check(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &config, nullptr, pipeline.receive(device_)));
    SDL_Log("Pipeline %s: %.1f ms", desc.name, double(SDL_GetTicksNS() - started) / 1.e6);
    built_.fetch_add(1, std::memory_order_relaxed);
    return pipeline;
}
} // namespace vt::boardvk
