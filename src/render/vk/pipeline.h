#pragma once

#include "render/vk/handles.h"
#include <cstdint>
#include <optional>
#include <span>

namespace vt::boardvk
{
inline constexpr VkColorComponentFlags rgbChannels =
    VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
inline constexpr VkColorComponentFlags allChannels = rgbChannels | VK_COLOR_COMPONENT_A_BIT;

// The new color replaces the old one.
VkPipelineColorBlendAttachmentState replaceColor(VkColorComponentFlags channels = allChannels);
// Combines the unscaled new and old colors, for example by addition.
VkPipelineColorBlendAttachmentState combineColor(VkBlendOp operation,
                                                 VkColorComponentFlags channels = allChannels);

struct DepthTest
{
    VkCompareOp compare = VK_COMPARE_OP_LESS;
    bool write = true;
};

struct DepthBias
{
    float constant = 0;
    float slope = 0;
};

// Triangle lists in the first subpass, one sample per pixel. The defaults suit a triangle that covers
// the target. Viewport and scissor are always dynamic, see coverTarget().
struct PipelineDesc
{
    std::span<const std::uint32_t> vertexShader;
    std::span<const std::uint32_t> fragmentShader{}; // Empty when the pass writes only depth.
    const VkSpecializationInfo* fragmentConstants = nullptr;
    // Empty when the vertex shader needs only the vertex index.
    std::span<const VkVertexInputBindingDescription> vertexBuffers{};
    std::span<const VkVertexInputAttributeDescription> vertexAttributes{};
    VkCullModeFlags cull = VK_CULL_MODE_NONE; // Front faces are counter-clockwise on the screen.
    std::optional<DepthTest> depth{};
    std::optional<DepthBias> depthBias{};
    VkPipelineColorBlendAttachmentState blend = replaceColor();
};

Pipeline makePipeline(VkDevice device, VkRenderPass pass, VkPipelineLayout layout, const PipelineDesc& desc);

// Sets the viewport and scissor to the whole target.
void coverTarget(VkCommandBuffer commands, VkExtent2D extent);
} // namespace vt::boardvk
